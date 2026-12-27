#include "core/errors.h"

#include <QCoreApplication>

namespace ks {

namespace {

QString pattern(ErrorCode code)
{
    const auto translated = [](const char *text) { return QCoreApplication::translate("Errors", text); };
    switch (code) {
    case ErrorCode::DatabaseCorrupt:
        return translated(QT_TRANSLATE_NOOP("Errors", "Data toko tidak bisa dibaca. Pulihkan dari cadangan terakhir yang sehat."));
    case ErrorCode::DatabaseTooNew:
        return translated(QT_TRANSLATE_NOOP("Errors", "Data ini dibuat oleh Kasir Stok versi lebih baru. Pasang versi terbaru dulu."));
    case ErrorCode::DatabaseUnavailable:
        return translated(QT_TRANSLATE_NOOP("Errors", "Data toko tidak bisa dibuka. Tutup program lain yang memakainya, lalu coba lagi."));
    case ErrorCode::NotKasirStok:
        return translated(QT_TRANSLATE_NOOP("Errors", "File ini bukan data Kasir Stok."));
    case ErrorCode::SaveFailed:
        return translated(QT_TRANSLATE_NOOP("Errors", "Belum tersimpan. Cek ruang disk, lalu coba lagi."));
    case ErrorCode::InvalidPin:
        return translated(QT_TRANSLATE_NOOP("Errors", "PIN harus 4 sampai 6 angka."));
    case ErrorCode::WrongPin:
        return translated(QT_TRANSLATE_NOOP("Errors", "PIN salah. Sisa %1 percobaan."));
    case ErrorCode::PinLocked:
        return translated(QT_TRANSLATE_NOOP("Errors", "Terlalu banyak PIN salah. Coba lagi dalam %1."));
    case ErrorCode::WrongRecoveryCode:
        return translated(QT_TRANSLATE_NOOP("Errors", "Kode pemulihan salah."));
    case ErrorCode::OwnerExists:
        return translated(QT_TRANSLATE_NOOP("Errors", "Pemilik sudah ada."));
    case ErrorCode::UserInactive:
        return translated(QT_TRANSLATE_NOOP("Errors", "Akun ini sudah dinonaktifkan."));
    case ErrorCode::NeedsOwner:
        return translated(QT_TRANSLATE_NOOP("Errors", "Tindakan ini perlu PIN Pemilik."));
    case ErrorCode::NameRequired:
        return translated(QT_TRANSLATE_NOOP("Errors", "Nama belum diisi."));
    case ErrorCode::NameTaken:
        return translated(QT_TRANSLATE_NOOP("Errors", "Nama %1 sudah dipakai."));
    case ErrorCode::PriceRequired:
        return translated(QT_TRANSLATE_NOOP("Errors", "Harga jual belum diisi."));
    case ErrorCode::PriceTooHigh:
        return translated(QT_TRANSLATE_NOOP("Errors", "Harga paling besar 999.999.999."));
    case ErrorCode::BarcodeTaken:
        return translated(QT_TRANSLATE_NOOP("Errors", "Barcode ini sudah dipakai %1."));
    case ErrorCode::KindLocked:
        return translated(QT_TRANSLATE_NOOP("Errors", "Cara jual tidak bisa diganti karena barang ini sudah punya riwayat stok."));
    case ErrorCode::CategoryInUse:
        return translated(QT_TRANSLATE_NOOP("Errors", "Kategori ini masih dipakai %1 barang."));
    case ErrorCode::LastCategory:
        return translated(QT_TRANSLATE_NOOP("Errors", "Sisakan paling sedikit satu kategori."));
    case ErrorCode::InvalidQty:
        return translated(QT_TRANSLATE_NOOP("Errors", "Banyaknya belum benar."));
    case ErrorCode::CostRequired:
        return translated(QT_TRANSLATE_NOOP("Errors", "Isi harga modalnya dulu."));
    case ErrorCode::CostTooHigh:
        return translated(QT_TRANSLATE_NOOP("Errors", "Harga modal paling besar 999.999.999 per satuan."));
    case ErrorCode::NothingToChange:
        return translated(QT_TRANSLATE_NOOP("Errors", "Jumlahnya sama dengan catatan. Tidak ada yang diubah."));
    case ErrorCode::NoteRequired:
        return translated(QT_TRANSLATE_NOOP("Errors", "Tulis alasannya."));
    case ErrorCode::EmptyCart:
        return translated(QT_TRANSLATE_NOOP("Errors", "Keranjang masih kosong."));
    case ErrorCode::OutOfStock:
        return translated(QT_TRANSLATE_NOOP("Errors", "Stok %1 tinggal %2."));
    case ErrorCode::ItemArchived:
        return translated(QT_TRANSLATE_NOOP("Errors", "%1 sudah diarsipkan."));
    case ErrorCode::TenderedTooLow:
        return translated(QT_TRANSLATE_NOOP("Errors", "Uangnya masih kurang %1."));
    case ErrorCode::DiscountTooLarge:
        return translated(QT_TRANSLATE_NOOP("Errors", "Diskon tidak bisa lebih besar dari total belanja."));
    case ErrorCode::PriceChanged:
        return translated(QT_TRANSLATE_NOOP("Errors", "Harga berubah. Cek totalnya lagi sebelum membayar."));
    case ErrorCode::ClockBehind:
        return translated(QT_TRANSLATE_NOOP("Errors", "Jam komputer mundur. Betulkan jam Windows dulu."));
    case ErrorCode::AlreadyVoided:
        return translated(QT_TRANSLATE_NOOP("Errors", "Transaksi ini sudah dibatalkan."));
    case ErrorCode::InvalidRefund:
        return translated(QT_TRANSLATE_NOOP("Errors", "Penjualan tunai dikembalikan tunai."));
    case ErrorCode::AmountRequired:
        return translated(QT_TRANSLATE_NOOP("Errors", "Jumlah uangnya belum diisi."));
    case ErrorCode::AmountTooHigh:
        return translated(QT_TRANSLATE_NOOP("Errors", "Jumlah paling besar 999.999.999."));
    case ErrorCode::ShiftNotOpen:
        return translated(QT_TRANSLATE_NOOP("Errors", "Kasir belum dibuka. Isi modal awalnya dulu."));
    case ErrorCode::ShiftAlreadyOpen:
        return translated(QT_TRANSLATE_NOOP("Errors", "Kasir masih terbuka. Tutup dulu yang sebelumnya."));
    case ErrorCode::ShiftChanged:
        return translated(QT_TRANSLATE_NOOP("Errors", "Ada uang masuk atau keluar sejak dihitung. Hitung lagi."));
    case ErrorCode::CustomerRequired:
        return translated(QT_TRANSLATE_NOOP("Errors", "Pilih pelanggannya dulu."));
    case ErrorCode::NothingOwed:
        return translated(QT_TRANSLATE_NOOP("Errors", "Uangnya sudah cukup. Pakai Tunai saja."));
    case ErrorCode::InstallmentTooHigh:
        return translated(QT_TRANSLATE_NOOP("Errors", "Sisa kasbonnya tinggal %1."));
    case ErrorCode::HasReturns:
        return translated(QT_TRANSLATE_NOOP("Errors", "Transaksi yang sudah punya retur tidak bisa dibatalkan, hanya bisa diretur sisanya."));
    case ErrorCode::NothingToReturn:
        return translated(QT_TRANSLATE_NOOP("Errors", "Isi dulu banyaknya barang yang dikembalikan."));
    case ErrorCode::ReturnTooMuch:
        return translated(QT_TRANSLATE_NOOP("Errors", "%1 tinggal %2 yang bisa diretur."));
    case ErrorCode::BackupFailed:
        return translated(QT_TRANSLATE_NOOP("Errors", "Cadangan gagal dibuat di %1."));
    case ErrorCode::BackupCorrupt:
        return translated(QT_TRANSLATE_NOOP("Errors", "File cadangan ini rusak."));
    case ErrorCode::BackupBusy:
        return translated(QT_TRANSLATE_NOOP("Errors", "File ini sedang dipakai program lain. Coba lagi sebentar."));
    case ErrorCode::BackupEmpty:
        return translated(QT_TRANSLATE_NOOP("Errors", "Cadangan ini belum berisi toko."));
    case ErrorCode::BackupTargetMissing:
        return translated(QT_TRANSLATE_NOOP("Errors", "Flashdisk cadangan tidak terpasang. Cadangan di komputer tetap dibuat."));
    case ErrorCode::RestoreFailed:
        return translated(QT_TRANSLATE_NOOP("Errors", "Pemulihan gagal. Data semula sudah dikembalikan."));
    case ErrorCode::PrinterNotSet:
        return translated(QT_TRANSLATE_NOOP("Errors", "Printer belum dipilih. Struk bisa dicetak nanti dari Riwayat."));
    case ErrorCode::PrinterMissing:
        return translated(QT_TRANSLATE_NOOP("Errors", "Printer %1 tidak ditemukan. Pilih printer di Pengaturan."));
    case ErrorCode::PrintFailed:
        return translated(QT_TRANSLATE_NOOP("Errors", "Struk belum tercetak. Cek kabel dan kertas printer, lalu cetak ulang."));
    case ErrorCode::InvalidImage:
        return translated(QT_TRANSLATE_NOOP("Errors", "Gambar tidak bisa dibaca. Pakai file PNG atau JPG."));
    case ErrorCode::FileBusy:
        return translated(QT_TRANSLATE_NOOP("Errors", "%1 sedang dibuka program lain. Tutup dulu, lalu coba lagi."));
    case ErrorCode::FileNotSaved:
        return translated(QT_TRANSLATE_NOOP("Errors", "%1 tidak bisa disimpan. Cek ruang disk dan foldernya."));
    case ErrorCode::ImportUnreadable:
        return translated(QT_TRANSLATE_NOOP("Errors", "File ini tidak bisa dibaca. Pakai .xlsx atau .csv seperti file contoh."));
    case ErrorCode::ImportOldExcel:
        return translated(QT_TRANSLATE_NOOP("Errors", "File .xls lama tidak bisa dibaca. Simpan ulang di Excel sebagai .xlsx."));
    case ErrorCode::ImportColumns:
        return translated(QT_TRANSLATE_NOOP("Errors", "Kolom %1 tidak ada. Samakan judul kolomnya dengan file contoh."));
    case ErrorCode::ImportTitleTwice:
        return translated(QT_TRANSLATE_NOOP("Errors", "Ada dua kolom untuk %1: %2 dan %3. Ganti judul salah satunya."));
    case ErrorCode::ImportEmpty:
        return translated(QT_TRANSLATE_NOOP("Errors", "Tidak ada barang di file ini."));
    case ErrorCode::ImportTooLarge:
        return translated(QT_TRANSLATE_NOOP("Errors", "File ini terlalu besar. Paling banyak 10.000 baris."));
    case ErrorCode::ImportRowFailed:
        return translated(QT_TRANSLATE_NOOP("Errors", "Baris %1, %2: %3 Belum ada yang disimpan."));
    case ErrorCode::GoogleOffline:
        return translated(QT_TRANSLATE_NOOP("Errors", "Tidak bisa terhubung ke Google. Cek internetnya, lalu coba lagi."));
    case ErrorCode::GoogleCancelled:
        return translated(QT_TRANSLATE_NOOP("Errors", "Login Google dibatalkan."));
    case ErrorCode::GoogleTooSlow:
        return translated(QT_TRANSLATE_NOOP("Errors", "Login Google-nya terlalu lama. Coba lagi."));
    case ErrorCode::GoogleNotAllowed:
        return translated(QT_TRANSLATE_NOOP("Errors", "Izin Google Drive-nya belum dicentang. Masuk lagi, lalu centang izinnya."));
    case ErrorCode::GoogleExpired:
        return translated(QT_TRANSLATE_NOOP("Errors", "Login Google-nya sudah tidak berlaku. Masuk lagi."));
    case ErrorCode::GoogleBusy:
        return translated(QT_TRANSLATE_NOOP("Errors", "Google sedang sibuk. Coba lagi dalam beberapa menit."));
    case ErrorCode::GoogleRefused:
        return translated(QT_TRANSLATE_NOOP("Errors", "Google menolak laporannya. Cek sisa ruang Google Drive-mu, lalu coba lagi."));
    case ErrorCode::GoogleGone:
        return translated(QT_TRANSLATE_NOOP("Errors", "File laporannya sudah tidak ada di Google Drive."));
    case ErrorCode::Count:
        break;
    }
    return {};
}

} // namespace

QString errorText(const Error &error)
{
    // sekaligus, karena nama barang bisa berisi %2
    const QString text = pattern(error.code);
    QString result;
    for (qsizetype i = 0; i < text.size(); ++i) {
        const int slot = text[i] == u'%' && i + 1 < text.size() ? text[i + 1].digitValue() - 1 : -1;
        if (slot >= 0 && slot < error.args.size()) {
            result += error.args[slot];
            ++i;
        } else {
            result += text[i];
        }
    }
    return result;
}

} // namespace ks
