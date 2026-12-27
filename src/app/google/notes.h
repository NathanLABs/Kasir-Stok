#pragma once

#include "core/reports.h"

#include <QDate>
#include <QMap>

namespace ks {

// catatan kiriman milik komputer ini. sengaja tidak di database, supaya cadangan yang dibuka
// di tempat lain tidak menulis ke file yang sama
struct GoogleNotes
{
    DataTrace data;                  // data terakhir yang dikirim
    QDateTime seen;                  // perubahan sampai waktu ini sudah dihitung
    QList<QDate> waiting;            // bulan yang belum terkirim, urut
    QMap<QDate, QString> files;      // file tiap bulan
    QMap<QDate, QDateTime> creating; // pembuatan file yang belum dijawab
    QDateTime last;
    QString lastFile;

    static GoogleNotes load(const QString &path);
    void save(const QString &path) const;
};

} // namespace ks
