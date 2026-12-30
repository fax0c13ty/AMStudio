#pragma once

#include "core/Project.h"
#include <QDialog>

namespace am {
class ProjectHub final : public QDialog {
public:
    explicit ProjectHub(QWidget *parent = nullptr);
    static void remember(const QString &path);
    static QString chooseProject(QWidget *parent);
    static void showGuide(QWidget *parent);
    Preset preset = Preset::Empty;
    QString path;
private:
    void build();
    void open(const QString &filename);
};
}
