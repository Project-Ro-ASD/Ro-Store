#include "TransferEstimate.h"

#include <cmath>

namespace {

constexpr double kKiB = 1024.0;
constexpr double kMiB = 1024.0 * 1024.0;
constexpr double kGiB = 1024.0 * 1024.0 * 1024.0;

// Türkçe biçim: binlik ayırıcı nokta, ondalık ayırıcı virgül.
QString turkishNumber(double value, int decimals)
{
    QString text = QString::number(value, 'f', decimals);
    QString integerPart = text;
    QString fraction;
    const int dot = text.indexOf(QLatin1Char('.'));
    if (dot >= 0) {
        integerPart = text.left(dot);
        fraction = text.mid(dot + 1);
    }

    QString grouped;
    int count = 0;
    for (int i = integerPart.size() - 1; i >= 0; --i) {
        const QChar ch = integerPart.at(i);
        if (count == 3 && ch.isDigit()) {
            grouped.prepend(QLatin1Char('.'));
            count = 0;
        }
        grouped.prepend(ch);
        if (ch.isDigit())
            ++count;
    }

    return fraction.isEmpty() ? grouped : grouped + QLatin1Char(',') + fraction;
}

} // namespace

namespace TransferEstimate {

Tracker::Tracker(qint64 windowMs)
    : m_windowMs(qMax<qint64>(1000, windowMs))
{
}

void Tracker::reset()
{
    m_samples.clear();
}

void Tracker::addSample(qint64 timeMs, qulonglong bytes)
{
    if (!m_samples.isEmpty()) {
        const Sample &last = m_samples.constLast();
        // Sayaç geri gittiyse ya da zaman geri saydıysa yeni bir aktarım başlamıştır.
        if (bytes < last.bytes || timeMs < last.timeMs)
            m_samples.clear();
    }

    m_samples.append({timeMs, bytes});

    // Pencere dışına düşenleri at; en az iki örnek her zaman kalsın.
    while (m_samples.size() > 2
           && timeMs - m_samples.constFirst().timeMs > m_windowMs) {
        m_samples.removeFirst();
    }
}

double Tracker::bytesPerSecond() const
{
    if (m_samples.size() < 2)
        return 0.0;

    const Sample &first = m_samples.constFirst();
    const Sample &last = m_samples.constLast();
    if (last.timeMs - first.timeMs <= 0 || last.bytes < first.bytes)
        return 0.0;

    // Ardışık örnek çiftlerinin anlık hızları; ağırlık = süre * exp(-yaş/tau).
    double weighted = 0.0;
    double weightSum = 0.0;
    for (qsizetype i = 1; i < m_samples.size(); ++i) {
        const qint64 dt = m_samples.at(i).timeMs - m_samples.at(i - 1).timeMs;
        if (dt <= 0)
            continue;
        const double rate = static_cast<double>(m_samples.at(i).bytes - m_samples.at(i - 1).bytes)
                            * 1000.0 / static_cast<double>(dt);
        const double age = static_cast<double>(last.timeMs - m_samples.at(i).timeMs);
        const double weight = static_cast<double>(dt)
                              * std::exp(-age / static_cast<double>(kEwmaTauMs));
        weighted += rate * weight;
        weightSum += weight;
    }
    return weightSum > 0.0 ? weighted / weightSum : 0.0;
}

qint64 etaSeconds(qulonglong downloaded, qulonglong total, double bytesPerSecond)
{
    if (total == 0)
        return -1;
    if (downloaded >= total)
        return 0;
    if (!(bytesPerSecond > 0.0))
        return -1;

    return static_cast<qint64>(
        std::ceil(static_cast<double>(total - downloaded) / bytesPerSecond));
}

QString formatEta(qint64 seconds)
{
    if (seconds < 0)
        return QStringLiteral("hesaplanıyor");

    if (seconds < 60)
        return QStringLiteral("%1 sn").arg(seconds);

    if (seconds < 3600) {
        return QStringLiteral("%1 dk %2 sn")
            .arg(seconds / 60)
            .arg(seconds % 60, 2, 10, QLatin1Char('0'));
    }

    return QStringLiteral("%1 sa %2 dk")
        .arg(seconds / 3600)
        .arg((seconds % 3600) / 60, 2, 10, QLatin1Char('0'));
}

QString formatSpeed(double bytesPerSecond)
{
    if (!(bytesPerSecond > 0.0))
        return {};

    if (bytesPerSecond < kMiB) {
        return QStringLiteral("%1 KB/sn")
            .arg(turkishNumber(std::round(bytesPerSecond / kKiB), 0));
    }

    return QStringLiteral("%1 MB/sn").arg(turkishNumber(bytesPerSecond / kMiB, 1));
}

QString formatSizePair(qulonglong downloaded, qulonglong total)
{
    const double reference = total > 0 ? static_cast<double>(total)
                                       : static_cast<double>(downloaded);
    const bool useGiB = reference >= kGiB;
    const double unit = useGiB ? kGiB : kMiB;
    const QString suffix = useGiB ? QStringLiteral("GB") : QStringLiteral("MB");

    const QString done = turkishNumber(static_cast<double>(downloaded) / unit, 1);
    if (total == 0)
        return done + QLatin1Char(' ') + suffix;

    return done + QStringLiteral(" / ")
           + turkishNumber(static_cast<double>(total) / unit, 1)
           + QLatin1Char(' ') + suffix;
}

} // namespace TransferEstimate
