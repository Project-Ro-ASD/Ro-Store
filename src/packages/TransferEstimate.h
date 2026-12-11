#pragma once

#include <QList>
#include <QString>
#include <QtGlobal>

// Aktarım hızı ve kalan süre için saf (arayüzden bağımsız) yardımcılar.
// Burada QObject, zamanlayıcı ya da QML yoktur; zaman damgası dışarıdan
// verilir, böylece birim testi gerçek zaman beklemeden yazılabilir.
namespace TransferEstimate {

// Kayan pencere üzerinde zaman ağırlıklı (üstel) hız hesaplayan izleyici.
// Örnekler (zaman ms, toplam indirilen bayt) olarak eklenir. Pencere dışına
// düşen örnekler atılır; bayt sayacı geri giderse (yeni indirme) izleyici
// sıfırlanır.
//
// Düz pencere ortalaması kısa ve hızlı indirmelerde başlangıçtaki yavaş
// (ısınma) evresini ya da sonradan düşen hızı uzun süre taşır ve ETA'yı
// bozar. Bu yüzden ardışık örnekler arasındaki anlık hızlar, ağırlığı
// süre * exp(-yaş / kEwmaTauMs) olan ortalamayla birleştirilir: yakın geçmiş
// baskındır, örnek aralığı düzensiz olsa da sonuç kararlıdır. Pencerede
// yalnızca iki örnek varsa sonuç düz ortalamaya eşittir.
class Tracker
{
public:
    static constexpr qint64 kEwmaTauMs = 1500;

    explicit Tracker(qint64 windowMs = 8000);

    void reset();
    void addSample(qint64 timeMs, qulonglong bytes);

    // Pencere içindeki örneklerden üstel ağırlıklı hız (bayt/sn).
    // En az iki örnek ve sıfırdan büyük süre yoksa 0 döner.
    double bytesPerSecond() const;

    int sampleCount() const { return m_samples.size(); }

private:
    struct Sample {
        qint64 timeMs;
        qulonglong bytes;
    };

    qint64 m_windowMs;
    QList<Sample> m_samples;
};

// Kalan saniye. Toplam ya da hız bilinmiyorsa (<= 0) -1 döner; indirme
// tamamlandıysa 0.
qint64 etaSeconds(qulonglong downloaded, qulonglong total, double bytesPerSecond);

// "8 sn", "1 dk 05 sn", "1 sa 05 dk". Negatif değer "hesaplanıyor" olur.
QString formatEta(qint64 seconds);

// "3,4 MB/sn" (1 MB/sn altında "512 KB/sn"). Hız <= 0 ise boş metin.
QString formatSpeed(double bytesPerSecond);

// "412,5 / 1.024,0 MB" gibi; birim toplamdan seçilir (MB ya da GB).
// Toplam 0 ise yalnız indirilen miktar döner.
QString formatSizePair(qulonglong downloaded, qulonglong total);

} // namespace TransferEstimate
