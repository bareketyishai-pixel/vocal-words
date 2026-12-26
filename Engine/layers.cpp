#include "layers.hpp"
#include "conv.hpp"
#include "model.hpp"
#include "tensor.hpp"
#include <Eigen/Dense>
#include <unsupported/Eigen/CXX11/Tensor>

// The functions below were rewritten by Bareket Studio to walk through memory in order.
// Results match the original demucs.cpp to rounding.
using ColMap = Eigen::Map<const Eigen::ArrayXXf>;

Eigen::Tensor3dXf demucscpp::group_norm(const Eigen::Tensor3dXf &x, const Eigen::Tensor1dXf &weight,
                                        const Eigen::Tensor1dXf &b, int num_groups, float eps)
{
    const Eigen::Index F = x.dimension(0), C = x.dimension(1), W = x.dimension(2);
    const Eigen::Index per = C / num_groups;
    Eigen::Tensor3dXf y(F, C, W);
    Eigen::Map<const Eigen::ArrayXf> gain(weight.data(), C), bias(b.data(), C);
    const float count = (float)(per * W);
    if (F == 1)
    {
        ColMap in(x.data(), C, W);
        Eigen::Map<Eigen::ArrayXXf> out(y.data(), C, W);
        for (int g = 0; g < num_groups; ++g)
        {
            auto part = in.middleRows(g * per, per);
            Eigen::ArrayXd sums = Eigen::ArrayXd::Zero(2);
            for (Eigen::Index w = 0; w < W; ++w) sums(0) += part.col(w).sum();
            const float mean = (float)(sums(0) / count);
            for (Eigen::Index w = 0; w < W; ++w) sums(1) += (part.col(w) - mean).square().sum();
            const float scale = 1.0f / std::sqrt((float)(sums(1) / (count - 1)) + eps);
            const Eigen::ArrayXf k = gain.segment(g * per, per) * scale;
            const Eigen::ArrayXf o = bias.segment(g * per, per) - k * mean;
            for (Eigen::Index w = 0; w < W; ++w) out.col(w).segment(g * per, per) = part.col(w) * k + o;
        }
        return y;
    }
    ColMap in(x.data(), F, C * W);
    Eigen::Map<Eigen::ArrayXXf> out(y.data(), F, C * W);
    for (int g = 0; g < num_groups; ++g)
    {
        Eigen::ArrayXf mean = Eigen::ArrayXf::Zero(F), var = Eigen::ArrayXf::Zero(F);
        for (Eigen::Index w = 0; w < W; ++w)
            for (Eigen::Index c = g * per; c < (g + 1) * per; ++c) mean += in.col(w * C + c);
        mean /= count;
        for (Eigen::Index w = 0; w < W; ++w)
            for (Eigen::Index c = g * per; c < (g + 1) * per; ++c) var += (in.col(w * C + c) - mean).square();
        const Eigen::ArrayXf scale = (var / (count - 1) + eps).sqrt().inverse();
        for (Eigen::Index w = 0; w < W; ++w)
            for (Eigen::Index c = g * per; c < (g + 1) * per; ++c)
                out.col(w * C + c) = (in.col(w * C + c) - mean) * scale * gain(c) + bias(c);
    }
    return y;
}

Eigen::Tensor3dXf demucscpp::group_norm_fused_gelu(const Eigen::Tensor3dXf &x, const Eigen::Tensor1dXf &weight,
                                                   const Eigen::Tensor1dXf &bias, float eps)
{
    Eigen::Tensor3dXf y = demucscpp::group_norm(x, weight, bias, 1, eps);
    fast::gelu(y.data(), y.size());
    return y;
}

Eigen::Tensor3dXf demucscpp::glu(const Eigen::Tensor3dXf &x, const int dim)
{
    Eigen::Index d[3] = {x.dimension(0), x.dimension(1), x.dimension(2)};
    d[dim] /= 2;
    Eigen::Tensor3dXf y(d[0], d[1], d[2]);
    Eigen::Index run = 1, runs = 1;          // contiguous stretch that belongs to one half
    for (int i = 0; i <= dim; ++i) run *= d[i];
    for (int i = dim + 1; i < 3; ++i) runs *= d[i];
    for (Eigen::Index r = 0; r < runs; ++r)
    {
        Eigen::Map<const Eigen::ArrayXf> a(x.data() + 2 * r * run, run), b(x.data() + (2 * r + 1) * run, run);
        Eigen::Map<Eigen::ArrayXf>(y.data() + r * run, run) = a / (1.0f + (-b).exp());
    }
    return y;
}

Eigen::Tensor3dXf demucscpp::layer_norm(const Eigen::Tensor3dXf &x, const Eigen::Tensor1dXf &weight,
                                        const Eigen::Tensor1dXf &bias, float eps)
{
    const Eigen::Index n = x.dimension(0) * x.dimension(1), W = x.dimension(2);
    Eigen::Tensor3dXf y(x.dimension(0), x.dimension(1), W);
    ColMap in(x.data(), n, W);
    Eigen::Map<Eigen::ArrayXXf> out(y.data(), n, W);
    Eigen::ArrayXf mean = Eigen::ArrayXf::Zero(n), var = Eigen::ArrayXf::Zero(n);
    for (Eigen::Index w = 0; w < W; ++w) mean += in.col(w);
    mean /= (float)W;
    for (Eigen::Index w = 0; w < W; ++w) var += (in.col(w) - mean).square();
    const Eigen::ArrayXf scale = (var / (float)(W - 1) + eps).sqrt().inverse();
    for (Eigen::Index w = 0; w < W; ++w) out.col(w) = (in.col(w) - mean) * scale * weight(w) + bias(w);
    return y;
}

void demucscpp::apply_dconv(const struct demucscpp::demucs_model &model,
                            Eigen::Tensor3dXf &y, int freq_idx, int encdec_idx,
                            int layer_idx, int mid_crop)
{
    // store another copy of y to sum back later
    Eigen::Tensor3dXf y_copy = y;

    // now dconv time

    switch (layer_idx)
    {
    case 0:
        y = demucscpp::conv1d<48, 6, 3, 1, 1, 1>(
            y,
            model.dconv_layers_0_conv1d_weight[freq_idx][encdec_idx][layer_idx]
                                              [0],
            model.dconv_layers_0_conv1d_bias[freq_idx][encdec_idx][layer_idx]
                                            [0]);
        break;
    case 1:
        y = demucscpp::conv1d<96, 12, 3, 1, 1, 1>(
            y,
            model.dconv_layers_0_conv1d_weight[freq_idx][encdec_idx][layer_idx]
                                              [0],
            model.dconv_layers_0_conv1d_bias[freq_idx][encdec_idx][layer_idx]
                                            [0]);
        break;
    case 2:
        y = demucscpp::conv1d<192, 24, 3, 1, 1, 1>(
            y,
            model.dconv_layers_0_conv1d_weight[freq_idx][encdec_idx][layer_idx]
                                              [0],
            model.dconv_layers_0_conv1d_bias[freq_idx][encdec_idx][layer_idx]
                                            [0]);
        break;
    case 3:
        y = demucscpp::conv1d<384, 48, 3, 1, 1, 1>(
            y,
            model.dconv_layers_0_conv1d_weight[freq_idx][encdec_idx][layer_idx]
                                              [0],
            model.dconv_layers_0_conv1d_bias[freq_idx][encdec_idx][layer_idx]
                                            [0]);
        break;
    };

    y = demucscpp::group_norm_fused_gelu(
        y,
        model.dconv_layers_1_groupnorm_weight[freq_idx][encdec_idx][layer_idx]
                                             [0],
        model.dconv_layers_1_groupnorm_bias[freq_idx][encdec_idx][layer_idx][0],
        1e-05);

    switch (layer_idx)
    {
    case 0:
        y = demucscpp::conv1d<6, 96, 1, 1, 0, 1>(
            y,
            model.dconv_layers_3_conv1d_weight[freq_idx][encdec_idx][layer_idx]
                                              [0],
            model.dconv_layers_3_conv1d_bias[freq_idx][encdec_idx][layer_idx]
                                            [0]);
        break;
    case 1:
        y = demucscpp::conv1d<12, 192, 1, 1, 0, 1>(
            y,
            model.dconv_layers_3_conv1d_weight[freq_idx][encdec_idx][layer_idx]
                                              [0],
            model.dconv_layers_3_conv1d_bias[freq_idx][encdec_idx][layer_idx]
                                            [0]);
        break;
    case 2:
        y = demucscpp::conv1d<24, 384, 1, 1, 0, 1>(
            y,
            model.dconv_layers_3_conv1d_weight[freq_idx][encdec_idx][layer_idx]
                                              [0],
            model.dconv_layers_3_conv1d_bias[freq_idx][encdec_idx][layer_idx]
                                            [0]);
        break;
    case 3:
        y = demucscpp::conv1d<48, 768, 1, 1, 0, 1>(
            y,
            model.dconv_layers_3_conv1d_weight[freq_idx][encdec_idx][layer_idx]
                                              [0],
            model.dconv_layers_3_conv1d_bias[freq_idx][encdec_idx][layer_idx]
                                            [0]);
        break;
    };

    y = demucscpp::group_norm(
        y,
        model.dconv_layers_4_groupnorm_weight[freq_idx][encdec_idx][layer_idx]
                                             [0],
        model.dconv_layers_4_groupnorm_bias[freq_idx][encdec_idx][layer_idx][0],
        1, 1e-05);

    y = demucscpp::glu(y, 1);

    y = demucscpp::layer_scale(
        y, model.dconv_layers_6_scale[freq_idx][encdec_idx][layer_idx][0]);

    // now we add y to itself
    y = y + y_copy;

    // store another copy of y to sum back later
    y_copy = y;

    // NEXT ENTIRE SUBSEQUENCE OF DCONV WITH SLIGHTLY DIFFERENT PARAMS

    // Conv1d(48, 6, kernel_size=(3,), stride=(1,), padding=(2,), dilation=(2,))
    switch (layer_idx)
    {
    case 0:
        y = demucscpp::conv1d<48, 6, 3, 1, 2, 2>(
            y,
            model.dconv_layers_0_conv1d_weight[freq_idx][encdec_idx][layer_idx]
                                              [1],
            model.dconv_layers_0_conv1d_bias[freq_idx][encdec_idx][layer_idx]
                                            [1]);
        break;
    case 1:
        y = demucscpp::conv1d<96, 12, 3, 1, 2, 2>(
            y,
            model.dconv_layers_0_conv1d_weight[freq_idx][encdec_idx][layer_idx]
                                              [1],
            model.dconv_layers_0_conv1d_bias[freq_idx][encdec_idx][layer_idx]
                                            [1]);
        break;
    case 2:
        y = demucscpp::conv1d<192, 24, 3, 1, 2, 2>(
            y,
            model.dconv_layers_0_conv1d_weight[freq_idx][encdec_idx][layer_idx]
                                              [1],
            model.dconv_layers_0_conv1d_bias[freq_idx][encdec_idx][layer_idx]
                                            [1]);
        break;
    case 3:
        y = demucscpp::conv1d<384, 48, 3, 1, 2, 2>(
            y,
            model.dconv_layers_0_conv1d_weight[freq_idx][encdec_idx][layer_idx]
                                              [1],
            model.dconv_layers_0_conv1d_bias[freq_idx][encdec_idx][layer_idx]
                                            [1]);
        break;
    };

    Eigen::Tensor3dXf y_cropped =
        y.slice(Eigen::array<Eigen::Index, 3>({0, 0, 0}),
                Eigen::array<Eigen::Index, 3>(
                    {y.dimension(0), y.dimension(1), mid_crop}));

    y = y_cropped;

    y = demucscpp::group_norm_fused_gelu(
        y,
        model.dconv_layers_1_groupnorm_weight[freq_idx][encdec_idx][layer_idx]
                                             [1],
        model.dconv_layers_1_groupnorm_bias[freq_idx][encdec_idx][layer_idx][1],
        1e-05);

    // Conv1d(6, 96, kernel_size=(1,), stride=(1,))
    switch (layer_idx)
    {
    case 0:
        y = demucscpp::conv1d<6, 96, 1, 1, 0, 1>(
            y,
            model.dconv_layers_3_conv1d_weight[freq_idx][encdec_idx][layer_idx]
                                              [1],
            model.dconv_layers_3_conv1d_bias[freq_idx][encdec_idx][layer_idx]
                                            [1]);
        break;
    case 1:
        y = demucscpp::conv1d<12, 192, 1, 1, 0, 1>(
            y,
            model.dconv_layers_3_conv1d_weight[freq_idx][encdec_idx][layer_idx]
                                              [1],
            model.dconv_layers_3_conv1d_bias[freq_idx][encdec_idx][layer_idx]
                                            [1]);
        break;
    case 2:
        y = demucscpp::conv1d<24, 384, 1, 1, 0, 1>(
            y,
            model.dconv_layers_3_conv1d_weight[freq_idx][encdec_idx][layer_idx]
                                              [1],
            model.dconv_layers_3_conv1d_bias[freq_idx][encdec_idx][layer_idx]
                                            [1]);
        break;
    case 3:
        y = demucscpp::conv1d<48, 768, 1, 1, 0, 1>(
            y,
            model.dconv_layers_3_conv1d_weight[freq_idx][encdec_idx][layer_idx]
                                              [1],
            model.dconv_layers_3_conv1d_bias[freq_idx][encdec_idx][layer_idx]
                                            [1]);
        break;
    };

    y = demucscpp::group_norm(
        y,
        model.dconv_layers_4_groupnorm_weight[freq_idx][encdec_idx][layer_idx]
                                             [1],
        model.dconv_layers_4_groupnorm_bias[freq_idx][encdec_idx][layer_idx][1],
        1, 1e-05);

    y = demucscpp::glu(y, 1);
    y = demucscpp::layer_scale(
        y, model.dconv_layers_6_scale[freq_idx][encdec_idx][layer_idx][1]);

    // if y_copy is shorter than y in the last dim
    // pad the last dim with zeros to match

    if (y_copy.dimension(2) < y.dimension(2))
    {
        // pad the last dim with zeros to match
        Eigen::Tensor3dXf padded_tensor_copy(
            y_copy.dimension(0), y_copy.dimension(1), y.dimension(2));
        padded_tensor_copy.setZero();
        padded_tensor_copy.slice(Eigen::array<Eigen::Index, 3>({0, 0, 0}),
                                 y_copy.dimensions()) = y_copy;
        y_copy = padded_tensor_copy;
    }

    // now sum with itself
    y = y + y_copy;
}

void demucscpp::common_encoder_layer(
    Eigen::Tensor3dXf &q,       // q = x = frequency
    const Eigen::Tensor3dXf &k, // k = xt = time
    const Eigen::Tensor1dXf &norm1_weight, const Eigen::Tensor1dXf &norm1_bias,
    const Eigen::Tensor1dXf &norm2_weight, const Eigen::Tensor1dXf &norm2_bias,
    const Eigen::MatrixXf &in_proj_weight, const Eigen::VectorXf &in_proj_bias,
    const Eigen::MatrixXf &out_proj_weight,
    const Eigen::VectorXf &out_proj_bias, const Eigen::VectorXf &gamma1_scale,
    const Eigen::Tensor1dXf &norm3_weight, const Eigen::Tensor1dXf &norm3_bias,
    const Eigen::MatrixXf &linear1_weight, const Eigen::VectorXf &linear1_bias,
    const Eigen::MatrixXf &linear2_weight, const Eigen::VectorXf &linear2_bias,
    const Eigen::VectorXf &gamma2_scale,
    const Eigen::Tensor1dXf &norm_out_weight,
    const Eigen::Tensor1dXf &norm_out_bias, const int num_heads,
    // optional params
    float eps, const bool self_attention)
{
    // Normalize x using the norm1 weights and biases
    Eigen::Tensor3dXf q_norm =
        demucscpp::layer_norm(q, norm1_weight, norm1_bias, eps);

    Eigen::Tensor3dXf k_norm;
    if (self_attention)
    {
        k_norm = q_norm;
    }
    else
    {
        k_norm = demucscpp::layer_norm(k, norm2_weight, norm2_bias, eps);
    }

    // Cross-attention block
    // Compute Q, K, V matrices

    int B = q.dimension(0);
    int T = q.dimension(1);
    int C = q.dimension(2);

    int S = k.dimension(1);

    // Reshape q, k to 2D matrix of dimensions (T*B, C)

    // Use Eigen::Map to avoid manual loops for reshaping
    Eigen::MatrixXf q_norm_2d =
        Eigen::Map<const Eigen::MatrixXf>(q_norm.data(), T, C);
    Eigen::MatrixXf k_norm_2d =
        Eigen::Map<const Eigen::MatrixXf>(k_norm.data(), S, C);

    // Compute Q, K, V matrices
    Eigen::MatrixXf Q =
        q_norm_2d * in_proj_weight.block(0, 0, C, C).transpose();
    Eigen::MatrixXf K =
        k_norm_2d * in_proj_weight.block(C, 0, C, C).transpose();
    Eigen::MatrixXf V =
        k_norm_2d * in_proj_weight.block(2 * C, 0, C, C).transpose();

    Eigen::VectorXf q_bias = in_proj_bias.segment(0, C);
    Eigen::VectorXf k_bias = in_proj_bias.segment(C, C);
    Eigen::VectorXf v_bias = in_proj_bias.segment(2 * C, C);

    // copied from linear layer: ff1.rowwise() += linear1_bias.transpose();
    Q.rowwise() += q_bias.transpose();
    K.rowwise() += k_bias.transpose();
    V.rowwise() += v_bias.transpose();

    int head_split = C / num_heads;

    // map matrices to tensors
    Eigen::Tensor3dXf Q_heads =
        Eigen::TensorMap<Eigen::Tensor3dXf>(Q.data(), T, head_split, num_heads);
    Eigen::Tensor3dXf K_heads =
        Eigen::TensorMap<Eigen::Tensor3dXf>(K.data(), S, head_split, num_heads);
    Eigen::Tensor3dXf V_heads =
        Eigen::TensorMap<Eigen::Tensor3dXf>(V.data(), S, head_split, num_heads);

    Eigen::MatrixXf cross_attn_out(T, C);

    for (int h = 0; h < num_heads; ++h)
    {
        // Extract the h-th head from Q_heads and K_heads
        Eigen::Tensor2dXf Q_head_tensor = Q_heads.chip(h, 2);
        Eigen::Tensor2dXf K_head_tensor = K_heads.chip(h, 2);
        Eigen::Tensor2dXf V_head_tensor = V_heads.chip(h, 2);

        // Reshape the tensors to matrices
        Eigen::Map<Eigen::MatrixXf> Q_head(Q_head_tensor.data(), T, head_split);
        Eigen::Map<Eigen::MatrixXf> K_head(K_head_tensor.data(), S, head_split);
        Eigen::Map<Eigen::MatrixXf> V_head(V_head_tensor.data(), S, head_split);

        // Compute the dot product of Q_head and K_head
        Eigen::MatrixXf dot_product =
            Q_head * K_head.transpose() / std::sqrt((float)head_split);

        // Apply softmax to the dot product
        const Eigen::ArrayXf max_vals = dot_product.rowwise().maxCoeff();
        Eigen::MatrixXf &softmax_scores = dot_product;
        Eigen::ArrayXf row_sums = Eigen::ArrayXf::Zero(T);
        for (int c = 0; c < S; ++c)
        {
            softmax_scores.col(c).array() = (dot_product.col(c).array() - max_vals).exp();
            row_sums += softmax_scores.col(c).array();
        }
        row_sums = row_sums.inverse();
        for (int c = 0; c < S; ++c) softmax_scores.col(c).array() *= row_sums;

        Eigen::MatrixXf cross_attn_head = softmax_scores * V_head;
        cross_attn_out.block(0, h * head_split, T, head_split) =
            cross_attn_head;
    }

    // Copy q into q_2d (Map q to 2D matrix)
    Eigen::Map<Eigen::MatrixXf> q_2d(q.data(), T, C);

    // Apply output projection with gamma1_scale
    Eigen::MatrixXf out_proj = cross_attn_out * out_proj_weight.transpose();
    out_proj.array().rowwise() += out_proj_bias.transpose().array();
    out_proj = out_proj.array().rowwise() * gamma1_scale.transpose().array();

    // Add to q
    q_2d += out_proj;

    // before feedforward, apply norm3 to x i.e. q
    q_norm = demucscpp::layer_norm(q, norm3_weight, norm3_bias, eps);
    q_norm_2d = Eigen::Map<const Eigen::MatrixXf>(q_norm.data(), T, C);

    // Feedforward block
    // Linear layer 1
    Eigen::MatrixXf ff1 = q_norm_2d * linear1_weight.transpose();
    ff1.rowwise() += linear1_bias.transpose();

    fast::gelu(ff1.data(), ff1.size());

    // Linear layer 2
    Eigen::MatrixXf ff2 = ff1 * linear2_weight.transpose();
    ff2.rowwise() += linear2_bias.transpose();

    // Apply gamma_2 scale directly on 2D matrix
    ff2 = ff2.array().rowwise() * gamma2_scale.transpose().array();

    // now x = x + self.gamma_2(self._ff_block(self.norm3(q))))
    q_2d += ff2;

    // Map the 2D data back into a 3D tensor with dimensions (T, B, C)
    q = Eigen::TensorMap<Eigen::Tensor3dXf>(q_2d.data(), T, B, C);

    // Swap the first and last dimensions to get a tensor with dimensions (B, C,
    // T)
    Eigen::array<Eigen::Index, 3> permute_dims_3 = {1, 2, 0};
    Eigen::Tensor3dXf q_shuf = q.shuffle(permute_dims_3);

    // Normalize the output with norm_out/MyGroupNorm
    q = demucscpp::group_norm(q_shuf, norm_out_weight, norm_out_bias, 1, eps);

    Eigen::array<Eigen::Index, 3> permute_dims_4 = {0, 2, 1};
    q_shuf = q.shuffle(permute_dims_4);

    q = q_shuf;
}
