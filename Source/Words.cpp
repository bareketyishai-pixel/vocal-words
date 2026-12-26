#include "Words.h"
#include <cmath>
#include <algorithm>

namespace words
{
juce::String normalise (const juce::String& s)
{
    juce::String out;
    for (auto p = s.getCharPointer(); ! p.isEmpty();)
    {
        auto c = p.getAndAdvance();
        switch (c)   // final letters
        {
            case 0x5DA: c = 0x5DB; break;
            case 0x5DD: c = 0x5DE; break;
            case 0x5DF: c = 0x5E0; break;
            case 0x5E3: c = 0x5E4; break;
            case 0x5E5: c = 0x5E6; break;
            default: break;
        }
        if ((c >= 0x5D0 && c <= 0x5EA) || juce::CharacterFunctions::isLetterOrDigit (c))
            if (! (c >= 0x591 && c <= 0x5C7))   // vowel points
                out += juce::String::charToString (juce::CharacterFunctions::toLowerCase (c));
    }
    return out;
}

float similarity (const juce::String& a, const juce::String& b)
{
    const int n = a.length(), m = b.length();
    if (n == 0 || m == 0) return 0;
    std::vector<int> row ((size_t) m + 1);
    for (int j = 0; j <= m; ++j) row[(size_t) j] = j;
    for (int i = 1; i <= n; ++i)
    {
        int diag = row[0];
        row[0] = i;
        for (int j = 1; j <= m; ++j)
        {
            const int up = row[(size_t) j];
            row[(size_t) j] = std::min ({ up + 1, row[(size_t) j - 1] + 1, diag + (a[i - 1] == b[j - 1] ? 0 : 1) });
            diag = up;
        }
    }
    return 1.0f - (float) row[(size_t) m] / (float) std::max (n, m);
}

static std::vector<float> levels (const std::vector<float>& x, int hop)
{
    std::vector<float> db;
    for (size_t i = 0; i < x.size(); i += (size_t) hop)
    {
        double sum = 0;
        const size_t e = std::min (x.size(), i + (size_t) hop);
        for (size_t k = i; k < e; ++k) sum += (double) x[k] * x[k];
        db.push_back ((float) (10.0 * std::log10 (sum / (double) (e - i) + 1e-12)));
    }
    return db;
}

static float threshold (const std::vector<float>& db)
{
    float peak = -120.0f;
    for (auto d : db) peak = std::max (peak, d);
    return std::max (-58.0f, peak - 34.0f);
}

std::vector<Span> findVoice (const std::vector<float>& mono, int sr)
{
    std::vector<Span> out;
    if (mono.empty()) return out;
    const int hop = sr / 50, n = (int) mono.size();
    const auto db = levels (mono, hop);
    const float th = threshold (db);
    const int join = sr * 45 / 100, pad = sr * 15 / 100;
    for (int f = 0; f < (int) db.size(); ++f)
    {
        if (db[(size_t) f] < th) continue;
        const int b = f * hop, e = std::min (n, b + hop);
        if (! out.empty() && b - out.back().end <= join) out.back().end = e;
        else out.push_back ({ b, e });
    }
    out.erase (std::remove_if (out.begin(), out.end(), [sr] (const Span& s) { return s.end - s.begin < sr / 12; }), out.end());
    for (auto& s : out) { s.begin = std::max (0, s.begin - pad); s.end = std::min (n, s.end + pad); }
    return out;
}

std::vector<Span> makeChunks (const std::vector<Span>& voice, const std::vector<float>& mono, int sr, double maxSeconds)
{
    const int maxLen = (int) (maxSeconds * sr), hop = sr / 50;
    std::vector<Span> out;
    for (auto v : voice)
    {
        while (v.end - v.begin > maxLen)   // one long phrase: cut at its quietest point
        {
            int best = v.begin + maxLen;
            double low = 1e30;
            for (int p = v.begin + maxLen / 2; p + hop * 3 < v.begin + maxLen; p += hop)
            {
                double s = 0;
                for (int k = p; k < p + hop * 3; ++k) s += (double) mono[(size_t) k] * mono[(size_t) k];
                if (s < low) { low = s; best = p + hop * 3 / 2; }
            }
            out.push_back ({ v.begin, best });
            v.begin = best;
        }
        if (! out.empty() && v.end - out.back().begin <= maxLen && v.begin - out.back().end < 4 * sr) out.back().end = v.end;
        else out.push_back (v);
    }
    return out;
}

void tidyEnds (std::vector<TimedWord>& w, const std::vector<float>& mono, int sr)
{
    if (w.empty() || mono.empty()) return;
    const int hop = sr / 50;
    const auto db = levels (mono, hop);
    const float th = threshold (db);
    const double total = (double) mono.size() / sr;
    std::stable_sort (w.begin(), w.end(), [] (auto& a, auto& b) { return a.t0 < b.t0; });
    for (size_t i = 0; i < w.size(); ++i)
    {
        w[i].t0 = juce::jlimit (0.0, total, w[i].t0);
        const double next = i + 1 < w.size() ? std::max (w[i].t0 + 0.05, w[i + 1].t0) : total;
        const double from = std::max (w[i].t0 + 0.06, std::min (w[i].t1, next));
        int f = (int) (from * sr / hop), quiet = 0;
        double end = from;
        for (; f < (int) db.size() && (double) f * hop / sr < next; ++f)
        {
            if (db[(size_t) f] >= th) { quiet = 0; end = (double) (f + 1) * hop / sr; }
            else if (++quiet > 4) break;
        }
        w[i].t1 = std::min (next, std::max (end, w[i].t0 + 0.05));
        if (i + 1 < w.size() && w[i + 1].t0 < w[i].t1) w[i + 1].t0 = w[i].t1;
    }
}

void breakLines (std::vector<TimedWord>& w)
{
    int count = 0;
    for (size_t i = 0; i < w.size(); ++i)
    {
        const bool gap = i > 0 && w[i].t0 - w[i - 1].t1 > 0.55;
        w[i].newLine = i == 0 || (gap && count >= 2) || count >= 9;
        count = w[i].newLine ? 1 : count + 1;
    }
}

std::vector<TimedWord> alignLyrics (const juce::String& lyrics, const std::vector<TimedWord>& heard, double from, double to)
{
    std::vector<TimedWord> out;
    std::vector<juce::String> a, b;
    for (auto& line : juce::StringArray::fromLines (lyrics))
    {
        bool first = true;
        for (auto& t : juce::StringArray::fromTokens (line, " \t", ""))
        {
            auto key = normalise (t);
            if (key.isEmpty()) continue;
            out.push_back ({ t.trim(), 0, 0, first });
            a.push_back (key);
            first = false;
        }
    }
    for (auto& h : heard) b.push_back (normalise (h.text));
    const int n = (int) a.size(), m = (int) b.size();
    if (n == 0) return out;

    // Best path through both word lists
    const float gap = -0.45f;
    std::vector<float> s ((size_t) (n + 1) * (size_t) (m + 1));
    std::vector<char> dir (s.size());
    auto at = [m] (int i, int j) { return (size_t) i * (size_t) (m + 1) + (size_t) j; };
    for (int i = 1; i <= n; ++i) { s[at (i, 0)] = gap * (float) i; dir[at (i, 0)] = 1; }
    for (int j = 1; j <= m; ++j) { s[at (0, j)] = gap * (float) j; dir[at (0, j)] = 2; }
    for (int i = 1; i <= n; ++i)
        for (int j = 1; j <= m; ++j)
        {
            const float sim = similarity (a[(size_t) i - 1], b[(size_t) j - 1]);
            const float d = s[at (i - 1, j - 1)] + sim * 2.0f - 1.0f;
            const float u = s[at (i - 1, j)] + gap, l = s[at (i, j - 1)] + gap;
            const float best = std::max ({ d, u, l });
            s[at (i, j)] = best;
            dir[at (i, j)] = best == d ? (char) 0 : best == u ? (char) 1 : (char) 2;
        }
    std::vector<int> match ((size_t) n, -1);
    for (int i = n, j = m; i > 0 || j > 0;)
    {
        const auto d = dir[at (i, j)];
        if (d == 0)
        {
            if (similarity (a[(size_t) i - 1], b[(size_t) j - 1]) >= 0.4f) match[(size_t) i - 1] = j - 1;
            --i; --j;
        }
        else if (d == 1) --i;
        else --j;
    }

    // Matched words take the heard times; the rest share the space between them
    for (int i = 0; i < n;)
    {
        if (match[(size_t) i] >= 0)
        {
            out[(size_t) i].t0 = heard[(size_t) match[(size_t) i]].t0;
            out[(size_t) i].t1 = heard[(size_t) match[(size_t) i]].t1;
            ++i;
            continue;
        }
        int e = i;
        while (e < n && match[(size_t) e] < 0) ++e;
        const int hPrev = i > 0 ? match[(size_t) i - 1] : -1, hNext = e < n ? match[(size_t) e] : m;
        double lo = i > 0 ? out[(size_t) i - 1].t1 : from;
        double hi = e < n ? heard[(size_t) hNext].t0 : std::max (to, lo);
        if (hNext - hPrev > 1)   // something was heard here, only misunderstood
        {
            lo = std::max (lo, heard[(size_t) hPrev + 1].t0);
            hi = std::min (hi, heard[(size_t) hNext - 1].t1);
        }
        const int run = e - i;
        const double need = 0.12 * run;
        const bool heardHere = hNext - hPrev > 1;
        if (m > 0 && ! heardHere)
        {
            // Lyrics that were not part of this recording must not push the others around
            const double room = hi - lo + (i > 0 ? (out[(size_t) i - 1].t1 - out[(size_t) i - 1].t0) * 0.6 : 0.0);
            const bool edge = i == 0 || e == n;
            if (edge ? hi - lo < need : room < 0.08 * run)
            {
                for (int k = i; k < e; ++k) out[(size_t) k].t0 = out[(size_t) k].t1 = -1.0;
                i = e;
                continue;
            }
            if (i == 0) lo = std::max (lo, hi - 0.6 * run);
            if (e == n) hi = std::min (hi, lo + 0.6 * run);
        }
        if (hi - lo < need)
        {
            if (i > 0)   // borrow from the end of the previous word
            {
                const double p0 = out[(size_t) i - 1].t0;
                lo = std::max (p0 + (out[(size_t) i - 1].t1 - p0) * 0.4, hi - need);
                out[(size_t) i - 1].t1 = std::min (out[(size_t) i - 1].t1, lo);
            }
            if (e == n) hi = std::max (hi, lo + need);
            hi = std::max (hi, lo + 0.02 * run);
        }
        double chars = 0, pos = lo;
        for (int k = i; k < e; ++k) chars += a[(size_t) k].length() + 1;
        for (int k = i; k < e; ++k)
        {
            out[(size_t) k].t0 = pos;
            pos += (hi - lo) * (a[(size_t) k].length() + 1) / chars;
            out[(size_t) k].t1 = pos;
        }
        i = e;
    }
    bool carry = false;
    std::vector<TimedWord> kept;
    for (auto& w : out)
    {
        if (w.t1 < 0) { carry = carry || w.newLine; continue; }
        w.newLine = w.newLine || carry;
        carry = false;
        kept.push_back (w);
    }
    out.swap (kept);
    for (int i = 1; i < (int) out.size(); ++i)
    {
        out[(size_t) i].t0 = std::max (out[(size_t) i].t0, out[(size_t) i - 1].t0 + 0.02);
        out[(size_t) i - 1].t1 = std::min (out[(size_t) i - 1].t1, out[(size_t) i].t0);
        out[(size_t) i].t1 = std::max (out[(size_t) i].t1, out[(size_t) i].t0 + 0.02);
    }
    return out;
}
}
