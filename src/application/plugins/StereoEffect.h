#pragma once

#include "application/PluginHost.h"
#include <cmath>

namespace am {
class StereoEffect : public MasterEffect {
protected:
    static constexpr int maxFrames = 512;
    alignas(64) float input[2][maxFrames]{};
    alignas(64) float output[2][maxFrames]{};
    virtual bool render(int frames) = 0;

public:
    void process(float *stereo, int frames) noexcept final
    {
        if (!stereo || frames <= 0 || frames > maxFrames)
            return;
        for (int i = 0; i < frames; ++i) {
            input[0][i] = stereo[2 * i];
            input[1][i] = stereo[2 * i + 1];
        }
        try {
            // Leave the dry block intact if the plug-in rejects it.
            if (!render(frames))
                return;
        } catch (...) {
            return;
        }
        for (int i = 0; i < frames; ++i) {
            stereo[2 * i] = std::isfinite(output[0][i]) ? output[0][i] : 0.f;
            stereo[2 * i + 1] = std::isfinite(output[1][i]) ? output[1][i] : 0.f;
        }
    }
};

std::shared_ptr<MasterEffect> openVstEffect(const QString &path, int rate, QString &error);
}
