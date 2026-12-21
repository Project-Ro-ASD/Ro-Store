#pragma once

#include "firstboot/Firstboot.h"

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <functional>

namespace Firstboot {

// Komut çalıştırıcı: gerçek süreçler ya da testlerde sahte yanıtlar.
class CommandRunner
{
public:
    struct Result {
        int exitCode = -1;          // süreç başlatılamadıysa -1
        QByteArray output;
        QByteArray errorOutput;
        bool ok() const { return exitCode == 0; }
    };
    virtual ~CommandRunner() = default;
    virtual Result run(const QString &program, const QStringList &arguments) = 0;
};

class ProcessRunner final : public CommandRunner
{
public:
    Result run(const QString &program, const QStringList &arguments) override;
};

struct InstallerOptions {
    QString catalogPath = defaultCatalogPath();
    QString selectionPath = defaultSelectionPath();
    QString stateDir = defaultStateDir();
    QString setupDoneFile = setupDonePath();
    // Kuru çalıştırma: sorgular ve dnf çözümü gerçek, kurma/kaldırma komutları yalnız yazılır.
    bool dryRun = false;
    int networkPollMs = 20 * 1000;
    QVector<int> retryDelaysMs = {30 * 1000, 120 * 1000};   // 3 deneme
    int maxNetworkWaitMs = -1;                                // -1: süresiz (açılış boyunca)
};

// ro-store-firstboot (root): Bitir'den sonra seçilen uygulamaları kurar.
//  1. Seçim dosyasını yalnız kimlik olarak okur, kendi kataloğuna karşı doğrular.
//  2. Ağ yoksa bekler; her uygulama için RPM resmi depoda (fedora, updates) varsa RPM, yoksa
//     sistem Flathub'dan Flatpak; başarısızsa birkaç kez yeniden dener.
//  3. Yalnız aynı kategoride bir uygulama kurulduysa kurulu gelen uygulamayı (firefox,
//     libreoffice-*) kaldırır: dnf5 işlemi önce kaydedilir (--store), içinde katalog
//     desenlerine uymayan tek bir paket bile varsa hiçbir şey kaldırılmaz; uygunsa kaydedilen
//     işlem aynen uygulanır (replay).
//  4. Her adımda durum dosyasını yazar; bitince "finished" işareti bırakır.
class Installer
{
public:
    enum ExitCode { Finished = 0, Failed = 1, NetworkTimeout = 75 };

    Installer(InstallerOptions options, CommandRunner &runner,
              std::function<void(int)> sleep = {});
    int run();
    const Status &status() const { return m_status; }

    // Ağ: NetworkManager'ın bilinen durumu (zorla denetim yapmaz). nmcli yoksa ya da durum
    // bilinmiyorsa denenir.
    bool networkReady();

private:
    enum class Availability { Yes, No, Unknown };

    bool waitForNetwork();
    Availability rpmAvailable(const QString &name);
    bool rpmInstalled(const QString &name);
    bool flatpakInstalled(const QString &id);
    bool installRpm(const QString &name, QString *error);
    bool installFlatpak(const QString &id, QString *error);
    bool installItem(ItemStatus &item, const App &app);
    void removeApp(RemovalStatus &removal, const App &app);
    void resolveDefaults(const Plan &plan);
    void save();
    void log(const QString &message) const;
    static QString lastLines(const QByteArray &text);

    InstallerOptions m_options;
    CommandRunner &m_runner;
    std::function<void(int)> m_sleep;
    Catalog m_catalog;
    Status m_status;
};

} // namespace Firstboot
