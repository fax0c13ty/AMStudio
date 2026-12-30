#pragma once

#include <QWidget>
#include <string>

namespace am {
class Session;

QString mixerTrackName(int index);
QString mixerEffectName(const std::string &effect);

class MixerWindow final : public QWidget {
    Q_OBJECT
public:
    explicit MixerWindow(Session &session, QWidget *parent = nullptr);
    QSize sizeHint() const override { return {1080, 270}; }

private:
    int selected = 0;
};
}
