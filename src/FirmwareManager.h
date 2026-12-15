#pragma once

#include <QObject>
#include <QPointer>
#include <QVariantList>

class QProcess;

// Donanım yazılımı (LVFS / fwupd) güncellemeleri — Discover'ın fwupd arka ucunun yerine.
// fwupdmgr'ı --json ile çalıştırır: bu kipte hiçbir etkileşimli soru sorulmaz (rapor
// yükleme ve "şimdi yeniden başlat" soruları dahil). Kurulumu fwupd hizmeti yapar; imza
// ve sağlama denetimleri ondadır, yetkiyi Polkit ister. Bilgisayar asla kendiliğinden
// yeniden başlatılmaz: gerekiyorsa kullanıcıya söylenir.
class FirmwareManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QVariantList updates READ updates NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(QString activeDevice READ activeDevice NOTIFY changed)
    Q_PROPERTY(bool rebootRequired READ rebootRequired NOTIFY changed)

public:
    explicit FirmwareManager(QObject *parent = nullptr);
    ~FirmwareManager() override;

    bool available() const { return !m_program.isEmpty(); }
    bool loading() const { return m_loading; }
    bool busy() const { return m_busy; }
    QVariantList updates() const { return m_updates; }
    QString message() const { return m_message; }
    QString activeDevice() const { return m_activeDevice; }
    bool rebootRequired() const { return m_rebootRequired; }

    // Satırlar: deviceId, name, vendor, currentVersion, version, summary, description,
    // size, needsReboot, requireAc, affectsFde, urgency.
    static QVariantList parseUpdates(const QByteArray &json);

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void update(const QString &deviceId);

signals:
    void changed();

private:
    QString m_program;
    QPointer<QProcess> m_process;
    QVariantList m_updates;
    QString m_message;
    QString m_activeDevice;
    bool m_loading = false;
    bool m_busy = false;
    bool m_rebootRequired = false;
};
