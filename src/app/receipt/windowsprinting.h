#pragma once

#include "core/errors.h"

#include <QList>
#include <QSizeF>

#include <optional>

namespace ks {

class ReceiptPainter;

struct DriverPage
{
    int id = 0; // nomor kertas di driver
    QSizeF mm;
};

// Kertas dari driver yang paling pas: lebarnya cukup untuk area cetak dan paling dekat dengan kertasnya, lalu
// yang terpendek yang masih muat. Kalau tidak ada yang cukup panjang, yang terpanjang.
std::optional<DriverPage> chooseDriverPage(const QList<DriverPage> &offered, int paperMm, qreal heightMm);

enum class JobState { Waiting, Done, Trouble };

// Menilai laporan Windows: status pekerjaan cetak (JOB_STATUS_*), lalu status dan atribut printernya.
JobState judgeJob(quint32 job, quint32 printer, quint32 attributes);

// Mencetak lewat driver Windows dan menunggu hasilnya paling lama 8 detik. Kosong kalau tidak ada laporan gagal;
// sebagian printer thermal memang tidak pernah melapor. Dipanggil dari utas sendiri.
// outputFile: untuk printer yang menulis ke berkas, seperti Microsoft Print to PDF.
std::optional<Error> printOnWindows(const ReceiptPainter &receipt, const QString &printerName, const QString &outputFile = {});

} // namespace ks
