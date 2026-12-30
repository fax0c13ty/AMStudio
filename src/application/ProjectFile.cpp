#include "application/ProjectFile.h"
#include "application/Language.h"
#include "core/Project.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <algorithm>
#include <utility>

namespace am {
namespace {
constexpr int Version = 2;
constexpr int PlaylistEnd = 64 * Bar;
constexpr int MaxFileBytes = 8 * 1024 * 1024;
constexpr int MaxPatterns = 128;
constexpr int MaxClips = 8192;
constexpr int MaxNotes = 65536;
constexpr int MaxSongEvents = 1'000'000;

QJsonObject encode(const Project &project)
{
    QJsonArray channels, patterns, tracks, clips, mixer, automation;
    for (const auto &c : project.channels) {
        channels.append(QJsonObject{
            {"name", QString::fromStdString(c.name)}, {"pan", c.pan}, {"volume", c.volume},
            {"mute", c.mute}, {"solo", c.solo}, {"insert", c.insert},
            {"voice", c.voice}, {"tone", c.tone}, {"decay", c.decay},
            {"samplePath", QString::fromStdString(c.samplePath)}
        });
    }
    for (const auto &p : project.patterns) {
        QJsonArray lanes;
        for (const auto &lane : p.notes) {
            QJsonArray notes;
            for (const auto &n : lane) {
                notes.append(QJsonObject{
                    {"pitch", n.pitch}, {"start_tick", n.start_tick},
                    {"duration", n.duration}, {"velocity", n.velocity}
                });
            }
            lanes.append(notes);
        }
        patterns.append(QJsonObject{
            {"name", QString::fromStdString(p.name)}, {"steps", p.steps}, {"notes", lanes}
        });
    }
    for (const auto &t : project.tracks)
        tracks.append(QJsonObject{{"mute", t.mute}, {"solo", t.solo}});
    for (const auto &c : project.clips) {
        clips.append(QJsonObject{
            {"track", c.track}, {"start_tick", c.start_tick}, {"duration", c.duration},
            {"pattern", c.pattern}, {"audioPath", QString::fromStdString(c.audioPath)}
        });
    }
    for (const auto &m : project.mixer) {
        QJsonArray effects;
        for (const auto &effect : m.effects)
            effects.append(QString::fromStdString(effect));
        mixer.append(QJsonObject{
            {"gain", m.gain}, {"separation", m.separation}, {"mute", m.mute}, {"effects", effects},
            {"output", m.output}
        });
    }
    for (const auto &c : project.automation) {
        QJsonArray points;
        for (auto point : c.points)
            points.append(QJsonArray{point.tick, point.value});
        automation.append(QJsonObject{{"insert", c.insert}, {"start_tick", c.start_tick},
                                      {"duration", c.duration}, {"points", points}});
    }
    return {
        {"version", Version}, {"name", QString::fromStdString(project.name)},
        {"bpm", project.bpm}, {"swing", project.swing},
        {"loopStart", project.loopStart}, {"loopEnd", project.loopEnd},
        {"channels", channels}, {"patterns", patterns}, {"tracks", tracks},
        {"clips", clips}, {"mixer", mixer}, {"automation", automation}
    };
}

bool readInt(const QJsonValue &value, int &out, int low, int high)
{
    out = value.toInt(low - 1);
    return out >= low && out <= high;
}

bool readDouble(const QJsonValue &value, double &out, double low, double high)
{
    out = value.toDouble(low - 1);
    return out >= low && out <= high;
}

bool readBool(const QJsonValue &value, bool &out)
{
    out = value.toBool();
    return value.isBool();
}

bool readString(const QJsonValue &value, std::string &out, int maxLength = 256)
{
    const QString text = value.toString();
    if (!value.isString() || text.size() > maxLength || !text.isValidUtf16() || text.contains(QChar::Null))
        return false;
    out = text.toStdString();
    return true;
}

bool decode(const QJsonObject &root, Project &project, QString &error)
{
    error = text("Unsupported or missing AMStudio project version.", "Неизвестная версия проекта AMStudio.");
    const int version = root["version"].toInt();
    if (version < 1 || version > Version)
        return false;

    error = text("Invalid project name, tempo, swing or loop range.",
                 "Проверьте название проекта, темп, свинг и границы цикла.");
    if (!readString(root["name"], project.name) || project.name.empty()
        || !readDouble(root["bpm"], project.bpm, 20, 522)
        || !readDouble(root["swing"], project.swing, 0, 1)
        || !readInt(root["loopStart"], project.loopStart, 0, PlaylistEnd - 1)
        || !readInt(root["loopEnd"], project.loopEnd, project.loopStart + 1, PlaylistEnd))
        return false;

    const auto channels = root["channels"].toArray();
    const auto patterns = root["patterns"].toArray();
    const auto tracks = root["tracks"].toArray();
    const auto clips = root["clips"].toArray();
    const auto mixer = root["mixer"].toArray();
    error = text("Invalid project arrays or item counts.", "Неверная структура проекта или число элементов.");
    if (channels.size() != ChannelCount || patterns.isEmpty() || patterns.size() > MaxPatterns
        || tracks.size() != TrackCount || !root["clips"].isArray() || clips.size() > MaxClips
        || mixer.size() != TrackCount + 1)
        return false;

    for (int i = 0; i < ChannelCount; ++i) {
        const auto obj = channels.at(i).toObject();
        auto &channel = project.channels[i];
        error = text("Invalid channel %1.", "Ошибка в канале %1.").arg(i + 1);
        if (obj["name"].toString() != QString::fromStdString(channel.name)
            || obj["insert"].toInt() != channel.insert
            || !readDouble(obj["pan"], channel.pan, -1, 1)
            || !readDouble(obj["volume"], channel.volume, 0, 1)
            || !readBool(obj["mute"], channel.mute) || !readBool(obj["solo"], channel.solo))
            return false;
        if (version >= 2 && (!readInt(obj["voice"], channel.voice, 0, 5)
            || !readDouble(obj["tone"], channel.tone, 0, 1)
            || !readDouble(obj["decay"], channel.decay, 0, 1)
            || !readString(obj["samplePath"], channel.samplePath, 4096)))
            return false;
    }

    qsizetype remainingNotes = MaxNotes;
    project.patterns.resize(patterns.size());
    for (int i = 0; i < patterns.size(); ++i) {
        const auto obj = patterns.at(i).toObject();
        const auto lanes = obj["notes"].toArray();
        auto &pattern = project.patterns[i];
        error = text("Invalid pattern %1.", "Ошибка в паттерне %1.").arg(i + 1);
        pattern.steps = obj["steps"].toInt();
        if (!readString(obj["name"], pattern.name) || pattern.name.empty()
            || (pattern.steps != 16 && pattern.steps != 32) || lanes.size() != ChannelCount)
            return false;

        const int length = pattern.steps * Step;
        for (int channel = 0; channel < ChannelCount; ++channel) {
            const auto notes = lanes.at(channel).toArray();
            error = text("Invalid notes in pattern %1, channel %2.",
                         "Ошибка в нотах паттерна %1, канал %2.").arg(i + 1).arg(channel + 1);
            if (!lanes.at(channel).isArray() || notes.size() > remainingNotes)
                return false;
            remainingNotes -= notes.size();
            auto &lane = pattern.notes[channel];
            lane.reserve(notes.size());
            for (const auto &value : notes) {
                const auto note = value.toObject();
                Note n;
                if (!readInt(note["pitch"], n.pitch, 0, 127)
                    || !readInt(note["start_tick"], n.start_tick, 0, length - 1)
                    || !readInt(note["duration"], n.duration, 1, length - n.start_tick)
                    || !readInt(note["velocity"], n.velocity, 1, 127))
                    return false;
                lane.push_back(n);
            }
        }
    }

    for (int i = 0; i < TrackCount; ++i) {
        const auto obj = tracks.at(i).toObject();
        auto &track = project.tracks[i];
        error = text("Invalid playlist track %1.", "Ошибка в треке %1.").arg(i + 1);
        if (!readBool(obj["mute"], track.mute) || !readBool(obj["solo"], track.solo))
            return false;
    }

    int remainingEvents = MaxSongEvents;
    project.clips.reserve(clips.size());
    for (int i = 0; i < clips.size(); ++i) {
        const auto obj = clips.at(i).toObject();
        PlaylistClip clip;
        error = text("Invalid playlist clip %1.", "Ошибка в клипе %1.").arg(i + 1);
        if (!readInt(obj["track"], clip.track, 0, TrackCount - 1)
            || !readInt(obj["start_tick"], clip.start_tick, 0, PlaylistEnd - 1)
            || !readInt(obj["duration"], clip.duration, 1, PlaylistEnd - clip.start_tick)
            || !readString(obj["audioPath"], clip.audioPath, 4096)
            || !readInt(obj["pattern"], clip.pattern, 0, int(patterns.size()) - 1))
            return false;
        if (clip.audioPath.empty()) {
            // The engine expands repeated patterns into individual song events.
            const auto &pattern = project.patterns[clip.pattern];
            const int repeats = 1 + (clip.duration - 1) / (pattern.steps * Step);
            for (const auto &lane : pattern.notes)
                remainingEvents -= repeats * int(lane.size());
            if (remainingEvents < 0) {
                error = text("Too many notes after expanding playlist clips.", "В плейлисте слишком много нот.");
                return false;
            }
        }
        project.clips.push_back(std::move(clip));
    }

    for (int i = 0; i <= TrackCount; ++i) {
        const auto obj = mixer.at(i).toObject();
        const auto effects = obj["effects"].toArray();
        auto &track = project.mixer[i];
        error = text("Invalid mixer insert %1 or effect.", "Ошибка в канале микшера %1 или эффекте.").arg(i);
        if (!readDouble(obj["gain"], track.gain, 0, 1.25)
            || !readDouble(obj["separation"], track.separation, -1, 1)
            || !readBool(obj["mute"], track.mute) || effects.size() != qsizetype(track.effects.size()))
            return false;
        if (version >= 2 && !readInt(obj["output"], track.output, 0, i == 0 ? 0 : TrackCount))
            return false;
        for (int slot = 0; slot < effects.size(); ++slot) {
            auto &effect = track.effects[slot];
            if (!readString(effects.at(slot), effect)
                || (!effect.empty() && std::find(std::begin(Effects), std::end(Effects), effect) == std::end(Effects)))
                return false;
        }
    }
    error = text("Invalid mixer routing.", "Недопустимый маршрут микшера.");
    for (int i = 1; i <= TrackCount; ++i)
        if (!canRoute(project, i, project.mixer[i].output))
            return false;

    if (version >= 2) {
        error = text("Invalid volume curve.", "Некорректная кривая громкости.");
        const auto automation = root["automation"].toArray();
        if (!root["automation"].isArray() || automation.size() > MaxClips)
            return false;
        qsizetype budget = MaxNotes;
        for (const auto &entry : automation) {
            const auto obj = entry.toObject();
            const auto points = obj["points"].toArray();
            AutomationClip clip;
            if (!readInt(obj["insert"], clip.insert, 0, TrackCount)
                || !readInt(obj["start_tick"], clip.start_tick, 0, PlaylistEnd - 1)
                || !readInt(obj["duration"], clip.duration, 1, PlaylistEnd - clip.start_tick)
                || points.size() < 2 || points.size() > budget)
                return false;
            budget -= points.size();
            int next = 0;
            for (const auto &pair : points) {
                const auto values = pair.toArray();
                AutomationPoint point;
                if (values.size() != 2 || !readInt(values[0], point.tick, next, clip.duration)
                    || !readDouble(values[1], point.value, 0, 1.25))
                    return false;
                next = point.tick + 1;
                clip.points.push_back(point);
            }
            if (clip.points.front().tick != 0 || clip.points.back().tick != clip.duration)
                return false;
            project.automation.push_back(std::move(clip));
        }
    }
    error.clear();
    return true;
}

bool checkedData(const Project &project, QByteArray &data, QString &error)
{
    const auto root = encode(project);
    // Do not overwrite a working file with a project that cannot be reopened.
    Project check = makeProject(Preset::Empty);
    if (!decode(root, check, error))
        return false;
    if (check != project) {
        error = text("Project text cannot be saved as UTF-8.", "Не удалось сохранить текст проекта в UTF-8.");
        return false;
    }
    data = QJsonDocument(root).toJson(QJsonDocument::Compact);
    if (data.size() > MaxFileBytes) {
        error = text("Project exceeds the file size limit.", "Превышен лимит размера проекта.");
        return false;
    }
    return true;
}
}

bool validateProject(const Project &project, QString &error)
{
    QByteArray data;
    return checkedData(project, data, error);
}

bool saveProject(const Project &project, const QString &path, QString &error)
{
    QByteArray data;
    if (!checkedData(project, data, error))
        return false;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
        error = file.errorString();
        return false;
    }
    return true;
}

bool loadProject(Project &project, const QString &path, QString &error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        error = file.errorString();
        return false;
    }
    const QByteArray data = file.read(MaxFileBytes + 1);
    if (file.error() != QFileDevice::NoError) {
        error = file.errorString();
        return false;
    }
    if (data.size() > MaxFileBytes) {
        error = text("Project exceeds the file size limit.", "Превышен лимит размера проекта.");
        return false;
    }
    QJsonParseError parseError;
    const auto doc = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        error = text("JSON error at byte %1: %2", "Ошибка JSON в байте %1: %2")
                    .arg(parseError.offset).arg(parseError.errorString());
        return false;
    }
    Project loaded = makeProject(Preset::Empty);
    if (!decode(doc.object(), loaded, error))
        return false;
    project = std::move(loaded);
    return true;
}
}
