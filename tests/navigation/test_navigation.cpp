// Navigation1 sözleşme testleri. Gerçek D-Bus çağrıları özel bir oturum veriyolunda
// (dbus-run-session) ayrı bir istemci bağlantısından yapılır; paket sorgusu sahte
// dnf5/rpm betikleriyle gerçek süreç yolundan geçer.
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QFile>
#include <QSignalSpy>
#include <QTest>
#include <QTimer>
#include <QXmlStreamReader>

#include "navigation/NavigationRules.h"
#include "navigation/NavigationService.h"
#include "navigation/PackageLookup.h"

namespace {

struct UiCall
{
    QString kind;
    QString packageId;
    QString repositoryId;
};

// Arayüz adındaki metotları "in:<imza> out:<imza>" biçiminde çıkarır.
QMap<QString, QString> methodSignatures(const QString &xml, const QString &interfaceName)
{
    QMap<QString, QString> methods;
    QXmlStreamReader reader(xml);
    bool inInterface = false;
    QString method;
    QString in;
    QString out;
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isStartElement()) {
            const auto name = reader.name();
            const auto attributes = reader.attributes();
            if (name == QLatin1String("interface"))
                inInterface = attributes.value(QLatin1String("name")) == interfaceName;
            else if (inInterface && name == QLatin1String("method")) {
                method = attributes.value(QLatin1String("name")).toString();
                in.clear();
                out.clear();
            } else if (inInterface && !method.isEmpty() && name == QLatin1String("arg")) {
                const QString type = attributes.value(QLatin1String("type")).toString();
                if (attributes.value(QLatin1String("direction")) == QLatin1String("out"))
                    out += type;
                else
                    in += type;
            }
        } else if (reader.isEndElement()) {
            if (reader.name() == QLatin1String("method") && inInterface && !method.isEmpty()) {
                methods.insert(method, QStringLiteral("in:%1 out:%2").arg(in, out));
                method.clear();
            } else if (reader.name() == QLatin1String("interface")) {
                inInterface = false;
            }
        }
    }
    return methods;
}

} // namespace

class NavigationTest : public QObject
{
    Q_OBJECT

private:
    NavigationService *m_service = nullptr;
    PackageLookup *m_lookup = nullptr;
    QDBusConnection m_client{QStringLiteral("unset")};
    QList<UiCall> m_uiCalls;
    bool m_uiOpens = true;
    bool m_busAvailable = false;

    QDBusMessage call(const QString &method, const QVariantList &arguments, int waitMs = 8000)
    {
        QDBusMessage message = QDBusMessage::createMethodCall(
            NavigationService::serviceName(), NavigationService::objectPath(),
            NavigationService::interfaceName(), method);
        message.setArguments(arguments);
        QDBusPendingCall pending = m_client.asyncCall(message, 30000);
        QDBusPendingCallWatcher watcher(pending);
        if (!watcher.isFinished()) {
            QSignalSpy spy(&watcher, &QDBusPendingCallWatcher::finished);
            spy.wait(waitMs);
        }
        return pending.reply();
    }

    static QString errorSuffix(const QDBusMessage &reply)
    {
        if (reply.type() != QDBusMessage::ErrorMessage)
            return QString();
        return reply.errorName().section(QLatin1Char('.'), -1);
    }

private slots:
    void initTestCase()
    {
        QDBusConnection bus = QDBusConnection::sessionBus();
        m_busAvailable = bus.isConnected();
        if (!m_busAvailable)
            return;

        m_lookup = new PackageLookup(this);
        m_service = new NavigationService(this);
        m_service->setLookup([this](const QString &packageId, PackageLookup::Callback done) {
            m_lookup->lookup(packageId, std::move(done));
        });
        connect(m_service, &NavigationService::navigationRequested, this,
                [this](int id, const QString &kind, const QString &packageId,
                       const QString &repositoryId) {
            m_uiCalls.append({kind, packageId, repositoryId});
            m_service->complete(id, m_uiOpens, QString());
        });

        QVERIFY(bus.registerObject(NavigationService::objectPath(), m_service,
                                   QDBusConnection::ExportScriptableSlots));
        QVERIFY(bus.registerService(NavigationService::serviceName()));
        m_client = QDBusConnection::connectToBus(QDBusConnection::SessionBus,
                                                 QStringLiteral("navigation-test-client"));
        QVERIFY(m_client.isConnected());
    }

    void init()
    {
        if (!m_busAvailable)
            QSKIP("No D-Bus session bus; run under dbus-run-session.");
        m_uiCalls.clear();
        m_uiOpens = true;
        m_service->setUiReady(true);
        m_service->setRequestTimeoutMs(20000);
        m_lookup->setDnfProgram(QStringLiteral(RO_STORE_TEST_FAKE_DNF));
        m_lookup->setRpmProgram(QStringLiteral(RO_STORE_TEST_FAKE_RPM));
        m_lookup->setTimeoutMs(15000);
    }

    // --- Girdi kuralları (ro-Control RoStoreClient ile aynı) ---

    void packageIdRules_data()
    {
        QTest::addColumn<QString>("id");
        QTest::addColumn<bool>("valid");
        QTest::newRow("plain") << "kate" << true;
        QTest::newRow("dots-plus") << "libstdc++.x86_64" << true;
        QTest::newRow("digit-first") << "0ad" << true;
        QTest::newRow("max-length") << QString(128, QLatin1Char('a')) << true;
        QTest::newRow("too-long") << QString(129, QLatin1Char('a')) << false;
        QTest::newRow("empty") << "" << false;
        QTest::newRow("dash-first") << "-rf" << false;
        QTest::newRow("dot-dot") << "a..b" << false;
        QTest::newRow("unknown") << "unknown" << false;
        QTest::newRow("unknown-case") << "UNKNOWN" << false;
        QTest::newRow("space") << "a b" << false;
        QTest::newRow("glob") << "kat*" << false;
        QTest::newRow("colon") << "a:b" << false;
        QTest::newRow("slash") << "a/b" << false;
        QTest::newRow("non-ascii") << QStringLiteral("çay") << false;
        QTest::newRow("newline") << "kate\n" << false;
    }

    void packageIdRules()
    {
        QFETCH(QString, id);
        QFETCH(bool, valid);
        QCOMPARE(NavigationRules::validPackageId(id), valid);
    }

    void repositoryIdRules_data()
    {
        QTest::addColumn<QString>("id");
        QTest::addColumn<bool>("valid");
        QTest::newRow("beta") << "ro-asd-beta" << true;
        QTest::newRow("colon") << "copr:copr.fedorainfracloud.org:a:b" << true;
        QTest::newRow("unknown-allowed") << "unknown" << true;
        QTest::newRow("plus") << "a+b" << false;
        QTest::newRow("dot-dot") << "a..b" << false;
        QTest::newRow("dash-first") << "-x" << false;
        QTest::newRow("too-long") << QString(129, QLatin1Char('r')) << false;
    }

    void repositoryIdRules()
    {
        QFETCH(QString, id);
        QFETCH(bool, valid);
        QCOMPARE(NavigationRules::validRepositoryId(id), valid);
    }

    void parseRepositories()
    {
        const QByteArray output = "kate\tupdates\nkate\tfedora\nkate\tfedora\n"
                                  "kate-libs\tfedora\nkate\t@System\n\ngarbage\n";
        QCOMPARE(PackageLookup::parseRepositories(output, QStringLiteral("kate")),
                 QStringList({QStringLiteral("fedora"), QStringLiteral("updates")}));
    }

    // --- Sözleşme yüzeyi ---

    void capabilities()
    {
        const QDBusMessage reply = call(QStringLiteral("GetCapabilities"), {});
        QCOMPARE(reply.type(), QDBusMessage::ReplyMessage);
        QCOMPARE(reply.signature(), QStringLiteral("uas"));
        QCOMPARE(reply.arguments().at(0).toUInt(), 1u);
        QCOMPARE(reply.arguments().at(1).toStringList(),
                 QStringList({QStringLiteral("open_package"), QStringLiteral("open_search"),
                              QStringLiteral("repository_hint")}));
    }

    // Yayımlanan introspection belgesi canlı nesneyle aynıdır ve arayüzde yalnız üç
    // gezinme metodu vardır (kurulum/kaldırma/güncelleme yüzeyi yok).
    void introspectionMatchesPublishedContract()
    {
        QFile file(QStringLiteral(RO_STORE_TEST_INTROSPECTION));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto published = methodSignatures(QString::fromUtf8(file.readAll()),
                                                NavigationService::interfaceName());

        QDBusMessage message = QDBusMessage::createMethodCall(
            NavigationService::serviceName(), NavigationService::objectPath(),
            QStringLiteral("org.freedesktop.DBus.Introspectable"), QStringLiteral("Introspect"));
        // Sunucu aynı süreçte: engelleyen çağrı onun olay döngüsünü de durdurur.
        QDBusPendingCall pending = m_client.asyncCall(message, 10000);
        QTRY_VERIFY_WITH_TIMEOUT(pending.isFinished(), 10000);
        const QDBusMessage reply = pending.reply();
        QCOMPARE(reply.type(), QDBusMessage::ReplyMessage);
        const auto live = methodSignatures(reply.arguments().at(0).toString(),
                                           NavigationService::interfaceName());

        const QMap<QString, QString> expected{
            {QStringLiteral("GetCapabilities"), QStringLiteral("in: out:uas")},
            {QStringLiteral("OpenPackage"), QStringLiteral("in:ss out:")},
            {QStringLiteral("OpenSearch"), QStringLiteral("in:ss out:")},
        };
        QCOMPARE(published, expected);
        QCOMPARE(live, expected);
    }

    // --- OpenPackage ---

    void openPackage()
    {
        const QDBusMessage reply = call(QStringLiteral("OpenPackage"),
                                        {QStringLiteral("kate"), QString()});
        QCOMPARE(reply.type(), QDBusMessage::ReplyMessage);
        QCOMPARE(m_uiCalls.size(), 1);
        QCOMPARE(m_uiCalls.at(0).kind, QStringLiteral("package"));
        QCOMPARE(m_uiCalls.at(0).packageId, QStringLiteral("kate"));
        QCOMPARE(m_uiCalls.at(0).repositoryId, QString());
    }

    void openPackageWithRepositoryHint()
    {
        const QDBusMessage reply = call(QStringLiteral("OpenPackage"),
                                        {QStringLiteral("ro-control"),
                                         QStringLiteral("ro-asd-beta")});
        QCOMPARE(reply.type(), QDBusMessage::ReplyMessage);
        QCOMPARE(m_uiCalls.size(), 1);
        QCOMPARE(m_uiCalls.at(0).repositoryId, QStringLiteral("ro-asd-beta"));
    }

    // Paket başka depolarda olsa bile verilen depoda yoksa görünüm açılmaz.
    void wrongRepositoryIsNotSilentlySwitched()
    {
        const QDBusMessage reply = call(QStringLiteral("OpenPackage"),
                                        {QStringLiteral("kate"), QStringLiteral("ro-asd-beta")});
        QCOMPARE(errorSuffix(reply), QStringLiteral("NotFound"));
        QVERIFY(reply.errorMessage().contains(QStringLiteral("ro-asd-beta")));
        QVERIFY(m_uiCalls.isEmpty());
    }

    void unknownPackageIsNotFound_data()
    {
        QTest::addColumn<QString>("packageId");
        QTest::newRow("missing") << "no-such-package";
        QTest::newRow("provider-only") << "virtual-name";
    }

    void unknownPackageIsNotFound()
    {
        QFETCH(QString, packageId);
        const QDBusMessage reply = call(QStringLiteral("OpenPackage"), {packageId, QString()});
        QCOMPARE(errorSuffix(reply), QStringLiteral("NotFound"));
        QVERIFY(m_uiCalls.isEmpty());
    }

    void installedPackageWithoutRepositoryOpens()
    {
        const QDBusMessage reply = call(QStringLiteral("OpenPackage"),
                                        {QStringLiteral("installed-only"), QString()});
        QCOMPARE(reply.type(), QDBusMessage::ReplyMessage);
        QCOMPARE(m_uiCalls.size(), 1);
    }

    void invalidArguments_data()
    {
        QTest::addColumn<QString>("method");
        QTest::addColumn<QString>("packageId");
        QTest::addColumn<QString>("repositoryId");
        QTest::newRow("empty") << "OpenPackage" << "" << "";
        QTest::newRow("traversal") << "OpenPackage" << "../etc" << "";
        QTest::newRow("unknown") << "OpenPackage" << "unknown" << "";
        QTest::newRow("option-like") << "OpenPackage" << "--help" << "";
        QTest::newRow("bad-repository") << "OpenPackage" << "kate" << "bad repo";
        QTest::newRow("search-empty") << "OpenSearch" << "" << "";
        QTest::newRow("search-bad-repository") << "OpenSearch" << "kate" << "a..b";
    }

    void invalidArguments()
    {
        QFETCH(QString, method);
        QFETCH(QString, packageId);
        QFETCH(QString, repositoryId);
        const QDBusMessage reply = call(method, {packageId, repositoryId});
        QCOMPARE(errorSuffix(reply), QStringLiteral("InvalidArgument"));
        QVERIFY(m_uiCalls.isEmpty());
    }

    void wrongArgumentTypesAreRejectedByDBus()
    {
        const QDBusMessage reply = call(QStringLiteral("OpenPackage"), {42, true});
        QCOMPARE(reply.type(), QDBusMessage::ErrorMessage);
        QVERIFY(m_uiCalls.isEmpty());
    }

    void metadataUnavailableIsTemporary()
    {
        const QDBusMessage reply = call(QStringLiteral("OpenPackage"),
                                        {QStringLiteral("broken-metadata"), QString()});
        QCOMPARE(errorSuffix(reply), QStringLiteral("TemporarilyUnavailable"));
        QVERIFY(m_uiCalls.isEmpty());
    }

    void missingLookupToolFails()
    {
        m_lookup->setDnfProgram(QStringLiteral("/nonexistent/ro-store-dnf5"));
        const QDBusMessage reply = call(QStringLiteral("OpenPackage"),
                                        {QStringLiteral("kate"), QString()});
        QCOMPARE(errorSuffix(reply), QStringLiteral("Failed"));
        QVERIFY(m_uiCalls.isEmpty());
    }

    void slowRequestTimesOut()
    {
        m_service->setRequestTimeoutMs(300);
        const QDBusMessage reply = call(QStringLiteral("OpenPackage"),
                                        {QStringLiteral("slow-package"), QString()});
        QCOMPARE(errorSuffix(reply), QStringLiteral("TemporarilyUnavailable"));
        QVERIFY(reply.errorMessage().contains(QStringLiteral("timed out")));
        QVERIFY(m_uiCalls.isEmpty());
    }

    // Başarı yalnız görünüm gerçekten açıldığında döner.
    void viewThatDoesNotOpenFails()
    {
        m_uiOpens = false;
        const QDBusMessage reply = call(QStringLiteral("OpenPackage"),
                                        {QStringLiteral("kate"), QString()});
        QCOMPARE(errorSuffix(reply), QStringLiteral("Failed"));
        QCOMPARE(m_uiCalls.size(), 1);
    }

    // Soğuk başlangıç: arayüz hazır olmadan gelen istek bekletilir, hazır olunca açılır.
    void coldStartRequestWaitsForUi()
    {
        m_service->setUiReady(false);
        QMetaObject::invokeMethod(this, [this]() {
            QTimer::singleShot(400, this, [this]() {
                QVERIFY(m_uiCalls.isEmpty());
                m_service->setUiReady(true);
            });
        }, Qt::QueuedConnection);
        const QDBusMessage reply = call(QStringLiteral("OpenPackage"),
                                        {QStringLiteral("kate"), QString()});
        QCOMPARE(reply.type(), QDBusMessage::ReplyMessage);
        QCOMPARE(m_uiCalls.size(), 1);
    }

    void coldStartWithoutUiTimesOut()
    {
        m_service->setUiReady(false);
        m_service->setRequestTimeoutMs(300);
        const QDBusMessage reply = call(QStringLiteral("OpenSearch"),
                                        {QStringLiteral("kate"), QString()});
        QCOMPARE(errorSuffix(reply), QStringLiteral("TemporarilyUnavailable"));
        QVERIFY(m_uiCalls.isEmpty());
    }

    void pendingRequestsAreBounded()
    {
        m_service->setUiReady(false);
        m_service->setRequestTimeoutMs(1500);
        QList<QDBusPendingCall> calls;
        for (int i = 0; i < NavigationService::MaxPendingRequests + 1; ++i) {
            QDBusMessage message = QDBusMessage::createMethodCall(
                NavigationService::serviceName(), NavigationService::objectPath(),
                NavigationService::interfaceName(), QStringLiteral("OpenSearch"));
            message.setArguments({QStringLiteral("kate"), QString()});
            calls.append(m_client.asyncCall(message, 30000));
        }
        QTRY_VERIFY_WITH_TIMEOUT(calls.last().isFinished(), 5000);
        QCOMPARE(errorSuffix(calls.last().reply()), QStringLiteral("TemporarilyUnavailable"));
        for (int i = 0; i < NavigationService::MaxPendingRequests; ++i) {
            QTRY_VERIFY_WITH_TIMEOUT(calls.at(i).isFinished(), 5000);
            QCOMPARE(errorSuffix(calls.at(i).reply()), QStringLiteral("TemporarilyUnavailable"));
        }
        QVERIFY(m_uiCalls.isEmpty());
    }

    // --- OpenSearch ---

    // Depo ipucu yoksa arama paket sorgusu gerektirmez (sorgu aracı olmasa da açılır).
    void openSearchWithoutRepositoryNeedsNoLookup()
    {
        m_lookup->setDnfProgram(QStringLiteral("/nonexistent/ro-store-dnf5"));
        const QDBusMessage reply = call(QStringLiteral("OpenSearch"),
                                        {QStringLiteral("nvidia"), QString()});
        QCOMPARE(reply.type(), QDBusMessage::ReplyMessage);
        QCOMPARE(m_uiCalls.size(), 1);
        QCOMPARE(m_uiCalls.at(0).kind, QStringLiteral("search"));
        QCOMPARE(m_uiCalls.at(0).packageId, QStringLiteral("nvidia"));
    }

    void openSearchChecksRepositoryHint()
    {
        QDBusMessage reply = call(QStringLiteral("OpenSearch"),
                                  {QStringLiteral("kate"), QStringLiteral("ro-asd-beta")});
        QCOMPARE(errorSuffix(reply), QStringLiteral("NotFound"));
        QVERIFY(m_uiCalls.isEmpty());

        reply = call(QStringLiteral("OpenSearch"),
                     {QStringLiteral("ro-control"), QStringLiteral("ro-asd-beta")});
        QCOMPARE(reply.type(), QDBusMessage::ReplyMessage);
        QCOMPARE(m_uiCalls.size(), 1);
    }
};

QTEST_GUILESS_MAIN(NavigationTest)
#include "test_navigation.moc"
