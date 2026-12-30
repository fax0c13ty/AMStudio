#include "application/mcp/MusicTools.h"
#include "application/Language.h"
#include "application/ProjectFile.h"
#include "application/Session.h"

#include <QSet>
#include <QUuid>
#include <algorithm>
#include <cmath>

namespace am {
namespace {
using Object = QJsonObject;
using Array = QJsonArray;
const QStringList voices{"original", "sine", "bass", "saw", "pluck", "keys"};
constexpr int PageSize = 256;

Object fields(Object properties, Array required = {})
{
    return {{"type", "object"}, {"properties", properties}, {"required", required}, {"additionalProperties", false}};
}

Object list(const Object &item, int limit)
{
    return {{"type", "array"}, {"items", item}, {"maxItems", limit}};
}

Object number(double min, double max, bool integral = false)
{
    return {{"type", integral ? "integer" : "number"}, {"minimum", min}, {"maximum", max}};
}

Object choice(Array choices)
{
    return {{"type", "string"}, {"enum", choices}};
}

Object tool(const QString &name, const QString &description, const Object &schema, bool readOnly = false)
{
    return {{"name", name}, {"description", description}, {"inputSchema", schema},
            {"annotations", Object{{"readOnlyHint", readOnly}, {"openWorldHint", false}}}};
}

Array schemas()
{
    const Object flag{{"type", "boolean"}};
    const auto channel = number(1, ChannelCount, true), pattern = number(1, 128, true);
    const auto unit = number(0, 1), pan = number(-1, 1), gain = number(0, 1.25);
    const auto insert = number(0, TrackCount, true), track = number(1, TrackCount, true);
    const auto pitch = number(0, 127, true), velocity = number(1, 127, true);
    const auto offset = number(0, 65536, true), bar = number(1, 64, true);
    const auto editor = choice({"beat", "piano", "song", "mix"});
    const auto note = fields({{"step", number(1, 33. - 1. / Step)}, {"pitch", pitch}, {"length", number(1. / Step, 32)},
                              {"velocity", velocity}}, {"step"});
    const auto lane = fields({{"channel", channel}, {"notes", list(note, 1024)},
                              {"steps", list(number(1, 32, true), 32)}}, {"channel"});
    const auto part = fields({{"pattern", pattern}, {"name", Object{{"type", "string"}, {"maxLength", 64}}},
                              {"length", Object{{"type", "integer"}, {"enum", Array{16, 32}}}},
                              {"lanes", list(lane, ChannelCount)}}, {"pattern"});
    const auto instrument = fields({{"channel", channel}, {"voice", choice(Array::fromStringList(voices))},
        {"pan", pan}, {"volume", unit}, {"tone", unit}, {"decay", unit}, {"mute", flag}, {"solo", flag}}, {"channel"});
    Array effects{""};
    for (const auto *name : Effects)
        effects.append(name);
    const auto strip = fields({{"insert", insert}, {"gain", gain}, {"separation", pan}, {"mute", flag},
                               {"output", insert}, {"effects", list(choice(effects), 10)}}, {"insert"});
    const auto clip = fields({{"pattern", pattern}, {"bar", bar}, {"track", track}, {"repeat", bar}},
                             {"pattern", "bar", "track"});
    const auto fade = fields({{"insert", insert}, {"bar", bar}, {"bars", bar}, {"from", gain}, {"to", gain}},
                             {"insert", "bar", "bars", "from", "to"});
    return {
        tool("get_project", "Read revision, tempo, loop, patterns, instruments, mixer, transport and a page of 256 clips. "
             "IDs, bars and steps start at 1. Master insert is 0. No file paths.", fields({{"offset", offset}}), true),
        tool("get_pattern", "Read notes for a pattern (optionally one channel). Offset counts notes, page size 256. "
             "One beat = 4 steps, one bar = 16. Fractional steps are allowed.", fields({{"pattern", pattern},
             {"channel", channel}, {"offset", offset}}, {"pattern"}), true),
        tool("apply_music", "Commit one undoable edit using the latest get_project revision. Omitted fields are preserved. "
             "Pattern IDs update existing or append consecutively. Each supplied lane REPLACES that lane: use steps "
             "(drums) OR notes (1-based step; pitch=60, length=1 step, velocity=100). A voice replaces any sample. "
             "Effects replace the insert chain. Clips append by default. Fades append. Loop bars are inclusive. "
             "Reveals the result without starting playback. Read amstudio://guide for examples.",
             fields({{"revision", Object{{"type", "string"}, {"maxLength", 64}}},
                     {"bpm", number(20, 522)}, {"swing", unit}, {"patterns", list(part, 128)},
                     {"instruments", list(instrument, ChannelCount)}, {"mixer", list(strip, TrackCount + 1)},
                     {"clips", list(clip, 512)}, {"replace_pattern_clips", flag}, {"fades", list(fade, 64)},
                     {"loop", fields({{"first", bar}, {"last", bar}}, {"first", "last"})},
                     {"show", editor}}, {"revision"})),
        tool("show_editor", "Reveal an editor without editing notes. Beat/piano selects pattern mode, song selects song mode.",
             fields({{"editor", editor}, {"pattern", pattern}, {"channel", channel}}, {"editor"})),
        tool("audition_note", "Play one short note without recording it.", fields({{"channel", channel},
             {"pitch", pitch}, {"velocity", velocity}}, {"channel", "pitch"})),
        tool("transport", "Control playback only when requested. Tick is zero-based, 960 per beat. Play is idempotent.",
             fields({{"action", choice({"play", "pause", "stop", "seek"})}, {"mode", choice({"pattern", "song"})},
                     {"tick", number(0, 64 * Bar - 1, true)}, {"loop", flag}, {"metronome", flag}}, {"action"}))
    };
}

// Validate the same small JSON Schema subset sent in tools/list, before converting any IDs.
QString validate(const QJsonValue &v, const Object &schema, const QString &path)
{
    const auto type = schema["type"].toString();
    if (schema.contains("enum"))
        return schema["enum"].toArray().contains(v) ? QString{} : path + ": unsupported value";
    if (type == "object" && v.isObject()) {
        const auto obj = v.toObject(), props = schema["properties"].toObject();
        for (const auto &key : schema["required"].toArray())
            if (!obj.contains(key.toString()))
                return path + ": missing " + key.toString();
        for (auto it = obj.begin(); it != obj.end(); ++it) {
            if (!props.contains(it.key()))
                return path + ": unknown field " + it.key();
            const auto error = validate(it.value(), props[it.key()].toObject(), path + "." + it.key());
            if (!error.isEmpty())
                return error;
        }
        return {};
    }
    if (type == "array" && v.isArray()) {
        const auto items = v.toArray();
        if (items.size() > schema["maxItems"].toInt())
            return path + ": too many items";
        for (int i = 0; i < items.size(); ++i) {
            const auto error = validate(items.at(i), schema["items"].toObject(), path + QString("[%1]").arg(i));
            if (!error.isEmpty())
                return error;
        }
        return {};
    }
    if (type == "boolean" && v.isBool())
        return {};
    if (type == "string" && v.isString() && !v.toString().trimmed().isEmpty()
        && v.toString().size() <= schema["maxLength"].toInt() && v.toString().isValidUtf16()
        && std::ranges::all_of(v.toString(), [](QChar c) { return c.isPrint() && c != '<' && c != '>'; }))
        return {};
    if ((type == "number" || type == "integer") && v.isDouble()
        && (type != "integer" || std::trunc(v.toDouble()) == v.toDouble())
        && v.toDouble() >= schema["minimum"].toDouble() && v.toDouble() <= schema["maximum"].toDouble())
        return {};
    return path + ": invalid " + type + " or out of range";
}

Object overview(const Session &session, int offset)
{
    const auto &p = session.project();
    Array patterns, instruments, mixer, clips, tracks;
    for (const auto &pattern : p.patterns) {
        Array counts;
        for (const auto &lane : pattern.notes)
            counts.append(int(lane.size()));
        patterns.append(Object{{"pattern", int(patterns.size()) + 1}, {"name", QString::fromStdString(pattern.name)},
                               {"length", pattern.steps}, {"notesPerChannel", counts}});
    }
    for (const auto &c : p.channels)
        instruments.append(Object{{"channel", int(instruments.size()) + 1}, {"name", QString::fromStdString(c.name)},
            {"voice", c.samplePath.empty() ? voices.at(c.voice) : QStringLiteral("sample")}, {"volume", c.volume},
            {"pan", c.pan}, {"tone", c.tone}, {"decay", c.decay}, {"insert", c.insert}, {"mute", c.mute}, {"solo", c.solo}});
    for (const auto &m : p.mixer) {
        Array fx;
        for (const auto &item : m.effects)
            fx.append(QString::fromStdString(item));
        while (!fx.isEmpty() && fx.last().toString().isEmpty())
            fx.removeLast();
        mixer.append(Object{{"insert", int(mixer.size())}, {"gain", m.gain}, {"separation", m.separation},
                            {"mute", m.mute}, {"effects", fx}, {"output", m.output}});
    }
    for (const auto &t : p.tracks)
        tracks.append(Object{{"track", int(tracks.size()) + 1}, {"mute", t.mute}, {"solo", t.solo}});
    for (int i = offset; i < std::min(int(p.clips.size()), offset + PageSize); ++i) {
        const auto &c = p.clips[i];
        Object entry{{"track", c.track + 1}, {"bar", 1. + double(c.start_tick) / Bar},
                     {"startTick", c.start_tick}, {"durationTicks", c.duration}};
        if (c.audioPath.empty())
            entry["pattern"] = c.pattern + 1;
        else
            entry["audio"] = true;
        clips.append(entry);
    }
    return {{"bpm", p.bpm}, {"swing", p.swing}, {"loopStartTick", p.loopStart}, {"loopEndTick", p.loopEnd},
            {"patterns", patterns}, {"instruments", instruments}, {"mixer", mixer}, {"tracks", tracks},
            {"clips", clips}, {"clipCount", int(p.clips.size())}, {"automationCount", int(p.automation.size())},
            {"externalMasterEffect", !session.externalEffect().isEmpty()}};
}

Object readPattern(const Pattern &part, const Object &args)
{
    const int offset = args["offset"].toInt(), filter = args["channel"].toInt();
    int count = 0;
    Array notes;
    for (int ch = 0; ch < ChannelCount; ++ch) {
        if (filter && filter != ch + 1)
            continue;
        for (const auto &n : part.notes[ch]) {
            if (count++ < offset || notes.size() == PageSize)
                continue;
            notes.append(Object{{"channel", ch + 1}, {"step", 1. + double(n.start_tick) / Step},
                                {"pitch", n.pitch}, {"length", double(n.duration) / Step}, {"velocity", n.velocity}});
        }
    }
    return {{"pattern", args["pattern"]}, {"name", QString::fromStdString(part.name)}, {"length", part.steps},
            {"notes", notes}, {"noteCount", count}};
}

struct Focus {
    QString editor;
    int pattern = -1, channel = -1, clip = -1;
};

QString patch(Project &p, const Object &a, Focus &focus)
{
    p.bpm = a["bpm"].toDouble(p.bpm);
    p.swing = a["swing"].toDouble(p.swing);
    QSet<int> parts, channels, inserts;
    for (const auto &value : a["patterns"].toArray()) {
        const auto part = value.toObject();
        const int index = part["pattern"].toInt() - 1;
        if (index > int(p.patterns.size()) || parts.contains(index))
            return "Pattern IDs must be unique; append consecutive IDs without gaps";
        parts.insert(index);
        if (index == int(p.patterns.size())) {
            p.patterns.emplace_back();
            p.patterns.back().name = "Pattern " + std::to_string(index + 1);
        }
        auto &pattern = p.patterns[index];
        if (part.contains("name"))
            pattern.name = part["name"].toString().toStdString();
        pattern.steps = part["length"].toInt(pattern.steps);
        focus.pattern = index;
        focus.editor = "beat";
        QSet<int> lanes;
        for (const auto &laneValue : part["lanes"].toArray()) {
            const auto lane = laneValue.toObject();
            const int channel = lane["channel"].toInt() - 1;
            if (lane.contains("steps") == lane.contains("notes") || lanes.contains(channel))
                return "Use each channel once per pattern, with either steps or notes";
            lanes.insert(channel);
            focus.channel = channel;
            auto &notes = pattern.notes[channel];
            notes.clear();
            for (const auto &step : lane["steps"].toArray()) {
                const int tick = (step.toInt() - 1) * Step;
                if (std::ranges::any_of(notes, [tick](const Note &n) { return n.start_tick == tick; }))
                    return "Duplicate drum step";
                notes.push_back({60, tick, Step, 100});
            }
            focus.editor = lane.contains("notes") ? "piano" : "beat";
            for (const auto &item : lane["notes"].toArray()) {
                const auto note = item.toObject();
                notes.push_back({note["pitch"].toInt(60), qRound((note["step"].toDouble() - 1) * Step),
                                 qRound(note["length"].toDouble(1) * Step), note["velocity"].toInt(100)});
            }
        }
    }
    for (const auto &value : a["instruments"].toArray()) {
        const auto spec = value.toObject();
        const int ch = spec["channel"].toInt() - 1;
        if (channels.contains(ch))
            return "Duplicate instrument channel";
        channels.insert(ch);
        auto &c = p.channels[ch];
        if (spec.contains("voice")) {
            c.voice = int(voices.indexOf(spec["voice"].toString()));
            c.samplePath.clear();
        }
        c.pan = spec["pan"].toDouble(c.pan);
        c.volume = spec["volume"].toDouble(c.volume);
        c.tone = spec["tone"].toDouble(c.tone);
        c.decay = spec["decay"].toDouble(c.decay);
        c.mute = spec["mute"].toBool(c.mute);
        c.solo = spec["solo"].toBool(c.solo);
        if (focus.pattern < 0) {
            focus.channel = ch;
            focus.editor = "beat";
        }
    }
    for (const auto &value : a["mixer"].toArray()) {
        const auto spec = value.toObject();
        const int index = spec["insert"].toInt();
        if (inserts.contains(index))
            return "Duplicate mixer insert";
        inserts.insert(index);
        auto &m = p.mixer[index];
        m.gain = spec["gain"].toDouble(m.gain);
        m.separation = spec["separation"].toDouble(m.separation);
        m.mute = spec["mute"].toBool(m.mute);
        m.output = spec["output"].toInt(m.output);
        if (spec.contains("effects")) {
            m.effects = {};
            int slot = 0;
            for (const auto &effect : spec["effects"].toArray())
                m.effects[slot++] = effect.toString().toStdString();
        }
        if (focus.editor.isEmpty())
            focus.editor = "mix";
    }
    if (a["replace_pattern_clips"].toBool()) {
        if (!a.contains("clips"))
            return "replace_pattern_clips requires clips";
        std::erase_if(p.clips, [](const PlaylistClip &c) { return c.audioPath.empty(); });
        focus.editor = "song";
    }
    for (const auto &value : a["clips"].toArray()) {
        const auto clip = value.toObject();
        const int index = clip["pattern"].toInt() - 1;
        if (index >= int(p.patterns.size()))
            return "Clip references a missing pattern";
        const int repeat = clip["repeat"].toInt(1), length = p.patterns[index].steps * Step;
        const int start = (clip["bar"].toInt() - 1) * Bar;
        if (start + length * repeat > 64 * Bar || p.clips.size() + repeat > 8192)
            return "Arrangement exceeds 64 bars or 8192 clips";
        if (focus.clip < 0)
            focus.clip = int(p.clips.size());
        for (int r = 0; r < repeat; ++r)
            p.clips.push_back({clip["track"].toInt() - 1, start + r * length, length, index, {}});
        focus.editor = "song";
    }
    for (const auto &value : a["fades"].toArray()) {
        const auto f = value.toObject();
        const int length = f["bars"].toInt() * Bar;
        p.automation.push_back({f["insert"].toInt(), (f["bar"].toInt() - 1) * Bar, length,
                               {{0, f["from"].toDouble()}, {length, f["to"].toDouble()}}});
        if (focus.editor.isEmpty())
            focus.editor = "mix";
    }
    if (a.contains("loop")) {
        const auto loop = a["loop"].toObject();
        p.loopStart = (loop["first"].toInt() - 1) * Bar;
        p.loopEnd = loop["last"].toInt() * Bar;
    }
    focus.editor = a["show"].toString(focus.editor);
    QString error;
    if (!validateProject(p, error))
        return error;
    return {};
}
}

MusicTools::MusicTools(Session &s, QObject *parent) : QObject(parent), session(s)
{
    const auto invalidate = [this] { revision = QUuid::createUuid().toString(QUuid::WithoutBraces); };
    connect(&s, &Session::changed, this, invalidate);
    invalidate();
}

const QJsonArray &MusicTools::catalog()
{
    static const auto tools = schemas();
    return tools;
}

QJsonObject MusicTools::call(const QString &tool, const Object &args, QString &error)
{
    error = "Unknown tool";
    for (const auto &entry : catalog()) {
        const auto spec = entry.toObject();
        if (spec["name"].toString() == tool) {
            error = validate(args, spec["inputSchema"].toObject(), tool);
            break;
        }
    }
    if (!error.isEmpty())
        return {};
    const auto &p = session.project();
    const auto &state = session.transport();
    const int pattern = args["pattern"].toInt(session.currentPattern() + 1) - 1;
    const int channel = args["channel"].toInt(session.currentChannel() + 1) - 1;
    if (pattern >= int(p.patterns.size())) {
        error = "Pattern does not exist";
        return {};
    }
    Object result;
    Focus focus;
    if (tool == "get_project")
        result = overview(session, args["offset"].toInt());
    else if (tool == "get_pattern")
        result = readPattern(p.patterns[pattern], args);
    else if (state.recording) {
        error = "Disarm recording in AMStudio before using this tool";
        return {};
    } else if (tool == "apply_music") {
        if (args["revision"].toString() != revision) {
            error = "Project changed. Call get_project and reconcile your changes before retrying";
            return {};
        }
        Project next = p;
        error = patch(next, args, focus);
        if (!error.isEmpty())
            return {};
        result["changed"] = next != p;
        if (next != p) {
            session.edit(text("MCP: edit music", "MCP: изменить музыку"), [&](Project &project) { project = std::move(next); });
            emit session.status(text("MCP: project updated. Undo in Edit.", "MCP: проект обновлён. Отмена в меню «Правка»."));
        }
    } else if (tool == "show_editor") {
        focus = {args["editor"].toString(), pattern, channel};
    } else if (tool == "audition_note") {
        session.preview(channel, args["pitch"].toInt(), args["velocity"].toInt(100));
    } else if (tool == "transport") {
        const auto action = args["action"].toString();
        const bool song = args.contains("mode") ? args["mode"] == "song" : state.song;
        const int tick = args["tick"].toInt(-1);
        if ((action == "seek" && tick < 0) || (action == "stop" && tick >= 0)
            || tick >= (song ? 64 * Bar : session.pattern().steps * Step)) {
            error = "Invalid tick for this action or mode";
            return {};
        }
        if (args.contains("loop"))
            session.setLoop(args["loop"].toBool());
        if (args.contains("metronome"))
            session.setMetronome(args["metronome"].toBool());
        if (song != state.song)
            session.setSong(song);
        if (tick >= 0)
            session.seek(tick);
        if (action == "stop")
            session.stop();
        else if ((action == "play" && !state.playing) || (action == "pause" && state.playing))
            session.playPause();
    }
    if (focus.pattern >= 0)
        session.selectPattern(focus.pattern);
    if (focus.channel >= 0 && focus.channel != session.currentChannel())
        session.selectChannel(focus.channel);
    if (!focus.editor.isEmpty()) {
        if (focus.editor != "mix" && state.song != (focus.editor == "song"))
            session.setSong(focus.editor == "song");
        emit editorRequested(focus.editor);
        if (focus.editor == "song" && focus.clip >= 0)
            emit session.clipAdded(focus.clip);
        result["editor"] = focus.editor;
    }
    result["revision"] = revision;
    result["selectedPattern"] = session.currentPattern() + 1;
    result["selectedChannel"] = session.currentChannel() + 1;
    result["transport"] = Object{{"mode", state.song ? "song" : "pattern"}, {"playing", state.playing},
        {"recording", state.recording}, {"tick", state.tick}, {"loop", state.loop}, {"metronome", state.metronome}};
    return result;
}
}
