// ro-store-firstboot: Plasma Setup'ın Tercihler sayfasında seçilen uygulamaları Bitir'den
// sonra kuran root servisi (ro-store-firstboot.service). Ayrıntı FirstbootInstaller.h'de.

#include "firstboot/FirstbootInstaller.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDebug>

#include <unistd.h>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("ro-store-firstboot"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Ro-Store ilk açılış uygulama kurulumu"));
    parser.addHelpOption();
    const QCommandLineOption dryRun(QStringLiteral("dry-run"),
        QStringLiteral("Sorgular ve dnf çözümü gerçek; hiçbir paket kurulmaz ya da kaldırılmaz."));
    const QCommandLineOption catalog(QStringLiteral("catalog"), QStringLiteral("Katalog dosyası."),
                                     QStringLiteral("path"), Firstboot::defaultCatalogPath());
    const QCommandLineOption selection(QStringLiteral("selection"), QStringLiteral("Seçim dosyası."),
                                       QStringLiteral("path"), Firstboot::defaultSelectionPath());
    const QCommandLineOption stateDir(QStringLiteral("state-dir"), QStringLiteral("Durum dizini."),
                                      QStringLiteral("path"), Firstboot::defaultStateDir());
    parser.addOptions({dryRun, catalog, selection, stateDir});
    parser.process(app);

    Firstboot::InstallerOptions options;
    options.dryRun = parser.isSet(dryRun);
    options.catalogPath = parser.value(catalog);
    options.selectionPath = parser.value(selection);
    options.stateDir = parser.value(stateDir);

    if (!options.dryRun && ::geteuid() != 0) {
        qCritical().noquote() << "ro-store-firstboot root olarak çalışmalı (denemek için --dry-run).";
        return 1;
    }

    Firstboot::ProcessRunner runner;
    Firstboot::Installer installer(options, runner);
    return installer.run();
}
