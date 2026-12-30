#pragma once

#include "application/Language.h"
#include <QColor>
#include <QFont>
#include <QString>

class QApplication;

namespace am {
namespace theme {
inline const QColor workspace("#1E2328"), panel("#282E34"), surface("#21262B"),
    edge("#15181B"), line("#363E46"), orange("#FF8C24"), green("#76C945"),
    blue("#4A90E2"), ink("#E2E6EA"), muted("#8F98A3"), dim("#555E68"),
    red("#EF6763"), amber("#FFB84D"), badge("#1A1E22"),
    stepA("#343B42"), stepB("#3E464E"), graphite("#191D21"),
    console("#242A30"), inset("#11161A"), silver("#B4BEC7"),
    hairline("#414951"), signal("#8DDEB6");
QColor channel(int index);
QFont font(int px = 12, bool bold = false, bool mono = false);
QFont title();
void install(QApplication &app);
void setRussian(bool value);
bool russian();
}
}
