// Sheep Shears - (c) Bareket Studio - AGPLv3
#pragma once
#include <vector>

/** The three kinds of sheep. */
enum Kind { kindS = 0, kindHard = 1, kindBreath = 2, kinds = 3 };

struct Found
{
    int kind = kindS;
    int begin = 0, end = 0;     // samples
};

/** Loudness and character of the voice, one value every `hop` samples. */
struct Analysis
{
    int hop = 1;
    double rate = 44100;
    std::vector<float> all, high, mid, voice, low, periodic;   // dB, dB, dB, dB, dB, 0..1
    float loud = -20;     // typical level of the sung parts
    float floor = -80;    // level of the quiet parts
    int size() const { return (int) all.size(); }
};

Analysis analyse (const std::vector<float>& mono, double rate);

/** sensitivity 0..1 for each kind, 0.5 is the normal setting. */
std::vector<Found> detect (const Analysis&, const std::vector<float>& mono, const float sensitivity[kinds]);
