#pragma once

#include <QObject>
#include <QStringList>
#include <functional>

struct PackageLookupResult
{
    enum class Status {
        Found,
        NotFound,
        // Sorgu tamamlanamadı (zaman aşımı, kilit, metadata hatası): yeniden denenebilir.
        Unavailable,
        // Sorgu aracı başlatılamadı.
        Failed
    };

    Status status = Status::Failed;
    // Paketi sunan etkin depoların kimlikleri (dnf repoid).
    QStringList repositories;
    bool installed = false;
    QString message;
};

// Bir RPM paket adının hangi etkin depolarda bulunduğunu ve kurulu olup olmadığını
// salt okunur sorgular. Hiçbir paket işlemi başlatmaz; ayrıcalık istemez.
class PackageLookup : public QObject
{
    Q_OBJECT

public:
    using Callback = std::function<void(const PackageLookupResult &)>;

    explicit PackageLookup(QObject *parent = nullptr);

    void setDnfProgram(const QString &program);
    void setRpmProgram(const QString &program);
    void setTimeoutMs(int milliseconds);

    // Geri çağrı tam bir kez, olay döngüsünden çağrılır. packageId önceden
    // NavigationRules::validPackageId ile doğrulanmış olmalıdır.
    void lookup(const QString &packageId, Callback done);

    static QStringList parseRepositories(const QByteArray &output, const QString &packageId);

private:
    void queryInstalled(const QString &packageId, PackageLookupResult result, Callback done);

    QString m_dnfProgram = QStringLiteral("dnf5");
    QString m_rpmProgram = QStringLiteral("rpm");
    int m_timeoutMs = 15000;
};
