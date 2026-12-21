#include "firstboot/FirstbootInstaller.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QProcessEnvironment>
#include <QThread>

namespace Firstboot {

CommandRunner::Result ProcessRunner::run(const QString &program, const QStringList &arguments)
{
    QProcess process;
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    // dnf ve flatpak çıktısı ayrıştırılır ya da günlüğe yazılır: dil sabit.
    environment.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
    process.setProcessEnvironment(environment);
    process.setStandardInputFile(QProcess::nullDevice());
    process.start(program, arguments);
    Result result;
    if (!process.waitForStarted(30 * 1000)) {
        result.errorOutput = process.errorString().toUtf8();
        return result;
    }
    process.waitForFinished(-1);
    result.output = process.readAllStandardOutput();
    result.errorOutput = process.readAllStandardError();
    result.exitCode = process.exitStatus() == QProcess::NormalExit ? process.exitCode() : -1;
    return result;
}

Installer::Installer(InstallerOptions options, CommandRunner &runner, std::function<void(int)> sleep)
    : m_options(std::move(options))
    , m_runner(runner)
    , m_sleep(sleep ? std::move(sleep) : [](int ms) { QThread::msleep(ulong(ms)); })
{
}

void Installer::log(const QString &message) const
{
    qInfo().noquote() << (m_options.dryRun ? QStringLiteral("FIRSTBOOT [kuru]:") : QStringLiteral("FIRSTBOOT:"))
                      << message;
}

QString Installer::lastLines(const QByteArray &text)
{
    QStringList lines = QString::fromUtf8(text).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    if (lines.size() > 3)
        lines = lines.mid(lines.size() - 3);
    return lines.join(QLatin1Char(' ')).trimmed().left(300);
}

void Installer::save()
{
    const QString path = QDir(m_options.stateDir).filePath(statusFileName());
    if (!m_status.save(path))
        log(QStringLiteral("durum dosyası yazılamadı: %1").arg(path));
}

bool Installer::networkReady()
{
    const CommandRunner::Result result =
        m_runner.run(QStringLiteral("nmcli"), {QStringLiteral("-t"), QStringLiteral("networking"),
                                               QStringLiteral("connectivity")});
    if (!result.ok())
        return true;   // NetworkManager yok: denenir, hata olursa yeniden denenir
    const QString state = QString::fromUtf8(result.output).trimmed();
    return state != QLatin1String("none") && state != QLatin1String("limited")
        && state != QLatin1String("portal");
}

bool Installer::waitForNetwork()
{
    if (networkReady())
        return true;
    const QString previous = m_status.state;
    m_status.state = QStringLiteral("waiting-network");
    save();
    log(QStringLiteral("internet bağlantısı bekleniyor"));
    int waited = 0;
    while (!networkReady()) {
        if (m_options.maxNetworkWaitMs >= 0 && waited >= m_options.maxNetworkWaitMs)
            return false;
        m_sleep(m_options.networkPollMs);
        waited += m_options.networkPollMs;
    }
    m_status.state = previous;
    save();
    log(QStringLiteral("internet bağlantısı var"));
    return true;
}

Installer::Availability Installer::rpmAvailable(const QString &name)
{
    // Yalnız Fedora'nın resmi depoları: RPM oradaysa RPM, değilse Flathub.
    const CommandRunner::Result result = m_runner.run(
        QStringLiteral("dnf5"),
        {QStringLiteral("-q"), QStringLiteral("repoquery"), QStringLiteral("--available"),
         QStringLiteral("--repo=fedora"), QStringLiteral("--repo=updates"),
         QStringLiteral("--latest-limit=1"), QStringLiteral("--qf"), QStringLiteral("%{name}\\n"),
         QStringLiteral("--"), name});
    if (!result.ok())
        return Availability::Unknown;
    const QStringList names = QString::fromUtf8(result.output).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &line : names) {
        if (line.trimmed() == name)
            return Availability::Yes;
    }
    return Availability::No;
}

bool Installer::rpmInstalled(const QString &name)
{
    return m_runner.run(QStringLiteral("rpm"), {QStringLiteral("-q"), QStringLiteral("--quiet"),
                                                QStringLiteral("--"), name}).ok();
}

bool Installer::flatpakInstalled(const QString &id)
{
    return m_runner.run(QStringLiteral("flatpak"), {QStringLiteral("--system"), QStringLiteral("info"),
                                                    QStringLiteral("--"), id}).ok();
}

bool Installer::installRpm(const QString &name, QString *error)
{
    const QStringList arguments{QStringLiteral("-y"), QStringLiteral("install"), QStringLiteral("--"), name};
    if (m_options.dryRun) {
        log(QStringLiteral("çalıştırılmadı: dnf5 %1").arg(arguments.join(QLatin1Char(' '))));
        return true;
    }
    const CommandRunner::Result result = m_runner.run(QStringLiteral("dnf5"), arguments);
    if (!result.ok())
        *error = lastLines(result.errorOutput.isEmpty() ? result.output : result.errorOutput);
    return result.ok();
}

bool Installer::installFlatpak(const QString &id, QString *error)
{
    const QStringList arguments{QStringLiteral("--system"), QStringLiteral("install"),
                                QStringLiteral("--noninteractive"), QStringLiteral("-y"),
                                QStringLiteral("flathub"), id};
    if (m_options.dryRun) {
        log(QStringLiteral("çalıştırılmadı: flatpak %1").arg(arguments.join(QLatin1Char(' '))));
        return true;
    }
    const CommandRunner::Result result = m_runner.run(QStringLiteral("flatpak"), arguments);
    if (!result.ok())
        *error = lastLines(result.errorOutput.isEmpty() ? result.output : result.errorOutput);
    return result.ok();
}

bool Installer::installItem(ItemStatus &item, const App &app)
{
    item.state = QStringLiteral("installing");
    save();

    if (!app.rpm.isEmpty() && rpmInstalled(app.rpm)) {
        item.source = QStringLiteral("rpm");
        item.state = QStringLiteral("installed");
        log(QStringLiteral("%1 zaten kurulu (RPM)").arg(app.id));
        return true;
    }
    if (!app.flatpak.isEmpty() && flatpakInstalled(app.flatpak)) {
        item.source = QStringLiteral("flatpak");
        item.state = QStringLiteral("installed");
        log(QStringLiteral("%1 zaten kurulu (Flatpak)").arg(app.id));
        return true;
    }

    QString error;
    const int attempts = int(m_options.retryDelaysMs.size()) + 1;
    for (int attempt = 0; attempt < attempts; ++attempt) {
        if (!waitForNetwork()) {
            item.state = QStringLiteral("pending");
            return false;
        }
        const Availability rpm = app.rpm.isEmpty() ? Availability::No : rpmAvailable(app.rpm);
        bool installed = false;
        if (rpm == Availability::Unknown) {
            error = QStringLiteral("Depo bilgisi alınamadı");
        } else {
            if (rpm == Availability::Yes) {
                item.source = QStringLiteral("rpm");
                save();
                installed = installRpm(app.rpm, &error);
            }
            if (!installed && !app.flatpak.isEmpty()) {
                if (rpm == Availability::Yes)
                    log(QStringLiteral("%1 RPM kurulamadı (%2); Flathub deneniyor").arg(app.id, error));
                item.source = QStringLiteral("flatpak");
                save();
                installed = installFlatpak(app.flatpak, &error);
            } else if (rpm == Availability::No && app.flatpak.isEmpty()) {
                item.state = QStringLiteral("failed");
                item.error = QStringLiteral("Resmi depoda yok");
                log(QStringLiteral("%1: %2 resmi depoda yok").arg(app.id, app.rpm));
                return false;
            }
        }
        if (installed) {
            item.state = QStringLiteral("installed");
            item.error.clear();
            log(QStringLiteral("%1 kuruldu (%2)").arg(app.id, item.source));
            return true;
        }
        log(QStringLiteral("%1 kurulamadı, deneme %2/%3: %4").arg(app.id).arg(attempt + 1).arg(attempts).arg(error));
        if (attempt + 1 < attempts && !m_options.dryRun)
            m_sleep(m_options.retryDelaysMs.at(attempt));
    }
    item.state = QStringLiteral("failed");
    item.error = error;
    return false;
}

void Installer::removeApp(RemovalStatus &removal, const App &app)
{
    // İnternet yoksa hiçbir şey kaldırılmaz (yerine gelen uygulama da güncellenemez).
    if (!networkReady()) {
        removal.state = QStringLiteral("kept");
        removal.detail = QStringLiteral("İnternet bağlantısı yok");
        return;
    }
    const CommandRunner::Result query = m_runner.run(
        QStringLiteral("rpm"), {QStringLiteral("-qa"), QStringLiteral("--qf"), QStringLiteral("%{NAME}\\n")});
    if (!query.ok()) {
        removal.state = QStringLiteral("failed");
        removal.detail = QStringLiteral("Kurulu paketler okunamadı");
        return;
    }
    const QStringList installed =
        QString::fromUtf8(query.output).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    const QStringList packages = matchPackages(installed, app.removePatterns);
    removal.packages = packages;
    if (packages.isEmpty()) {
        removal.state = QStringLiteral("absent");
        log(QStringLiteral("%1: kaldırılacak paket yok").arg(app.id));
        return;
    }

    // Önce yalnız çözüm: dnf işlemi kaydedilir, denetlenir, sonra aynen uygulanır.
    const QString storeDir = QDir(m_options.stateDir).filePath(QStringLiteral("remove-%1").arg(app.id));
    QDir(storeDir).removeRecursively();
    QStringList arguments{QStringLiteral("-y"), QStringLiteral("--setopt=clean_requirements_on_remove=False"),
                          QStringLiteral("remove"), QStringLiteral("--store"), storeDir, QStringLiteral("--")};
    arguments += packages;
    const CommandRunner::Result stored = m_runner.run(QStringLiteral("dnf5"), arguments);
    if (!stored.ok()) {
        removal.state = QStringLiteral("failed");
        removal.detail = lastLines(stored.errorOutput.isEmpty() ? stored.output : stored.errorOutput);
        QDir(storeDir).removeRecursively();
        return;
    }
    QFile transaction(QDir(storeDir).filePath(QStringLiteral("transaction.json")));
    QString error;
    const QStringList unexpected = transaction.open(QIODevice::ReadOnly)
        ? unexpectedInStoredTransaction(transaction.readAll(), packages, &error)
        : QStringList();
    if (!transaction.isOpen())
        error = QStringLiteral("dnf işlemi kaydedilmedi");
    transaction.close();
    if (!error.isEmpty()) {
        removal.state = QStringLiteral("failed");
        removal.detail = error;
    } else if (!unexpected.isEmpty()) {
        removal.state = QStringLiteral("kept");
        removal.detail = QStringLiteral("Beklenmeyen paketler: %1").arg(unexpected.mid(0, 5).join(QStringLiteral(", ")));
        log(QStringLiteral("%1 kaldırılmadı; dnf beklenmeyen paket istedi: %2")
                .arg(app.id, unexpected.join(QStringLiteral(", "))));
    } else if (m_options.dryRun) {
        removal.state = QStringLiteral("removed");
        log(QStringLiteral("çalıştırılmadı: dnf5 -y replay (%1 paket: %2)")
                .arg(packages.size()).arg(packages.join(QLatin1Char(' '))));
    } else {
        const CommandRunner::Result replay =
            m_runner.run(QStringLiteral("dnf5"), {QStringLiteral("-y"), QStringLiteral("replay"), storeDir});
        removal.state = replay.ok() ? QStringLiteral("removed") : QStringLiteral("failed");
        if (!replay.ok())
            removal.detail = lastLines(replay.errorOutput.isEmpty() ? replay.output : replay.errorOutput);
        log(QStringLiteral("%1 %2 (%3 paket)").arg(app.id, removal.state).arg(packages.size()));
    }
    QDir(storeDir).removeRecursively();
}

void Installer::resolveDefaults(const Plan &plan)
{
    auto itemInstalled = [this](const QString &id) {
        for (const ItemStatus &item : std::as_const(m_status.items)) {
            if (item.id == id)
                return item.state == QLatin1String("installed");
        }
        return false;
    };
    QJsonObject defaults;
    for (const Category &category : m_catalog.categories()) {
        if (!category.defaultHandler)
            continue;
        const App *pick = nullptr;
        const QString chosen = plan.defaults.value(category.id);
        if (!chosen.isEmpty() && itemInstalled(chosen)) {
            pick = m_catalog.app(chosen);
        } else {
            // Seçilen varsayılan kurulamadı ama kurulu gelen kaldırıldıysa kurulan ilk uygulama.
            bool replaced = false;
            for (const RemovalStatus &removal : std::as_const(m_status.removals))
                replaced = replaced || (removal.category == category.id && removal.state == QLatin1String("removed"));
            for (int i = 0; replaced && !pick && i < category.apps.size(); ++i) {
                if (itemInstalled(category.apps.at(i)))
                    pick = m_catalog.app(category.apps.at(i));
            }
        }
        if (pick && !pick->desktop.isUndefined() && !pick->desktop.isNull()) {
            defaults.insert(category.id, QJsonObject{{QStringLiteral("id"), pick->id},
                                                     {QStringLiteral("name"), pick->name},
                                                     {QStringLiteral("desktop"), pick->desktop}});
        }
    }
    m_status.defaults = defaults;
}

int Installer::run()
{
    QDir().mkpath(m_options.stateDir);
    m_status = Status();
    m_status.started = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    m_status.dryRun = m_options.dryRun;
    const QString finishedPath = QDir(m_options.stateDir).filePath(finishedFileName());
    auto finish = [&](const QString &state, int code) {
        m_status.state = state;
        save();
        QFile marker(finishedPath);
        if (marker.open(QIODevice::WriteOnly | QIODevice::Truncate))
            marker.write(QDateTime::currentDateTimeUtc().toString(Qt::ISODate).toUtf8() + '\n');
        return code;
    };

    QString error;
    m_catalog = Catalog::load(m_options.catalogPath, &error);
    if (!m_catalog.isValid()) {
        log(QStringLiteral("katalog okunamadı (%1): %2").arg(m_options.catalogPath, error));
        return finish(QStringLiteral("nothing"), Failed);
    }

    QJsonObject selection;
    switch (readSelection(m_options.selectionPath, &selection, &error)) {
    case SelectionRead::Missing:
        // "Bir şey seçilmedi" yalnız sihirbaz gerçekten bittiyse kesindir. Değilse iz bırakmadan
        // çık: "finished" kalıcıdır ve sonradan gelecek seçimin kurulmasını engellerdi.
        if (!setupCompletedByWizard(m_options.setupDoneFile)) {
            log(QStringLiteral("seçim dosyası yok ve kurulum sihirbazı tamamlanmamış: iş yok"));
            return Finished;
        }
        log(QStringLiteral("seçim dosyası yok: kullanıcı bir şey seçmedi"));
        return finish(QStringLiteral("nothing"), Finished);
    case SelectionRead::Rejected:
        log(QStringLiteral("seçim dosyası reddedildi: %1").arg(error));
        return finish(QStringLiteral("nothing"), Failed);
    case SelectionRead::Ok:
        break;
    }

    const Plan plan = makePlan(m_catalog, selection);
    for (const QString &ignored : plan.ignored)
        log(QStringLiteral("yok sayıldı: %1").arg(ignored));
    if (plan.isEmpty()) {
        log(QStringLiteral("kurulacak uygulama yok"));
        return finish(QStringLiteral("nothing"), Finished);
    }

    for (const App *app : plan.installs) {
        m_status.items.append(ItemStatus{app->id, app->name, app->category, m_catalog.iconSource(*app),
                                         QString(), QStringLiteral("pending"), QString()});
    }
    for (const App *app : plan.removals) {
        m_status.removals.append(RemovalStatus{app->id, app->name, app->category,
                                               QStringLiteral("pending"), QString(), {}});
    }
    m_status.state = QStringLiteral("running");
    save();
    log(QStringLiteral("%1 uygulama kurulacak, %2 kaldırma bekliyor")
            .arg(m_status.items.size()).arg(m_status.removals.size()));

    for (int i = 0; i < m_status.items.size(); ++i) {
        const App *app = plan.installs.at(i);
        installItem(m_status.items[i], *app);
        save();
        if (m_status.state == QLatin1String("waiting-network"))
            return NetworkTimeout;   // yalnız süre sınırı verildiyse (testler); sonraki açılışta sürer
    }

    for (int i = 0; i < m_status.removals.size(); ++i) {
        RemovalStatus &removal = m_status.removals[i];
        bool replaced = false;
        for (const ItemStatus &item : std::as_const(m_status.items))
            replaced = replaced || (item.category == removal.category && item.state == QLatin1String("installed"));
        if (!replaced) {
            removal.state = QStringLiteral("kept");
            removal.detail = QStringLiteral("Yerine seçilen uygulama kurulamadı");
        } else {
            removeApp(removal, *plan.removals.at(i));
        }
        save();
    }

    resolveDefaults(plan);
    log(QStringLiteral("bitti: %1/%2 kuruldu").arg(m_status.installed()).arg(m_status.total()));
    return finish(QStringLiteral("finished"), Finished);
}

} // namespace Firstboot
