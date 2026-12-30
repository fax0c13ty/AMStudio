#include "Engine.h"
#include "Dsp.h"
#include "SpscQueue.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <numbers>
#include <set>
#include <utility>

namespace am {
namespace {
constexpr float Tau = 2 * std::numbers::pi_v<float>;
enum Instrument { Kick, Clap, Hat, Snare, Synth, Click };
struct Hit { int channel, pitch, velocity, track = -1; };
struct Event { int tick, duration; Hit hit; };
struct AudioClip { int start, end, insert; Engine::Sample sample; };
using dsp::Stereo;
using Buses = std::array<Stereo, TrackCount + 1>;

struct GainRamp { int start, end; double gain, slope; };

// Resolve overlaps and interpolation on the producer, not per audio frame.
std::vector<GainRamp> gainRamps(const Project &p, int insert)
{
    struct Boundary { int tick; size_t clip; };
    std::vector<Boundary> boundaries;
    for (size_t i = 0; i < p.automation.size(); ++i) {
        const auto &clip = p.automation[i];
        if (clip.insert != insert || clip.duration <= 0 || clip.points.empty())
            continue;
        boundaries.push_back({clip.start_tick, i});
        for (const auto &point : clip.points)
            if (point.tick > 0 && point.tick < clip.duration)
                boundaries.push_back({clip.start_tick + point.tick, i});
        boundaries.push_back({clip.start_tick + clip.duration, i});
    }
    std::sort(boundaries.begin(), boundaries.end(),
              [](const Boundary &a, const Boundary &b) { return a.tick < b.tick; });
    std::vector<GainRamp> ramps;
    std::set<size_t> active;
    for (size_t i = 0; i < boundaries.size(); ++i) {
        const auto [tick, index] = boundaries[i];
        const auto &clip = p.automation[index];
        if (tick == clip.start_tick)
            active.insert(index);
        else if (tick == clip.start_tick + clip.duration)
            active.erase(index);
        if (active.empty() || i + 1 == boundaries.size() || boundaries[i + 1].tick == tick)
            continue;
        const int end = boundaries[i + 1].tick;
        const auto &top = p.automation[*active.rbegin()];
        const double gain = automationValue(top, tick - top.start_tick);
        const double target = automationValue(top, end - top.start_tick);
        ramps.push_back({tick, end, gain, (target - gain) / (end - tick)});
    }
    return ramps;
}

struct Score {
    double ticksPerFrame = 0;
    int patternEnd = Bar, loopStart = 0, loopEnd = Bar, songEnd = Bar;
    std::vector<Event> pattern, song;
    std::vector<AudioClip> clips;
    std::array<Channel, ChannelCount> channels;
    std::array<Engine::Sample, ChannelCount> instruments;
    std::array<uint32_t, ChannelCount> sampleVersion{};
    std::array<bool, TrackCount> muted{};
    std::array<MixerTrack, TrackCount + 1> mixer;
    std::array<std::vector<std::shared_ptr<dsp::Effect>>, TrackCount + 1> effects;
    std::array<std::vector<GainRamp>, TrackCount + 1> automation;
    std::vector<int> inserts;

    Score(const Project &p, int selected, const Engine::Samples &samples, int rate, const Score *previous = nullptr)
        : ticksPerFrame(std::clamp(p.bpm, 1., 999.) * PPQ / (60 * rate)),
          loopStart(p.loopStart), loopEnd(std::max(p.loopStart + 1, p.loopEnd)),
          songEnd(0), channels(p.channels), mixer(p.mixer)
    {
        const auto solo = [](const auto &item) { return item.solo; };
        if (std::any_of(channels.begin(), channels.end(), solo))
            for (auto &channel : channels)
                channel.mute |= !channel.solo;
        const bool trackSolo = std::any_of(p.tracks.begin(), p.tracks.end(), solo);
        for (int i = 0; i < TrackCount; ++i)
            muted[i] = p.tracks[i].mute || (trackSolo && !p.tracks[i].solo);
        const int delay = std::lround(Step * .5 * std::clamp(p.swing, 0., 1.));
        auto add = [&](std::vector<Event> &events, const Pattern &pat, int start, int length, int track) {
            const int period = std::max(1, pat.steps) * Step;
            for (int offset = 0; offset < length; offset += period) {
                for (int i = 0; i < ChannelCount; ++i) {
                    for (const Note &note : pat.notes[i]) {
                        const int tick = offset + note.start_tick + (note.start_tick / Step % 2 ? delay : 0);
                        if (tick < length && note.start_tick < period)
                            events.push_back({start + tick, std::min(note.duration, length - tick),
                                              {i, note.pitch, note.velocity, track}});
                    }
                }
            }
        };
        if (selected >= 0 && selected < int(p.patterns.size())) {
            patternEnd = std::max(1, p.patterns[selected].steps) * Step;
            add(pattern, p.patterns[selected], 0, patternEnd, -1);
        }
        for (const auto &clip : p.clips) {
            const int end = clip.start_tick + clip.duration;
            songEnd = std::max(songEnd, end);
            if (clip.track < 0 || clip.track >= TrackCount || muted[clip.track])
                continue;
            if (!clip.audioPath.empty()) {
                const auto it = samples.find(clip.audioPath);
                if (it != samples.end() && it->second)
                    clips.push_back({clip.start_tick, end, clip.track + 1, it->second});
            } else if (clip.pattern >= 0 && clip.pattern < int(p.patterns.size())) {
                add(song, p.patterns[clip.pattern], clip.start_tick, clip.duration, clip.track);
            }
        }
        for (const auto &clip : p.automation)
            songEnd = std::max(songEnd, clip.start_tick + clip.duration);
        if (songEnd == 0)
            songEnd = loopEnd;
        std::array<bool, TrackCount + 1> routed{};
        for (int i = 0; i < ChannelCount; ++i) {
            auto &channel = channels[i];
            channel.insert = std::clamp(channel.insert, 0, TrackCount);
            routed[channel.insert] = true;
            if (!channel.samplePath.empty()) {
                const auto it = samples.find(channel.samplePath);
                if (it != samples.end())
                    instruments[i] = it->second;
            }
            if (previous)
                sampleVersion[i] = previous->sampleVersion[i] + (instruments[i] != previous->instruments[i]);
        }
        for (const auto &clip : clips)
            routed[clip.insert] = true;
        // Process every source before its destination, including shared submixes.
        std::array<int, TrackCount + 1> depth{};
        for (int i = 1; i <= TrackCount; ++i)
            if (!canRoute(p, i, mixer[i].output))
                mixer[i].output = 0;
        for (int i = 1; i <= TrackCount; ++i) {
            if (!routed[i])
                continue;
            int distance = 0;
            for (int j = i; j; j = mixer[j].output)
                ++distance;
            for (int j = i; j; j = mixer[j].output)
                depth[j] = distance--;
        }
        for (int i = 0; i <= TrackCount; ++i) {
            if (i && !depth[i])
                continue;
            inserts.push_back(i);
            if (mixer[i].mute)
                continue;
            automation[i] = gainRamps(p, i);
            if (previous && !previous->effects[i].empty() && previous->mixer[i].effects == mixer[i].effects) {
                effects[i] = previous->effects[i]; // Keep tails across unrelated edits.
                continue;
            }
            for (const auto &name : mixer[i].effects) {
                if (name.empty())
                    continue;
                const auto effect = std::find(std::begin(Effects), std::end(Effects), name);
                if (effect != std::end(Effects))
                    effects[i].push_back(std::make_shared<dsp::Effect>(int(effect - Effects), rate));
            }
        }
        std::stable_sort(inserts.begin(), inserts.end(), [&](int a, int b) { return depth[a] > depth[b]; });
        const auto earlier = [](const Event &a, const Event &b) { return a.tick < b.tick; };
        std::sort(pattern.begin(), pattern.end(), earlier);
        std::sort(song.begin(), song.end(), earlier);
    }
};

struct Snapshot {
    std::shared_ptr<const Score> score;
    TransportState transport;
    Engine::Sample audition;
    std::shared_ptr<MasterEffect> masterEffect;
    uint32_t seek = 0, preview = 0;
};

struct Voice {
    int channel = 0, track = -1;
    float time = 0, duration = 0, frequency = 0, gain = 0, previous = 0;
    int mode = 0;
    float tone = 0, decay = 1;
    Stereo low;
    uint32_t sampleVersion = 0;
    double samplePosition = 0, sampleStep = 0, sampleSlope = 0;

    Stereo read(const std::vector<float> &sample)
    {
        const size_t frames = sample.size() / 2;
        const size_t i = size_t(samplePosition);
        const size_t next = std::min(i + 1, frames - 1);
        const float fraction = samplePosition - i;
        const float envelope = std::clamp(1. + sampleSlope * samplePosition, 0., 1.5);
        samplePosition += sampleStep;
        if (samplePosition >= frames || envelope == 0)
            sampleStep = 0;
        return {envelope * std::lerp(sample[2 * i], sample[2 * next], fraction),
                envelope * std::lerp(sample[2 * i + 1], sample[2 * next + 1], fraction)};
    }

    Stereo colour(Stereo input)
    {
        if (tone == 0)
            return input;
        low.left += .08f * (input.left - low.left);
        low.right += .08f * (input.right - low.right);
        return {input.left + tone * (input.left - low.left), input.right + tone * (input.right - low.right)};
    }

    float sound(float noise, float dt)
    {
        const float t = time;
        time += dt;
        const float phase = Tau * frequency * t;
        const float age = t / decay;
        const float gate = std::min({1.f, t * 180, (duration - t) * 40});
        switch (mode) {
        case 1: // Sine
            return .42f * std::sin(phase) * gate;
        case 2: // Bass with sub-octave
            return (.32f * std::sin(phase * .5f) + .17f * std::sin(phase)) * gate;
        case 3: { // Saw, smoothing the discontinuity with a two-sample polyBLEP.
            const float cycle = frequency * t - std::floor(frequency * t);
            const float step = std::min(.5f, frequency * dt);
            float saw = 2 * cycle - 1;
            if (cycle < step) {
                const float x = cycle / step - 1;
                saw += x * x;
            } else if (cycle > 1 - step) {
                const float x = (cycle - 1) / step + 1;
                saw -= x * x;
            }
            return .38f * saw * gate;
        }
        case 4: // Pluck
            return (.35f * std::sin(phase) + .14f * std::sin(3 * phase)) * std::exp(-10 * age) * gate;
        case 5: // Keys
            return .4f * std::sin(phase + 1.6f * std::exp(-6 * age) * std::sin(2 * phase))
                   * std::exp(-2 * age) * gate;
        }
        switch (channel) {
        case Kick:
            return .85f * std::sin(Tau * (49 * t + 2.8f * (1 - std::exp(-54 * t)))) * std::exp(-12 * age);
        case Clap:
            return .55f * noise * std::exp(-18 * age) * (t < .035f && std::fmod(t, .012f) > .007f ? .1f : 1);
        case Hat: {
            const float high = noise - previous;
            previous = noise;
            return .28f * high * std::exp(-46 * age);
        }
        case Snare:
            return .5f * (noise + std::sin(Tau * 185 * t) * std::exp(-24 * age)) * std::exp(-16 * age);
        case Synth:
            return (.32f * std::sin(phase) + .09f * std::sin(phase * 2.006f)) * gate;
        default:
            return .4f * std::sin(phase) * std::exp(-68 * t);
        }
    }
};

void mix(Stereo &bus, const MixerTrack &track, double level, const std::vector<std::shared_ptr<dsp::Effect>> &effects)
{
    if (track.mute) {
        bus = {};
        return;
    }
    if (track.separation != 0) {
        const float mid = .5f * (bus.left + bus.right);
        const float side = .5f * (bus.left - bus.right) * (1 - std::clamp(track.separation, -1., 1.));
        bus = {mid + side, mid - side};
    }
    const float gain = std::clamp(level, 0., 1.25);
    bus = {bus.left * gain, bus.right * gain};
    for (const auto &effect : effects)
        bus = effect->process(bus);
}
}

struct Engine::Impl {
    explicit Impl(int rate) : rate(rate) {
        ui.score = std::make_shared<Score>(Project{}, 0, Samples{}, rate);
        publish();
    }

    int rate;
    // Only the producer overwrites snapshots (and thus frees old scores and PCM).
    // One slot per thread plus an atomically exchanged, latest-wins middle slot.
    Snapshot ui, snapshots[3];
    static constexpr int Dirty = 4;
    int writer = 0, reader = 1;
    std::atomic<int> middle{2};
    SpscQueue<Hit, 128> hits;
    std::atomic<uint64_t> position{0};
    std::atomic<float> meters[TrackCount + 1][2]{}, scope[64]{};

    void publish() {
        snapshots[writer] = ui;
        writer = middle.exchange(writer | Dirty, std::memory_order_acq_rel) & ~Dirty;
    }

    uint32_t seek = 0, preview = 0, random = 12345;
    size_t fileIndex = 0, nextEvent = 0, nextVoice = 0;
    double tick = 0;
    bool playing = false;
    int nextClick = 0;
    std::array<Voice, 64> voices{};
    std::array<size_t, TrackCount + 1> nextRamp{};
    std::array<float, 64> history{};
    unsigned cursor = 0;

    void trigger(const Score &score, Hit hit, float duration)
    {
        auto &voice = voices[nextVoice++ % voices.size()];
        voice = {};
        voice.channel = hit.channel;
        voice.track = hit.track;
        voice.gain = std::clamp(hit.velocity, 0, 127) / 127.f;
        voice.duration = duration;
        const int pitch = std::clamp(hit.pitch, 0, 127);
        voice.frequency = 440.f * std::exp2((pitch - 69) / 12.f);
        if (hit.channel == Click)
            return;
        const auto &channel = score.channels[hit.channel];
        voice.tone = 2 * std::clamp(channel.tone, 0., 1.) - 1;
        voice.decay = std::exp2(4 * (std::clamp(channel.decay, 0., 1.) - .5));
        voice.mode = channel.voice;
        if (!channel.samplePath.empty()) {
            voice.duration = 0;
            const auto &sample = score.instruments[hit.channel];
            if (sample && sample->size() >= 2) {
                voice.sampleVersion = score.sampleVersion[hit.channel];
                voice.sampleStep = std::exp2((pitch - 60) / 12.);
                voice.sampleSlope = (1. - 1. / voice.decay) / (sample->size() / 2);
            }
            return;
        }
        if (!voice.mode && hit.channel < Synth)
            voice.duration = hit.channel == Hat ? .15f : .45f;
        voice.duration *= voice.decay;
    }

    void render(float *out, int frames)
    {
        const bool changed = middle.load(std::memory_order_acquire) & Dirty;
        if (changed)
            reader = middle.exchange(reader, std::memory_order_acq_rel) & ~Dirty;
        const auto &snapshot = snapshots[reader];
        const auto &score = *snapshot.score;
        const auto &transport = snapshot.transport;
        const auto &events = transport.song ? score.song : score.pattern;
        const int end = !transport.song ? score.patternEnd : transport.loop ? score.loopEnd : score.songEnd;
        const int begin = transport.song ? score.loopStart : 0;
        auto locate = [&](double from) {
            nextEvent = std::lower_bound(events.begin(), events.end(), from,
                                         [](const Event &e, double t) { return e.tick < t; }) - events.begin();
            nextClick = int(std::ceil(from / PPQ)) * PPQ;
            for (int i : score.inserts) {
                const auto &ramps = score.automation[i];
                nextRamp[i] = std::upper_bound(ramps.begin(), ramps.end(), tick,
                    [](double t, const GainRamp &r) { return t < r.end; }) - ramps.begin();
            }
        };
        if (seek != snapshot.seek) {
            seek = snapshot.seek;
            tick = std::max(0, transport.tick);
            playing = transport.playing;
            voices = {};
            for (int i : score.inserts)
                for (const auto &effect : score.effects[i])
                    effect->reset();
        }
        // Keep fractional overshoot for tempo accuracy, but include events on
        // the loop boundary even when it falls between two samples.
        auto wrap = [&] {
            if (transport.loop) {
                tick = begin + std::fmod(std::max(0., tick - end), end - begin);
                locate(begin);
            } else {
                tick = 0;
                playing = false;
                voices = {};
            }
        };
        if (changed) {
            // A voice never owns PCM. Stop it rather than resuming at the
            // same offset in a different (possibly shorter) sample.
            for (auto &v : voices)
                if (v.sampleStep && v.sampleVersion != score.sampleVersion[v.channel])
                    v.sampleStep = 0;
            if (playing && tick >= end)
                wrap();
            else
                locate(std::floor(tick - score.ticksPerFrame) + 1);
        }
        if (preview != snapshot.preview) {
            preview = snapshot.preview;
            fileIndex = 0;
        }
        Hit hit;
        while (hits.pop(hit))
            trigger(score, hit, .32f);

        Buses peak{};
        const float dt = 1.f / rate;
        for (int frame = 0; frame < frames; ++frame) {
            Buses bus{};
            if (playing) {
                while (nextEvent < events.size() && events[nextEvent].tick <= tick) {
                    const auto &event = events[nextEvent++];
                    trigger(score, event.hit, event.duration * dt / score.ticksPerFrame);
                }
                if (transport.metronome && tick >= nextClick) {
                    trigger(score, {Click, nextClick % Bar ? 84 : 91, 110}, .09f);
                    nextClick += PPQ;
                }
                if (transport.song) {
                    for (const auto &clip : score.clips) {
                        if (tick < clip.start || tick >= clip.end)
                            continue;
                        const size_t index = 2 * size_t((tick - clip.start) / score.ticksPerFrame + 1e-6);
                        if (index + 1 < clip.sample->size()) {
                            bus[clip.insert].left += (*clip.sample)[index];
                            bus[clip.insert].right += (*clip.sample)[index + 1];
                        }
                    }
                }
            }
            if (snapshot.audition && fileIndex + 1 < snapshot.audition->size()) {
                bus[0].left += (*snapshot.audition)[fileIndex++];
                bus[0].right += (*snapshot.audition)[fileIndex++];
            }
            for (auto &v : voices) {
                Stereo value;
                if (v.sampleStep) {
                    value = v.read(*score.instruments[v.channel]);
                } else {
                    if (v.time >= v.duration)
                        continue;
                    random = random * 1664525u + 1013904223u;
                    const float mono = v.sound((random >> 8) / 8388608.f - 1, dt);
                    value = {mono, mono};
                }
                if (v.channel == Click) {
                    bus[0].left += v.gain * value.left;
                    bus[0].right += v.gain * value.right;
                    continue;
                }
                const auto &channel = score.channels[v.channel];
                value = v.colour(value);
                if (!channel.mute && (v.track < 0 || !score.muted[v.track])) {
                    auto &dest = bus[channel.insert];
                    const float amp = v.gain * channel.volume;
                    const float pan = std::clamp(channel.pan, -1., 1.);
                    dest.left += value.left * amp * std::min(1.f, 1 - pan);
                    dest.right += value.right * amp * std::min(1.f, 1 + pan);
                }
            }
            for (int i : score.inserts) {
                const auto &track = score.mixer[i];
                double level = track.gain;
                if (playing && transport.song) {
                    const auto &ramps = score.automation[i];
                    auto &index = nextRamp[i];
                    while (index < ramps.size() && tick + 1e-6 >= ramps[index].end)
                        ++index;
                    if (index < ramps.size() && tick + 1e-6 >= ramps[index].start) {
                        const auto &r = ramps[index];
                        level = r.gain + (tick - r.start) * r.slope;
                    }
                }
                mix(bus[i], track, level, score.effects[i]);
                if (i) {
                    peak[i].left = std::max(peak[i].left, std::abs(bus[i].left));
                    peak[i].right = std::max(peak[i].right, std::abs(bus[i].right));
                    bus[track.output].left += bus[i].left;
                    bus[track.output].right += bus[i].right;
                }
            }
            out[2 * frame] = bus[0].left;
            out[2 * frame + 1] = bus[0].right;
            if (playing) {
                tick += score.ticksPerFrame;
                if (tick + 1e-6 >= end)
                    wrap();
            }
        }
        if (snapshot.masterEffect) {
            for (int offset = 0; offset < frames; ) {
                const int count = std::min(512, frames - offset);
                snapshot.masterEffect->process(out + 2 * offset, count);
                offset += count;
            }
        }
        for (int frame = 0; frame < frames; ++frame) {
            auto &l = out[2 * frame];
            auto &r = out[2 * frame + 1];
            l = !score.mixer[0].mute && std::isfinite(l) ? std::clamp(l, -1.f, 1.f) : 0;
            r = !score.mixer[0].mute && std::isfinite(r) ? std::clamp(r, -1.f, 1.f) : 0;
            peak[0].left = std::max(peak[0].left, std::abs(l));
            peak[0].right = std::max(peak[0].right, std::abs(r));
            if (++cursor % 4 == 0)
                history[cursor / 4 % 64] = .5f * (l + r);
        }
        const float release = std::exp(-frames * dt * 8);
        for (int i = 0; i <= TrackCount; ++i) {
            for (int side = 0; side < 2; ++side) {
                auto &meter = meters[i][side];
                const float value = side ? peak[i].right : peak[i].left;
                meter.store(std::max(std::min(value, 1.f), meter.load() * release), std::memory_order_relaxed);
            }
        }
        for (unsigned i = 0; i < 64; ++i)
            scope[i].store(history[(cursor / 4 + 1 + i) % 64], std::memory_order_relaxed);
        position.store((uint64_t(seek) << 32) | (uint64_t(tick + 1e-6) << 1) | playing);
    }
};

Engine::Engine(int sampleRate) : impl(std::make_unique<Impl>(sampleRate)) {}
Engine::~Engine() = default;

void Engine::updateProject(const Project &project, int pattern, const Samples &samples)
{
    impl->ui.score = std::make_shared<Score>(project, pattern, samples, impl->rate, impl->ui.score.get());
    impl->publish();
}

void Engine::updateTransport(const TransportState &state)
{
    impl->ui.transport = state;
    ++impl->ui.seek;
    impl->publish();
}

TransportState Engine::position() const
{
    auto state = impl->ui.transport;
    const uint64_t current = impl->position.load();
    if (current >> 32 == impl->ui.seek) {
        state.tick = uint32_t(current) >> 1;
        state.playing = current & 1;
    }
    return state;
}

void Engine::preview(int channel, int pitch, int velocity)
{
    if (channel >= 0 && channel < ChannelCount)
        impl->hits.push({channel, pitch, velocity});
}

void Engine::previewFile(Sample sample)
{
    impl->ui.audition = std::move(sample);
    ++impl->ui.preview;
    impl->publish();
}

void Engine::setMasterEffect(std::shared_ptr<MasterEffect> effect)
{
    impl->ui.masterEffect = std::move(effect);
    impl->publish();
}

float Engine::level(int insert, int side) const
{
    if (insert < 0 || insert > TrackCount || side < 0 || side > 1)
        return 0;
    return impl->meters[insert][side].load(std::memory_order_relaxed);
}

float Engine::scope(int index) const
{
    return index >= 0 && index < 64 ? impl->scope[index].load(std::memory_order_relaxed) : 0;
}

void Engine::render(float *stereo, int frames) { impl->render(stereo, frames); }
}
