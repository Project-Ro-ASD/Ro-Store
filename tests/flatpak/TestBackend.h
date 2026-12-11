#pragma once

#include "flatpak/FlatpakManager.h"
#include "QaMode.h"
#include "FakeCoordinator.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

class FlatpakBackendTest : public QObject
{
    Q_OBJECT
private:
    QTemporaryDir m_directory;
    QString m_program;
    QString m_state;
    QString m_remoteState;
    QString m_journal;

    static void writeFile(const QString &path, const QByteArray &content)
    {
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        QCOMPARE(file.write(content), content.size());
    }

    void readInventory(FlatpakManager &manager)
    {
        manager.refresh();
        QTRY_VERIFY_WITH_TIMEOUT(!manager.loading(), 10000);
    }

    void readCatalog(FlatpakManager &manager)
    {
        manager.loadCatalog(QStringLiteral("user"), QStringLiteral("flathub"));
        QTRY_VERIFY_WITH_TIMEOUT(!manager.loading(), 10000);
        QVERIFY(manager.isCatalogApp(QStringLiteral("user"), QStringLiteral("flathub"),
                                     QStringLiteral("app.test.Test")));
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_directory.isValid());
        qputenv("XDG_DATA_HOME", (m_directory.path() + QStringLiteral("/data")).toUtf8());
        m_program = m_directory.path() + QStringLiteral("/flatpak-fixture");
        m_state = m_directory.path() + QStringLiteral("/installed");
        m_remoteState = m_directory.path() + QStringLiteral("/remote-state.json");
        qputenv("RO_STORE_TEST_STATE", m_state.toUtf8());
        qputenv("RO_STORE_TEST_REMOTE_STATE", m_remoteState.toUtf8());
        QVERIFY(QFile::copy(QStringLiteral(RO_STORE_TEST_FIXTURE_PATH), m_program));
        QVERIFY(QFile::setPermissions(m_program, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                                | QFileDevice::ExeOwner));
        m_journal = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
                    + QStringLiteral("/flatpak-transaction-journal.json");
        QVERIFY(m_journal.startsWith(m_directory.path()));
        QVERIFY(QDir().mkpath(QFileInfo(m_journal).absolutePath()));
    }

    void init()
    {
        QFile::remove(m_state);
        QFile::remove(m_remoteState);
        QFile::remove(m_journal);
        QFile::remove(m_journal + QStringLiteral(".lock"));
        qputenv("RO_STORE_TEST_MODE", "normal");
    }

    void readsRemoteAvailabilityAndRejectsDisabledCatalog()
    {
        FlatpakManager manager(m_program, nullptr);
        readInventory(manager);
        QVERIFY(manager.hasRemote(QStringLiteral("user"), QStringLiteral("flathub")));
        QVERIFY(manager.isRemoteEnabled(QStringLiteral("user"), QStringLiteral("flathub")));
        QVERIFY(manager.hasRemote(QStringLiteral("user"), QStringLiteral("disabled-test")));
        QVERIFY(!manager.isRemoteEnabled(QStringLiteral("user"), QStringLiteral("disabled-test")));
        manager.loadCatalog(QStringLiteral("user"), QStringLiteral("disabled-test"));
        QVERIFY(!manager.loading());
        QVERIFY(!manager.isCatalogApp(QStringLiteral("user"), QStringLiteral("disabled-test"),
                                      QStringLiteral("app.test.Test")));
    }

    void parsesRemotesWithoutTrailingTabForEmptyOptions()
    {
        // Gerçek flatpak boş seçenek sütununda sondaki sekmeyi yazmaz (2 sütun).
        qputenv("RO_STORE_TEST_MODE", "remotes-no-trailing-tab");
        FlatpakManager manager(m_program, nullptr);
        readInventory(manager);
        qputenv("RO_STORE_TEST_MODE", "normal");
        QVERIFY(manager.hasRemote(QStringLiteral("user"), QStringLiteral("flathub")));
        QVERIFY(manager.isRemoteEnabled(QStringLiteral("user"), QStringLiteral("flathub")));
        QVERIFY(manager.hasRemote(QStringLiteral("user"), QStringLiteral("disabled-test")));
    }

    void changesUserRemoteAndRefreshesVerifiedState()
    {
        FlatpakManager manager(m_program, nullptr);
        readInventory(manager);
        QVERIFY(!manager.isRemoteEnabled(QStringLiteral("user"), QStringLiteral("disabled-test")));
        manager.setRemoteEnabled(QStringLiteral("user"), QStringLiteral("disabled-test"), true);
        QTRY_VERIFY_WITH_TIMEOUT(!manager.remoteMutationRunning() && !manager.loading(), 10000);
        QVERIFY(manager.remoteMutationError().isEmpty());
        QVERIFY(manager.isRemoteEnabled(QStringLiteral("user"), QStringLiteral("disabled-test")));

        manager.setRemoteEnabled(QStringLiteral("user"), QStringLiteral("disabled-test"), false);
        QTRY_VERIFY_WITH_TIMEOUT(!manager.remoteMutationRunning() && !manager.loading(), 10000);
        QVERIFY(manager.remoteMutationError().isEmpty());
        QVERIFY(!manager.isRemoteEnabled(QStringLiteral("user"), QStringLiteral("disabled-test")));
    }

    void rejectsUnsafeRequests()
    {
        FakeCoordinator coordinator;
        FlatpakManager manager(m_program, nullptr);
        manager.setTransactionManager(&coordinator);
        readInventory(manager);
        readCatalog(manager);
        manager.install(QStringLiteral("user"), QStringLiteral("flathub"), QStringLiteral("../unsafe"));
        QVERIFY(!QFile::exists(m_journal));
        manager.install(QStringLiteral("system"), QStringLiteral("flathub"), QStringLiteral("app.test.Test"));
        manager.update(QStringLiteral("user"), QStringLiteral("app.test.Test"));
        QVERIFY(!QFile::exists(m_journal));
        QVERIFY(!QFile::exists(m_state));
    }

    void successfulInstallClearsJournalOnlyAfterRead()
    {
        FakeCoordinator coordinator;
        FlatpakManager manager(m_program, nullptr);
        manager.setTransactionManager(&coordinator);
        readInventory(manager);
        readCatalog(manager);
        manager.install(QStringLiteral("user"), QStringLiteral("flathub"), QStringLiteral("app.test.Test"));
        QTRY_VERIFY_WITH_TIMEOUT(!manager.busy() && !manager.loading(), 10000);
        QVERIFY(QFile::exists(m_state));
        QVERIFY(manager.isInstalled(QStringLiteral("user"), QStringLiteral("app.test.Test")));
        QVERIFY(!manager.outcomeUnknown());
        QVERIFY(!QFile::exists(m_journal));
        QVERIFY(!coordinator.occupied);
    }

    void installProgressIsMonotoneAndGrowsDuringInstall()
    {
        // flatpak yüzdeyi yalnız terminale çizer; kurulum sürerken yüzde artmalı,
        // geri gitmemeli ve adımlar arası (1/2 -> 2/2) sıfırlanmamalı.
        qputenv("RO_STORE_TEST_MODE", "pty-progress");
        FakeCoordinator coordinator;
        FlatpakManager manager(m_program, nullptr);
        manager.setTransactionManager(&coordinator);
        readInventory(manager);
        readCatalog(manager);
        QList<int> seen;
        connect(&manager, &FlatpakManager::changed, &manager, [&]() {
            if (manager.busy() && manager.progressAvailable())
                seen << manager.operationProgress();
        });
        manager.install(QStringLiteral("user"), QStringLiteral("flathub"), QStringLiteral("app.test.Test"));
        QTRY_VERIFY_WITH_TIMEOUT(!manager.busy() && !manager.loading() && !manager.verifying(), 15000);
        qputenv("RO_STORE_TEST_MODE", "normal");
        QVERIFY2(!manager.outcomeUnknown(), qPrintable(manager.operationLog()));
        QVERIFY2(seen.size() >= 4, qPrintable(QStringLiteral("az örnek: %1").arg(seen.size())));
        int last = -1;
        for (int value : std::as_const(seen)) {
            QVERIFY2(value >= last, qPrintable(QStringLiteral("ilerleme geriledi %1 -> %2").arg(last).arg(value)));
            QVERIFY(value <= 99);
            last = value;
        }
        QVERIFY2(seen.last() >= 80, qPrintable(QStringLiteral("son kurulum yüzdesi %1").arg(seen.last())));
        QCOMPARE(manager.operationProgress(), 100);
        // Plan tablosundaki boyutlar (90 MB + 10 MB) adım ağırlığıdır: 1. adım bitince ~%90.
        bool nearNinety = false;
        for (int value : std::as_const(seen))
            nearNinety = nearNinety || (value >= 88 && value <= 92);
        QVERIFY2(nearNinety, "adım ağırlığı indirme boyutuna göre uygulanmadı");
        // Günlük kaçış dizisi ya da ilerleme karesi çöpü içermemeli, ama boş da olmamalı.
        QVERIFY(!manager.operationLog().contains(QChar(0x1b)));
        QVERIFY2(manager.operationLog().contains(QStringLiteral("Installing 2/2")), qPrintable(manager.operationLog()));
    }

    // QA modunda hiçbir değişiklik işlemi başlamaz (merkezi kapı); mod kapanınca normale döner.
    void qaModeBlocksMutations()
    {
        FakeCoordinator coordinator;
        FlatpakManager manager(m_program, nullptr);
        manager.setTransactionManager(&coordinator);
        readInventory(manager);
        readCatalog(manager);
        QString shown;
        QaMode::setBlockedHandler([&shown](const QString &message) { shown = message; });
        QaMode::setEnabled(true);
        manager.install(QStringLiteral("user"), QStringLiteral("flathub"), QStringLiteral("app.test.Test"));
        QaMode::setEnabled(false);
        QaMode::setBlockedHandler({});
        QVERIFY(!manager.busy());
        QVERIFY(!QFile::exists(m_state));
        QVERIFY(!QFile::exists(m_journal));
        QCOMPARE(shown, QStringLiteral("QA modu: işlem devre dışı"));
        // Mod kapalıyken aynı istek çalışır.
        manager.install(QStringLiteral("user"), QStringLiteral("flathub"), QStringLiteral("app.test.Test"));
        QTRY_VERIFY_WITH_TIMEOUT(!manager.busy() && !manager.loading() && !manager.verifying(), 15000);
        QVERIFY(QFile::exists(m_state));
    }

    // Türkçe yerelde flatpak "Kuruluyor i/N…" yazar; ayrıştırıcı yerelden bağımsız olmalı.
    void turkishProgressFramesAreParsed()
    {
        qputenv("RO_STORE_TEST_MODE", "pty-turkish-always");
        FakeCoordinator coordinator;
        FlatpakManager manager(m_program, nullptr);
        manager.setTransactionManager(&coordinator);
        readInventory(manager);
        readCatalog(manager);
        QList<int> seen;
        connect(&manager, &FlatpakManager::changed, &manager, [&]() {
            if (manager.busy() && manager.progressAvailable())
                seen << manager.operationProgress();
        });
        manager.install(QStringLiteral("user"), QStringLiteral("flathub"), QStringLiteral("app.test.Test"));
        QTRY_VERIFY_WITH_TIMEOUT(!manager.busy() && !manager.loading() && !manager.verifying(), 15000);
        QVERIFY2(!manager.outcomeUnknown(), qPrintable(manager.operationLog()));
        QVERIFY2(seen.size() >= 4, qPrintable(QStringLiteral("az örnek: %1").arg(seen.size())));
        int last = -1;
        bool nearNinety = false;
        for (int value : std::as_const(seen)) {
            QVERIFY2(value >= last, qPrintable(QStringLiteral("ilerleme geriledi %1 -> %2").arg(last).arg(value)));
            last = value;
            nearNinety = nearNinety || (value >= 88 && value <= 92);
        }
        QVERIFY2(seen.last() >= 80, qPrintable(QStringLiteral("son yüzde %1").arg(seen.last())));
        QVERIFY2(nearNinety, "Türkçe plan tablosundaki boyutlar (virgüllü) ağırlık olmadı");
        QVERIFY(manager.operationLog().contains(QStringLiteral("Kuruluyor 2/2")));
    }

    // Yönetici LC_ALL=C verir, stdin'i /dev/null yapar, tam ref kullanır ve
    // --noninteractive'i pty kipinde çıkarır.
    void installUsesCLocaleNullStdinAndFullRef()
    {
        const QString argsLog = m_directory.path() + QStringLiteral("/args.log");
        QFile::remove(argsLog);
        qputenv("RO_STORE_TEST_ARGS_LOG", argsLog.toUtf8());
        qputenv("RO_STORE_TEST_MODE", "pty-turkish");   // yerel C değilse Türkçe yazar
        FakeCoordinator coordinator;
        FlatpakManager manager(m_program, nullptr);
        manager.setTransactionManager(&coordinator);
        readInventory(manager);
        readCatalog(manager);
        manager.install(QStringLiteral("user"), QStringLiteral("flathub"), QStringLiteral("app.test.Test"));
        QTRY_VERIFY_WITH_TIMEOUT(!manager.busy() && !manager.loading() && !manager.verifying(), 15000);
        qunsetenv("RO_STORE_TEST_ARGS_LOG");
        QVERIFY2(!manager.outcomeUnknown(), qPrintable(manager.operationLog()));
        QFile log(argsLog);
        QVERIFY(log.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(log.readAll());
        QVERIFY2(text.contains(QStringLiteral("app/app.test.Test//stable")), qPrintable(text));
        QVERIFY2(!text.contains(QStringLiteral("--noninteractive")), qPrintable(text));
        QVERIFY2(text.contains(QStringLiteral("LC_ALL=C LANGUAGE=C stdin_tty=False stdout_tty=True")), qPrintable(text));
        QVERIFY(manager.operationLog().contains(QStringLiteral("Installing 2/2")));
    }

    // flatpak soru ya da parola isterse süreç sonsuza dek takılmaz.
    void interactivePromptAbortsInstall_data()
    {
        QTest::addColumn<QByteArray>("mode");
        QTest::newRow("coklu-eslesme") << QByteArray("prompt-hang");
        QTest::newRow("parola") << QByteArray("password-hang");
    }

    void interactivePromptAbortsInstall()
    {
        QFETCH(QByteArray, mode);
        qputenv("RO_STORE_TEST_MODE", mode);
        FakeCoordinator coordinator;
        FlatpakManager manager(m_program, nullptr);
        manager.setTransactionManager(&coordinator);
        readInventory(manager);
        readCatalog(manager);
        manager.install(QStringLiteral("user"), QStringLiteral("flathub"), QStringLiteral("app.test.Test"));
        QVERIFY(manager.busy());
        QTRY_VERIFY_WITH_TIMEOUT(!manager.busy() && !manager.loading() && !manager.verifying(), 15000);
        QVERIFY(manager.outcomeUnknown());
        QVERIFY2(manager.operationLog().contains(QStringLiteral("etkileşimli")), qPrintable(manager.operationLog()));
        QVERIFY(QFile::exists(m_journal));
        QVERIFY(!QFile::exists(m_state));
        QVERIFY(!coordinator.occupied);
    }

    void silentHangIsStoppedBySafetyTimeout()
    {
        qputenv("RO_STORE_TEST_MODE", "silent-hang");
        FakeCoordinator coordinator;
        FlatpakManager manager(m_program, nullptr);
        manager.setTransactionManager(&coordinator);
        manager.setMutationTimeoutMs(1000);
        readInventory(manager);
        readCatalog(manager);
        manager.install(QStringLiteral("user"), QStringLiteral("flathub"), QStringLiteral("app.test.Test"));
        QTRY_VERIFY_WITH_TIMEOUT(!manager.busy() && !manager.loading() && !manager.verifying(), 15000);
        QVERIFY(manager.outcomeUnknown());
        QVERIFY2(manager.operationLog().contains(QStringLiteral("zaman aşımı")), qPrintable(manager.operationLog()));
        QVERIFY(QFile::exists(m_journal));
    }

    void failureKeepsJournalUntilReviewed()
    {
        FakeCoordinator coordinator;
        FlatpakManager manager(m_program, nullptr);
        manager.setTransactionManager(&coordinator);
        readInventory(manager);
        readCatalog(manager);
        qputenv("RO_STORE_TEST_MODE", "mutation-fail");
        manager.install(QStringLiteral("user"), QStringLiteral("flathub"), QStringLiteral("app.test.Test"));
        QTRY_VERIFY_WITH_TIMEOUT(!manager.busy() && !manager.loading(), 10000);
        QVERIFY(manager.outcomeUnknown());
        QVERIFY(QFile::exists(m_journal));
        QVERIFY(!QFile::exists(m_state));
        QVERIFY(!coordinator.occupied);
        manager.acknowledgeRecovery();
        QVERIFY(!QFile::exists(m_journal));
    }

    void failedVerificationKeepsJournal()
    {
        FakeCoordinator coordinator;
        FlatpakManager manager(m_program, nullptr);
        manager.setTransactionManager(&coordinator);
        readInventory(manager);
        readCatalog(manager);
        qputenv("RO_STORE_TEST_MODE", "read-fail-after-install");
        manager.install(QStringLiteral("user"), QStringLiteral("flathub"), QStringLiteral("app.test.Test"));
        QTRY_VERIFY_WITH_TIMEOUT(!manager.busy() && !manager.loading(), 10000);
        QVERIFY(QFile::exists(m_state));
        QVERIFY(manager.outcomeUnknown());
        QVERIFY(!manager.recoveryChecked());
        QVERIFY(QFile::exists(m_journal));
        manager.acknowledgeRecovery();
        QVERIFY(QFile::exists(m_journal));
        qputenv("RO_STORE_TEST_MODE", "normal");
        manager.checkRecovery();
        QTRY_VERIFY_WITH_TIMEOUT(!manager.loading(), 10000);
        QVERIFY(manager.recoveryChecked());
        manager.acknowledgeRecovery();
        QVERIFY(!QFile::exists(m_journal));
    }

    void lockAndExistingJournalFailClosed()
    {
        FakeCoordinator coordinator;
        FlatpakManager manager(m_program, nullptr);
        manager.setTransactionManager(&coordinator);
        readInventory(manager);
        readCatalog(manager);
        coordinator.occupied = true;
        manager.install(QStringLiteral("user"), QStringLiteral("flathub"), QStringLiteral("app.test.Test"));
        QVERIFY(!QFile::exists(m_journal));
        coordinator.occupied = false;
        writeFile(m_journal, "broken journal");
        manager.install(QStringLiteral("user"), QStringLiteral("flathub"), QStringLiteral("app.test.Test"));
        QVERIFY(QFile::exists(m_journal));
        QVERIFY(!QFile::exists(m_state));
    }

    void externalFailuresKeepRecoveryRecord_data()
    {
        QTest::addColumn<QByteArray>("mode");
        QTest::newRow("disk-full") << QByteArray("disk-full");
        QTest::newRow("process-crash") << QByteArray("crash");
    }

    void externalFailuresKeepRecoveryRecord()
    {
        QFETCH(QByteArray, mode);
        FakeCoordinator coordinator;
        FlatpakManager manager(m_program, nullptr);
        manager.setTransactionManager(&coordinator);
        readInventory(manager);
        readCatalog(manager);
        qputenv("RO_STORE_TEST_MODE", mode);
        manager.install(QStringLiteral("user"), QStringLiteral("flathub"), QStringLiteral("app.test.Test"));
        QTRY_VERIFY_WITH_TIMEOUT(!manager.busy() && !manager.loading(), 10000);
        QVERIFY(manager.outcomeUnknown());
        QVERIFY(QFile::exists(m_journal));
        QVERIFY(!QFile::exists(m_state));
        QVERIFY(!coordinator.occupied);
    }

    void parallelInstancesDoNotBothMutate()
    {
        FakeCoordinator firstCoordinator;
        FakeCoordinator secondCoordinator;
        FlatpakManager first(m_program, nullptr);
        FlatpakManager second(m_program, nullptr);
        first.setTransactionManager(&firstCoordinator);
        second.setTransactionManager(&secondCoordinator);
        readInventory(first);
        readCatalog(first);
        readInventory(second);
        readCatalog(second);
        qputenv("RO_STORE_TEST_MODE", "slow-install");
        first.install(QStringLiteral("user"), QStringLiteral("flathub"), QStringLiteral("app.test.Test"));
        QVERIFY(first.busy());
        second.install(QStringLiteral("user"), QStringLiteral("flathub"), QStringLiteral("app.test.Test"));
        QVERIFY(!second.busy());
        QVERIFY(!secondCoordinator.occupied);
        QTRY_VERIFY_WITH_TIMEOUT(!first.busy() && !first.loading(), 10000);
        QVERIFY(QFile::exists(m_state));
        QVERIFY(!QFile::exists(m_journal));
    }

    void readsPermissionsBeforeInstallation()
    {
        FlatpakManager manager(m_program, nullptr);
        readInventory(manager);
        readCatalog(manager);
        manager.requestPermissions(QStringLiteral("user"), QStringLiteral("flathub"),
                                   QStringLiteral("app.test.Test"));
        QTRY_COMPARE_WITH_TIMEOUT(manager.permissionInfo(QStringLiteral("app.test.Test"))
                                      .value(QStringLiteral("status")).toString(),
                                  QStringLiteral("ready"), 10000);
        QVERIFY(manager.permissionInfo(QStringLiteral("app.test.Test"))
                    .value(QStringLiteral("text")).toString().contains(QStringLiteral("shared=network")));
        manager.requestPermissions(QStringLiteral("system"), QStringLiteral("flathub"),
                                   QStringLiteral("app.test.Test"));
        QVERIFY(!QFile::exists(m_journal));
    }

    void permissionReadCanBeRetried()
    {
        FlatpakManager manager(m_program, nullptr);
        readInventory(manager);
        readCatalog(manager);
        qputenv("RO_STORE_TEST_MODE", "permission-fail");
        manager.requestPermissions(QStringLiteral("user"), QStringLiteral("flathub"),
                                   QStringLiteral("app.test.Test"));
        QTRY_COMPARE_WITH_TIMEOUT(manager.permissionInfo(QStringLiteral("app.test.Test"))
                                      .value(QStringLiteral("status")).toString(),
                                  QStringLiteral("error"), 10000);
        qputenv("RO_STORE_TEST_MODE", "normal");
        manager.requestPermissions(QStringLiteral("user"), QStringLiteral("flathub"),
                                   QStringLiteral("app.test.Test"));
        QTRY_COMPARE_WITH_TIMEOUT(manager.permissionInfo(QStringLiteral("app.test.Test"))
                                      .value(QStringLiteral("status")).toString(),
                                  QStringLiteral("ready"), 10000);
    }

    void closingDuringPermissionReadIsSafe()
    {
        auto *manager = new FlatpakManager(m_program, nullptr);
        readInventory(*manager);
        readCatalog(*manager);
        qputenv("RO_STORE_TEST_MODE", "permission-slow");
        manager->requestPermissions(QStringLiteral("user"), QStringLiteral("flathub"),
                                    QStringLiteral("app.test.Test"));
        QCOMPARE(manager->permissionInfo(QStringLiteral("app.test.Test"))
                     .value(QStringLiteral("status")).toString(), QStringLiteral("loading"));
        delete manager;
        QVERIFY(!QFile::exists(m_journal));
    }
};
