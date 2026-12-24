#include "app/images.h"

#include <QBuffer>
#include <QDir>
#include <QImageReader>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace ks {

QByteArray normalizedPng(const QString &file, int maxSide)
{
    QImageReader reader(file);
    reader.setAutoTransform(true); // foto dari HP bisa menyimpan arah putarnya terpisah
    reader.setDecideFormatFromContent(true);
    QImage image = reader.read();
    if (image.isNull())
        return {};
    if (qMax(image.width(), image.height()) > maxSide)
        image = image.scaled(maxSide, maxSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    return image.save(&buffer, "PNG") ? png : QByteArray();
}

QString preparationDir()
{
    const auto chosen = qEnvironmentVariable("KASIRSTOK_PREPARATION_DIR");
    if (!chosen.isEmpty())
        return chosen;
    return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + u"/Kasir Stok/Preparation"_s;
}

QString preparedImage(const QString &name)
{
    const QDir folder(preparationDir());
    for (const auto &extension : {u".png"_s, u".jpg"_s, u".jpeg"_s}) {
        if (folder.exists(name + extension))
            return folder.filePath(name + extension);
    }
    return {};
}

} // namespace ks
