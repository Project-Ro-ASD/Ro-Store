#pragma once

#include <QObject>
#include <QPointer>
#include <QTimer>

class FirstbootStatus;
class KNotification;

// `ro-store --firstboot` (systemd kullanıcı birimi ro-store-firstboot.service, ilk girişte):
// root servisinin ilerlemesini bildirimle gösterir, bitince sonucu bildirir ve seçilen tarayıcı
// ile ofis uygulamasını kullanıcının varsayılanı yapar. Kullanıcı başına bir kez çalışır
// ($XDG_STATE_HOME/ro-store/firstboot-done). Paket işlemi yapmaz.
class FirstbootSession : public QObject
{
    Q_OBJECT
public:
    explicit FirstbootSession(QObject *parent = nullptr);

    static QString doneMarkerPath();
    void start();

private:
    void evaluate();
    void showProgress();
    void showSummary();
    void applyDefaults();
    void finishUser(int lingerMs);
    void openInstalled(KNotification *notification);

    FirstbootStatus *m_status = nullptr;
    QPointer<KNotification> m_progress;
    QPointer<KNotification> m_summary;
    QTimer m_giveUp;
    QTimer m_poll;
    bool m_finishing = false;
};
