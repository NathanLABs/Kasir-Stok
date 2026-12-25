#pragma once

#include "uisupport.h"

struct SceneOptions
{
    QSize size = {1366, 688};
    QString folder;
    std::function<void(const QString &name, QWidget &window, const QList<QWidget *> &above, const UiShop &shop)> look;
};

QStringList sceneNames();
void runScene(const QString &name, const SceneOptions &options);
