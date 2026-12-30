#pragma once

#include "core/Engine.h"
#include <QList>
#include <QString>

namespace am {
struct PluginInfo {
    QString id, name;
};

class PluginHost {
public:
    static QList<PluginInfo> audioUnits();
    // Audio Unit ID from audioUnits(), or a user-selected absolute .vst3 bundle path.
    static std::shared_ptr<MasterEffect> create(const QString &id, int sampleRate, QString &error);
};
}
