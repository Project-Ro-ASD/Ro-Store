#pragma once

#include "firstboot/Firstboot.h"

#include <QObject>
#include <QString>
#include <QVariantList>

class QFileSystemWatcher;
class QTimer;

namespace Firstboot {
// Kart ve bildirim metinleri (aynı durumdan aynı cümle).
QString progressTitle(const Status &status);
QString progressText(const Status &status);
QString summaryTitle(const Status &status);
QString summaryText(const Status &status);
} // namespace Firstboot

// Root servisinin yazdığı durum dosyasını izler (salt okunur). Ro-Store penceresindeki
// "İlk kurulum n/m" kartı ve `ro-store --firstboot` bildirimleri bunu kullanır.
class FirstbootStatus : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool visible READ visible NOTIFY changed)
    Q_PROPERTY(bool active READ active NOTIFY changed)
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(int total READ total NOTIFY changed)
    Q_PROPERTY(int completed READ completed NOTIFY changed)
    Q_PROPERTY(int failed READ failed NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString detail READ detail NOTIFY changed)
    Q_PROPERTY(QString icon READ icon NOTIFY changed)
    Q_PROPERTY(QVariantList items READ items NOTIFY changed)

public:
    // stateDir boşsa RO_STORE_FIRSTBOOT_STATE_DIR ya da /var/lib/ro-store/firstboot.
    explicit FirstbootStatus(QObject *parent = nullptr, const QString &stateDir = {});

    bool present() const { return m_present; }
    const Firstboot::Status &status() const { return m_status; }
    QString stateDir() const { return m_stateDir; }
    bool rootFinished() const;

    // Kart: kurulum sürerken, bittikten sonra da kullanıcı kapatana kadar.
    bool visible() const;
    bool active() const;
    QString state() const { return m_status.state; }
    int total() const { return m_status.total(); }
    int completed() const { return m_status.completed(); }
    int failed() const { return m_status.failed(); }
    QString title() const;
    QString detail() const;
    QString icon() const;
    QVariantList items() const;

    Q_INVOKABLE void dismiss();
    Q_INVOKABLE void reload();

signals:
    void changed();

private:
    void watch();

    QString m_stateDir;
    Firstboot::Status m_status;
    bool m_present = false;
    bool m_dismissed = false;
    QFileSystemWatcher *m_watcher = nullptr;
    QTimer *m_debounce = nullptr;
};
