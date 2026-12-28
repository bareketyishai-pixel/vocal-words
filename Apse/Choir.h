// Apse - (c) Bareket Studio - AGPLv3
#pragma once
#include "../Molten/Voice.h"
#include <array>
#include <atomic>
#include <juce_dsp/juce_dsp.h>

enum Section { soprano, alto, tenor, bass, child, numSections };
enum Kind { gospel, children, menOnly, womenOnly, chamber, numKinds };
enum Part { unison, octaveUp, octaveDown, thirdUp, thirdDown, fifthUp, fifthDown, numParts };

/** One person in the choir. x is -1 (left) to 1 (right), depth 0 (front) to 1 (back). */
struct Person
{
    int section = soprano, part = unison, octave = 0, seed = 1;
    float x = 0, depth = 0, home = 0, homeDepth = 0;
    float formant = 0;          // semitones against the singer who was recorded
    float level = 1;
};

struct Wishes
{
    int kind = gospel, count = 16;
    std::array<bool, numParts> parts { true };
    float together = 0.6f, colour = 0;
    Scale scale;
    bool operator== (const Wishes& o) const { return kind == o.kind && count == o.count && parts == o.parts && together == o.together && colour == o.colour && scale.root == o.scale.root && scale.kind == o.scale.kind; }
};

float middleOf (const std::vector<FoundNote>&);
std::vector<Person> gather (const Wishes&, float middle);
/** Semitones from a sung note to the note this person sings. */
float interval (const Person&, const Wishes&, float centre);
/** The whole recording, sung by one person. Same length as the recording plus a short tail. */
std::vector<float> perform (const Voice&, const std::vector<FoundNote>&, const Person&, const Wishes&, const std::atomic<bool>* stop = nullptr);
static constexpr double tail = 0.3;

struct Place2 { float left, right, sendLeft, sendRight; };
Place2 standing (const Person&);

/** A room for the choir: early reflections and a dense, slowly moving tail. */
class Space
{
public:
    void prepare (double rate);
    void set (int type);                 // 0 room, 1 hall, 2 church
    void clear();
    void add (const float* inL, const float* inR, float* outL, float* outR, int n, float gain);
    static double decay (int type);
private:
    static constexpr int lines = 16;
    struct Line { std::vector<float> d; int at = 0, length = 1; float low = 0, fb = 0.5f; double ph = 0, speed = 0; };
    struct Pass { std::vector<float> d; int at = 0; float go (float x, float g) { const float y = d[(size_t) at]; const float v = x - g * y; d[(size_t) at] = v; at = (at + 1) % (int) d.size(); return y + g * v; } };
    std::array<Line, lines> line;
    std::array<std::array<Pass, 4>, 2> smear;
    std::array<std::vector<float>, 2> early;
    std::array<std::array<std::pair<int, float>, 9>, 2> taps {};
    std::array<float, 2> hp {}, hx {};
    int earlyAt = 0, pre = 0, type = -1;
    double sr = 44100;
    float damp = 0.4f, earlyGain = 0.5f;
};
