#pragma once

#include <array>
#include <string>
#include <vector>

namespace am {

inline constexpr int PPQ = 960;
inline constexpr int Bar = PPQ * 4;
inline constexpr int Step = PPQ / 4;
inline constexpr int ChannelCount = 5;
inline constexpr int TrackCount = 16;

struct Note {
    int pitch = 60, start_tick = 0, duration = Step, velocity = 100;
    bool operator==(const Note &) const = default;
};

struct Pattern {
    std::string name;
    int steps = 16;
    std::array<std::vector<Note>, ChannelCount> notes;
    bool operator==(const Pattern &) const = default;
};

struct Channel {
    std::string name;
    double pan = 0, volume = 0.8;
    bool mute = false, solo = false;
    int insert = 1;
    // Built-in voice: 0 original, 1 sine, 2 bass, 3 saw, 4 pluck, 5 keys.
    int voice = 0;
    std::string samplePath;
    double tone = .5, decay = .5;
    bool operator==(const Channel &) const = default;
};

struct PlaylistClip {
    int track = 0, start_tick = 0, duration = Bar, pattern = 0;
    std::string audioPath; // UTF-8; nonempty for audio clips.
    bool operator==(const PlaylistClip &) const = default;
};

struct Track {
    bool mute = false, solo = false;
    bool operator==(const Track &) const = default;
};

struct MixerTrack {
    double gain = 1, separation = 0;
    bool mute = false;
    std::array<std::string, 10> effects;
    int output = 0; // Master, or another insert. Feedback is not supported.
    bool operator==(const MixerTrack &) const = default;
};

struct AutomationPoint {
    int tick = 0;
    double value = 1;
    bool operator==(const AutomationPoint &) const = default;
};

struct AutomationClip {
    int insert = 0, start_tick = 0, duration = Bar;
    std::vector<AutomationPoint> points; // Relative ticks, linear gain 0..1.25
    bool operator==(const AutomationClip &) const = default;
};

inline constexpr const char *Effects[] = {
    "Drive", "Low Pass", "Gain -6 dB", "High Pass", "Compressor", "Chorus", "Delay", "Reverb"
};

struct Project {
    std::string name = "Untitled";
    double bpm = 120, swing = 0;
    int loopStart = 0, loopEnd = 8 * Bar;
    std::array<Channel, ChannelCount> channels;
    std::vector<Pattern> patterns;
    std::array<Track, TrackCount> tracks;
    std::vector<PlaylistClip> clips;
    std::array<MixerTrack, TrackCount + 1> mixer;
    std::vector<AutomationClip> automation;
    bool operator==(const Project &) const = default;
};

struct TransportState {
    bool playing = false, recording = false, loop = true, song = false, metronome = false;
    int tick = 0;
};

enum class Preset { Empty, Beat, Demo };
Project makeProject(Preset preset);
bool canRoute(const Project &project, int insert, int output);
double automationValue(const AutomationClip &clip, int relativeTick);
}
