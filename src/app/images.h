#pragma once

#include <QByteArray>
#include <QString>

namespace ks {

QByteArray normalizedPng(const QString &file, int maxSide = 1000);

// Documents/Kasir Stok/Preparation
QString preparationDir();
QString preparedImage(const QString &name);

} // namespace ks
