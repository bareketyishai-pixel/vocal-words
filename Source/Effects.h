// Vocal Words - (c) Bareket Studio - AGPLv3
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>
#include <cmath>
#include "Words.h"

struct FxSettings
{
    double bpm = 120;
    float delayBeats = 0.5f, delayFeedback = 0.45f, delayLevel = 0.6f, delayTone = 0.5f;
    bool pingPong = true;
    float reverbSize = 0.7f, reverbTone = 0.5f, reverbLevel = 0.5f;
    float stutterBeats = 0.25f, stutterLevel = 1.0f;
    float output = 1.0f;
};

/** Runs the voice through; only samples that belong to a marked word reach the effects. */
class WordEffects
{
public:
    void prepare (double sampleRate, int maxBlock)
    {
        sr = sampleRate;
        const int len = (int) (sr * 4.1);
        for (auto& l : line) l.assign ((size_t) len, 0.0f);
        for (auto& c : slice) c.assign ((size_t) (sr * 2.1), 0.0f);
        wet.setSize (2, maxBlock);
        reverb.setSampleRate (sr);
        delayTime.reset (sr, 0.08);
        sendD.reset (sr, 0.006); sendR.reset (sr, 0.006); stut.reset (sr, 0.004); out.reset (sr, 0.02);
        reset();
    }

    void reset()
    {
        for (auto& l : line) std::fill (l.begin(), l.end(), 0.0f);
        writePos = 0; lp[0] = lp[1] = hp[0] = hp[1] = 0;
        reverb.reset(); current = -1; first = true;
    }

    /** Call when the list of marked words was replaced. */
    void listChanged() { current = -2; }

    /** ppq is the song position of the first sample; playing=false lets tails ring out only. */
    void process (float* L, float* R, int n, const std::vector<Word>& marked, double ppq, bool playing, const FxSettings& s)
    {
        const double perSample = s.bpm / 60.0 / sr;
        const int size = (int) line[0].size();
        delayTime.setTargetValue ((float) juce::jlimit (64.0, (double) size - 4.0, s.delayBeats * 60.0 / s.bpm * sr));
        out.setTargetValue (s.output);
        if (first) { delayTime.setCurrentAndTargetValue (delayTime.getTargetValue()); out.setCurrentAndTargetValue (s.output); first = false; }
        const float lpC = 1.0f - std::exp (-6.2831853f * (900.0f * std::pow (14.0f, s.delayTone)) / (float) sr);
        const float hpC = 1.0f - std::exp (-6.2831853f * 180.0f / (float) sr);

        int next = 0;
        if (playing)
            next = (int) (std::upper_bound (marked.begin(), marked.end(), ppq, [] (double p, const Word& w) { return p < w.end; }) - marked.begin());

        float* wl = wet.getWritePointer (0);
        float* wr = wet.getWritePointer (1);
        for (int i = 0; i < n; ++i)
        {
            const double pos = ppq + i * perSample;
            int now = -1;
            if (playing)
            {
                while (next < (int) marked.size() && pos >= marked[(size_t) next].end) ++next;
                if (next < (int) marked.size() && pos >= marked[(size_t) next].start) now = next;
            }
            if (now != current)
            {
                current = now;
                const int fx = now >= 0 ? marked[(size_t) now].fx : 0;
                const float amt = now >= 0 ? marked[(size_t) now].amount : 0.0f;
                sendD.setTargetValue ((fx & fxDelay) ? amt : 0.0f);
                sendR.setTargetValue ((fx & fxReverb) ? amt : 0.0f);
                stuttering = (fx & fxStutter) != 0;
                stut.setTargetValue (0.0f);
                if (stuttering)
                {
                    const auto& w = marked[(size_t) now];
                    const double left = (w.end - pos) / perSample;
                    double len = s.stutterBeats * 60.0 / s.bpm * sr;
                    while (len > left * 0.5 && len > sr * 0.03) len *= 0.5;   // always at least one repeat
                    sliceLen = juce::jlimit (64, (int) slice[0].size(), (int) len);
                    slicePos = 0; captured = false; stutAmount = std::min (1.0f, amt) * s.stutterLevel;
                }
            }
            float l = L[i], r = R[i];
            if (stuttering)
            {
                if (! captured)
                {
                    slice[0][(size_t) slicePos] = l; slice[1][(size_t) slicePos] = r;
                    if (++slicePos >= sliceLen) { captured = true; slicePos = 0; stut.setTargetValue (stutAmount); }
                }
            }
            const float mix = stut.getNextValue();
            if (mix > 0.0f && captured)
            {
                const int fade = std::min (sliceLen / 4, (int) (sr * 0.004));
                const float g = std::min (1.0f, std::min ((float) slicePos, (float) (sliceLen - slicePos)) / (float) std::max (1, fade));
                l += (slice[0][(size_t) slicePos] * g - l) * mix;
                r += (slice[1][(size_t) slicePos] * g - r) * mix;
                if (++slicePos >= sliceLen) slicePos = 0;
            }

            // delay
            const float d = delayTime.getNextValue();
            float rp = (float) writePos - d;
            if (rp < 0) rp += (float) size;
            const int i0 = std::min ((int) rp, size - 1), i1 = i0 + 1 >= size ? 0 : i0 + 1;
            const float fr = rp - (float) i0;
            const float dl = line[0][(size_t) i0] + fr * (line[0][(size_t) i1] - line[0][(size_t) i0]);
            const float dr = line[1][(size_t) i0] + fr * (line[1][(size_t) i1] - line[1][(size_t) i0]);
            auto tone = [&] (int c, float x) { lp[c] += lpC * (x - lp[c]); hp[c] += hpC * (lp[c] - hp[c]); return lp[c] - hp[c] + 1.0e-20f; };
            const float fl = tone (0, dl) * s.delayFeedback, frr = tone (1, dr) * s.delayFeedback;
            const float gd = sendD.getNextValue();
            if (s.pingPong) { line[0][(size_t) writePos] = (l + r) * 0.5f * gd + frr; line[1][(size_t) writePos] = fl; }
            else            { line[0][(size_t) writePos] = l * gd + fl;               line[1][(size_t) writePos] = r * gd + frr; }
            if (++writePos >= size) writePos = 0;

            const float gr = sendR.getNextValue();
            wl[i] = l * gr; wr[i] = r * gr;
            L[i] = l + dl * s.delayLevel;
            R[i] = r + dr * s.delayLevel;
        }

        juce::Reverb::Parameters p;
        p.roomSize = 0.35f + 0.63f * s.reverbSize; p.damping = 1.0f - s.reverbTone; p.wetLevel = 0.5f; p.dryLevel = 0; p.width = 1;
        reverb.setParameters (p);
        reverb.processStereo (wl, wr, n);
        for (int i = 0; i < n; ++i)
        {
            const float g = out.getNextValue();
            L[i] = (L[i] + wl[i] * s.reverbLevel * 1.6f) * g;
            R[i] = (R[i] + wr[i] * s.reverbLevel * 1.6f) * g;
        }
    }

private:
    double sr = 44100;
    std::vector<float> line[2], slice[2];
    juce::AudioBuffer<float> wet;
    juce::Reverb reverb;
    juce::SmoothedValue<float> delayTime, sendD, sendR, stut, out;
    float lp[2] {}, hp[2] {}, stutAmount = 1;
    int writePos = 0, current = -1, sliceLen = 64, slicePos = 0;
    bool stuttering = false, captured = false, first = true;
};
