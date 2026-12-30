#pragma once

#include <QString>

namespace am {
namespace language {
inline bool russian = false;
}

inline QString text(const char *en, const char *ru)
{
    return QString::fromUtf8(language::russian ? ru : en);
}

inline QString channelLabel(int i)
{
    static constexpr const char *names[][2] = {
        {"Kick", "Бочка"}, {"Clap", "Хлопок"}, {"Hi-hat", "Хай-хэт"},
        {"Snare", "Малый"}, {"Synth", "Синтезатор"}
    };
    return text(names[i][0], names[i][1]);
}
}
