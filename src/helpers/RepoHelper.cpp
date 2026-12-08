#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStringList>
#include <QTextStream>

#include <unistd.h>

namespace {

constexpr auto repoSection = "ro-asd-beta";

const QString repoDirectory =
    QStringLiteral("/etc/yum.repos.d");

const QString keyDirectory =
    QStringLiteral("/etc/pki/rpm-gpg");

const QString defaultRepoPath =
    repoDirectory
    + QStringLiteral("/ro-asd.repo");

const QString rpmKeyPath =
    keyDirectory
    + QStringLiteral("/RPM-GPG-KEY-ro-asd");

const QString metadataKeyPath =
    keyDirectory
    + QStringLiteral("/REPODATA-GPG-KEY-ro-asd");


void printError(const QString &message)
{
    QTextStream(stderr)
        << "ro-store-repo-helper: "
        << message
        << '\n';
}


void printInfo(const QString &message)
{
    QTextStream(stdout)
        << "ro-store-repo-helper: "
        << message
        << '\n';
}


QByteArray readResource(
    const QString &resourcePath
)
{
    QFile file(resourcePath);

    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }

    return file.readAll();
}


bool writeSystemFile(
    const QString &path,
    const QByteArray &data,
    QString *error
)
{
    QSaveFile file(path);

    if (!file.open(QIODevice::WriteOnly)) {
        if (error) {
            *error =
                QStringLiteral(
                    "Dosya açılamadı: %1"
                ).arg(path);
        }

        return false;
    }

    if (file.write(data) != data.size()) {
        if (error) {
            *error =
                QStringLiteral(
                    "Dosya tam olarak yazılamadı: %1"
                ).arg(path);
        }

        file.cancelWriting();
        return false;
    }

    if (!file.commit()) {
        if (error) {
            *error =
                QStringLiteral(
                    "Dosya kaydedilemedi: %1"
                ).arg(path);
        }

        return false;
    }

    QFile::setPermissions(
        path,
        QFileDevice::ReadOwner
            | QFileDevice::WriteOwner
            | QFileDevice::ReadGroup
            | QFileDevice::ReadOther
    );

    return true;
}


bool fileContainsRepositorySection(
    const QString &path
)
{
    QFile file(path);

    if (!file.open(
            QIODevice::ReadOnly
            | QIODevice::Text
        )) {
        return false;
    }

    while (!file.atEnd()) {
        const QString line =
            QString::fromUtf8(
                file.readLine()
            ).trimmed();

        if (!line.startsWith('[')
            || !line.endsWith(']')) {
            continue;
        }

        const QString section =
            line.mid(
                1,
                line.size() - 2
            ).trimmed();

        if (section.compare(
                QString::fromLatin1(repoSection),
                Qt::CaseInsensitive
            ) == 0) {
            return true;
        }
    }

    return false;
}


QString findRepositoryFile()
{
    const QDir directory(repoDirectory);

    const QStringList files =
        directory.entryList(
            {
                QStringLiteral("*.repo")
            },
            QDir::Files
        );

    for (const QString &name : files) {
        const QString path =
            directory.filePath(name);

        if (fileContainsRepositorySection(path)) {
            return path;
        }
    }

    return {};
}


bool ensureDirectory(
    const QString &path,
    QString *error
)
{
    QDir directory;

    if (directory.mkpath(path)) {
        return true;
    }

    if (error) {
        *error =
            QStringLiteral(
                "Dizin oluşturulamadı: %1"
            ).arg(path);
    }

    return false;
}


bool installRepository(QString *error)
{
    if (!ensureDirectory(
            repoDirectory,
            error
        )) {
        return false;
    }

    if (!ensureDirectory(
            keyDirectory,
            error
        )) {
        return false;
    }

    const QByteArray rpmKey =
        readResource(
            QStringLiteral(
                ":/repository/"
                "RPM-GPG-KEY-ro-asd"
            )
        );

    const QByteArray metadataKey =
        readResource(
            QStringLiteral(
                ":/repository/"
                "REPODATA-GPG-KEY-ro-asd"
            )
        );

    const QByteArray repoData =
        readResource(
            QStringLiteral(
                ":/repository/ro-asd.repo"
            )
        );

    if (rpmKey.isEmpty()
        || metadataKey.isEmpty()
        || repoData.isEmpty()) {

        if (error) {
            *error =
                QStringLiteral(
                    "Gömülü repository dosyaları okunamadı."
                );
        }

        return false;
    }

    if (!writeSystemFile(
            rpmKeyPath,
            rpmKey,
            error
        )) {
        return false;
    }

    if (!writeSystemFile(
            metadataKeyPath,
            metadataKey,
            error
        )) {
        return false;
    }

    // Aynı repo başka bir .repo dosyasında zaten
    // tanımlıysa ikinci bir tanım oluşturmayalım.
    if (findRepositoryFile().isEmpty()) {
        if (!writeSystemFile(
                defaultRepoPath,
                repoData,
                error
            )) {
            return false;
        }
    }

    return true;
}


bool enableRepository(QString *error)
{
    // Önce gerçekten ro-asd-beta tanımının sistemde
    // bulunduğunu doğrula.
    if (findRepositoryFile().isEmpty()) {
        if (error) {
            *error =
                QStringLiteral(
                    "ro-asd-beta repository tanımı bulunamadı."
                );
        }

        return false;
    }

    const QString dnf5Path =
        QStringLiteral("/usr/bin/dnf5");

    if (!QFileInfo::exists(dnf5Path)) {
        if (error) {
            *error =
                QStringLiteral(
                    "DNF5 sistemde bulunamadı."
                );
        }

        return false;
    }

    QProcess process;

    process.setProgram(
        dnf5Path
    );

    // Shell kullanılmaz ve kullanıcıdan hiçbir argüman
    // alınmaz. Repository kimliği sabittir.
    process.setArguments(
        {
            QStringLiteral("config-manager"),
            QStringLiteral("setopt"),
            QStringLiteral(
                "ro-asd-beta.enabled=1"
            )
        }
    );

    process.start();

    if (!process.waitForStarted(5000)) {
        if (error) {
            *error =
                QStringLiteral(
                    "DNF5 repository etkinleştirme "
                    "işlemi başlatılamadı."
                );
        }

        return false;
    }

    if (!process.waitForFinished(30000)) {
        process.kill();
        process.waitForFinished();

        if (error) {
            *error =
                QStringLiteral(
                    "DNF5 repository etkinleştirme "
                    "işlemi zaman aşımına uğradı."
                );
        }

        return false;
    }

    if (process.exitStatus()
            == QProcess::NormalExit
        && process.exitCode() == 0) {

        return true;
    }

    QString processError =
        QString::fromUtf8(
            process.readAllStandardError()
        ).trimmed();

    if (processError.isEmpty()) {
        processError =
            QString::fromUtf8(
                process.readAllStandardOutput()
            ).trimmed();
    }

    if (processError.isEmpty()) {
        processError =
            QStringLiteral(
                "DNF5 repository etkinleştirme "
                "işlemi başarısız oldu."
            );
    }

    if (error) {
        *error = processError;
    }

    return false;
}

bool setSystemRepositoryEnabled(const QString &repoId, bool enabled, QString *error)
{
    static const QRegularExpression safeId(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9_.:-]{0,127}$"));
    if (!safeId.match(repoId).hasMatch()) {
        if (error) *error = QStringLiteral("Depo kimliği geçersiz.");
        return false;
    }
    if (repoId == QStringLiteral("fedora") || repoId == QStringLiteral("updates")) {
        if (error) *error = QStringLiteral("Fedora temel depolarının durumu değiştirilemez.");
        return false;
    }

    auto query = [&repoId](bool *found, bool *isEnabled, QString *queryError) {
        QProcess process;
        process.setProgram(QStringLiteral("/usr/bin/dnf5"));
        process.setArguments({QStringLiteral("repo"), QStringLiteral("list"), QStringLiteral("--all"),
                              QStringLiteral("--json"), repoId});
        process.setStandardInputFile(QProcess::nullDevice());
        process.start();
        if (!process.waitForStarted(5000) || !process.waitForFinished(20000)
            || process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
            if (queryError) *queryError = QString::fromUtf8(process.readAllStandardError()).trimmed();
            return false;
        }
        QJsonParseError parseError;
        const QJsonDocument doc = QJsonDocument::fromJson(process.readAllStandardOutput(), &parseError);
        if (parseError.error != QJsonParseError::NoError || !doc.isArray()) {
            if (queryError) *queryError = QStringLiteral("DNF5 depo listesi doğrulanamadı.");
            return false;
        }
        *found = false;
        for (const QJsonValue &entry : doc.array()) {
            const QJsonObject object = entry.toObject();
            if (object.value(QStringLiteral("id")).toString() != repoId) continue;
            if (!object.value(QStringLiteral("is_enabled")).isBool()) return false;
            *found = true;
            *isEnabled = object.value(QStringLiteral("is_enabled")).toBool();
            return true;
        }
        return true;
    };

    bool found = false;
    bool current = false;
    if (!query(&found, &current, error)) return false;
    if (!found) {
        if (error) *error = QStringLiteral("Seçilen depo DNF5 yapılandırmasında bulunamadı.");
        return false;
    }
    if (current == enabled) return true;

    QProcess process;
    process.setProgram(QStringLiteral("/usr/bin/dnf5"));
    process.setArguments({QStringLiteral("config-manager"),
                          enabled ? QStringLiteral("enable") : QStringLiteral("disable"), repoId});
    process.setStandardInputFile(QProcess::nullDevice());
    process.start();
    if (!process.waitForStarted(5000) || !process.waitForFinished(30000)
        || process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        QString message = QString::fromUtf8(process.readAllStandardError()).trimmed();
        if (message.isEmpty()) message = QStringLiteral("DNF5 depo ayarını değiştiremedi.");
        if (error) *error = message.left(500);
        return false;
    }
    found = false;
    current = !enabled;
    if (!query(&found, &current, error) || !found || current != enabled) {
        if (error && error->isEmpty()) *error = QStringLiteral("DNF5 değişikliği doğrulanamadı.");
        return false;
    }
    return true;
}

bool setSystemFlatpakRemoteEnabled(const QString &remote, bool enabled, QString *error)
{
    static const QRegularExpression safeName(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9_.-]{0,127}$"));
    if (!safeName.match(remote).hasMatch()) {
        if (error) *error = QStringLiteral("Flatpak kaynak adı geçersiz.");
        return false;
    }
    if (remote == QStringLiteral("fedora")) {
        if (error) *error = QStringLiteral("Fedora sistem bileşenleri kaynağı kapatılamaz.");
        return false;
    }
    auto query = [&remote](bool *found, bool *isEnabled, QString *queryError) {
        QProcess process;
        process.setProgram(QStringLiteral("/usr/bin/flatpak"));
        process.setArguments({QStringLiteral("remotes"), QStringLiteral("--json"),
                              QStringLiteral("--show-disabled"), QStringLiteral("--system")});
        process.setStandardInputFile(QProcess::nullDevice());
        process.start();
        if (!process.waitForStarted(5000) || !process.waitForFinished(20000)
            || process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
            if (queryError) *queryError = QString::fromUtf8(process.readAllStandardError()).trimmed();
            return false;
        }
        QJsonParseError parseError;
        const QJsonDocument doc = QJsonDocument::fromJson(process.readAllStandardOutput(), &parseError);
        if (parseError.error != QJsonParseError::NoError || !doc.isArray()) {
            if (queryError) *queryError = QStringLiteral("Flatpak sistem kaynakları doğrulanamadı.");
            return false;
        }
        *found = false;
        for (const QJsonValue &entry : doc.array()) {
            const QJsonObject object = entry.toObject();
            if (object.value(QStringLiteral("name")).toString() != remote) continue;
            *found = true;
            *isEnabled = !object.value(QStringLiteral("options")).toString()
                .split(QLatin1Char(','), Qt::SkipEmptyParts).contains(QStringLiteral("disabled"));
            return true;
        }
        return true;
    };
    bool found = false;
    bool current = false;
    if (!query(&found, &current, error)) return false;
    if (!found) {
        if (error) *error = QStringLiteral("Flatpak sistem kaynağı bulunamadı.");
        return false;
    }
    if (current == enabled) return true;
    QProcess process;
    process.setProgram(QStringLiteral("/usr/bin/flatpak"));
    process.setArguments({QStringLiteral("--system"), QStringLiteral("remote-modify"),
                          enabled ? QStringLiteral("--enable") : QStringLiteral("--disable"), remote});
    process.setStandardInputFile(QProcess::nullDevice());
    process.start();
    if (!process.waitForStarted(5000) || !process.waitForFinished(30000)
        || process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        QString message = QString::fromUtf8(process.readAllStandardError()).trimmed();
        if (message.isEmpty()) message = QStringLiteral("Flatpak sistem kaynağı değiştirilemedi.");
        if (error) *error = message.left(500);
        return false;
    }
    found = false;
    current = !enabled;
    if (!query(&found, &current, error) || !found || current != enabled) {
        if (error && error->isEmpty()) *error = QStringLiteral("Flatpak kaynak değişikliği doğrulanamadı.");
        return false;
    }
    return true;
}


void printUsage()
{
    QTextStream(stdout)
        << "Usage:\n"
        << "  ro-store-repo-helper --install\n"
        << "  ro-store-repo-helper --enable\n"
        << "  ro-store-repo-helper --set-repository ID --enable|--disable\n"
        << "  ro-store-repo-helper --set-flatpak-remote system NAME --enable|--disable\n";
}

}


int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    const QStringList arguments =
        app.arguments();

    if (arguments.contains(
            QStringLiteral("--help")
        )
        || (arguments.size() != 2 && arguments.size() != 4 && arguments.size() != 5)) {

        printUsage();

        return arguments.size() == 2
            ? EXIT_SUCCESS
            : EXIT_FAILURE;
    }

    if (geteuid() != 0) {
        printError(
            QStringLiteral(
                "Bu işlem yönetici yetkisi gerektiriyor."
            )
        );

        return EXIT_FAILURE;
    }

    QString error;

    if (arguments.size() == 5
        && arguments.at(1) == QStringLiteral("--set-flatpak-remote")
        && arguments.at(2) == QStringLiteral("system")
        && (arguments.at(4) == QStringLiteral("--enable")
            || arguments.at(4) == QStringLiteral("--disable"))) {
        const bool enabled = arguments.at(4) == QStringLiteral("--enable");
        if (!setSystemFlatpakRemoteEnabled(arguments.at(3), enabled, &error)) {
            printError(error);
            return EXIT_FAILURE;
        }
        printInfo(QStringLiteral("Flatpak sistem kaynağı %1.")
            .arg(enabled ? QStringLiteral("etkinleştirildi") : QStringLiteral("devre dışı bırakıldı")));
        return EXIT_SUCCESS;
    }

    if (arguments.size() == 4
        && arguments.at(1) == QStringLiteral("--set-repository")
        && (arguments.at(3) == QStringLiteral("--enable")
            || arguments.at(3) == QStringLiteral("--disable"))) {
        const bool enabled = arguments.at(3) == QStringLiteral("--enable");
        if (!setSystemRepositoryEnabled(arguments.at(2), enabled, &error)) {
            printError(error);
            return EXIT_FAILURE;
        }
        printInfo(QStringLiteral("%1 deposu %2.").arg(arguments.at(2),
            enabled ? QStringLiteral("etkinleştirildi") : QStringLiteral("devre dışı bırakıldı")));
        return EXIT_SUCCESS;
    }

    if (arguments.at(1)
        == QStringLiteral("--install")) {

        if (!installRepository(&error)) {
            printError(error);
            return EXIT_FAILURE;
        }

        printInfo(
            QStringLiteral(
                "Ro-ASD repository dosyaları kuruldu."
            )
        );

        return EXIT_SUCCESS;
    }

    if (arguments.at(1)
        == QStringLiteral("--enable")) {

        if (!enableRepository(&error)) {
            printError(error);
            return EXIT_FAILURE;
        }

        printInfo(
            QStringLiteral(
                "Ro-ASD beta repository etkinleştirildi."
            )
        );

        return EXIT_SUCCESS;
    }

    printError(
        QStringLiteral(
            "Geçersiz işlem."
        )
    );

    printUsage();
    return EXIT_FAILURE;
}
