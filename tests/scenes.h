#pragma once

#include "uisupport.h"

// Semua layar dan dialog dalam keadaan yang bisa diperiksa: dipotret, atau dicek tata letaknya.
struct SceneOptions
{
    QSize size = {1366, 688};
    QString folder; // kosong: tidak menyimpan gambar
    // Dipanggil di setiap keadaan. above: dialog yang sedang terbuka di atas jendelanya.
    std::function<void(const QString &name, QWidget &window, const QList<QWidget *> &above, const UiShop &shop)> look;
};

QStringList sceneNames(); // tanpa yang perlu printer sungguhan
void runScene(const QString &name, const SceneOptions &options);
