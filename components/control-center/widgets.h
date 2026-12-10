#pragma once

#include <QString>

struct WidgetBackupResult
{
    QString error;
    int count = 0;
    int skipped = 0;
};

WidgetBackupResult exportWidgets(const QString &path);
WidgetBackupResult importWidgets(const QString &path);
