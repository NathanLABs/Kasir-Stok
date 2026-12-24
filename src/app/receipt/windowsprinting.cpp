#include "app/receipt/windowsprinting.h"

#include "app/receipt/receiptpainter.h"

#include <QImage>
#include <QPainter>
#include <QThread>

#include <windows.h>

#include <winspool.h>

#include <vector>

namespace ks {

namespace {

constexpr int kWatchMs = 8000;
constexpr int kPollMs = 200;

struct Printer
{
    explicit Printer(const QString &name)
    {
        if (!OpenPrinterW(const_cast<LPWSTR>(reinterpret_cast<LPCWSTR>(name.utf16())), &handle, nullptr)) {
            error = GetLastError();
            handle = nullptr;
        }
    }
    ~Printer()
    {
        if (handle)
            ClosePrinter(handle);
    }
    Q_DISABLE_COPY_MOVE(Printer)

    HANDLE handle = nullptr;
    DWORD error = 0;
};

struct Canvas
{
    Canvas(const std::wstring &name, const std::vector<BYTE> &mode)
        : dc(CreateDCW(L"WINSPOOL", name.c_str(), nullptr, mode.empty() ? nullptr : reinterpret_cast<const DEVMODEW *>(mode.data())))
    {
    }
    ~Canvas()
    {
        if (dc)
            DeleteDC(dc);
    }
    Q_DISABLE_COPY_MOVE(Canvas)

    int cap(int which) const { return GetDeviceCaps(dc, which); }
    QSizeF paperMm() const { return {cap(PHYSICALWIDTH) * 25.4 / cap(LOGPIXELSX), cap(PHYSICALHEIGHT) * 25.4 / cap(LOGPIXELSY)}; }

    HDC dc;
};

std::vector<BYTE> defaultMode(HANDLE printer, std::wstring &name)
{
    const auto size = DocumentPropertiesW(nullptr, printer, name.data(), nullptr, nullptr, 0);
    if (size <= 0)
        return {};
    std::vector<BYTE> mode(static_cast<size_t>(size));
    if (DocumentPropertiesW(nullptr, printer, name.data(), reinterpret_cast<DEVMODEW *>(mode.data()), nullptr, DM_OUT_BUFFER) != IDOK)
        return {};
    auto *dev = reinterpret_cast<DEVMODEW *>(mode.data());
    dev->dmFields |= DM_ORIENTATION | DM_COPIES;
    dev->dmOrientation = DMORIENT_PORTRAIT;
    dev->dmCopies = 1;
    return mode;
}

// Biarkan driver memeriksa dan melengkapi permintaannya.
void merge(HANDLE printer, std::wstring &name, std::vector<BYTE> &mode)
{
    auto *dev = reinterpret_cast<DEVMODEW *>(mode.data());
    DocumentPropertiesW(nullptr, printer, name.data(), dev, dev, DM_IN_BUFFER | DM_OUT_BUFFER);
}

std::vector<BYTE> withCustomPaper(HANDLE printer, std::wstring &name, std::vector<BYTE> mode, const QSizeF &mm)
{
    auto *dev = reinterpret_cast<DEVMODEW *>(mode.data());
    dev->dmFields |= DM_PAPERSIZE | DM_PAPERWIDTH | DM_PAPERLENGTH;
    dev->dmPaperSize = DMPAPER_USER;
    dev->dmPaperWidth = short(qRound(mm.width() * 10));
    dev->dmPaperLength = short(qMin(32'000, qCeil(mm.height() * 10)));
    merge(printer, name, mode);
    return mode;
}

std::vector<BYTE> withDriverPaper(HANDLE printer, std::wstring &name, std::vector<BYTE> mode, int id)
{
    auto *dev = reinterpret_cast<DEVMODEW *>(mode.data());
    dev->dmFields = (dev->dmFields | DM_PAPERSIZE) & ~DWORD(DM_PAPERWIDTH | DM_PAPERLENGTH);
    dev->dmPaperSize = short(id);
    merge(printer, name, mode);
    return mode;
}

QList<DriverPage> driverPages(const std::wstring &name)
{
    const int count = int(DeviceCapabilitiesW(name.c_str(), nullptr, DC_PAPERS, nullptr, nullptr));
    if (count <= 0)
        return {};
    std::vector<WORD> ids(static_cast<size_t>(count));
    std::vector<POINT> sizes(static_cast<size_t>(count));
    if (int(DeviceCapabilitiesW(name.c_str(), nullptr, DC_PAPERS, reinterpret_cast<LPWSTR>(ids.data()), nullptr)) != count
        || int(DeviceCapabilitiesW(name.c_str(), nullptr, DC_PAPERSIZE, reinterpret_cast<LPWSTR>(sizes.data()), nullptr)) != count)
        return {};
    QList<DriverPage> pages;
    for (size_t i = 0; i < ids.size(); ++i)
        pages << DriverPage{ids[i], QSizeF(sizes[i].x / 10.0, sizes[i].y / 10.0)};
    return pages;
}

bool suits(const Canvas &canvas, const QSizeF &wanted)
{
    const auto paper = canvas.paperMm();
    return qAbs(paper.width() - wanted.width()) <= 12 && paper.height() >= wanted.height() - 1 && paper.height() <= wanted.height() + 10;
}

// Struk digambar dulu sebesar titik printer, hitam putih, baru dikirim. Dengan begitu driver tidak menghaluskan
// atau mengganti hurufnya.
QImage render(const ReceiptPainter &receipt, const Canvas &canvas)
{
    const qreal dotsX = canvas.cap(LOGPIXELSX) / 25.4, dotsY = canvas.cap(LOGPIXELSY) / 25.4;
    const qreal printable = ReceiptPainter::printableMm(receipt.paperMm());
    const qreal shrink = qMin(1.0, canvas.cap(HORZRES) / dotsX / printable);
    const qreal margin = (receipt.paperMm() - printable) / 2;
    QImage image(canvas.cap(HORZRES), qCeil(receipt.sizeMm().height() * dotsY * shrink), QImage::Format_RGB32);
    image.fill(Qt::white);
    QPainter p(&image);
    p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform, false);
    p.translate(qRound((image.width() - printable * dotsX * shrink) / 2 - margin * dotsX * shrink), 0);
    p.scale(1, dotsY / dotsX);
    receipt.paint(p, dotsX * shrink);
    return image;
}

int lastInkedRow(const QImage &image)
{
    for (int y = image.height() - 1; y >= 0; --y) {
        const auto *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        if (std::any_of(line, line + image.width(), [](QRgb c) { return (c & 0xffffff) != 0xffffff; }))
            return y;
    }
    return 0;
}

bool sendPage(HDC dc, const QImage &page)
{
    const auto bottomUp = page.flipped(Qt::Vertical); // sebagian driver printer tidak bisa membaca gambar dari atas ke bawah
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = bottomUp.width();
    info.bmiHeader.biHeight = bottomUp.height();
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    SetStretchBltMode(dc, COLORONCOLOR);
    return StretchDIBits(dc, 0, 0, bottomUp.width(), bottomUp.height(), 0, 0, bottomUp.width(), bottomUp.height(), bottomUp.constBits(),
                         &info, DIB_RGB_COLORS, SRCCOPY)
        != int(GDI_ERROR);
}

template <class Info, class Read>
std::optional<Info> readInfo(Read read, std::vector<BYTE> &buffer)
{
    DWORD needed = 0;
    if (!read(buffer.data(), DWORD(buffer.size()), &needed)) {
        if (GetLastError() != ERROR_INSUFFICIENT_BUFFER)
            return {};
        buffer.resize(needed);
        if (!read(buffer.data(), DWORD(buffer.size()), &needed))
            return {};
    }
    return *reinterpret_cast<const Info *>(buffer.data());
}

std::optional<Error> watch(HANDLE printer, DWORD job)
{
    std::vector<BYTE> jobBuffer, printerBuffer;
    int troubled = 0;
    for (int waited = 0; waited < kWatchMs && !QThread::currentThread()->isInterruptionRequested(); waited += kPollMs) {
        QThread::msleep(kPollMs);
        const auto info = readInfo<JOB_INFO_1W>([&](BYTE *data, DWORD size, DWORD *needed) { return GetJobW(printer, job, 1, data, size, needed); },
                                                jobBuffer);
        if (!info)
            return {}; // sudah keluar dari antrean: selesai
        const auto device = readInfo<PRINTER_INFO_2W>(
            [&](BYTE *data, DWORD size, DWORD *needed) { return GetPrinterW(printer, 2, data, size, needed); }, printerBuffer);
        switch (judgeJob(info->Status, device ? device->Status : 0, device ? device->Attributes : 0)) {
        case JobState::Done:
            return {};
        case JobState::Waiting:
            troubled = 0;
            break;
        case JobState::Trouble:
            if (++troubled < 2) // satu laporan bisa hanya sekejap
                break;
            // Jangan ditinggal di antrean: kalau printernya hidup lagi, struknya keluar dua kali.
            SetJobW(printer, job, 0, nullptr, JOB_CONTROL_DELETE);
            return Error{ErrorCode::PrintFailed, {},
                         QStringLiteral("status %1/%2/%3").arg(info->Status, 0, 16).arg(device ? device->Status : 0, 0, 16).arg(device ? device->Attributes : 0, 0, 16)};
        }
    }
    return {};
}

} // namespace

std::optional<DriverPage> chooseDriverPage(const QList<DriverPage> &offered, int paperMm, qreal heightMm)
{
    constexpr qreal sameWidth = 1.5;
    std::optional<DriverPage> best;
    for (const auto &page : offered) {
        if (page.mm.width() < ReceiptPainter::printableMm(paperMm) - 0.5)
            continue;
        if (!best) {
            best = page;
            continue;
        }
        const qreal distance = qAbs(page.mm.width() - paperMm) - qAbs(best->mm.width() - paperMm);
        if (qAbs(distance) > sameWidth) {
            if (distance < 0)
                best = page;
            continue;
        }
        const bool fits = page.mm.height() >= heightMm, bestFits = best->mm.height() >= heightMm;
        if (fits != bestFits ? fits : (fits ? page.mm.height() < best->mm.height() : page.mm.height() > best->mm.height()))
            best = page;
    }
    return best;
}

JobState judgeJob(quint32 job, quint32 printer, quint32 attributes)
{
    constexpr quint32 jobTrouble = JOB_STATUS_PAUSED | JOB_STATUS_ERROR | JOB_STATUS_OFFLINE | JOB_STATUS_PAPEROUT | JOB_STATUS_BLOCKED_DEVQ
        | JOB_STATUS_USER_INTERVENTION;
    constexpr quint32 printerTrouble = PRINTER_STATUS_PAUSED | PRINTER_STATUS_ERROR | PRINTER_STATUS_PAPER_JAM | PRINTER_STATUS_PAPER_OUT
        | PRINTER_STATUS_PAPER_PROBLEM | PRINTER_STATUS_OFFLINE | PRINTER_STATUS_NOT_AVAILABLE | PRINTER_STATUS_USER_INTERVENTION
        | PRINTER_STATUS_DOOR_OPEN;
    if (job & jobTrouble)
        return JobState::Trouble;
    if (job & (JOB_STATUS_PRINTED | JOB_STATUS_COMPLETE))
        return JobState::Done;
    if ((printer & printerTrouble) || (attributes & PRINTER_ATTRIBUTE_WORK_OFFLINE))
        return JobState::Trouble;
    return JobState::Waiting;
}

std::optional<Error> printOnWindows(const ReceiptPainter &receipt, const QString &printerName, const QString &outputFile)
{
    const auto failed = [](const char *step) {
        return Error{ErrorCode::PrintFailed, {}, QStringLiteral("%1: %2").arg(QLatin1StringView(step)).arg(GetLastError())};
    };
    const Printer printer(printerName);
    if (!printer.handle) {
        if (printer.error == ERROR_INVALID_PRINTER_NAME)
            return Error{ErrorCode::PrinterMissing, {printerName}};
        return Error{ErrorCode::PrintFailed, {}, QStringLiteral("OpenPrinter: %1").arg(printer.error)};
    }

    auto name = printerName.toStdWString();
    const auto base = defaultMode(printer.handle, name);
    std::vector<BYTE> mode = base;
    if (!base.empty()) {
        mode = withCustomPaper(printer.handle, name, base, receipt.sizeMm());
        const Canvas custom(name, mode);
        if (!custom.dc || !suits(custom, receipt.sizeMm())) {
            const auto page = chooseDriverPage(driverPages(name), receipt.paperMm(), receipt.sizeMm().height());
            mode = page ? withDriverPaper(printer.handle, name, base, page->id) : base;
        }
    }
    const Canvas canvas(name, mode);
    if (!canvas.dc)
        return failed("CreateDC");

    const auto image = render(receipt, canvas);
    const auto title = receipt.title().toStdWString(), output = outputFile.toStdWString();
    DOCINFOW document{};
    document.cbSize = sizeof document;
    document.lpszDocName = title.c_str();
    document.lpszOutput = outputFile.isEmpty() ? nullptr : output.c_str();
    const int job = StartDocW(canvas.dc, &document);
    if (job <= 0)
        return failed("StartDoc");
    // Kertas driver bisa lebih pendek dari struknya; sisanya diteruskan di halaman berikutnya.
    const int pageHeight = canvas.cap(VERTRES), inked = lastInkedRow(image) + 1;
    for (int y = 0; y < inked; y += pageHeight) {
        const auto page = image.copy(0, y, image.width(), qMin(pageHeight, image.height() - y));
        if (StartPage(canvas.dc) <= 0 || !sendPage(canvas.dc, page) || EndPage(canvas.dc) <= 0) {
            const auto error = failed("StretchDIBits");
            AbortDoc(canvas.dc);
            return error;
        }
    }
    if (EndDoc(canvas.dc) <= 0)
        return failed("EndDoc");
    return outputFile.isEmpty() ? watch(printer.handle, DWORD(job)) : std::nullopt;
}

} // namespace ks
