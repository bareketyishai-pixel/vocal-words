// Convolutions for Demucs, rewritten by Bareket Studio for speed (MIT, like demucs.cpp).
// Tensors are column-major, so all channels of one position lie next to each other in memory:
// a convolution is one matrix product over neatly packed patches.
#ifndef CONV_HPP
#define CONV_HPP

#include "tensor.hpp"

namespace fast
{
using Index = Eigen::Index;

inline void gelu(float *p, Index n)
{
    const Index step = 4096;
    for (Index i = 0; i < n; i += step)
    {
        const Index m = std::min(step, n - i);
        Eigen::TensorMap<Eigen::Tensor<float, 1>> v(p + i, m);
        v = v * ((v * 0.70710678118654752f).erf() * 0.5f + 0.5f);
    }
}

struct Shape
{
    int kh, kw, sh, sw, ph, pw, dh, dw;
};

/** x: (in, H, W), w: (out, in, kh, kw), y: (out, outH, outW) */
inline void conv(const float *x, Index in, Index H, Index W, const float *w, const float *b, Index out,
                 const Shape &s, float *y, Index outH, Index outW, bool activate)
{
    const Index K = in * s.kh * s.kw;
    Eigen::Map<const Eigen::MatrixXf> weights(w, out, K);
    Eigen::Map<const Eigen::VectorXf> bias(b, out);
    // Rows the kernel really reaches; the original leaves the rest at zero
    const Index realH = std::min<Index>(outH, (H + 2 * s.ph - s.dh * (s.kh - 1) - 1 + s.sh - 1) / s.sh + 1);
    if (realH < outH) std::fill(y, y + out * outH * outW, 0.0f);
    const bool direct = s.kh == 1 && s.kw == 1 && s.sh == 1 && s.sw == 1 && s.ph == 0 && s.pw == 0;
    const Index block = std::max<Index>(64, std::min<Index>(4096, 1 << 20 >> 2) / std::max<Index>(1, K / 256 + 1));
    Eigen::MatrixXf patch;
    if (!direct) patch.resize(K, block);

    for (Index ow = 0; ow < outW; ++ow)
        for (Index h0 = 0; h0 < realH; h0 += block)
        {
            const Index n = std::min(block, realH - h0);
            Eigen::Map<Eigen::MatrixXf> dst(y + out * (h0 + outH * ow), out, n);
            if (direct)
            {
                dst.noalias() = weights * Eigen::Map<const Eigen::MatrixXf>(x + in * (h0 + H * ow), in, n);
            }
            else
            {
                for (Index i = 0; i < n; ++i)
                {
                    float *p = patch.data() + K * i;
                    for (int kw = 0; kw < s.kw; ++kw)
                    {
                        const Index iw = ow * s.sw + kw * s.dw - s.pw;
                        for (int kh = 0; kh < s.kh; ++kh, p += in)
                        {
                            const Index ih = (h0 + i) * s.sh + kh * s.dh - s.ph;
                            if (iw >= 0 && iw < W && ih >= 0 && ih < H)
                                std::memcpy(p, x + in * (ih + H * iw), sizeof(float) * (size_t)in);
                            else
                                std::memset(p, 0, sizeof(float) * (size_t)in);
                        }
                    }
                }
                dst.noalias() = weights * patch.leftCols(n);
            }
            dst.colwise() += bias;
            if (activate) gelu(dst.data(), out * n);
        }
}

/** Transposed convolution along H. x: (in, H, W), w: (in, out, k), y: (out, outH, W) */
inline void conv_tr(const float *x, Index in, Index H, Index W, const float *w, const float *b, Index out, int k,
                    int stride, int pad, float *y, Index outH, bool activate)
{
    Eigen::MatrixXf weights(out * k, in);      // rows: all outputs of tap 0, then of tap 1...
    for (Index t = 0; t < k; ++t)
        weights.middleRows(out * t, out) = Eigen::Map<const Eigen::MatrixXf>(w + in * out * t, in, out).transpose();
    Eigen::Map<const Eigen::VectorXf> bias(b, out);
    std::fill(y, y + out * outH * W, 0.0f);
    const Index block = 1024;
    Eigen::MatrixXf spread(out * k, std::min(block, H));
    for (Index ow = 0; ow < W; ++ow)
        for (Index h0 = 0; h0 < H; h0 += block)
        {
            const Index n = std::min(block, H - h0);
            spread.leftCols(n).noalias() = weights * Eigen::Map<const Eigen::MatrixXf>(x + in * (h0 + H * ow), in, n);
            for (Index i = 0; i < n; ++i)
            {
                const Index at = (h0 + i) * stride - pad;
                const Index a = std::max<Index>(0, -at), e = std::min<Index>(k, outH - at);
                if (e > a)
                    Eigen::Map<Eigen::ArrayXf>(y + out * (at + a + outH * ow), out * (e - a)) +=
                        spread.col(i).segment(out * a, out * (e - a)).array();
            }
        }
    Eigen::Map<Eigen::MatrixXf>(y, out, outH * W).colwise() += bias;
    if (activate) gelu(y, out * outH * W);
}

inline int out_size(int n, int pad, int k, int stride)
{
    return (int)std::ceil((float)(n + 2 * pad - (k - 1) - 1) / (float)stride) + 1;
}
} // namespace fast

namespace demucscpp
{
template <int in, int out, int kh, int kw, int sh, int sw, int ph, int pw, int dh, int dw>
Eigen::Tensor3dXf conv2d(const Eigen::Tensor3dXf &x, const Eigen::Tensor4dXf &w, const Eigen::Tensor1dXf &b,
                         bool activate = false)
{
    const int H = (int)x.dimension(1), W = (int)x.dimension(2);
    const int oh = fast::out_size(H, ph, kh, sh), ow = fast::out_size(W, pw, kw, sw);
    Eigen::Tensor3dXf y(out, oh, ow);
    fast::conv(x.data(), in, H, W, w.data(), b.data(), out, {kh, kw, sh, sw, ph, pw, dh, dw}, y.data(), oh, ow, activate);
    return y;
}

template <int in, int out, int kh, int kw, int sh, int sw, int ph, int pw, int dh, int dw>
Eigen::Tensor3dXf conv2d_fused_gelu(const Eigen::Tensor3dXf &x, const Eigen::Tensor4dXf &w, const Eigen::Tensor1dXf &b)
{
    return conv2d<in, out, kh, kw, sh, sw, ph, pw, dh, dw>(x, w, b, true);
}

/** x: (batch, in, T) */
template <int in, int out, int k, int stride, int pad, int dilation>
Eigen::Tensor3dXf conv1d(const Eigen::Tensor3dXf &x, const Eigen::Tensor3dXf &w, const Eigen::Tensor1dXf &b,
                         bool activate = false)
{
    const int B = (int)x.dimension(0), T = (int)x.dimension(2);
    const int ot = fast::out_size(T, pad, k, stride);
    const fast::Shape s{k, 1, stride, 1, pad, 0, dilation, 1};
    if (B == 1)
    {
        Eigen::Tensor3dXf y(1, out, ot);
        fast::conv(x.data(), in, T, 1, w.data(), b.data(), out, s, y.data(), ot, 1, activate);
        return y;
    }
    const Eigen::Tensor3dXf xs = x.shuffle(Eigen::array<Eigen::Index, 3>({1, 2, 0}));
    Eigen::Tensor3dXf y(out, ot, B);
    fast::conv(xs.data(), in, T, B, w.data(), b.data(), out, s, y.data(), ot, B, activate);
    return y.shuffle(Eigen::array<Eigen::Index, 3>({2, 0, 1}));
}

template <int in, int out, int k, int stride, int pad, int dilation>
Eigen::Tensor3dXf conv1d_fused_gelu(const Eigen::Tensor3dXf &x, const Eigen::Tensor3dXf &w, const Eigen::Tensor1dXf &b)
{
    return conv1d<in, out, k, stride, pad, dilation>(x, w, b, true);
}

template <int in, int out, int kh, int kw, int sh, int sw, int ph, int pw, int dh, int dw>
Eigen::Tensor3dXf conv2d_tr(const Eigen::Tensor3dXf &x, const Eigen::Tensor4dXf &w, const Eigen::Tensor1dXf &b,
                            bool activate = false)
{
    static_assert(kw == 1 && sw == 1 && pw == 0 && dh == 1 && dw == 1, "only what Demucs needs");
    const int H = (int)x.dimension(1), W = (int)x.dimension(2), oh = (H - 1) * sh + kh - 2 * ph;
    Eigen::Tensor3dXf y(out, oh, W);
    fast::conv_tr(x.data(), in, H, W, w.data(), b.data(), out, kh, sh, ph, y.data(), oh, activate);
    return y;
}

template <int in, int out, int kh, int kw, int sh, int sw, int ph, int pw, int dh, int dw>
Eigen::Tensor3dXf conv2d_tr_fused_gelu(const Eigen::Tensor3dXf &x, const Eigen::Tensor4dXf &w, const Eigen::Tensor1dXf &b)
{
    return conv2d_tr<in, out, kh, kw, sh, sw, ph, pw, dh, dw>(x, w, b, true);
}

template <int in, int out, int k, int stride, int pad, int dilation>
Eigen::Tensor3dXf conv1d_tr(const Eigen::Tensor3dXf &x, const Eigen::Tensor3dXf &w, const Eigen::Tensor1dXf &b,
                            bool activate = false)
{
    static_assert(dilation == 1, "only what Demucs needs");
    const int B = (int)x.dimension(0), T = (int)x.dimension(2), ot = (T - 1) * stride + k - 2 * pad;
    if (B == 1)
    {
        Eigen::Tensor3dXf y(1, out, ot);
        fast::conv_tr(x.data(), in, T, 1, w.data(), b.data(), out, k, stride, pad, y.data(), ot, activate);
        return y;
    }
    const Eigen::Tensor3dXf xs = x.shuffle(Eigen::array<Eigen::Index, 3>({1, 2, 0}));
    Eigen::Tensor3dXf y(out, ot, B);
    fast::conv_tr(xs.data(), in, T, B, w.data(), b.data(), out, k, stride, pad, y.data(), ot, activate);
    return y.shuffle(Eigen::array<Eigen::Index, 3>({2, 0, 1}));
}

template <int in, int out, int k, int stride, int pad, int dilation>
Eigen::Tensor3dXf conv1d_tr_fused_gelu(const Eigen::Tensor3dXf &x, const Eigen::Tensor3dXf &w, const Eigen::Tensor1dXf &b)
{
    return conv1d_tr<in, out, k, stride, pad, dilation>(x, w, b, true);
}
} // namespace demucscpp

#endif
