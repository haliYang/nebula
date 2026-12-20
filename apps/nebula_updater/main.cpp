#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QStringList>
#include <QTemporaryDir>
#include <QVector>

#include <windows.h>

namespace {
struct Arguments {
    qint64 waitPid = 0;
    QString archive;
    QString installDirectory;
    QString restartExecutable;
    QString expectedVersion;
    QString sha256;
    QString backupDirectory;
    QStringList restartArguments;
    bool noRestart = false;
    bool silent = false;
};

struct ManifestEntry {
    QString path;
    QString sha256;
    qint64 size = 0;
};

struct Manifest {
    QString version;
    QString entrypoint;
    QVector<ManifestEntry> entries;
};

QString g_logPath;
bool g_silent = false;

void writeLog(const QString& message)
{
    if (g_logPath.isEmpty()) {
        return;
    }
    QDir().mkpath(QFileInfo(g_logPath).absolutePath());
    QFile file(g_logPath);
    if (!file.open(QIODevice::WriteOnly
                   | QIODevice::Append
                   | QIODevice::Text)) {
        return;
    }
    file.write(
        QDateTime::currentDateTime().toString(
            Qt::ISODateWithMs).toUtf8());
    file.write("  ");
    file.write(message.toUtf8());
    file.write("\r\n");
}

void showMessage(const QString& message, bool error)
{
    writeLog(message);
    if (g_silent) {
        return;
    }
    MessageBoxW(
        nullptr,
        reinterpret_cast<LPCWSTR>(message.utf16()),
        error ? L"Nebula 更新失败" : L"Nebula 更新",
        MB_OK | (error ? MB_ICONERROR : MB_ICONINFORMATION));
}

bool parseArguments(
    const QStringList& values, Arguments* result, QString* error)
{
    for (int index = 1; index < values.size(); ++index) {
        const QString option = values.at(index);
        if (option == QStringLiteral("--restart-arg")) {
            if (++index >= values.size()) {
                *error = QStringLiteral("Missing restart argument.");
                return false;
            }
            result->restartArguments.append(values.at(index));
            continue;
        }
        if (option == QStringLiteral("--no-restart")) {
            result->noRestart = true;
            continue;
        }
        if (option == QStringLiteral("--silent")) {
            result->silent = true;
            continue;
        }
        if (++index >= values.size()) {
            *error = QStringLiteral("Missing value for %1.").arg(option);
            return false;
        }
        const QString value = values.at(index);
        if (option == QStringLiteral("--wait-pid")) {
            bool ok = false;
            result->waitPid = value.toLongLong(&ok);
            if (!ok || result->waitPid <= 0) {
                *error = QStringLiteral("Invalid process ID.");
                return false;
            }
        } else if (option == QStringLiteral("--archive")) {
            result->archive = value;
        } else if (option == QStringLiteral("--install-dir")) {
            result->installDirectory = value;
        } else if (option == QStringLiteral("--restart-exe")) {
            result->restartExecutable = value;
        } else if (option == QStringLiteral("--expected-version")) {
            result->expectedVersion = value;
        } else if (option == QStringLiteral("--sha256")) {
            result->sha256 = value.toLower();
        } else if (option == QStringLiteral("--backup-dir")) {
            result->backupDirectory = value;
        } else {
            *error = QStringLiteral("Unknown option: %1").arg(option);
            return false;
        }
    }

    if (result->archive.isEmpty()
        || result->installDirectory.isEmpty()
        || result->restartExecutable.isEmpty()
        || result->expectedVersion.isEmpty()
        || result->sha256.isEmpty()
        || result->backupDirectory.isEmpty()) {
        *error = QStringLiteral("Required update arguments are missing.");
        return false;
    }
    return true;
}

bool waitForProcess(qint64 processId, QString* error)
{
    HANDLE process = OpenProcess(
        SYNCHRONIZE, FALSE, static_cast<DWORD>(processId));
    if (!process) {
        if (GetLastError() == ERROR_INVALID_PARAMETER) {
            return true;
        }
        *error = QStringLiteral(
            "Unable to open the running application process.");
        return false;
    }
    const DWORD waitResult = WaitForSingleObject(process, 60000);
    CloseHandle(process);
    if (waitResult != WAIT_OBJECT_0) {
        *error = QStringLiteral(
            "The application did not exit before the update timeout.");
        return false;
    }
    return true;
}

bool sha256File(const QString& path, QString* hash, QString* error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = QStringLiteral("Cannot read %1: %2")
                     .arg(path, file.errorString());
        return false;
    }
    QCryptographicHash digest(QCryptographicHash::Sha256);
    if (!digest.addData(&file)) {
        *error = QStringLiteral("Cannot hash %1.").arg(path);
        return false;
    }
    *hash = QString::fromLatin1(digest.result().toHex());
    return true;
}

bool isSafeRelativePath(const QString& value)
{
    if (value.isEmpty()
        || value.startsWith(QLatin1Char('/'))
        || value.startsWith(QLatin1Char('\\'))
        || value.contains(QLatin1Char(':'))) {
        return false;
    }
    const QString normalized = QDir::cleanPath(value);
    return normalized == value
        && normalized != QStringLiteral("..")
        && !normalized.startsWith(QStringLiteral("../"))
        && !normalized.contains(QStringLiteral("/../"));
}

QString joinedPath(
    const QString& root, const QString& relativePath)
{
    return QDir(root).filePath(
        QDir::fromNativeSeparators(relativePath));
}

bool parseManifest(
    const QString& path, Manifest* manifest, QString* error,
    bool requireEntries)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = QStringLiteral("Cannot read update manifest: %1")
                     .arg(file.errorString());
        return false;
    }
    if (file.size() > 5 * 1024 * 1024) {
        *error = QStringLiteral("Update manifest is too large.");
        return false;
    }
    const QJsonDocument document =
        QJsonDocument::fromJson(file.readAll());
    if (!document.isObject()) {
        *error = QStringLiteral("Update manifest JSON is invalid.");
        return false;
    }
    const QJsonObject object = document.object();
    if (object.value(QStringLiteral("schema")).toInt() != 1
        || object.value(QStringLiteral("product")).toString()
            != QStringLiteral("nebula")
        || object.value(QStringLiteral("platform")).toString()
            != QStringLiteral("windows-x64")) {
        *error = QStringLiteral("Update manifest identity is invalid.");
        return false;
    }
    manifest->version =
        object.value(QStringLiteral("version")).toString();
    manifest->entrypoint =
        object.value(QStringLiteral("entrypoint")).toString();
    if (manifest->version.isEmpty()
        || !isSafeRelativePath(manifest->entrypoint)) {
        *error = QStringLiteral("Update manifest version or entrypoint is invalid.");
        return false;
    }

    const QJsonArray files =
        object.value(QStringLiteral("files")).toArray();
    if ((requireEntries && files.isEmpty())
        || files.size() > 10000) {
        *error = QStringLiteral("Update manifest does not list any files.");
        return false;
    }
    QSet<QString> seen;
    for (const QJsonValue& value : files) {
        const QJsonObject entry = value.toObject();
        ManifestEntry fileEntry;
        fileEntry.path =
            entry.value(QStringLiteral("path")).toString();
        fileEntry.sha256 =
            entry.value(QStringLiteral("sha256"))
                .toString().toLower();
        fileEntry.size =
            entry.value(QStringLiteral("size"))
                .toVariant().toLongLong();
        const QString key = fileEntry.path.toLower();
        if (!isSafeRelativePath(fileEntry.path)
            || fileEntry.sha256.size() != 64
            || fileEntry.size < 0
            || seen.contains(key)) {
            *error = QStringLiteral("Update manifest contains an invalid file entry.");
            return false;
        }
        seen.insert(key);
        manifest->entries.append(fileEntry);
    }
    return true;
}

QString packageRoot(
    const QString& extractionRoot, QString* error)
{
    if (QFileInfo::exists(joinedPath(
            extractionRoot,
            QStringLiteral("nebula_markdown_editor.exe")))) {
        return extractionRoot;
    }
    const QFileInfoList children =
        QDir(extractionRoot).entryInfoList(
            QDir::Dirs | QDir::NoDotAndDotDot,
            QDir::Name);
    QString found;
    for (const QFileInfo& child : children) {
        if (QFileInfo::exists(joinedPath(
                child.absoluteFilePath(),
                QStringLiteral("nebula_markdown_editor.exe")))) {
            if (!found.isEmpty()) {
                *error = QStringLiteral(
                    "Update archive contains multiple application roots.");
                return QString();
            }
            found = child.absoluteFilePath();
        }
    }
    if (found.isEmpty()) {
        *error = QStringLiteral(
            "Update archive does not contain nebula_markdown_editor.exe.");
    }
    return found;
}

bool extractArchive(
    const QString& archive,
    const QString& destination,
    QString* error)
{
    const QString scriptPath =
        QDir(destination).filePath(
            QStringLiteral("expand-nebula-update.ps1"));
    QSaveFile script(scriptPath);
    if (!script.open(QIODevice::WriteOnly)) {
        *error = QStringLiteral("Cannot create archive extractor.");
        return false;
    }
    const QByteArray source = R"PS(
param([string]$Archive, [string]$Destination)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$destinationRoot = [IO.Path]::GetFullPath($Destination).TrimEnd('\')
$prefix = $destinationRoot + '\'
$archiveFile = [IO.Compression.ZipFile]::OpenRead($Archive)
try {
    foreach ($entry in $archiveFile.Entries) {
        $relative = $entry.FullName.Replace('/', '\')
        $target = [IO.Path]::GetFullPath(
            [IO.Path]::Combine($destinationRoot, $relative))
        if (-not $target.StartsWith(
                $prefix,
                [StringComparison]::OrdinalIgnoreCase)) {
            throw "Unsafe archive entry: $($entry.FullName)"
        }
        if ($entry.FullName.EndsWith('/')) {
            [IO.Directory]::CreateDirectory($target) | Out-Null
            continue
        }
        $parent = [IO.Path]::GetDirectoryName($target)
        if ($parent) {
            [IO.Directory]::CreateDirectory($parent) | Out-Null
        }
        [IO.Compression.ZipFileExtensions]::ExtractToFile(
            $entry, $target, $true)
    }
}
finally {
    $archiveFile.Dispose()
}
)PS";
    if (script.write(source) != source.size()
        || !script.commit()) {
        *error = QStringLiteral("Cannot write archive extractor.");
        return false;
    }

    QString powershell =
        QStandardPaths::findExecutable(
            QStringLiteral("powershell.exe"));
    if (powershell.isEmpty()) {
        const QString systemRoot =
            qEnvironmentVariable("SystemRoot");
        if (!systemRoot.isEmpty()) {
            const QString windowsPowerShell =
                QDir(systemRoot).filePath(
                    QStringLiteral(
                        "System32/WindowsPowerShell/v1.0/powershell.exe"));
            if (QFileInfo(windowsPowerShell).isFile()) {
                powershell = windowsPowerShell;
            }
        }
    }
    if (powershell.isEmpty()) {
        powershell =
            QStandardPaths::findExecutable(
                QStringLiteral("pwsh.exe"));
    }
    if (powershell.isEmpty()) {
        const QString programFiles =
            qEnvironmentVariable("ProgramFiles");
        if (!programFiles.isEmpty()) {
            const QString pwsh =
                QDir(programFiles).filePath(
                    QStringLiteral("PowerShell/7/pwsh.exe"));
            if (QFileInfo(pwsh).isFile()) {
                powershell = pwsh;
            }
        }
    }
    if (powershell.isEmpty()) {
        *error = QStringLiteral("PowerShell is unavailable.");
        return false;
    }

    QProcess process;
    process.setProgram(powershell);
    process.setArguments({
        QStringLiteral("-NoProfile"),
        QStringLiteral("-NonInteractive"),
        QStringLiteral("-ExecutionPolicy"),
        QStringLiteral("Bypass"),
        QStringLiteral("-File"),
        scriptPath,
        archive,
        destination
    });
    process.start();
    if (!process.waitForStarted(15000)) {
        *error = QStringLiteral("Cannot start the archive extractor.");
        return false;
    }
    if (!process.waitForFinished(180000)
        || process.exitStatus() != QProcess::NormalExit
        || process.exitCode() != 0) {
        const QString details =
            QString::fromLocal8Bit(
                process.readAllStandardError()).trimmed();
        *error = QStringLiteral("Cannot extract the update archive.%1")
                     .arg(details.isEmpty()
                              ? QString()
                              : QStringLiteral("\n") + details);
        return false;
    }
    return true;
}

bool generateLegacyManifest(
    const QString& root,
    const QString& expectedVersion,
    QString* error)
{
    QFile versionFile(
        joinedPath(root, QStringLiteral("VERSION")));
    if (versionFile.open(QIODevice::ReadOnly)) {
        const QString packageVersion =
            QString::fromUtf8(
                versionFile.readAll()).trimmed();
        if (!packageVersion.isEmpty()
            && packageVersion != expectedVersion) {
            *error = QStringLiteral(
                "Legacy update package version does not match the selected release.");
            return false;
        }
    }

    QJsonArray files;
    qint64 totalSize = 0;
    int fileCount = 0;
    QDirIterator iterator(
        root,
        QDir::Files | QDir::NoSymLinks,
        QDirIterator::Subdirectories);
    while (iterator.hasNext()) {
        const QString path = iterator.next();
        const QString relative =
            QDir(root).relativeFilePath(path);
        if (relative == QStringLiteral(".nebula-install.json")) {
            continue;
        }
        if (!isSafeRelativePath(relative)
            || ++fileCount > 10000) {
            *error = QStringLiteral(
                "Legacy update package contains an invalid path or too many files.");
            return false;
        }
        const QFileInfo info(path);
        QString hash;
        if (!sha256File(path, &hash, error)) {
            return false;
        }
        totalSize += info.size();
        if (totalSize > 4LL * 1024 * 1024 * 1024) {
            *error = QStringLiteral(
                "Legacy update package exceeds the supported size limit.");
            return false;
        }
        QJsonObject entry;
        entry.insert(QStringLiteral("path"), relative);
        entry.insert(
            QStringLiteral("size"), info.size());
        entry.insert(QStringLiteral("sha256"), hash);
        files.append(entry);
    }

    QJsonObject manifest;
    manifest.insert(QStringLiteral("schema"), 1);
    manifest.insert(
        QStringLiteral("product"), QStringLiteral("nebula"));
    manifest.insert(
        QStringLiteral("version"), expectedVersion);
    manifest.insert(
        QStringLiteral("platform"),
        QStringLiteral("windows-x64"));
    manifest.insert(
        QStringLiteral("entrypoint"),
        QStringLiteral("nebula_markdown_editor.exe"));
    manifest.insert(QStringLiteral("files"), files);

    const QString manifestPath =
        joinedPath(
            root, QStringLiteral(".nebula-install.json"));
    QSaveFile output(manifestPath);
    if (!output.open(QIODevice::WriteOnly)) {
        *error = QStringLiteral(
            "Cannot create a manifest for the legacy update package.");
        return false;
    }
    const QByteArray json =
        QJsonDocument(manifest).toJson(
            QJsonDocument::Compact);
    if (output.write(json) != json.size()
        || !output.commit()) {
        *error = QStringLiteral(
            "Cannot write the legacy update manifest.");
        return false;
    }
    writeLog(QStringLiteral(
        "Generated compatibility manifest for legacy version %1.")
                 .arg(expectedVersion));
    return true;
}

bool validatePackage(
    const QString& root,
    const Manifest& manifest,
    const QString& expectedVersion,
    qint64* totalSize,
    QString* error)
{
    if (manifest.version != expectedVersion) {
        *error = QStringLiteral(
            "Update version mismatch: expected %1, found %2.")
                     .arg(expectedVersion, manifest.version);
        return false;
    }
    *totalSize = 0;
    bool entrypointFound = false;
    for (const ManifestEntry& entry : manifest.entries) {
        if (entry.path.compare(
                manifest.entrypoint,
                Qt::CaseInsensitive) == 0) {
            entrypointFound = true;
        }
        const QString path = joinedPath(root, entry.path);
        const QFileInfo info(path);
        if (!info.isFile()
            || info.size() != entry.size) {
            *error = QStringLiteral(
                "Update payload file is missing or has an invalid size: %1")
                         .arg(entry.path);
            return false;
        }
        QString actualHash;
        if (!sha256File(path, &actualHash, error)
            || actualHash.compare(
                   entry.sha256,
                   Qt::CaseInsensitive) != 0) {
            *error = QStringLiteral(
                "Update payload hash validation failed: %1")
                         .arg(entry.path);
            return false;
        }
        *totalSize += entry.size;
        if (*totalSize > 4LL * 1024 * 1024 * 1024) {
            *error = QStringLiteral(
                "Update payload exceeds the supported size limit.");
            return false;
        }
    }
    if (!entrypointFound) {
        *error = QStringLiteral(
            "Update manifest does not include its entrypoint.");
        return false;
    }
    return true;
}

bool installFileAtomically(
    const QString& source,
    const QString& target,
    QString* error)
{
    const QString temporary =
        target + QStringLiteral(".nebula-new-")
        + QString::number(QCoreApplication::applicationPid());
    QFile::remove(temporary);
    if (!QFile::copy(source, temporary)) {
        *error = QStringLiteral("Cannot stage update file: %1")
                     .arg(target);
        return false;
    }
    const std::wstring sourcePath =
        QDir::toNativeSeparators(temporary).toStdWString();
    const std::wstring targetPath =
        QDir::toNativeSeparators(target).toStdWString();
    if (!MoveFileExW(
            sourcePath.c_str(),
            targetPath.c_str(),
            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        QFile::remove(temporary);
        *error = QStringLiteral(
            "Cannot replace update file: %1 (Windows error %2)")
                     .arg(target)
                     .arg(GetLastError());
        return false;
    }
    return true;
}

bool copyToBackup(
    const QString& source,
    const QString& backupRoot,
    const QString& relativePath,
    QString* error)
{
    const QString destination =
        joinedPath(backupRoot, relativePath);
    if (!QDir().mkpath(QFileInfo(destination).absolutePath())) {
        *error = QStringLiteral("Cannot create backup directory.");
        return false;
    }
    QFile::remove(destination);
    if (!QFile::copy(source, destination)) {
        *error = QStringLiteral("Cannot back up %1.")
                     .arg(relativePath);
        return false;
    }
    return true;
}

bool installPackage(
    const QString& packageRoot,
    const Manifest& manifest,
    const Arguments& arguments,
    QString* error)
{
    const QString installRoot =
        QFileInfo(arguments.installDirectory).absoluteFilePath();
    if (!QDir().mkpath(installRoot)
        || !QDir().mkpath(arguments.backupDirectory)) {
        *error = QStringLiteral("Cannot create installation directories.");
        return false;
    }
    const QStorageInfo storage(installRoot);
    qint64 payloadSize = 0;
    for (const ManifestEntry& entry : manifest.entries) {
        payloadSize += entry.size;
    }
    if (storage.isValid()
        && storage.bytesAvailable()
            < payloadSize * 2 + 64LL * 1024 * 1024) {
        *error = QStringLiteral(
            "Not enough disk space for the update and its rollback backup.");
        return false;
    }

    const QString oldManifestPath =
        joinedPath(installRoot,
                   QStringLiteral(".nebula-install.json"));
    Manifest oldManifest;
    QHash<QString, ManifestEntry> oldEntries;
    if (QFileInfo::exists(oldManifestPath)) {
        QString ignoredError;
        if (parseManifest(
                oldManifestPath, &oldManifest,
                &ignoredError, false)) {
            for (const ManifestEntry& entry :
                 oldManifest.entries) {
                oldEntries.insert(
                    entry.path.toLower(), entry);
            }
        }
    }

    QHash<QString, ManifestEntry> newEntries;
    for (const ManifestEntry& entry : manifest.entries) {
        newEntries.insert(entry.path.toLower(), entry);
    }

    QStringList preserved;
    for (const ManifestEntry& entry : manifest.entries) {
        if (entry.path.compare(
                QStringLiteral("app.qss"),
                Qt::CaseInsensitive) != 0) {
            continue;
        }
        const QString installedPath =
            joinedPath(installRoot, entry.path);
        if (!QFileInfo::exists(installedPath)) {
            continue;
        }
        const ManifestEntry oldEntry =
            oldEntries.value(entry.path.toLower());
        QString installedHash;
        QString ignoredError;
        if (oldEntry.sha256.isEmpty()
            || !sha256File(
                installedPath, &installedHash,
                &ignoredError)
            || installedHash.compare(
                   oldEntry.sha256,
                   Qt::CaseInsensitive) != 0) {
            preserved.append(entry.path);
        }
    }
    const QSet<QString> preservedSet(
        preserved.cbegin(), preserved.cend());

    QHash<QString, QString> backups;
    const auto backUpIfExists =
        [&](const QString& relativePath) {
            const QString target =
                joinedPath(installRoot, relativePath);
            if (!QFileInfo::exists(target)) {
                return true;
            }
            if (preservedSet.contains(relativePath)) {
                return true;
            }
            QString backupError;
            if (!copyToBackup(
                    target, arguments.backupDirectory,
                    relativePath, &backupError)) {
                *error = backupError;
                return false;
            }
            backups.insert(
                relativePath,
                joinedPath(
                    arguments.backupDirectory,
                    relativePath));
            return true;
        };

    QStringList newTargets;
    for (const ManifestEntry& entry : manifest.entries) {
        if (preservedSet.contains(entry.path)) {
            continue;
        }
        if (!backUpIfExists(entry.path)) {
            return false;
        }
        newTargets.append(entry.path);
    }
    if (!backUpIfExists(
            QStringLiteral(".nebula-install.json"))) {
        return false;
    }
    newTargets.append(
        QStringLiteral(".nebula-install.json"));

    QStringList staleFiles;
    for (auto it = oldEntries.cbegin();
         it != oldEntries.cend(); ++it) {
        if (newEntries.contains(it.key())
            || preservedSet.contains(it.value().path)) {
            continue;
        }
        // Older packages predate the standalone updater. Keep it in place so
        // the installation can still be recovered or updated after rollback.
        if (it.value().path.compare(
                QStringLiteral("nebula_updater.exe"),
                Qt::CaseInsensitive) == 0) {
            continue;
        }
        const QString target =
            joinedPath(installRoot, it.value().path);
        if (!QFileInfo::exists(target)) {
            continue;
        }
        QString actualHash;
        QString ignoredError;
        if (sha256File(target, &actualHash, &ignoredError)
            && actualHash.compare(
                   it.value().sha256,
                   Qt::CaseInsensitive) == 0) {
            if (!backUpIfExists(it.value().path)) {
                return false;
            }
            staleFiles.append(it.value().path);
        }
    }

    const auto rollback = [&] {
        for (const QString& relativePath : newTargets) {
            if (!backups.contains(relativePath)) {
                QFile::remove(
                    joinedPath(installRoot, relativePath));
            }
        }
        for (auto it = backups.cbegin();
             it != backups.cend(); ++it) {
            QString ignoredError;
            installFileAtomically(
                it.value(),
                joinedPath(installRoot, it.key()),
                &ignoredError);
        }
    };

    for (const QString& relativePath : staleFiles) {
        if (!QFile::remove(
                joinedPath(installRoot, relativePath))) {
            *error = QStringLiteral(
                "Cannot remove obsolete update file: %1")
                         .arg(relativePath);
            rollback();
            return false;
        }
    }

    for (const ManifestEntry& entry : manifest.entries) {
        if (preservedSet.contains(entry.path)) {
            continue;
        }
        const QString target =
            joinedPath(installRoot, entry.path);
        if (!QDir().mkpath(QFileInfo(target).absolutePath())
            || !installFileAtomically(
                joinedPath(packageRoot, entry.path),
                target, error)) {
            rollback();
            return false;
        }
        QString installedHash;
        if (!sha256File(target, &installedHash, error)
            || installedHash.compare(
                   entry.sha256,
                   Qt::CaseInsensitive) != 0) {
            if (error->isEmpty()) {
                *error = QStringLiteral(
                    "Installed update file failed hash validation: %1")
                             .arg(entry.path);
            }
            rollback();
            return false;
        }
    }

    const QString packagedManifest =
        joinedPath(
            packageRoot,
            QStringLiteral(".nebula-install.json"));
    if (!installFileAtomically(
            packagedManifest,
            oldManifestPath, error)) {
        rollback();
        return false;
    }
    return true;
}

bool restartApplication(const Arguments& arguments)
{
    if (arguments.noRestart) {
        return true;
    }
    qint64 ignoredPid = 0;
    const bool started = QProcess::startDetached(
        arguments.restartExecutable,
        arguments.restartArguments,
        QFileInfo(arguments.restartExecutable).absolutePath(),
        &ignoredPid);
    if (!started) {
        writeLog(QStringLiteral(
            "Unable to restart the application: %1")
                     .arg(arguments.restartExecutable));
    }
    return started;
}
}

int main(int argc, char* argv[])
{
    QCoreApplication application(argc, argv);
    QCoreApplication::setApplicationName(
        QStringLiteral("Nebula Updater"));
    QCoreApplication::setOrganizationName(
        QStringLiteral("Nebula"));
    QCoreApplication::setApplicationVersion(
        QStringLiteral(NEBULA_VERSION));
    g_logPath =
        QStandardPaths::writableLocation(
            QStandardPaths::AppDataLocation)
        + QStringLiteral("/updates/updater.log");

    Arguments arguments;
    QString error;
    if (!parseArguments(
            QCoreApplication::arguments(),
            &arguments, &error)) {
        showMessage(
            QStringLiteral("Command line error: %1").arg(error),
            true);
        return 2;
    }
    g_silent = arguments.silent;
    writeLog(QStringLiteral(
        "Updater starting for version %1.")
                 .arg(arguments.expectedVersion));

    const auto failAndRestart =
        [&arguments](const QString& message) {
            showMessage(message, true);
            if (!restartApplication(arguments)) {
                showMessage(
                    QStringLiteral(
                        "Nebula 未能自动重新启动，请手动打开程序并重试更新。"),
                    true);
            }
            return 1;
        };

    if (!waitForProcess(arguments.waitPid, &error)) {
        return failAndRestart(error);
    }

    QString archiveHash;
    if (!sha256File(arguments.archive, &archiveHash, &error)
        || archiveHash.compare(
               arguments.sha256,
               Qt::CaseInsensitive) != 0) {
        if (error.isEmpty()) {
            error = QStringLiteral(
                "Downloaded update archive failed SHA-256 validation.");
        }
        return failAndRestart(error);
    }

    QTemporaryDir extraction;
    if (!extraction.isValid()
        || !extractArchive(
            arguments.archive,
            extraction.path(), &error)) {
        return failAndRestart(error);
    }

    const QString root =
        packageRoot(extraction.path(), &error);
    if (root.isEmpty()) {
        return failAndRestart(error);
    }
    Manifest manifest;
    const QString manifestPath =
        joinedPath(
            root, QStringLiteral(".nebula-install.json"));
    if (!QFileInfo::exists(manifestPath)
        && !generateLegacyManifest(
            root, arguments.expectedVersion, &error)) {
        return failAndRestart(error);
    }
    if (!parseManifest(
            manifestPath, &manifest, &error, true)) {
        return failAndRestart(error);
    }

    qint64 payloadSize = 0;
    if (!validatePackage(
            root, manifest, arguments.expectedVersion,
            &payloadSize, &error)) {
        return failAndRestart(error);
    }
    writeLog(
        QStringLiteral(
            "Validated %1 update files (%2 bytes).")
            .arg(manifest.entries.size())
            .arg(payloadSize));

    if (!installPackage(
            root, manifest, arguments, &error)) {
        return failAndRestart(error);
    }

    writeLog(QStringLiteral("Update installed successfully."));
    const bool restarted = restartApplication(arguments);
    if (!restarted) {
        showMessage(
            QStringLiteral(
                "Nebula 已更新，但未能自动重新启动，请手动打开程序。"),
            true);
    }
    QFile::remove(arguments.archive);
    return restarted ? 0 : 1;
}
