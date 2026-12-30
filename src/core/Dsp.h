#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace am::dsp {

struct Stereo { float left = 0, right = 0; };

// One processor per occupied mixer slot. Construction (including delay storage)
// happens on the UI thread; only the audio consumer touches its state afterwards.
class Effect {
    enum Kind { Drive, LowPass, Gain, HighPass, Compressor, Chorus, Delay, Reverb };
    Kind kind;
    Stereo filter;
    float envelope = 0, release, phase = 0, phaseStep;
    std::vector<Stereo> line;
    int cursor = 0, valid = 0;

    // Keep long feedback tails out of the subnormal range.
    static float clean(float value)
    {
        return std::abs(value) < 1e-20f ? 0.f : value;
    }

    Stereo tap(int distance) const
    {
        if (distance > valid)
            return {};
        int index = cursor - distance;
        return line[index >= 0 ? index : index + int(line.size())];
    }

    void write(Stereo input)
    {
        line[cursor] = input;
        if (++cursor == int(line.size()))
            cursor = 0;
        if (valid < int(line.size()))
            ++valid;
    }

public:
    // Index in am::Effects. Even at high sample rates each slot uses at
    // most 24,000 stereo frames, and only time-based effects need storage.
    Effect(int index, int rate)
        : kind(Kind(index)), release(std::exp(-12.f / rate)), phaseStep(.65f / rate)
    {
        const int bounded = std::clamp(rate, 1000, 96000);
        if (kind == Delay)
            line.resize(bounded / 4);
        else if (kind == Chorus)
            line.resize(bounded / 40);
        else if (kind == Reverb)
            line.resize(bounded * 43 / 1000);
    }

    void reset()
    {
        filter = {};
        envelope = phase = 0;
        cursor = valid = 0; // Invalidate history without clearing large buffers.
    }

    Stereo process(Stereo input)
    {
        const auto [l, r] = input;
        switch (kind) {
        case Drive:
            return {std::tanh(3 * l), std::tanh(3 * r)};
        case LowPass:
        case HighPass: {
            const float amount = kind == LowPass ? .14f : .025f;
            filter.left = clean(filter.left + amount * (l - filter.left));
            filter.right = clean(filter.right + amount * (r - filter.right));
            if (kind == LowPass)
                return filter;
            return {l - filter.left, r - filter.right};
        }
        case Gain:
            return {.501187f * l, .501187f * r};
        case Compressor: {
            envelope = clean(std::max({std::abs(l), std::abs(r), envelope * release}));
            // Stereo-linked peak compressor, 4:1 above -12 dB.
            const float gain = envelope > .25f ? .25f + .1875f / envelope : 1;
            return {l * gain, r * gain};
        }
        case Chorus: {
            phase += phaseStep;
            if (phase >= 1)
                phase -= 1;
            const float depth = (.45f + .8f * std::abs(phase - .5f)) * line.size();
            const int offset = int(depth);
            const auto a = tap(offset), b = tap(offset + 1);
            write(input);
            return {.78f * l + .32f * std::lerp(a.left, b.left, depth - offset),
                    .78f * r + .32f * std::lerp(a.right, b.right, depth - offset)};
        }
        case Delay: {
            const auto echo = tap(int(line.size()));
            write({clean(l + .38f * echo.left), clean(r + .38f * echo.right)});
            return {.8f * l + .4f * echo.left, .8f * r + .4f * echo.right};
        }
        case Reverb: {
            // Unequal delay lengths with cross-feedback and damped reflections.
            const int length = int(line.size());
            const float a = tap(length).left, b = tap(length * 31 / 43).right;
            filter.left = clean(filter.left + .45f * (a + b - filter.left));
            filter.right = clean(filter.right + .45f * (a - b - filter.right));
            write({l + .52f * filter.left, r + .52f * filter.right});
            const auto early = tap(length * 13 / 43);
            return {.82f * l + .18f * early.right + .27f * a,
                    .82f * r + .18f * early.left + .27f * b};
        }
        }
        return input;
    }
};
}
