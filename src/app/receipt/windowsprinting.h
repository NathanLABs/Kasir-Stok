#pragma once

#include "core/errors.h"

#include <QList>
#include <QSizeF>

#include <optional>

namespace ks {

class PaperPainter;

struct DriverPage
{
    int id = 0;
    QSizeF mm;
};

std::optional<DriverPage> chooseDriverPage(const QList<DriverPage> &offered, int paperMm, qreal heightMm);

enum class JobState { Waiting, Done, Trouble };

JobState judgeJob(quint32 job, quint32 printer, quint32 attributes);

// menunggu paling lama 8 detik, kosong = tidak ada laporan gagal
std::optional<Error> printOnWindows(const PaperPainter &paper, const QString &printerName, const QString &outputFile = {});

} // namespace ks
