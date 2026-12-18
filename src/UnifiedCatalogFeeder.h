#pragma once

#include <QObject>
#include <QPointer>
#include <QHash>
#include <QTimer>

#include "CatalogModel.h"
#include "FedoraPackageModel.h"
#include "InstalledRpmModel.h"
#include "UnifiedCatalogModel.h"
#include "flatpak/FlatpakManager.h"

// Var olan kaynakları (Ro-ASD kataloğu, Fedora AppStream, Flathub, kurulu listeler)
// UnifiedCatalogModel'e besler. Kaynak sınıflarına dokunmadan yalnız genel API'lerini
// okur; değişiklikleri kısa bir gecikmeyle birleştirir (art arda sinyallerde tek kurulum).
class UnifiedCatalogFeeder : public QObject
{
    Q_OBJECT
    Q_PROPERTY(UnifiedCatalogModel *target READ target WRITE setTarget NOTIFY targetChanged)
    Q_PROPERTY(CatalogModel *roAsd READ roAsd WRITE setRoAsd NOTIFY roAsdChanged)
    Q_PROPERTY(FedoraPackageModel *fedora READ fedora WRITE setFedora NOTIFY fedoraChanged)
    Q_PROPERTY(FlatpakManager *flatpak READ flatpak WRITE setFlatpak NOTIFY flatpakChanged)
    // QA: gerçek kaynaklar yerine sahte katalog (yalnız --qa-fake-catalog bayrağıyla).
    Q_PROPERTY(bool qaSample READ qaSample WRITE setQaSample NOTIFY qaSampleChanged)
    // QA: kaynaklar boş döner (boş/hata durumu önizlemesi).
    Q_PROPERTY(bool qaEmpty READ qaEmpty WRITE setQaEmpty NOTIFY qaEmptyChanged)
    Q_PROPERTY(InstalledRpmModel *installedRpm READ installedRpm WRITE setInstalledRpm NOTIFY installedRpmChanged)

public:
    explicit UnifiedCatalogFeeder(QObject *parent = nullptr);
    ~UnifiedCatalogFeeder() override;

    UnifiedCatalogModel *target() const { return m_target; }
    void setTarget(UnifiedCatalogModel *model);
    CatalogModel *roAsd() const { return m_roAsd; }
    void setRoAsd(CatalogModel *model);
    FedoraPackageModel *fedora() const { return m_fedora; }
    void setFedora(FedoraPackageModel *model);
    FlatpakManager *flatpak() const { return m_flatpak; }
    void setFlatpak(FlatpakManager *manager);
    InstalledRpmModel *installedRpm() const { return m_installedRpm; }
    void setInstalledRpm(InstalledRpmModel *model);
    bool qaSample() const { return m_qaSample; }
    void setQaSample(bool value);
    bool qaEmpty() const { return m_qaEmpty; }
    void setQaEmpty(bool value);

signals:
    void targetChanged();
    void roAsdChanged();
    void fedoraChanged();
    void flatpakChanged();
    void installedRpmChanged();
    void qaSampleChanged();
    void qaEmptyChanged();

private:
    void schedule(bool roAsd, bool fedora, bool flathub, bool installed);
    void flush();
    void syncRoAsd();
    void syncFedora();
    void syncFlathub();
    void syncInstalled();
    void requestFlathubCatalog();
    // Flathub AppStream verisi: yoksa ya da bir günden eskiyse tazeletir, sonra okur.
    void ensureFlathubMetadata();
    void loadFlathubMetadata();
    struct FlathubMeta {
        QString name;
        QString summary;
        QString description;
        QString developer;
        QString iconUrl;
        QStringList categories;
        int screenshotCount = 0;
        bool openSource = false;
    };
    QHash<QString, FlathubMeta> m_flathubMeta;
    QString m_flathubMetaFile;          // okunan AppStream dosyası (değişirse yeniden okunur)
    bool m_flathubMetaLoading = false;
    bool m_appstreamRefreshRequested = false;
    void loadQaSample();

    QPointer<UnifiedCatalogModel> m_target;
    QPointer<CatalogModel> m_roAsd;
    QPointer<FedoraPackageModel> m_fedora;
    QPointer<FlatpakManager> m_flatpak;
    QPointer<InstalledRpmModel> m_installedRpm;
    QTimer m_timer;
    bool m_dirtyRoAsd = false;
    bool m_dirtyFedora = false;
    bool m_dirtyFlathub = false;
    bool m_dirtyInstalled = false;
    bool m_flathubRequested = false;
    bool m_qaSample = false;
    bool m_qaEmpty = false;
    int m_lastFlatpakCatalogSize = -1;
    int m_lastFlatpakInstalledSize = -1;
};
