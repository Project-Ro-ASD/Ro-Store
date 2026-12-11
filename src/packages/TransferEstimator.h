#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>

#include "TransferEstimate.h"

class PackageTransaction;

// TransferEstimate saf yardımcılarını QML'e açan ince sarmalayıcı.
// Bir PackageTransaction'ı izler; indirilen bayt değiştikçe kayan ortalama hızı
// ve kalan süreyi günceller. Bayt bilgisi yoksa (toplam 0) yalnız yüzde geçerlidir
// ve kalan süre / hız uydurulmaz.
class TransferEstimator : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QObject* transaction READ transaction WRITE setTransaction NOTIFY transactionChanged)
    // Toplam bayt biliniyor mu (boyut / hız / kalan süre ancak o zaman anlamlı).
    Q_PROPERTY(bool hasBytes READ hasBytes NOTIFY estimateChanged)
    Q_PROPERTY(int percent READ percent NOTIFY estimateChanged)
    Q_PROPERTY(double bytesPerSecond READ bytesPerSecond NOTIFY estimateChanged)
    // -1: bilinmiyor / hesaplanıyor.
    Q_PROPERTY(qint64 etaSeconds READ etaSeconds NOTIFY estimateChanged)
    Q_PROPERTY(QString speedText READ speedText NOTIFY estimateChanged)
    Q_PROPERTY(QString etaText READ etaText NOTIFY estimateChanged)
    Q_PROPERTY(QString sizeText READ sizeText NOTIFY estimateChanged)

public:
    explicit TransferEstimator(QObject *parent = nullptr);

    QObject *transaction() const;
    void setTransaction(QObject *transaction);

    bool hasBytes() const;
    int percent() const;
    double bytesPerSecond() const { return m_bytesPerSecond; }
    qint64 etaSeconds() const { return m_etaSeconds; }
    QString speedText() const;
    QString etaText() const;
    QString sizeText() const;

signals:
    void transactionChanged();
    void estimateChanged();

private:
    void sample();

    QPointer<PackageTransaction> m_transaction;
    QElapsedTimer m_clock;
    TransferEstimate::Tracker m_tracker;
    double m_bytesPerSecond = 0.0;
    qint64 m_etaSeconds = -1;
};
