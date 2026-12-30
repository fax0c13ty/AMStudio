#pragma once

#include "ui/theme/Theme.h"
#include <QIcon>

class QToolButton;

namespace am {
enum class Icon {
    Play, Pause, Stop, Record, Loop, Metronome, Snap, Pencil, Brush, Slice, Select,
    Mute, Solo, Fx, Playlist, Piano, Rack, Mixer, Browser, Open, Save, New, Undo, Redo,
    Close, Float, Add, Remove, Search, Wave, Plugin, Folder, File, Back, Next, Down,
    Menu, Check, Home, Clock, Music, Pattern, Song, Export, Mic, Speaker, Kick, Clap, Hat, Snare, Tune
};
QIcon icon(Icon glyph, QColor color = theme::ink);
QIcon logo();
QWidget *wordmark(int height, QWidget *parent);
QToolButton *tool(Icon glyph, const QString &tip, QWidget *parent = nullptr, int size = 24);
}
