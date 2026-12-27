#pragma once

#include "app/google/client.h"
#include "app/google/config.h"
#include "app/google/notes.h"
#include "app/google/sheetwriter.h"
#include "app/google/signin.h"
#include "app/google/tokenstore.h"

#include <QSet>
#include <QTimer>

#include <memory>

namespace ks {

class AppContext;

// semua urusan Google lewat sini. kasir tidak pernah menunggunya
class GoogleSheets : public QObject
{
    Q_OBJECT
public:
    explicit GoogleSheets(AppContext &context);
    ~GoogleSheets() override;

    void setConfig(const GoogleConfig &config);
    void setBrowser(GoogleSignIn::Browser open) { m_browser = std::move(open); }
    void setPace(int ms);
    bool isAvailable() const { return m_config.isAvailable(); }
    void onStart();

    void signIn();
    void openBrowserAgain();
    void open(const QUrl &file);
    void cancelSignIn();
    void signOut();
    bool isSignedIn() const { return m_account.has_value(); }
    bool isSigningIn() const { return m_signingIn; }
    QString email() const { return m_account ? m_account->email : QString(); }

    // laporan yang dipilih Pemilik. file baru, kecuali kalau laporan yang sama tadi gagal
    void send(const QString &title, const QList<SheetTable> &tables);
    void stopSending();
    bool isSending() const { return m_sending; }

    // satu file tiap bulan, dikirim setelah Tutup kasir
    bool automatic() const;
    Result<void> setAutomatic(bool on);
    void registerClosed(qint64 shiftId);
    void sendNow();
    void sendBeforeClosing();
    int closingLimit() const { return kClosingSeconds * m_pace; }
    bool isUpdating() const { return m_updating.has_value(); }
    bool isBusy() const { return m_updating || m_revoking; }
    const QList<QDate> &waiting() const { return m_notes.waiting; }
    QList<QDate> refused() const { return m_refused.keys(); }
    std::optional<QDateTime> lastSent() const;
    QUrl lastFile() const;
    std::optional<Error> problem() const;
    std::optional<Error> needsOwner() const; // tidak akan beres sendiri

    void dataClosing();
    void dataOpened(bool replaced);

signals:
    void changed();
    void signInFailed(const ks::Error &error);
    void sent(const QUrl &file, const std::optional<ks::Error> &error);
    void ownerNeeded();
    void stillAllowed(); // sudah keluar, tapi izinnya di Google belum tercabut

private:
    static constexpr int kClosingSeconds = 8;
    struct Engine;
    Engine &engine();
    void withNetwork(std::function<void()> then);
    QString titled(const QString &title) const;
    void loadAccount();
    void keep(const GoogleAccount &account);
    void askEmail();
    void loginLost();
    void update();
    void updated(const QDate &month, const Result<QString> &file);
    bool matchData(bool replaced);
    void queue(QList<QDate> months);
    void retryLater();
    void save() const { m_notes.save(m_notesFile); }

    AppContext &m_context;
    GoogleConfig m_config;
    TokenStore m_store;
    QString m_notesFile;
    GoogleNotes m_notes;
    GoogleSignIn::Browser m_browser;
    std::optional<GoogleAccount> m_account;
    std::unique_ptr<Engine> m_engine;
    QTimer m_timer;
    int m_pace = 1000;
    int m_round = 0;
    bool m_signingIn = false;
    bool m_sending = false;
    bool m_revoking = false;
    struct
    {
        QString title, file;
        QDateTime tried;
    } m_unfinished; // laporan yang gagal terisi, dilanjutkan kalau dikirim lagi
    std::optional<QDate> m_updating;
    QSet<QDate> m_tried; // yang sudah ditolak di putaran ini
    QMap<QDate, Error> m_refused;
    bool m_again = false;
    std::optional<bool> m_wasAutomatic; // kosong = belum ada data toko
    int m_failures = 0;
    std::optional<Error> m_problem;
};

} // namespace ks
