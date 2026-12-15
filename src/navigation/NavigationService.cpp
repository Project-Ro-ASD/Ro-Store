#include "NavigationService.h"

#include "NavigationRules.h"

#include <QDBusConnection>
#include <QDebug>
#include <QPointer>
#include <QTimer>

namespace {
const QString InvalidArgument = QStringLiteral("InvalidArgument");
const QString NotFound = QStringLiteral("NotFound");
const QString TemporarilyUnavailable = QStringLiteral("TemporarilyUnavailable");
const QString Failed = QStringLiteral("Failed");
} // namespace

struct NavigationService::Request
{
    enum class Stage { Lookup, WaitingForUi, Dispatched };

    int id = 0;
    QString kind;
    QString packageId;
    QString repositoryId;
    QDBusMessage message;   // uygulama içi isteklerde boş (yanıt gönderilmez)
    QString connectionName;
    QString fallbackQuery;
    QTimer *deadline = nullptr;
    Stage stage = Stage::Lookup;
};

QString NavigationService::serviceName()
{
    return QStringLiteral("org.projectro.RoStore");
}

QString NavigationService::objectPath()
{
    return QStringLiteral("/org/projectro/RoStore/Navigation");
}

QString NavigationService::interfaceName()
{
    return QStringLiteral("org.projectro.RoStore.Navigation1");
}

QString NavigationService::errorName(const QString &suffix)
{
    return interfaceName() + QStringLiteral(".Error.") + suffix;
}

QStringList NavigationService::capabilities()
{
    return {QStringLiteral("open_package"), QStringLiteral("open_search"),
            QStringLiteral("repository_hint")};
}

QString ApplicationService::objectPath()
{
    return QStringLiteral("/org/projectro/RoStore");
}

QString ApplicationService::interfaceName()
{
    return QStringLiteral("org.projectro.RoStore.Application1");
}

void ApplicationService::ActivateSection(const QString &section, const QString &activationToken)
{
    if (!activationToken.isEmpty())
        qputenv("XDG_ACTIVATION_TOKEN", activationToken.toUtf8());
    emit sectionRequested(section);
}

void ApplicationService::Open(const QStringList &uris, const QString &activationToken)
{
    if (!activationToken.isEmpty())
        qputenv("XDG_ACTIVATION_TOKEN", activationToken.toUtf8());
    emit openRequested(uris);
}

NavigationService::NavigationService(QObject *parent)
    : QObject(parent)
{
}

NavigationService::~NavigationService()
{
    m_shuttingDown = true;
    const auto ids = m_requests.keys();
    for (int id : ids)
        finish(id, TemporarilyUnavailable, QStringLiteral("Ro-Store is shutting down"));
}

void NavigationService::setLookup(Lookup lookup)
{
    m_lookup = std::move(lookup);
}

void NavigationService::setRequestTimeoutMs(int milliseconds)
{
    m_requestTimeoutMs = qMax(50, milliseconds);
}

bool NavigationService::uiReady() const
{
    return m_uiReady;
}

void NavigationService::setUiReady(bool ready)
{
    if (m_uiReady == ready)
        return;
    m_uiReady = ready;
    emit uiReadyChanged();
    if (!ready)
        return;
    QList<int> waiting;
    for (auto it = m_requests.cbegin(); it != m_requests.cend(); ++it)
        if (it.value()->stage == Request::Stage::WaitingForUi)
            waiting.append(it.key());
    std::sort(waiting.begin(), waiting.end());
    for (int id : waiting)
        dispatch(id);
}

uint NavigationService::GetCapabilities(QStringList &features)
{
    features = capabilities();
    return ContractVersion;
}

void NavigationService::OpenPackage(const QString &packageId, const QString &repositoryId)
{
    begin(QStringLiteral("package"), packageId, repositoryId);
}

void NavigationService::OpenSearch(const QString &packageId, const QString &repositoryId)
{
    begin(QStringLiteral("search"), packageId, repositoryId);
}

void NavigationService::begin(const QString &kind, const QString &packageId,
                              const QString &repositoryId)
{
    if (!calledFromDBus())
        return;

    if (!NavigationRules::validPackageId(packageId)) {
        sendErrorReply(errorName(InvalidArgument), QStringLiteral("invalid package id"));
        return;
    }
    if (!repositoryId.isEmpty() && !NavigationRules::validRepositoryId(repositoryId)) {
        sendErrorReply(errorName(InvalidArgument), QStringLiteral("invalid repository id"));
        return;
    }
    if (m_requests.size() >= MaxPendingRequests) {
        sendErrorReply(errorName(TemporarilyUnavailable),
                       QStringLiteral("too many navigation requests are pending"));
        return;
    }

    setDelayedReply(true);
    const int id = enqueue(kind, packageId, repositoryId);
    const auto request = m_requests.value(id);
    request->message = message();
    request->connectionName = connection().name();
    start(id);
}

void NavigationService::openLocal(const QString &kind, const QString &packageId,
                                  const QString &fallbackQuery)
{
    const QString query = NavigationRules::validPackageId(fallbackQuery) ? fallbackQuery : QString();
    if (!NavigationRules::validPackageId(packageId) || m_requests.size() >= MaxPendingRequests) {
        if (!query.isEmpty() && m_requests.size() < MaxPendingRequests)
            start(enqueue(QStringLiteral("search"), query, QString()));
        return;
    }
    const int id = enqueue(kind, packageId, QString());
    m_requests.value(id)->fallbackQuery = query;
    start(id);
}

int NavigationService::enqueue(const QString &kind, const QString &packageId,
                               const QString &repositoryId)
{
    auto request = std::make_shared<Request>();
    request->id = m_nextRequestId++;
    request->kind = kind;
    request->packageId = packageId;
    request->repositoryId = repositoryId;
    m_requests.insert(request->id, request);
    return request->id;
}

void NavigationService::start(int id)
{
    const auto request = m_requests.value(id);
    const QString kind = request->kind;
    const QString packageId = request->packageId;
    const QString repositoryId = request->repositoryId;
    request->deadline = new QTimer(this);
    request->deadline->setSingleShot(true);
    connect(request->deadline, &QTimer::timeout, this, [this, id]() {
        finish(id, TemporarilyUnavailable, QStringLiteral("navigation timed out"));
    });
    request->deadline->start(m_requestTimeoutMs);

    // Arama yalnız depo ipucu verildiğinde paket sorgusu gerektirir: ipucu sessizce
    // yok sayılmaz, paketin o depoda olduğu doğrulanır.
    const bool needsLookup = kind == QStringLiteral("package") || !repositoryId.isEmpty();
    if (!needsLookup) {
        dispatch(id);
        return;
    }
    if (!m_lookup) {
        finish(id, Failed, QStringLiteral("package lookup is not configured"));
        return;
    }
    QPointer<NavigationService> guard(this);
    m_lookup(packageId, [guard, id](const PackageLookupResult &result) {
        if (guard)
            guard->onLookupFinished(id, result);
    });
}

void NavigationService::onLookupFinished(int requestId, const PackageLookupResult &result)
{
    const auto request = m_requests.value(requestId);
    if (!request)
        return; // zaman aşımına uğradı

    switch (result.status) {
    case PackageLookupResult::Status::Failed:
        finish(requestId, Failed, result.message);
        return;
    case PackageLookupResult::Status::Unavailable:
        finish(requestId, TemporarilyUnavailable, result.message);
        return;
    case PackageLookupResult::Status::NotFound:
        finish(requestId, NotFound, QStringLiteral("package not found"));
        return;
    case PackageLookupResult::Status::Found:
        break;
    }

    // Depo ipucu verildiyse paket o depodan sunulmalı; başka depoya sessizce geçilmez.
    if (!request->repositoryId.isEmpty()
        && !result.repositories.contains(request->repositoryId)) {
        finish(requestId, NotFound,
               QStringLiteral("package is not available from repository %1")
                   .arg(request->repositoryId));
        return;
    }
    dispatch(requestId);
}

void NavigationService::dispatch(int requestId)
{
    const auto request = m_requests.value(requestId);
    if (!request)
        return;
    if (!m_uiReady) {
        request->stage = Request::Stage::WaitingForUi;
        return;
    }
    request->stage = Request::Stage::Dispatched;
    emit navigationRequested(request->id, request->kind, request->packageId,
                             request->repositoryId);
}

void NavigationService::complete(int requestId, bool opened, const QString &detail)
{
    const auto request = m_requests.value(requestId);
    if (!request || request->stage != Request::Stage::Dispatched)
        return;
    finish(requestId, opened ? QString() : Failed,
           detail.isEmpty() ? QStringLiteral("the requested view could not be opened") : detail);
}

void NavigationService::finish(int requestId, const QString &errorSuffix, const QString &detail)
{
    const auto request = m_requests.take(requestId);
    if (!request)
        return;
    if (request->deadline) {
        request->deadline->stop();
        request->deadline->deleteLater();
    }
    if (request->message.type() == QDBusMessage::InvalidMessage) {
        // Uygulama içi istek: yanıt yok. Paket bulunamadıysa aramaya düşülür.
        if (!errorSuffix.isEmpty() && !request->fallbackQuery.isEmpty() && !m_shuttingDown
            && request->kind != QStringLiteral("search"))
            start(enqueue(QStringLiteral("search"), request->fallbackQuery, QString()));
        else if (!errorSuffix.isEmpty())
            qWarning() << "Ro-Store navigation failed:" << request->packageId << detail;
        return;
    }
    QDBusConnection connection(request->connectionName);
    const QDBusMessage reply = errorSuffix.isEmpty()
        ? request->message.createReply()
        : request->message.createErrorReply(errorName(errorSuffix), detail);
    connection.send(reply);
}
