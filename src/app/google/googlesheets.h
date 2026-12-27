#pragma once

#include "app/google/client.h"
#include "app/google/config.h"
#include "app/google/sheetwriter.h"
#include "app/google/signin.h"
#include "app/google/tokenstore.h"

#include <QDate>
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

    // laporan yang dipilih Pemilik, selalu file baru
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
    QList<QDate> waiting() const;
    std::optional<QDateTime> lastSent() const;
    QUrl lastFile() const;
    const std::optional<Error> &problem() const { return m_problem; }
    std::optional<Error> needsOwner() const; // tidak akan beres sendiri

    void dataClosing();
    void dataOpened();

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
    QJsonObject monthFiles() const;
    void loadAccount();
    void keep(const GoogleAccount &account);
    void askEmail();
    void loginLost();
    void update();
    void updated(const QDate &month, const Result<QString> &file);
    void setWaiting(const QList<QDate> &months);
    void retryLater();

    AppContext &m_context;
    GoogleConfig m_config;
    TokenStore m_store;
    GoogleSignIn::Browser m_browser;
    std::optional<GoogleAccount> m_account;
    std::unique_ptr<Engine> m_engine;
    QTimer m_timer;
    int m_pace = 1000;
    int m_round = 0;
    bool m_signingIn = false;
    bool m_sending = false;
    QString m_unfinished; // file yang gagal terisi penuh, dipakai lagi untuk kiriman berikutnya
    std::optional<QDate> m_updating;
    bool m_again = false;
    int m_failures = 0;
    std::optional<Error> m_problem;
};

} // namespace ks
