#include <QApplication>
#include <QQmlApplicationEngine>
#include <QtQml>
#include <QDBusMetaType>
#include <QMap>
#include <QIcon>
#include <QQuickImageProvider>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QBuffer>
#include <QEventLoop>
#include <QImageReader>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrl>
#include <QQmlNetworkAccessManagerFactory>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QProcess>

#include "AppDisplayName.h"
#include "TrayController.h"
#include "Notifier.h"
#include "OfflineOutcome.h"
#include "UpdateWatcher.h"
#include "firstboot/FirstbootSession.h"
#include "firstboot/FirstbootStatus.h"
#include "navigation/LinkRouter.h"
#include "QaMode.h"
#include "CatalogModel.h"
#include "FedoraPackageModel.h"
#include "UnifiedCatalogModel.h"
#include "UnifiedCatalogFeeder.h"
#include "InstalledRpmModel.h"
#include "SoftwareHistoryModel.h"
#include "SystemUpdateModel.h"
#include "SystemUpdateCache.h"
#include "SystemOfflineUpgrade.h"
#include "SystemReleaseUpgrade.h"
#include "flatpak/FlatpakManager.h"
#include "FirmwareManager.h"
#include "PackageStatus.h"
#include "AppLauncher.h"
#include "SystemFontMonitor.h"
#include "SystemIconMonitor.h"
#include "sources/SourceManager.h"
#include "packages/backends/Dnf5Backend.h"
#include "packages/PackageTransaction.h"
#include "packages/PackageTransactionModel.h"
#include "packages/PackageTransactionManager.h"
#include "packages/TransferEstimator.h"
#include "navigation/NavigationService.h"
#include "navigation/PackageLookup.h"


// Uygulamanın kendini dürüstçe tanıttığı istemci kimliği. Qt'nin varsayılanı
// "Mozilla/5.0" bir tarayıcı gibi görünür; Fedora'nın ekran görüntüsü aynası (bot
// koruması) ve Cloudflare arkasındaki bazı üretici siteleri bu kimliği tarayıcı
// doğrulamasına yönlendirip ya da 403 ile reddedip görüntüleri yükletmez.
static QString roStoreUserAgent()
{
#ifdef RO_STORE_VERSION
    return QStringLiteral("Ro-Store/" RO_STORE_VERSION " (+https://github.com/Project-Ro-ASD/Ro-Store)");
#else
    return QStringLiteral("Ro-Store (+https://github.com/Project-Ro-ASD/Ro-Store)");
#endif
}

namespace {
class RoStoreNetworkAccessManager : public QNetworkAccessManager
{
public:
    using QNetworkAccessManager::QNetworkAccessManager;

protected:
    QNetworkReply *createRequest(Operation op, const QNetworkRequest &original,
                                 QIODevice *outgoingData) override
    {
        QNetworkRequest request(original);
        request.setHeader(QNetworkRequest::UserAgentHeader, roStoreUserAgent());
        return QNetworkAccessManager::createRequest(op, request, outgoingData);
    }
};

class RoStoreNetworkAccessManagerFactory : public QQmlNetworkAccessManagerFactory
{
public:
    QNetworkAccessManager *create(QObject *parent) override
    {
        return new RoStoreNetworkAccessManager(parent);
    }
};
} // namespace

// QML Image does not resolve stock icon names on its own. Qt's QIcon theme
// lookup preserves Plasma/KDE theme selection and supplies a normal pixmap.
class ThemeIconProvider final : public QQuickImageProvider
{
public:
    ThemeIconProvider() : QQuickImageProvider(QQuickImageProvider::Pixmap) {}

    QPixmap requestPixmap(const QString &id, QSize *size,
                          const QSize &requestedSize) override
    {
        static const QRegularExpression safeName(QStringLiteral("^[A-Za-z0-9._-]{1,128}$"));
        if (!safeName.match(id).hasMatch())
            return {};

        const QSize target = requestedSize.isValid() ? requestedSize : QSize(64, 64);
        const QPixmap result = QIcon::fromTheme(id).pixmap(target);
        if (size)
            *size = result.size();
        return result;
    }
};

// Run only when explicitly requested; useful for diagnosing image servers
// which return a JPEG to curl but non-image content to Qt Quick.
static int checkImageWithQt(const QString &rawUrl)
{
    const QUrl url(rawUrl);
    if (!url.isValid() || (url.scheme() != QStringLiteral("https")
                           && !url.isLocalFile())) {
        qWarning() << "QA IMAGE: supply an HTTPS or file:/// URL";
        return 2;
    }

    const auto formats = QImageReader::supportedImageFormats();
    qInfo() << "QA IMAGE JPEG DECODER:"
            << (formats.contains(QByteArrayLiteral("jpeg"))
                || formats.contains(QByteArrayLiteral("jpg")));
    qInfo() << "QA IMAGE URL:" << url;

    RoStoreNetworkAccessManager manager;
    QNetworkRequest request(url);
    QNetworkReply *reply = manager.get(request);
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(&timeout, &QTimer::timeout, reply, &QNetworkReply::abort);
    timeout.start(20000);
    loop.exec();
    timeout.stop();

    const QByteArray bytes = reply->readAll();
    qInfo() << "QA IMAGE HTTP:"
            << reply->attribute(QNetworkRequest::HttpStatusCodeAttribute)
            << "Content-Type:" << reply->header(QNetworkRequest::ContentTypeHeader)
            << "Network error:" << reply->errorString();
    qInfo() << "QA IMAGE BYTES:" << bytes.size()
            << "FIRST HEX:" << bytes.left(24).toHex()
            << "FIRST TEXT:" << bytes.left(80);

    QBuffer buffer;
    buffer.setData(bytes);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    const QImage image = reader.read();
    qInfo() << "QA IMAGE FORMAT:" << reader.format()
            << "SIZE:" << image.size()
            << "DECODE ERROR:" << reader.errorString();
    reply->deleteLater();
    return image.isNull() ? 1 : 0;
}

namespace {
const QString kDesktopId = QStringLiteral("org.projectro.RoStore");

// ro-store --check-updates: systemd kullanıcı zamanlayıcısının (packaging/systemd) ya da
// kapanan Ro-Store'un başlattığı pencere açmayan denetim; ayrıntı UpdateWatcher.h'de.
// Ro-Store açıksa hiçbir şey yapmaz: güncellemeleri o denetler ve tepside o durur.
int runUpdateCheck(int argc, char *argv[])
{
    if (qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY") && qEnvironmentVariableIsEmpty("DISPLAY"))
        qputenv("QT_QPA_PLATFORM", "offscreen");   // oturum yok: yalnız bildirim, tepsi yok
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    QGuiApplication::setDesktopFileName(kDesktopId);
    QGuiApplication::setApplicationDisplayName(AppDisplayName::current());

    // Ro-Store kapanırken bizi başlattıysa D-Bus adını bırakması birkaç saniye sürebilir.
    QDBusConnection bus = QDBusConnection::sessionBus();
    auto storeRunning = [&bus] {
        return bus.isConnected() && bus.interface()
            && bus.interface()->isServiceRegistered(NavigationService::serviceName()).value();
    };
    for (int waited = 0; storeRunning() && waited < 5000; waited += 250) {
        QEventLoop loop;
        QTimer::singleShot(250, &loop, &QEventLoop::quit);
        loop.exec();
    }
    if (storeRunning())
        return 0;

    UpdateWatcher watcher;
    watcher.start();
    return app.exec();
}

// ro-store --firstboot: ilk girişte systemd kullanıcı birimi (ro-store-firstboot.service)
// başlatır. Root servisinin kurulum ilerlemesini bildirir, bitince varsayılan uygulamaları
// ayarlar; ayrıntı firstboot/FirstbootSession.h'de.
int runFirstbootSession(int argc, char *argv[])
{
    if (qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY") && qEnvironmentVariableIsEmpty("DISPLAY"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    QGuiApplication::setDesktopFileName(kDesktopId);
    QGuiApplication::setApplicationDisplayName(AppDisplayName::current());
    FirstbootSession session;
    session.start();
    return app.exec();
}

QString argumentValue(const QStringList &args, const QString &name)
{
    const int index = args.indexOf(name);
    return index >= 0 && index + 1 < args.size() ? args.at(index + 1) : QString();
}
} // namespace

int main(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i) {
        if (qstrcmp(argv[i], "--check-updates") == 0)
            return runUpdateCheck(argc, argv);
        if (qstrcmp(argv[i], "--firstboot") == 0)
            return runFirstbootSession(argc, argv);
    }

    QApplication app(argc, argv);
    // Bildirimlerin ve pencerenin doğru uygulamaya (desktop-entry / Wayland app_id) bağlanması için.
    QGuiApplication::setDesktopFileName(kDesktopId);
    // Kullanıcıya görünen ad sistem diline göre (Uygulama Mağazası / Software Store);
    // pencere başlığı ve kenar çubuğu Application.displayName ile bunu gösterir.
    QGuiApplication::setApplicationDisplayName(AppDisplayName::current());
    const QStringList args = app.arguments();
    const int qaIndex = args.indexOf(QStringLiteral("--qa-image-check"));
    if (qaIndex >= 0) {
        if (qaIndex + 1 >= args.size()) {
            qWarning() << "Usage: ro-store --qa-image-check https://example.org/image.jpg";
            return 2;
        }
        return checkImageWithQt(args.at(qaIndex + 1));
    }
    // Herhangi bir --qa-* bayrağı: sistemi değiştiren tüm işlemler (dnf/flatpak/pkexec)
    // merkezi kapıda engellenir. Üretimde bayrak yoktur; kapı etkisizdir.
    for (const QString &arg : args) {
        if (arg.startsWith(QStringLiteral("--qa-"))) {
            QaMode::setEnabled(true);
            break;
        }
    }
    app.setQuitOnLastWindowClosed(false);

    if (!QaMode::enabled()) {
        // Yeniden başlatmada uygulanan güncelleme başarıyla bittiyse güvenlik kaydını kapat.
        if (OfflineOutcome::settleFinishedJournal())
            qInfo() << "Offline update finished; Ro-Store safety journal closed.";
        // Kapanırken: bekleyen güncelleme varsa tepsi simgesini ve günlük denetimi
        // pencere açmayan denetim sürdürür (UpdateWatcher).
        QObject::connect(&app, &QCoreApplication::aboutToQuit, [] {
            QProcess::startDetached(QStringLiteral("systemctl"),
                                    {QStringLiteral("--user"), QStringLiteral("start"),
                                     QStringLiteral("--no-block"),
                                     QStringLiteral("ro-store-update-check.service")});
        });
    }

    TrayController trayController;
    qmlRegisterSingletonInstance(
        "RoStore", 1, 0, "TrayController", &trayController
    );

    Notifier notifier;
    qmlRegisterSingletonInstance(
        "RoStore", 1, 0, "Notifier", &notifier
    );
    // Kurulum sihirbazında seçilen uygulamaların ilk açılış kurulumu (kenar çubuğu kartı).
    FirstbootStatus firstbootStatus;
    qmlRegisterSingletonInstance("RoStore", 1, 0, "FirstbootStatus", &firstbootStatus);
    // Bildirimden gelen "--section updates" gibi istekler (bkz. runUpdateCheck).
    const QString startSection = argumentValue(args, QStringLiteral("--section"));

    // Navigation1: ro-Control gibi uygulamaların paket ayrıntısını ya da aramayı açması
    // için oturum D-Bus arayüzü (yalnız gezinme). Aynı ad tek örneği de sağlar: ad
    // alınmışsa çalışan pencere öne getirilir ve bu süreç çıkar. QA çalıştırmaları adı
    // yalnız --qa-navigation ile alır, böylece gerçek bir örneği engellemez.
    PackageLookup packageLookup;
    NavigationService navigation;
    navigation.setLookup([&packageLookup](const QString &packageId,
                                          PackageLookup::Callback done) {
        packageLookup.lookup(packageId, std::move(done));
    });
    ApplicationService applicationService;
    QObject::connect(&applicationService, &ApplicationService::activateRequested,
                     &trayController, &TrayController::showRequested);
    qmlRegisterSingletonInstance("RoStore", 1, 0, "ExternalNavigation", &navigation);

    // appstream:// bağlantıları ve .rpm/.flatpakref/.flatpakrepo dosyaları (Exec=ro-store %U).
    const QStringList startLinks = LinkRouter::linkArguments(args);
    LinkRouter linkRouter;
    linkRouter.setNavigation(&navigation);
    qmlRegisterSingletonInstance("RoStore", 1, 0, "ExternalLinks", &linkRouter);
    QObject::connect(&applicationService, &ApplicationService::openRequested,
                     &linkRouter, &LinkRouter::open);
    QObject::connect(&applicationService, &ApplicationService::sectionRequested,
                     &notifier, &Notifier::activateRequested);

    QDBusConnection sessionBus = QDBusConnection::sessionBus();
    const bool navigationAllowed =
        !QaMode::enabled() || args.contains(QStringLiteral("--qa-navigation"));
    if (navigationAllowed && sessionBus.isConnected()) {
        sessionBus.registerObject(NavigationService::objectPath(), &navigation,
                                  QDBusConnection::ExportScriptableSlots);
        sessionBus.registerObject(ApplicationService::objectPath(), &applicationService,
                                  QDBusConnection::ExportScriptableSlots);
        if (!sessionBus.registerService(NavigationService::serviceName())) {
            sessionBus.unregisterObject(NavigationService::objectPath());
            sessionBus.unregisterObject(ApplicationService::objectPath());
            // İsteği (bölüm, bağlantı ya da yalnız öne getirme) çalışan örneğe ilet.
            const QString token = QString::fromUtf8(qgetenv("XDG_ACTIVATION_TOKEN"));
            QDBusMessage call;
            if (!startLinks.isEmpty()) {
                call = QDBusMessage::createMethodCall(NavigationService::serviceName(),
                    ApplicationService::objectPath(), ApplicationService::interfaceName(),
                    QStringLiteral("Open"));
                call << startLinks << token;
            } else if (!startSection.isEmpty()) {
                call = QDBusMessage::createMethodCall(NavigationService::serviceName(),
                    ApplicationService::objectPath(), ApplicationService::interfaceName(),
                    QStringLiteral("ActivateSection"));
                call << startSection << token;
            } else {
                call = QDBusMessage::createMethodCall(NavigationService::serviceName(),
                    ApplicationService::objectPath(), ApplicationService::interfaceName(),
                    QStringLiteral("Activate"));
            }
            const QDBusMessage reply = sessionBus.call(call, QDBus::Block, 5000);
            if (reply.type() == QDBusMessage::ReplyMessage) {
                qInfo() << "Ro-Store is already running; activated the existing window.";
                return 0;
            }
            qWarning() << "Ro-Store navigation service is unavailable:"
                       << reply.errorMessage();
        }
    }

    SystemFontMonitor systemFontMonitor;
    qmlRegisterSingletonInstance(
        "RoStore", 1, 0, "SystemFontMonitor", &systemFontMonitor
    );

    SystemIconMonitor systemIconMonitor;
    qmlRegisterSingletonInstance(
        "RoStore", 1, 0, "SystemIconMonitor", &systemIconMonitor
    );

    qmlRegisterType<CatalogModel>("RoStore", 1, 0, "CatalogModel");
    qmlRegisterType<FedoraPackageModel>("RoStore", 1, 0, "FedoraPackageModel");
    qmlRegisterType<UnifiedCatalogModel>("RoStore", 1, 0, "UnifiedCatalogModel");
    qmlRegisterType<UnifiedCatalogFeeder>("RoStore", 1, 0, "UnifiedCatalogFeeder");
    qmlRegisterType<InstalledRpmModel>("RoStore", 1, 0, "InstalledRpmModel");
    qmlRegisterType<SoftwareHistoryModel>("RoStore", 1, 0, "SoftwareHistoryModel");
    qmlRegisterType<SystemUpdateModel>("RoStore", 1, 0, "SystemUpdateModel");
    qmlRegisterType<SystemUpdateCache>("RoStore", 1, 0, "SystemUpdateCache");
    qmlRegisterType<SystemOfflineUpgrade>("RoStore", 1, 0, "SystemOfflineUpgrade");
    qmlRegisterType<SystemReleaseUpgrade>("RoStore", 1, 0, "SystemReleaseUpgrade");
    qmlRegisterType<FlatpakManager>("RoStore", 1, 0, "FlatpakManager");
    qmlRegisterType<FirmwareManager>("RoStore", 1, 0, "FirmwareManager");
    qmlRegisterType<PackageStatus>("RoStore", 1, 0, "PackageStatus");
    qmlRegisterType<AppLauncher>("RoStore", 1, 0, "AppLauncher");
    qmlRegisterType<SourceManager>("RoStore", 1, 0, "SourceManager");
    qmlRegisterType<Dnf5Backend>("RoStore", 1, 0, "Dnf5Backend");

    qmlRegisterType<PackageTransactionManager>(
        "RoStore",
        1,
        0,
        "PackageTransactionManager"
    );

    qmlRegisterType<TransferEstimator>("RoStore", 1, 0, "TransferEstimator");

    qmlRegisterUncreatableType<PackageTransaction>(
        "RoStore",
        1,
        0,
        "PackageTransaction",
        "Created by PackageTransactionManager"
    );

    qmlRegisterUncreatableType<PackageTransactionModel>(
        "RoStore",
        1,
        0,
        "PackageTransactionModel",
        "Owned by PackageTransactionManager"
    );

    // Fabrika motordan uzun yaşamalı: önce tanımlanır, motordan sonra yok edilir.
    RoStoreNetworkAccessManagerFactory networkFactory;
    QQmlApplicationEngine engine;
    engine.setNetworkAccessManagerFactory(&networkFactory);
    engine.addImageProvider(QStringLiteral("rostore-theme"), new ThemeIconProvider);
    // Explicit QA-only UI preview: never creates a DNF5 transaction or
    // touches the persistent recovery journal.
    QVariantMap initialProperties{
        {QStringLiteral("qaMode"), QaMode::enabled()},
        {QStringLiteral("qaSafetyBannerPreview"),
         app.arguments().contains(QStringLiteral("--qa-safety-banner"))},
        {QStringLiteral("qaInstalledPreview"),
         app.arguments().contains(QStringLiteral("--qa-open-installed"))},
        {QStringLiteral("qaHistoryPreview"),
         app.arguments().contains(QStringLiteral("--qa-open-history"))},
        {QStringLiteral("qaUnifiedPreview"),
         app.arguments().contains(QStringLiteral("--qa-open-unified"))},
        {QStringLiteral("qaFlatpakDetailPreview"),
         app.arguments().contains(QStringLiteral("--qa-open-flatpak-detail"))},
        {QStringLiteral("qaUpdatesPreview"),
         app.arguments().contains(QStringLiteral("--qa-open-system-updates"))},
        {QStringLiteral("qaSourceSettingsPreview"),
         app.arguments().contains(QStringLiteral("--qa-open-source-settings"))},
        {QStringLiteral("qaDrawerPreview"),
         app.arguments().contains(QStringLiteral("--qa-open-drawer"))},
        // QA: gerçek kaynaklar yerine sahte katalog (yalnız bu bayrakla; gerçek akışı etkilemez).
        {QStringLiteral("qaFakeCatalog"),
         app.arguments().contains(QStringLiteral("--qa-fake-catalog"))},
        {QStringLiteral("qaEmptyCatalog"),
         app.arguments().contains(QStringLiteral("--qa-empty-catalog"))},
        {QStringLiteral("qaOpenExplore"),
         app.arguments().contains(QStringLiteral("--qa-open-explore"))},
        {QStringLiteral("qaOpenDownloads"),
         app.arguments().contains(QStringLiteral("--qa-open-downloads"))}
    };
    // QA: sahte katalogdaki bir uygulamanın önizleme panelini ya da ayrıntı sayfasını aç
    // (ad ya da kimlik; ikinci değer "source" ile Flathub/Fedora/Ro-ASD kaynağı seçilebilir).
    const int qaPreviewIndex = args.indexOf(QStringLiteral("--qa-open-preview"));
    const int qaDetailIndex = args.indexOf(QStringLiteral("--qa-open-detail"));
    const int qaSourceIndex = args.indexOf(QStringLiteral("--qa-app-source"));
    if (qaPreviewIndex >= 0 && qaPreviewIndex + 1 < args.size())
        initialProperties.insert(QStringLiteral("qaOpenPreview"), args.at(qaPreviewIndex + 1));
    if (qaDetailIndex >= 0 && qaDetailIndex + 1 < args.size())
        initialProperties.insert(QStringLiteral("qaOpenDetail"), args.at(qaDetailIndex + 1));
    if (qaSourceIndex >= 0 && qaSourceIndex + 1 < args.size())
        initialProperties.insert(QStringLiteral("qaAppSource"), args.at(qaSourceIndex + 1));
    const int qaCategoryIndex = args.indexOf(QStringLiteral("--qa-explore-category"));
    const int qaSearchIndex = args.indexOf(QStringLiteral("--qa-search"));
    if (qaSearchIndex >= 0 && qaSearchIndex + 1 < args.size())
        initialProperties.insert(QStringLiteral("qaSearch"), args.at(qaSearchIndex + 1));
    if (qaCategoryIndex >= 0 && qaCategoryIndex + 1 < args.size())
        initialProperties.insert(QStringLiteral("qaExploreCategory"), args.at(qaCategoryIndex + 1));
    const int sizeIndex = args.indexOf(QStringLiteral("--qa-window-size"));
    if (sizeIndex >= 0 && sizeIndex + 1 < args.size()) {
        static const QRegularExpression sizePattern(QStringLiteral("^(\\d{3,4})x(\\d{3,4})$"));
        const auto match = sizePattern.match(args.at(sizeIndex + 1));
        if (match.hasMatch()) {
            initialProperties.insert(QStringLiteral("width"), match.captured(1).toInt());
            initialProperties.insert(QStringLiteral("height"), match.captured(2).toInt());
        }
    }
    // QA önizlemesi: sahte (hiçbir backend'e bağlı olmayan) indirme durumu; yalnız
    // kenar çubuğundaki indirme kartını görsel olarak denemek içindir.
    if (args.contains(QStringLiteral("--qa-download-preview"))) {
        auto *preview = new PackageTransaction(
            QStringLiteral("firefox"), PackageTransaction::Operation::Install,
            QStringLiteral("fedora"), &app);
        preview->setState(PackageTransaction::State::Downloading);
        preview->setTotalBytes(900ull * 1024 * 1024);
        preview->setDownloadedBytes(412ull * 1024 * 1024 + 512 * 1024);
        preview->setProgress(45);
        preview->setDownloadSpeedBytesPerSecond(
            static_cast<qulonglong>(3.4 * 1024 * 1024));
        initialProperties.insert(QStringLiteral("qaPreviewTransaction"),
                                 QVariant::fromValue(static_cast<QObject *>(preview)));
        initialProperties.insert(QStringLiteral("qaPreviewQueue"),
                                 QVariantList{QStringLiteral("vlc"), QStringLiteral("gimp"),
                                              QStringLiteral("inkscape")});
    }
    engine.setInitialProperties(initialProperties);

    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() {
            QCoreApplication::exit(-1);
        },
        Qt::QueuedConnection
    );

    engine.loadFromModule("RoStore", "Main");
    if (!startLinks.isEmpty())
        linkRouter.open(startLinks);
    // Bildirimden ya da ikinci çağrıdan gelen "--section updates" gibi istekler.
    if (!startSection.isEmpty())
        QTimer::singleShot(0, &notifier, [&notifier, startSection] {
            emit notifier.activateRequested(startSection);
        });
    // Engellenen her değişiklik girişimi arayüzde görünür ileti olarak gösterilir.
    QaMode::setBlockedHandler([&engine](const QString &message) {
        if (engine.rootObjects().isEmpty())
            return;
        QObject *root = engine.rootObjects().constFirst();
        root->setProperty("qaBlockedMessage", QString());
        root->setProperty("qaBlockedMessage", message);
    });

    const int screenshotIndex = args.indexOf(QStringLiteral("--qa-screenshot"));
    if (screenshotIndex >= 0 && screenshotIndex + 1 < args.size()) {
        const QString path = args.at(screenshotIndex + 1);
        const int delayIndex = args.indexOf(QStringLiteral("--qa-screenshot-delay-ms"));
        const int delayMs = delayIndex >= 0 && delayIndex + 1 < args.size()
            ? qBound(1000, args.at(delayIndex + 1).toInt(), 60000) : 10000;
        QTimer::singleShot(delayMs, &app, [&app, &engine, path]() {
            QQuickWindow *window = engine.rootObjects().isEmpty()
                ? nullptr : qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
            const bool saved = window && window->grabWindow().save(path);
            app.exit(saved ? 0 : 2);
        });
    }

    return app.exec();
}
