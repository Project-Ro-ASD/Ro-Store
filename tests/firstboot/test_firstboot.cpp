#include "firstboot/DefaultApps.h"
#include "firstboot/Firstboot.h"
#include "firstboot/FirstbootInstaller.h"
#include "firstboot/FirstbootStatus.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

#include <sys/stat.h>

using namespace Firstboot;

namespace {

QString catalogPath()
{
    return QStringLiteral(RO_STORE_TEST_CATALOG);
}

QByteArray json(const QJsonObject &object)
{
    return QJsonDocument(object).toJson();
}

bool writeFile(const QString &path, const QByteArray &data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

QJsonObject entry(const QString &id, const QString &category, const QJsonObject &extra = {})
{
    QJsonObject object = extra;
    object.insert(QStringLiteral("id"), id);
    object.insert(QStringLiteral("category"), category);
    return object;
}

QJsonObject selection(const QJsonArray &install, const QJsonArray &remove, const QJsonObject &defaults)
{
    return QJsonObject{{QStringLiteral("version"), 1},
                       {QStringLiteral("catalog"), catalogPath()},
                       {QStringLiteral("install"), install},
                       {QStringLiteral("remove"), remove},
                       {QStringLiteral("defaults"), defaults}};
}

// Komutları kaydeden, yanıtları teste bırakan çalıştırıcı.
class FakeRunner final : public CommandRunner
{
public:
    std::function<Result(const QString &, const QStringList &)> handler;
    QStringList calls;

    Result run(const QString &program, const QStringList &arguments) override
    {
        calls.append(program + QLatin1Char(' ') + arguments.join(QLatin1Char(' ')));
        return handler ? handler(program, arguments) : Result{};
    }

    int count(const QString &prefix) const
    {
        int n = 0;
        for (const QString &call : calls)
            n += call.startsWith(prefix);
        return n;
    }
};

CommandRunner::Result ok(const QByteArray &output = {})
{
    return CommandRunner::Result{0, output, {}};
}

CommandRunner::Result fail(const QByteArray &error = "hata")
{
    return CommandRunner::Result{1, {}, error};
}

QByteArray storedRemoval(const QStringList &nevras, const QString &action = QStringLiteral("Remove"))
{
    QJsonArray rpms;
    for (const QString &nevra : nevras) {
        rpms.append(QJsonObject{{QStringLiteral("nevra"), nevra},
                                {QStringLiteral("action"), action},
                                {QStringLiteral("reason"), QStringLiteral("User")},
                                {QStringLiteral("repo_id"), QStringLiteral("@System")}});
    }
    return json(QJsonObject{{QStringLiteral("rpms"), rpms}, {QStringLiteral("version"), QStringLiteral("1.0")}});
}

// Kurulu sistem: Firefox (dil paketiyle) ve LibreOffice; yeni uygulamalar kurulu değil.
struct FakeSystem {
    QString network = QStringLiteral("full");
    bool flatpakInstallWorks = true;
    QStringList installed{QStringLiteral("firefox"), QStringLiteral("firefox-langpacks"),
                          QStringLiteral("langpacks-en"), QStringLiteral("hunspell-tr"),
                          QStringLiteral("libreoffice-core"), QStringLiteral("libreoffice-langpack-tr")};
    QStringList rpmInRepo{QStringLiteral("lutris"), QStringLiteral("calligra"), QStringLiteral("audiotube")};
    QStringList extraRemoved;   // dnf'in kaldırmak isteyeceği beklenmeyen paketler

    CommandRunner::Result handle(const QString &program, const QStringList &args)
    {
        if (program == QLatin1String("nmcli"))
            return ok(network.toUtf8() + '\n');
        if (program == QLatin1String("rpm") && args.contains(QStringLiteral("--quiet")))
            return installed.contains(args.constLast()) ? ok() : fail();
        if (program == QLatin1String("rpm") && args.contains(QStringLiteral("-qa")))
            return ok(installed.join(QLatin1Char('\n')).toUtf8() + '\n');
        if (program == QLatin1String("flatpak") && args.contains(QStringLiteral("info")))
            return fail();
        if (program == QLatin1String("flatpak") && args.contains(QStringLiteral("install")))
            return flatpakInstallWorks ? ok() : fail("error: Unable to connect");
        if (program == QLatin1String("dnf5") && args.contains(QStringLiteral("repoquery"))) {
            const QString name = args.constLast();
            return ok(rpmInRepo.contains(name) ? name.toUtf8() + '\n' : QByteArray());
        }
        if (program == QLatin1String("dnf5") && args.contains(QStringLiteral("install")))
            return ok();
        if (program == QLatin1String("dnf5") && args.contains(QStringLiteral("--store"))) {
            const QString dir = args.at(args.indexOf(QStringLiteral("--store")) + 1);
            QStringList nevras;
            for (const QString &name : args.mid(args.indexOf(QStringLiteral("--")) + 1))
                nevras.append(name + QStringLiteral("-1.0-1.fc44.x86_64"));
            for (const QString &name : std::as_const(extraRemoved))
                nevras.append(name + QStringLiteral("-2:6.0-3.fc44.noarch"));
            QDir().mkpath(dir);
            writeFile(dir + QStringLiteral("/transaction.json"), storedRemoval(nevras));
            return ok();
        }
        if (program == QLatin1String("dnf5") && args.contains(QStringLiteral("replay")))
            return ok();
        return fail("beklenmeyen komut");
    }
};

InstallerOptions options(const QTemporaryDir &dir)
{
    InstallerOptions result;
    result.catalogPath = catalogPath();
    result.selectionPath = dir.filePath(QStringLiteral("selection-v1.json"));
    result.stateDir = dir.filePath(QStringLiteral("state"));
    result.setupDoneFile = dir.filePath(QStringLiteral("plasma-setup-done"));
    result.networkPollMs = 1;
    result.retryDelaysMs = {1, 1};
    return result;
}

} // namespace

class FirstbootTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QSettings(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("ro-store"),
                  QStringLiteral("firstboot")).clear();
    }

    void packagedCatalogFollowsContract()
    {
        QString error;
        const Catalog catalog = Catalog::load(catalogPath(), &error);
        QVERIFY2(catalog.isValid(), qPrintable(error));
        QCOMPARE(catalog.problems(), QStringList());

        QStringList order;
        for (const Category &category : catalog.categories())
            order.append(category.id);
        QCOMPARE(order, (QStringList{QStringLiteral("browser"), QStringLiteral("music"), QStringLiteral("chat"),
                                     QStringLiteral("ai"), QStringLiteral("office"), QStringLiteral("games")}));

        QVERIFY(catalog.app(QStringLiteral("firefox"))->preinstalled);
        QVERIFY(catalog.app(QStringLiteral("libreoffice"))->preinstalled);
        QVERIFY(!catalog.app(QStringLiteral("sentinel"))->available);
        // Fedora 44 resmi deposunda RPM'i olanlar (dnf repoquery --repo=fedora,updates ile denetlendi).
        QCOMPARE(catalog.app(QStringLiteral("audiotube"))->rpm, QStringLiteral("audiotube"));
        QCOMPARE(catalog.app(QStringLiteral("calligra"))->rpm, QStringLiteral("calligra"));
        QCOMPARE(catalog.app(QStringLiteral("lutris"))->rpm, QStringLiteral("lutris"));
        for (const QString &flatpakOnly : {QStringLiteral("google-chrome"), QStringLiteral("brave"),
                                           QStringLiteral("spotify"), QStringLiteral("steam"),
                                           QStringLiteral("onlyoffice")})
            QVERIFY2(catalog.app(flatpakOnly)->rpm.isEmpty(), qPrintable(flatpakOnly));
        // Kaldırma yalnız Firefox ve LibreOffice için.
        QCOMPARE(catalog.app(QStringLiteral("firefox"))->removePatterns,
                 (QStringList{QStringLiteral("firefox"), QStringLiteral("firefox-*")}));
        QCOMPARE(catalog.app(QStringLiteral("libreoffice"))->removePatterns,
                 (QStringList{QStringLiteral("libreoffice"), QStringLiteral("libreoffice-*")}));
        // Kurulu olmayan uygulamaların simgesi pakette gelir.
        for (const Category &category : catalog.categories()) {
            for (const QString &id : category.apps) {
                const QString icon = catalog.iconSource(*catalog.app(id));
                QVERIFY2(icon.startsWith(QLatin1Char('/')) && QFileInfo(icon).isFile(), qPrintable(id));
            }
        }
    }

    void catalogRejectsUnsafeEntries()
    {
        const QByteArray data = R"({"version":1,"categories":[{"id":"browser","defaultHandler":true,"apps":[
            {"id":"ok","name":"Ok","icon":"x","flatpak":"org.example.Ok"},
            {"id":"opt","name":"Opt","icon":"x","rpm":"--setopt=x"},
            {"id":"Bad Id","name":"Bad","icon":"x","rpm":"bad"},
            {"id":"glob","name":"Glob","icon":"x","rpm":"glob","remove":["*"]},
            {"id":"none","name":"None","icon":"x"}]}]})";
        const Catalog catalog = Catalog::fromJson(data, QStringLiteral("/tmp"));
        QVERIFY(catalog.app(QStringLiteral("ok")));
        QVERIFY(!catalog.app(QStringLiteral("opt")));
        QVERIFY(!catalog.app(QStringLiteral("Bad Id")));
        QVERIFY(!catalog.app(QStringLiteral("glob")));
        QVERIFY(!catalog.app(QStringLiteral("none")));
    }

    void planTrustsOnlyTheCatalog()
    {
        const Catalog catalog = Catalog::load(catalogPath());
        const QJsonObject chosen = selection(
            {entry(QStringLiteral("brave"), QStringLiteral("browser"),
                   {{QStringLiteral("flatpak"), QStringLiteral("org.evil.App")},
                    {QStringLiteral("rpm"), QStringLiteral("evil")}}),
             entry(QStringLiteral("rm-rf"), QStringLiteral("browser")),
             entry(QStringLiteral("firefox"), QStringLiteral("browser")),
             entry(QStringLiteral("sentinel"), QStringLiteral("ai")),
             entry(QStringLiteral("lutris"), QStringLiteral("music")),
             entry(QStringLiteral("steam"), QStringLiteral("games"))},
            {entry(QStringLiteral("firefox"), QStringLiteral("browser"),
                   {{QStringLiteral("rpm"), QStringLiteral("kernel")}}),
             entry(QStringLiteral("libreoffice"), QStringLiteral("office")),
             entry(QStringLiteral("brave"), QStringLiteral("browser"))},
            {{QStringLiteral("browser"), QStringLiteral("brave")},
             {QStringLiteral("office"), QStringLiteral("steam")},
             {QStringLiteral("games"), QStringLiteral("steam")}});
        const Plan plan = makePlan(catalog, chosen);

        QStringList installs;
        for (const App *app : plan.installs)
            installs.append(app->id);
        QCOMPARE(installs, (QStringList{QStringLiteral("brave"), QStringLiteral("steam")}));
        QCOMPARE(plan.installs.constFirst()->flatpak, QStringLiteral("com.brave.Browser"));
        QVERIFY(plan.installs.constFirst()->rpm.isEmpty());

        // LibreOffice'in yerine bir şey seçilmedi: kaldırılmaz.
        QCOMPARE(plan.removals.size(), 1);
        QCOMPARE(plan.removals.constFirst()->id, QStringLiteral("firefox"));
        QCOMPARE(plan.removals.constFirst()->removePatterns.constFirst(), QStringLiteral("firefox"));

        QCOMPARE(plan.defaults.value(QStringLiteral("browser")), QStringLiteral("brave"));
        QVERIFY(!plan.defaults.contains(QStringLiteral("office")));
        QVERIFY(!plan.defaults.contains(QStringLiteral("games")));
    }

    void selectionIsReadSafely()
    {
        QTemporaryDir dir;
        QJsonObject read;
        QString error;
        const QString path = dir.filePath(QStringLiteral("selection-v1.json"));
        QCOMPARE(readSelection(path, &read, &error), SelectionRead::Missing);

        QVERIFY(writeFile(dir.filePath(QStringLiteral("secret")), "{\"version\":1}"));
        QVERIFY(QFile::link(dir.filePath(QStringLiteral("secret")), path));
        QCOMPARE(readSelection(path, &read, &error), SelectionRead::Rejected);
        QFile::remove(path);

        QVERIFY(::mkfifo(QFile::encodeName(path).constData(), 0600) == 0);
        QCOMPARE(readSelection(path, &read, &error), SelectionRead::Rejected);
        QFile::remove(path);

        QVERIFY(writeFile(path, QByteArray(kSelectionMaxBytes + 1, ' ')));
        QCOMPARE(readSelection(path, &read, &error), SelectionRead::Rejected);

        QVERIFY(writeFile(path, "not json"));
        QCOMPARE(readSelection(path, &read, &error), SelectionRead::Rejected);

        QVERIFY(writeFile(path, json(selection({}, {}, {}))));
        QCOMPARE(readSelection(path, &read, &error), SelectionRead::Ok);
        QCOMPARE(read.value(QStringLiteral("version")).toInt(), 1);
    }

    void removalTouchesOnlyCatalogPackages()
    {
        const QStringList installed{QStringLiteral("firefox"), QStringLiteral("firefox-langpacks"),
                                    QStringLiteral("firefoxpwa"), QStringLiteral("langpacks-en"),
                                    QStringLiteral("hunspell-tr"), QStringLiteral("libreoffice"),
                                    QStringLiteral("libreoffice-core"), QStringLiteral("libreoffice-langpack-tr"),
                                    QStringLiteral("langpacks-core-tr")};
        QCOMPARE(matchPackages(installed, {QStringLiteral("firefox"), QStringLiteral("firefox-*")}),
                 (QStringList{QStringLiteral("firefox"), QStringLiteral("firefox-langpacks")}));
        QCOMPARE(matchPackages(installed, {QStringLiteral("libreoffice"), QStringLiteral("libreoffice-*")}),
                 (QStringList{QStringLiteral("libreoffice"), QStringLiteral("libreoffice-core"),
                              QStringLiteral("libreoffice-langpack-tr")}));

        QCOMPARE(packageNameFromNevra(QStringLiteral("firefox-162.0-1.fc44.x86_64")), QStringLiteral("firefox"));
        QCOMPARE(packageNameFromNevra(QStringLiteral("libreoffice-langpack-tr-1:26.2.7.3-2.fc44.x86_64")),
                 QStringLiteral("libreoffice-langpack-tr"));

        const QStringList allowed{QStringLiteral("firefox"), QStringLiteral("firefox-langpacks")};
        QString error;
        QCOMPARE(unexpectedInStoredTransaction(
                     storedRemoval({QStringLiteral("firefox-162.0-1.fc44.x86_64"),
                                    QStringLiteral("firefox-langpacks-162.0-1.fc44.x86_64")}),
                     allowed, &error),
                 QStringList());
        QVERIFY(error.isEmpty());
        QCOMPARE(unexpectedInStoredTransaction(
                     storedRemoval({QStringLiteral("firefox-162.0-1.fc44.x86_64"),
                                    QStringLiteral("kde-settings-44.0-1.fc44.noarch")}),
                     allowed, &error).size(), 1);
        QCOMPARE(unexpectedInStoredTransaction(
                     storedRemoval({QStringLiteral("firefox-162.0-1.fc44.x86_64")}, QStringLiteral("Install")),
                     allowed, &error).size(), 1);
        QCOMPARE(unexpectedInStoredTransaction("{", allowed, &error), QStringList());
        QVERIFY(!error.isEmpty());
    }

    void installerInstallsThenRemoves()
    {
        QTemporaryDir dir;
        const InstallerOptions opts = options(dir);
        QVERIFY(writeFile(opts.selectionPath,
                          json(selection({entry(QStringLiteral("brave"), QStringLiteral("browser")),
                                          entry(QStringLiteral("lutris"), QStringLiteral("games"))},
                                         {entry(QStringLiteral("firefox"), QStringLiteral("browser"))},
                                         {{QStringLiteral("browser"), QStringLiteral("brave")},
                                          {QStringLiteral("office"), QStringLiteral("libreoffice")}}))));
        FakeSystem system;
        FakeRunner runner;
        runner.handler = [&system](const QString &p, const QStringList &a) { return system.handle(p, a); };
        Installer installer(opts, runner, [](int) {});
        QCOMPARE(installer.run(), int(Installer::Finished));

        Status status;
        QVERIFY(Status::load(QDir(opts.stateDir).filePath(statusFileName()), &status));
        QCOMPARE(status.state, QStringLiteral("finished"));
        QCOMPARE(status.total(), 2);
        QCOMPARE(status.installed(), 2);
        QCOMPARE(status.items.at(0).source, QStringLiteral("flatpak"));
        QCOMPARE(status.items.at(1).source, QStringLiteral("rpm"));
        QCOMPARE(status.removals.size(), 1);
        QCOMPARE(status.removals.at(0).state, QStringLiteral("removed"));
        QCOMPARE(status.removals.at(0).packages,
                 (QStringList{QStringLiteral("firefox"), QStringLiteral("firefox-langpacks")}));
        QCOMPARE(status.defaults.value(QStringLiteral("browser")).toObject().value(QStringLiteral("desktop")).toString(),
                 QStringLiteral("com.brave.Browser.desktop"));
        // LibreOffice zaten varsayılan: dokunulmaz.
        QVERIFY(!status.defaults.contains(QStringLiteral("office")));
        QVERIFY(QFileInfo::exists(QDir(opts.stateDir).filePath(finishedFileName())));

        QCOMPARE(runner.count(QStringLiteral("flatpak --system install --noninteractive -y flathub com.brave.Browser")), 1);
        QCOMPARE(runner.count(QStringLiteral("dnf5 -y install -- lutris")), 1);
        QCOMPARE(runner.count(QStringLiteral("dnf5 -y replay")), 1);
        // Kaldırma kurulumlardan sonra.
        // QStringList::indexOf(QRegularExpression) tam eşleşme arar.
        const int lastInstall = runner.calls.indexOf(QRegularExpression(QStringLiteral("^dnf5 -y install .*")));
        const int store = runner.calls.indexOf(QRegularExpression(QStringLiteral(".* --store .*")));
        QVERIFY(lastInstall >= 0 && store > lastInstall);
        // Kaydedilen işlem dizini temizlenir.
        QVERIFY(!QFileInfo::exists(QDir(opts.stateDir).filePath(QStringLiteral("remove-firefox"))));
    }

    void installerKeepsOldAppWhenReplacementFails()
    {
        QTemporaryDir dir;
        const InstallerOptions opts = options(dir);
        QVERIFY(writeFile(opts.selectionPath,
                          json(selection({entry(QStringLiteral("brave"), QStringLiteral("browser"))},
                                         {entry(QStringLiteral("firefox"), QStringLiteral("browser"))},
                                         {{QStringLiteral("browser"), QStringLiteral("brave")}}))));
        FakeSystem system;
        system.flatpakInstallWorks = false;
        FakeRunner runner;
        runner.handler = [&system](const QString &p, const QStringList &a) { return system.handle(p, a); };
        Installer installer(opts, runner, [](int) {});
        QCOMPARE(installer.run(), int(Installer::Finished));

        const Status &status = installer.status();
        QCOMPARE(status.items.at(0).state, QStringLiteral("failed"));
        QCOMPARE(runner.count(QStringLiteral("flatpak --system install")), 3);
        QCOMPARE(status.removals.at(0).state, QStringLiteral("kept"));
        QCOMPARE(runner.count(QStringLiteral("dnf5 -y --setopt")), 0);
        QCOMPARE(runner.count(QStringLiteral("dnf5 -y replay")), 0);
        QVERIFY(status.defaults.isEmpty());
        QCOMPARE(summaryTitle(status), QStringLiteral("İlk kurulum eksik kaldı"));
        QVERIFY(summaryText(status).contains(QStringLiteral("Kaldırılmadı: Firefox.")));
    }

    void installerStopsOnUnexpectedPackage()
    {
        QTemporaryDir dir;
        const InstallerOptions opts = options(dir);
        QVERIFY(writeFile(opts.selectionPath,
                          json(selection({entry(QStringLiteral("calligra"), QStringLiteral("office"))},
                                         {entry(QStringLiteral("libreoffice"), QStringLiteral("office"))},
                                         {{QStringLiteral("office"), QStringLiteral("calligra")}}))));
        FakeSystem system;
        system.extraRemoved = {QStringLiteral("langpacks-tr")};
        FakeRunner runner;
        runner.handler = [&system](const QString &p, const QStringList &a) { return system.handle(p, a); };
        Installer installer(opts, runner, [](int) {});
        QCOMPARE(installer.run(), int(Installer::Finished));

        const Status &status = installer.status();
        QCOMPARE(status.items.at(0).state, QStringLiteral("installed"));
        QCOMPARE(status.removals.at(0).state, QStringLiteral("kept"));
        QVERIFY(status.removals.at(0).detail.contains(QStringLiteral("langpacks-tr")));
        QCOMPARE(status.removals.at(0).packages,
                 (QStringList{QStringLiteral("libreoffice-core"), QStringLiteral("libreoffice-langpack-tr")}));
        QCOMPARE(runner.count(QStringLiteral("dnf5 -y replay")), 0);
        // Ofis varsayılanı kurulan Calligra'ya geçer.
        QCOMPARE(status.defaults.value(QStringLiteral("office")).toObject().value(QStringLiteral("id")).toString(),
                 QStringLiteral("calligra"));
    }

    void installerWaitsForNetworkAndRemovesNothing()
    {
        QTemporaryDir dir;
        InstallerOptions opts = options(dir);
        opts.maxNetworkWaitMs = 0;
        QVERIFY(writeFile(opts.selectionPath,
                          json(selection({entry(QStringLiteral("brave"), QStringLiteral("browser"))},
                                         {entry(QStringLiteral("firefox"), QStringLiteral("browser"))}, {}))));
        FakeSystem system;
        system.network = QStringLiteral("none");
        FakeRunner runner;
        runner.handler = [&system](const QString &p, const QStringList &a) { return system.handle(p, a); };
        Installer installer(opts, runner, [](int) {});
        QCOMPARE(installer.run(), int(Installer::NetworkTimeout));

        Status status;
        QVERIFY(Status::load(QDir(opts.stateDir).filePath(statusFileName()), &status));
        QCOMPARE(status.state, QStringLiteral("waiting-network"));
        QCOMPARE(status.items.at(0).state, QStringLiteral("pending"));
        QCOMPARE(status.removals.at(0).state, QStringLiteral("pending"));
        QCOMPARE(runner.count(QStringLiteral("flatpak --system install")), 0);
        QCOMPARE(runner.count(QStringLiteral("dnf5")), 0);
        QVERIFY(!QFileInfo::exists(QDir(opts.stateDir).filePath(finishedFileName())));
        QCOMPARE(progressTitle(status), QStringLiteral("İlk kurulum: bağlantı bekleniyor"));
    }

    // B-26: canlı oturumda livesys boş plasma-setup-done oluşturur, seçim yoktur; /var diske
    // kopyalanır. Kurulu sistemde sihirbazın yazdığı seçim yine de kurulmalı.
    void liveSessionDoesNotBlockInstalledSystem()
    {
        QTemporaryDir dir;
        const InstallerOptions opts = options(dir);
        const QDir state(opts.stateDir);
        FakeSystem system;
        FakeRunner runner;
        runner.handler = [&system](const QString &p, const QStringList &a) { return system.handle(p, a); };

        QVERIFY(writeFile(opts.setupDoneFile, ""));
        Installer live(opts, runner, [](int) {});
        QCOMPARE(live.run(), int(Installer::Finished));
        QVERIFY(!QFileInfo::exists(state.filePath(finishedFileName())));
        QVERIFY(!QFileInfo::exists(state.filePath(statusFileName())));
        QVERIFY(runner.calls.isEmpty());

        QVERIFY(writeFile(opts.setupDoneFile, "Plasma Setup completed at 2026-12-21T12:00:00Z\n"));
        QVERIFY(writeFile(opts.selectionPath,
                          json(selection({entry(QStringLiteral("brave"), QStringLiteral("browser"))}, {}, {}))));
        Installer installed(opts, runner, [](int) {});
        QCOMPARE(installed.run(), int(Installer::Finished));
        QCOMPARE(installed.status().installed(), 1);
        QVERIFY(QFileInfo::exists(state.filePath(finishedFileName())));
    }

    void unitsSkipTheLiveSession()
    {
        for (const QString &unit : {QStringLiteral("ro-store-firstboot.path"),
                                    QStringLiteral("ro-store-firstboot.service"),
                                    QStringLiteral("ro-store-firstboot-notify.service")}) {
            QFile file(QStringLiteral(RO_STORE_TEST_UNITS "/") + unit);
            QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(unit));
            QVERIFY2(file.readAll().contains("\nConditionKernelCommandLine=!rd.live.image\n"), qPrintable(unit));
        }
    }

    void installerWithoutSelectionFinishes()
    {
        QTemporaryDir dir;
        const InstallerOptions opts = options(dir);
        QVERIFY(writeFile(opts.setupDoneFile, "Plasma Setup completed at 2026-12-21T12:00:00Z\n"));
        FakeRunner runner;
        Installer installer(opts, runner, [](int) {});
        QCOMPARE(installer.run(), int(Installer::Finished));
        QCOMPARE(installer.status().state, QStringLiteral("nothing"));
        QVERIFY(QFileInfo::exists(QDir(opts.stateDir).filePath(finishedFileName())));
        QVERIFY(runner.calls.isEmpty());
    }

    void dryRunChangesNothing()
    {
        QTemporaryDir dir;
        InstallerOptions opts = options(dir);
        opts.dryRun = true;
        QVERIFY(writeFile(opts.selectionPath,
                          json(selection({entry(QStringLiteral("brave"), QStringLiteral("browser"))},
                                         {entry(QStringLiteral("firefox"), QStringLiteral("browser"))}, {}))));
        FakeSystem system;
        FakeRunner runner;
        runner.handler = [&system](const QString &p, const QStringList &a) { return system.handle(p, a); };
        Installer installer(opts, runner, [](int) {});
        QCOMPARE(installer.run(), int(Installer::Finished));
        QVERIFY(installer.status().dryRun);
        QCOMPARE(installer.status().removals.at(0).state, QStringLiteral("removed"));
        QCOMPARE(runner.count(QStringLiteral("flatpak --system install")), 0);
        QCOMPARE(runner.count(QStringLiteral("dnf5 -y install")), 0);
        QCOMPARE(runner.count(QStringLiteral("dnf5 -y replay")), 0);
        // Çözüm (--store) kuru çalıştırmada da gerçek: beklenmeyen paket yakalanır.
        QCOMPARE(runner.count(QStringLiteral("dnf5 -y --setopt=clean_requirements_on_remove=False remove --store")), 1);
    }

    void defaultAppsKeepTheRestOfTheFile()
    {
        const QByteArray mimeApps = "[Added Associations]\ntext/html=org.mozilla.firefox.desktop;\n\n"
                                    "[Default Applications]\nimage/png=ro-gallery.desktop;\n";
        const QByteArray result = DefaultApps::applyToMimeApps(
            mimeApps, DefaultApps::assignments(QStringLiteral("browser"), QStringLiteral("com.brave.Browser.desktop")));
        QCOMPARE(DefaultApps::iniValue(result, QStringLiteral("Added Associations"), QStringLiteral("text/html")),
                 QStringLiteral("com.brave.Browser.desktop;org.mozilla.firefox.desktop;"));
        QCOMPARE(DefaultApps::iniValue(result, QStringLiteral("Default Applications"),
                                       QStringLiteral("x-scheme-handler/https")),
                 QStringLiteral("com.brave.Browser.desktop;"));
        QCOMPARE(DefaultApps::iniValue(result, QStringLiteral("Default Applications"), QStringLiteral("image/png")),
                 QStringLiteral("ro-gallery.desktop;"));
        // İkinci uygulama: yinelenmez.
        const QByteArray again = DefaultApps::applyToMimeApps(
            result, DefaultApps::assignments(QStringLiteral("browser"), QStringLiteral("com.brave.Browser.desktop")));
        QCOMPARE(again, result);

        const QByteArray kdeglobals = "[General]\nColorScheme=RoDark\n\n[KDE]\nSingleClick=false\n";
        const QByteArray updated = DefaultApps::setIniValue(kdeglobals, QStringLiteral("General"),
                                                            QStringLiteral("BrowserApplication"),
                                                            QStringLiteral("com.brave.Browser.desktop"));
        QCOMPARE(updated, QByteArray("[General]\nColorScheme=RoDark\nBrowserApplication=com.brave.Browser.desktop\n\n"
                                     "[KDE]\nSingleClick=false\n"));
        QCOMPARE(DefaultApps::setIniValue(QByteArray(), QStringLiteral("General"), QStringLiteral("A"), QStringLiteral("b")),
                 QByteArray("[General]\nA=b\n"));

        const auto office = DefaultApps::assignments(
            QStringLiteral("office"),
            QJsonObject{{QStringLiteral("document"), QStringLiteral("org.kde.calligra.words.desktop")},
                        {QStringLiteral("spreadsheet"), QStringLiteral("org.kde.calligra.sheets.desktop")}});
        QCOMPARE(office.size(), 7);
        QCOMPARE(office.constFirst().mimeType, QStringLiteral("application/vnd.oasis.opendocument.text"));
    }

    void statusFileFeedsTheCard()
    {
        QTemporaryDir dir;
        Status status;
        status.state = QStringLiteral("running");
        status.items = {ItemStatus{QStringLiteral("brave"), QStringLiteral("Brave"), QStringLiteral("browser"),
                                   QStringLiteral("/usr/share/x.png"), QStringLiteral("flatpak"),
                                   QStringLiteral("installed"), {}},
                        ItemStatus{QStringLiteral("steam"), QStringLiteral("Steam"), QStringLiteral("games"),
                                   QStringLiteral("/usr/share/y.png"), QString(), QStringLiteral("installing"), {}}};
        QVERIFY(status.save(dir.filePath(statusFileName())));
        QVERIFY(QFileInfo(dir.filePath(statusFileName())).permissions().testFlag(QFileDevice::ReadOther));

        FirstbootStatus card(nullptr, dir.path());
        QVERIFY(card.present());
        QVERIFY(card.visible());
        QVERIFY(card.active());
        QCOMPARE(card.title(), QStringLiteral("İlk kurulum 1/2"));
        QCOMPARE(card.detail(), QStringLiteral("Kuruluyor: Steam"));
        QCOMPARE(card.icon(), QStringLiteral("file:///usr/share/y.png"));

        status.state = QStringLiteral("finished");
        status.items[1].state = QStringLiteral("installed");
        status.removals = {RemovalStatus{QStringLiteral("firefox"), QStringLiteral("Firefox"),
                                         QStringLiteral("browser"), QStringLiteral("removed"), {}, {}}};
        QVERIFY(status.save(dir.filePath(statusFileName())));
        card.reload();
        QVERIFY(!card.active());
        QVERIFY(card.visible());
        QCOMPARE(card.title(), QStringLiteral("İlk kurulum tamamlandı"));
        QCOMPARE(card.detail(), QStringLiteral("2/2 uygulama kuruldu. Kaldırıldı: Firefox."));
        card.dismiss();
        QVERIFY(!card.visible());
    }
};

QTEST_GUILESS_MAIN(FirstbootTest)
#include "test_firstboot.moc"
