#pragma once

#include "Project.h"
#include <memory>
#include <unordered_map>

namespace am {

struct MasterEffect {
    virtual ~MasterEffect() = default;
    // In-place, interleaved 32-bit float stereo. At most 512 frames per call.
    virtual void process(float *stereo, int frames) noexcept = 0;
};

class Engine {
public:
    // Interleaved stereo at the engine's sample rate.
    using Sample = std::shared_ptr<const std::vector<float>>;
    using Samples = std::unordered_map<std::string, Sample>;

    explicit Engine(int sampleRate = 48000);
    ~Engine();

    // UI thread.
    void updateProject(const Project &project, int pattern, const Samples &samples = {});
    void updateTransport(const TransportState &state);
    TransportState position() const;
    void preview(int channel, int pitch, int velocity);
    void previewFile(Sample sample);
    void setMasterEffect(std::shared_ptr<MasterEffect> effect);
    float level(int insert, int side) const;
    float scope(int index) const;

    // Single audio consumer. No allocation, destruction of snapshots or locks.
    void render(float *stereo, int frames);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
