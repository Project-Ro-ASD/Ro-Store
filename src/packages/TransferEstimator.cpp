#include "TransferEstimator.h"

#include "PackageTransaction.h"

TransferEstimator::TransferEstimator(QObject *parent)
    : QObject(parent)
{
    m_clock.start();
}

QObject *TransferEstimator::transaction() const
{
    return m_transaction;
}

void TransferEstimator::setTransaction(QObject *object)
{
    auto *transaction = qobject_cast<PackageTransaction *>(object);
    if (transaction == m_transaction)
        return;

    if (m_transaction)
        m_transaction->disconnect(this);

    m_transaction = transaction;
    m_tracker.reset();
    m_bytesPerSecond = 0.0;
    m_etaSeconds = -1;

    if (m_transaction) {
        connect(m_transaction, &PackageTransaction::downloadedBytesChanged,
                this, &TransferEstimator::sample);
        connect(m_transaction, &PackageTransaction::totalBytesChanged,
                this, &TransferEstimator::sample);
        connect(m_transaction, &PackageTransaction::progressChanged,
                this, &TransferEstimator::estimateChanged);
        connect(m_transaction, &PackageTransaction::stateChanged,
                this, &TransferEstimator::estimateChanged);
        connect(m_transaction, &PackageTransaction::downloadSpeedBytesPerSecondChanged,
                this, &TransferEstimator::sample);
        m_tracker.addSample(m_clock.elapsed(), m_transaction->downloadedBytes());
    }

    emit transactionChanged();
    sample();
}

void TransferEstimator::sample()
{
    if (!m_transaction) {
        m_bytesPerSecond = 0.0;
        m_etaSeconds = -1;
        emit estimateChanged();
        return;
    }

    const qulonglong downloaded = m_transaction->downloadedBytes();
    const qulonglong total = m_transaction->totalBytes();

    m_tracker.addSample(m_clock.elapsed(), downloaded);

    // Kendi kayan ortalamamız yeterli örnek biriktirmediyse yöneticinin
    // (zaten düzleştirilmiş) hız değerine düş; ikisi de yoksa 0.
    double speed = m_tracker.bytesPerSecond();
    if (!(speed > 0.0))
        speed = static_cast<double>(m_transaction->downloadSpeedBytesPerSecond());

    m_bytesPerSecond = speed;
    m_etaSeconds = TransferEstimate::etaSeconds(downloaded, total, speed);
    emit estimateChanged();
}

bool TransferEstimator::hasBytes() const
{
    return m_transaction && m_transaction->totalBytes() > 0;
}

int TransferEstimator::percent() const
{
    return m_transaction ? qBound(0, m_transaction->progress(), 100) : 0;
}

QString TransferEstimator::speedText() const
{
    return TransferEstimate::formatSpeed(m_bytesPerSecond);
}

QString TransferEstimator::etaText() const
{
    return TransferEstimate::formatEta(m_etaSeconds);
}

QString TransferEstimator::sizeText() const
{
    if (!m_transaction || m_transaction->totalBytes() == 0)
        return {};
    return TransferEstimate::formatSizePair(m_transaction->downloadedBytes(),
                                            m_transaction->totalBytes());
}
