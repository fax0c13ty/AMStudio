#pragma once

#include <QString>

namespace am {
struct Project;

// Apply the same size, event and round-trip checks as saving, without touching disk.
bool validateProject(const Project &project, QString &error);

// Save atomically. A failed load leaves the current project unchanged.
bool saveProject(const Project &project, const QString &path, QString &error);
bool loadProject(Project &project, const QString &path, QString &error);
}
