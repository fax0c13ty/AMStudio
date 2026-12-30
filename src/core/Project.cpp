#include "core/Project.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace am {
namespace {
enum Instrument { Kick, Clap, Hat, Snare, Synth };

void hits(Pattern &pattern, Instrument channel, std::initializer_list<int> steps, int velocity)
{
    for (int step : steps)
        pattern.notes[channel].push_back({60, step * Step, Step, velocity});
}

Note tone(int step, int pitch, int length, int velocity)
{
    return {pitch, step * Step, length * Step, velocity};
}
}

bool canRoute(const Project &project, int insert, int output)
{
    if (insert < 1 || insert > TrackCount)
        return false;
    for (int hops = 0; output != 0; ++hops) {
        if (output < 1 || output > TrackCount || output == insert || hops >= TrackCount)
            return false;
        output = project.mixer[output].output;
    }
    return true;
}

double automationValue(const AutomationClip &clip, int relativeTick)
{
    if (clip.points.empty())
        return 1;
    const int tick = std::clamp(relativeTick, 0, std::max(0, clip.duration));
    const auto next = std::upper_bound(clip.points.begin(), clip.points.end(), tick,
                                       [](int t, const AutomationPoint &p) { return t < p.tick; });
    if (next == clip.points.begin())
        return next->value;
    const auto &previous = *(next - 1);
    if (next == clip.points.end())
        return previous.value;
    return std::lerp(previous.value, next->value, double(tick - previous.tick) / (next->tick - previous.tick));
}

Project makeProject(Preset preset)
{
    Project project;
    constexpr const char *names[ChannelCount] = {"Kick", "Clap", "Hat", "Snare", "Synth"};
    for (int i = 0; i < ChannelCount; ++i) {
        project.channels[i].name = names[i];
        project.channels[i].insert = i + 1;
    }
    project.patterns.resize(preset == Preset::Demo ? 5 : 1);
    Pattern &first = project.patterns.front();
    first.name = "Pattern 1";
    if (preset == Preset::Empty)
        return project;

    project.channels[Hat].pan = 0.16;
    project.channels[Hat].volume = 0.52;
    project.channels[Clap].pan = -0.08;
    project.channels[Synth].volume = 0.65;
    if (preset == Preset::Beat) {
        project.name = "Starter Beat";
        project.bpm = 124;
        project.swing = 0.12;
        project.loopEnd = 4 * Bar;
        first.name = "Pocket";
        hits(first, Kick, {0, 4, 8, 12}, 115);
        hits(first, Clap, {4, 12}, 104);
        hits(first, Hat, {2, 6, 10, 14}, 94);
        hits(first, Hat, {3, 9, 15}, 47);
        hits(first, Snare, {7, 11}, 57);
        first.notes[Synth] = {tone(0, 45, 3, 98), tone(6, 52, 2, 85),
                              tone(9, 45, 2, 91), tone(14, 55, 1, 77)};
        for (int bar = 0; bar < 4; ++bar)
            project.clips.push_back({0, bar * Bar, Bar, 0, {}});
        return project;
    }

    project.name = "Afterglow";
    project.bpm = 112;
    project.swing = 0.16;
    first.name = "Neon Pulse";
    first.steps = 32;
    hits(first, Kick, {0, 6, 8, 11, 16, 19, 24, 26}, 113);
    hits(first, Clap, {4, 12, 20, 28}, 98);
    hits(first, Hat, {0, 4, 8, 12, 16, 20, 24, 28}, 52);
    hits(first, Hat, {2, 6, 10, 14, 18, 22, 26, 30}, 90);
    hits(first, Hat, {7, 15, 21}, 40);
    hits(first, Snare, {7, 10, 23}, 48);
    hits(first, Snare, {12, 28}, 77);
    first.notes[Synth] = {
        tone(0,  64, 3, 94), tone(3,  67, 1, 72), tone(6,  69, 3, 97),
        tone(10, 72, 1, 86), tone(11, 71, 2, 73), tone(14, 67, 2, 82),
        tone(16, 69, 3, 96), tone(19, 67, 1, 68), tone(22, 64, 2, 87),
        tone(25, 62, 2, 80), tone(28, 60, 3, 74)
    };

    for (int i : {1, 2}) {
        Pattern &bass = project.patterns[i];
        bass.name = i == 1 ? "Low Tide" : "High Tide";
        bass.steps = 32;
        const int root = i == 1 ? 45 : 48;
        const int next = i == 1 ? 41 : 43;
        bass.notes[Synth] = {
            tone(0, root, 5, 104), tone(6, root + 12, 2, 78), tone(8, root, 3, 95),
            tone(11, root + 7, 3, 83), tone(16, next, 6, 101), tone(22, next + 7, 2, 77),
            tone(24, next, 3, 94), tone(27, next + 12, 3, 81)
        };
    }
    Pattern &keys = project.patterns[3];
    keys.name = "Glass Keys";
    keys.steps = 32;
    keys.notes[Synth] = {
        tone(2, 60, 3, 55), tone(2, 67, 3, 49), tone(9, 64, 4, 50), tone(9, 67, 4, 47),
        tone(18, 60, 3, 52), tone(18, 64, 3, 48), tone(26, 57, 3, 55), tone(26, 62, 3, 46)
    };
    Pattern &fill = project.patterns[4];
    fill.name = "Turnaround";
    hits(fill, Hat, {9, 11, 13, 15}, 67);
    hits(fill, Snare, {10, 13}, 64);
    hits(fill, Snare, {14}, 83);
    hits(fill, Snare, {15}, 102);
    fill.notes[Synth] = {tone(12, 67, 2, 61), tone(14, 69, 1, 69), tone(15, 71, 1, 75)};

    for (int bar : {0, 2, 4, 6}) {
        project.clips.push_back({0, bar * Bar, 2 * Bar, 0, {}});
        project.clips.push_back({1, bar * Bar, 2 * Bar, bar % 4 == 0 ? 1 : 2, {}});
        if (bar != 0)
            project.clips.push_back({2, bar * Bar, 2 * Bar, 3, {}});
        if (bar % 4 == 2)
            project.clips.push_back({3, (bar + 1) * Bar, Bar, 4, {}});
    }
    return project;
}
}
