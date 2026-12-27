// Molten - (c) Bareket Studio - AGPLv3
#pragma once
#include <vector>
#include <memory>
#include <cmath>
#include <utility>

/** A recording, with everything the voice engine has to know about it. Never changed once made. */
struct Voice
{
    double rate = 44100;
    std::vector<float> left, right;          // right is empty for a mono voice
    static constexpr double hop = 0.005;     // seconds between pitch values
    std::vector<float> pitch;                // MIDI notes, 0 where there is no pitch
    std::vector<float> slow;                 // the same, without vibrato
    std::vector<float> level;                // dB
    struct Mark { double at; bool voiced; };
    std::vector<Mark> marks;                 // one per vibration of the vocal cords
    float clarity = 0;                       // how much of the sounding part is one clear pitch

    double seconds() const { return (double) left.size() / rate; }
    float pitchAt (double sec) const;
    float slowAt (double sec) const;
};

struct FoundNote { double a = 0, b = 0; float centre = 60; };

std::shared_ptr<Voice> listen (std::vector<float> left, std::vector<float> right, double rate);
std::vector<FoundNote> findNotes (const Voice&);
float centreOf (const Voice&, double a, double b);

/** Where every moment of the recording ends up. */
struct TimeMap
{
    std::vector<std::pair<double, double>> points;   // from, to; both rising
    double to (double from) const { return walk (from, false); }
    double from (double to) const { return walk (to, true); }
private:
    double walk (double, bool back) const;
};

struct Shape      // what one note should become
{
    double a = 0, b = 0;
    float centre = 60, shift = 0, drift = 1, vibrato = 1, formant = 0, gain = 1;
};

struct Rendered { std::vector<float> left, right; };

/** Sings [outStart, outStart + length) again. Where nothing is asked to change, the result is the recording itself. */
Rendered sing (const Voice&, const std::vector<Shape>&, const TimeMap&, double outStart, int length, double outRate);

// ---------------------------------------------------------------- scales
struct Scale { int root = 9, kind = 1; };
struct ScaleKind { const char* name; int mask; };
extern const ScaleKind scaleKinds[];
extern const int numScaleKinds;
inline bool inScale (const Scale& s, int midi) { return (scaleKinds[s.kind].mask >> (((midi - s.root) % 12 + 12) % 12)) & 1; }
float nearestInScale (const Scale&, float midi);
struct KeyGuess { Scale best, second; float sure = 0; float tuning = 0; };
KeyGuess keyFromNotes (const std::vector<FoundNote>&);
KeyGuess keyFromSound (const std::vector<float>& mono, double rate);     // whole songs, chords and all
