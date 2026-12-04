#include "WebExtensionPage.h"

#include "ExtensionBridge.h"

#include <QDir>
#include <QDebug>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHash>
#include <QMessageBox>
#include <QMutex>
#include <QMutexLocker>
#include <QSaveFile>
#include <QUuid>
#include <QVBoxLayout>
#include <QWebChannel>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineScript>
#include <QWebEngineScriptCollection>
#include <QWebEngineSettings>
#include <QWebEngineUrlRequestJob>
#include <QWebEngineUrlRequestInfo>
#include <QWebEngineUrlRequestInterceptor>
#include <QWebEngineUrlScheme>
#include <QWebEngineUrlSchemeHandler>
#include <QWebEngineView>

namespace {
const QByteArray kExtensionScheme =
    QByteArrayLiteral("nebula-extension");

const bool kExtensionSchemeRegistered = [] {
    QWebEngineUrlScheme scheme(kExtensionScheme);
    scheme.setSyntax(QWebEngineUrlScheme::Syntax::Host);
    scheme.setFlags(
        QWebEngineUrlScheme::SecureScheme
        | QWebEngineUrlScheme::LocalScheme
        | QWebEngineUrlScheme::LocalAccessAllowed
        | QWebEngineUrlScheme::CorsEnabled);
    QWebEngineUrlScheme::registerScheme(scheme);
    return true;
}();

QString normalizedPath(QString path)
{
    path.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (path.startsWith(QStringLiteral(":/"))) {
        return QDir::cleanPath(path);
    }
    if (path.startsWith(QStringLiteral("qrc:/"))) {
        return QDir::cleanPath(
            QStringLiteral(":/") + path.mid(5));
    }
    return QDir::cleanPath(path);
}

bool pathInside(const QString& candidate, const QString& root)
{
    const QString child = normalizedPath(candidate);
    const QString parent = normalizedPath(root);
#ifdef Q_OS_WIN
    constexpr Qt::CaseSensitivity sensitivity = Qt::CaseInsensitive;
#else
    constexpr Qt::CaseSensitivity sensitivity = Qt::CaseSensitive;
#endif
    return child == parent
        || child.startsWith(
            parent + QLatin1Char('/'), sensitivity);
}

QByteArray mimeTypeForPath(const QString& path)
{
    const QString suffix =
        QFileInfo(path).suffix().toLower();
    if (suffix == QStringLiteral("html")
        || suffix == QStringLiteral("htm")) {
        return QByteArrayLiteral("text/html; charset=utf-8");
    }
    if (suffix == QStringLiteral("js")
        || suffix == QStringLiteral("mjs")) {
        return QByteArrayLiteral("text/javascript; charset=utf-8");
    }
    if (suffix == QStringLiteral("css")) {
        return QByteArrayLiteral("text/css; charset=utf-8");
    }
    if (suffix == QStringLiteral("json")) {
        return QByteArrayLiteral("application/json; charset=utf-8");
    }
    if (suffix == QStringLiteral("csv")) {
        return QByteArrayLiteral("text/csv; charset=utf-8");
    }
    if (suffix == QStringLiteral("docx")) {
        return QByteArrayLiteral(
            "application/vnd.openxmlformats-officedocument."
            "wordprocessingml.document");
    }
    if (suffix == QStringLiteral("xlsx")) {
        return QByteArrayLiteral(
            "application/vnd.openxmlformats-officedocument."
            "spreadsheetml.sheet");
    }
    if (suffix == QStringLiteral("svg")) {
        return QByteArrayLiteral("image/svg+xml");
    }
    if (suffix == QStringLiteral("png")) {
        return QByteArrayLiteral("image/png");
    }
    if (suffix == QStringLiteral("jpg")
        || suffix == QStringLiteral("jpeg")) {
        return QByteArrayLiteral("image/jpeg");
    }
    if (suffix == QStringLiteral("webp")) {
        return QByteArrayLiteral("image/webp");
    }
    if (suffix == QStringLiteral("gif")) {
        return QByteArrayLiteral("image/gif");
    }
    if (suffix == QStringLiteral("woff")) {
        return QByteArrayLiteral("font/woff");
    }
    if (suffix == QStringLiteral("woff2")) {
        return QByteArrayLiteral("font/woff2");
    }
    if (suffix == QStringLiteral("ttf")) {
        return QByteArrayLiteral("font/ttf");
    }
    if (suffix == QStringLiteral("otf")) {
        return QByteArrayLiteral("font/otf");
    }
    if (suffix == QStringLiteral("wasm")) {
        return QByteArrayLiteral("application/wasm");
    }
    if (suffix == QStringLiteral("map")) {
        return QByteArrayLiteral("application/json");
    }
    return QByteArrayLiteral("application/octet-stream");
}

class ExtensionRootRegistry
{
public:
    static ExtensionRootRegistry& instance()
    {
        static ExtensionRootRegistry registry;
        return registry;
    }

    void add(const QString& id, const QString& root)
    {
        const QMutexLocker locker(&m_mutex);
        m_roots.insert(id, normalizedPath(root));
    }

    QString rootFor(const QString& id) const
    {
        const QMutexLocker locker(&m_mutex);
        return m_roots.value(id);
    }

    bool contains(const QString& id) const
    {
        const QMutexLocker locker(&m_mutex);
        return m_roots.contains(id);
    }

    QString addDocument(
        const QString& id,
        const QString& path)
    {
        const QFileInfo info(path);
        if (!info.isFile()) {
            return QString();
        }
        const QString token = QUuid::createUuid().toString(
            QUuid::WithoutBraces);
        const QMutexLocker locker(&m_mutex);
        m_documents.insert(
            token,
            QHash<QString, QString>{
                {QStringLiteral("host"), id},
                {QStringLiteral("path"), info.absoluteFilePath()}
            });
        return token;
    }

    QString documentFor(
        const QString& token,
        const QString& host) const
    {
        const QMutexLocker locker(&m_mutex);
        const auto document = m_documents.value(token);
        return document.value(QStringLiteral("host")) == host
            ? document.value(QStringLiteral("path"))
            : QString();
    }

    void removeDocument(const QString& token)
    {
        const QMutexLocker locker(&m_mutex);
        m_documents.remove(token);
    }

private:
    mutable QMutex m_mutex;
    QHash<QString, QString> m_roots;
    QHash<QString, QHash<QString, QString>> m_documents;
};

class ExtensionSchemeHandler final : public QWebEngineUrlSchemeHandler
{
    Q_OBJECT

public:
    using QWebEngineUrlSchemeHandler::QWebEngineUrlSchemeHandler;

    void requestStarted(QWebEngineUrlRequestJob* job) override
    {
        if (!job) {
            return;
        }
        const QUrl requestUrl = job->requestUrl();
        QString relative = QUrl::fromPercentEncoding(
            requestUrl.path().toUtf8());
        while (relative.startsWith(QLatin1Char('/'))) {
            relative.remove(0, 1);
        }
        if (relative.isEmpty()
            || relative.startsWith(QStringLiteral("../"))
            || relative.contains(QStringLiteral("/../"))
            || relative.contains(QLatin1Char(':'))) {
            job->fail(QWebEngineUrlRequestJob::UrlNotFound);
            return;
        }
        QString path;
        const QString documentPrefix =
            QStringLiteral("__nebula_document__/");
        if (relative.startsWith(documentPrefix)) {
            const QString token = relative.section(
                QLatin1Char('/'), 1, 1);
            path = ExtensionRootRegistry::instance().documentFor(
                token, requestUrl.host());
            if (path.isEmpty()) {
                job->fail(QWebEngineUrlRequestJob::UrlNotFound);
                return;
            }
        } else {
            const QString root =
                ExtensionRootRegistry::instance().rootFor(
                    requestUrl.host());
            if (root.isEmpty()) {
                job->fail(QWebEngineUrlRequestJob::UrlNotFound);
                return;
            }
            path = normalizedPath(QDir(root).filePath(relative));
            if (!pathInside(path, root)) {
                job->fail(QWebEngineUrlRequestJob::RequestDenied);
                return;
            }
        }
        auto* file = new QFile(path, job);
        if (!file->open(QIODevice::ReadOnly)) {
            job->fail(QWebEngineUrlRequestJob::UrlNotFound);
            return;
        }
        job->reply(mimeTypeForPath(path), file);
    }
};

class ExtensionRequestInterceptor final
    : public QWebEngineUrlRequestInterceptor
{
    Q_OBJECT

public:
    using QWebEngineUrlRequestInterceptor::QWebEngineUrlRequestInterceptor;

    void interceptRequest(QWebEngineUrlRequestInfo& info) override
    {
        const QUrl url = info.requestUrl();
        QString host = info.initiator().host();
        if (host.isEmpty()) {
            host = info.firstPartyUrl().host();
        }
        if (!ExtensionRootRegistry::instance().contains(host)) {
            return;
        }
        const QString path = url.path();
        const QString marker = QStringLiteral("/dist/prod/");
        const int markerIndex = path.indexOf(marker);
        if (url.scheme() == QStringLiteral("https")
            && url.host() == QStringLiteral("esm.sh")
            && markerIndex >= 0) {
            QUrl local;
            local.setScheme(QString::fromLatin1(kExtensionScheme));
            local.setHost(host);
            local.setPath(
                QStringLiteral("/")
                + path.mid(markerIndex + marker.size()));
            info.redirect(local);
            return;
        }
        if (url.scheme() == QStringLiteral("http")
            || url.scheme() == QStringLiteral("https")) {
            info.block(true);
        }
    }
};

class SafeExtensionWebPage final : public QWebEnginePage
{
    Q_OBJECT

public:
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    SafeExtensionWebPage(
        QWebEngineProfile* profile,
        QString rootDirectory,
        QObject* parent)
        : QWebEnginePage(profile, parent)
        , m_rootDirectory(std::move(rootDirectory))
    {
    }
#else
    SafeExtensionWebPage(
        QString rootDirectory,
        QObject* parent)
        : QWebEnginePage(parent)
        , m_rootDirectory(std::move(rootDirectory))
    {
    }
#endif

signals:
    void blockedNavigation(const QUrl& url);
    void blockedPermission(const QUrl& origin);

protected:
    bool acceptNavigationRequest(
        const QUrl& url,
        NavigationType type,
        bool isMainFrame) override
    {
        Q_UNUSED(type)
        const QString scheme = url.scheme().toLower();
        if (scheme == QStringLiteral("about")
            || scheme == QStringLiteral("data")
            || scheme == QStringLiteral("blob")) {
            return true;
        }
        if (scheme == QLatin1String(kExtensionScheme)
            && !url.host().isEmpty()) {
            return true;
        }
        QString path;
        if (scheme == QStringLiteral("file")) {
            path = url.toLocalFile();
        } else if (scheme == QStringLiteral("qrc")) {
            path = QStringLiteral(":/") + url.path();
        } else {
            emit blockedNavigation(url);
            return false;
        }
        if (!pathInside(path, m_rootDirectory)) {
            emit blockedNavigation(url);
            return false;
        }
        Q_UNUSED(isMainFrame)
        return true;
    }

    bool javaScriptConfirm(
        const QUrl& securityOrigin,
        const QString& message) override
    {
        Q_UNUSED(message)
        emit blockedPermission(securityOrigin);
        return false;
    }

    bool javaScriptPrompt(
        const QUrl& securityOrigin,
        const QString& message,
        const QString& defaultValue,
        QString*) override
    {
        Q_UNUSED(message)
        Q_UNUSED(defaultValue)
        emit blockedPermission(securityOrigin);
        return false;
    }

    void javaScriptAlert(
        const QUrl&,
        const QString& message) override
    {
        qInfo().noquote()
            << QStringLiteral("[Nebula extension] ") + message;
    }

    bool certificateError(
        const QWebEngineCertificateError&) override
    {
        return false;
    }

    QWebEnginePage* createWindow(
        WebWindowType) override
    {
        return nullptr;
    }

private:
    QString m_rootDirectory;
};
} // namespace

WebExtensionPage::WebExtensionPage(
    const QString& extensionId,
    const QString& title,
    const QUrl& entryUrl,
    const QString& rootDirectory,
    const QString& dataDirectory,
    const QStringList& permissions,
    QWidget* parent,
    const QUrl& documentUrl,
    const QString& documentName,
    const QString& commandId,
    int documentAnchorPosition,
    int documentSelectionStart,
    int documentSelectionEnd)
    : QWidget(parent)
    , m_extensionId(extensionId)
    , m_rootDirectory(normalizedPath(rootDirectory))
{
    setObjectName(
        QStringLiteral("WebExtensionPage_%1").arg(extensionId));
    setWindowTitle(title);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    const QDir dataRoot(dataDirectory);
    QDir().mkpath(dataRoot.absolutePath());
    QDir().mkpath(dataRoot.filePath(QStringLiteral("cache")));
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    m_profile = new QWebEngineProfile(
        QStringLiteral("nebula-extension-%1").arg(extensionId),
        this);
    m_profile->setPersistentStoragePath(
        dataRoot.absolutePath());
    m_profile->setCachePath(
        dataRoot.filePath(QStringLiteral("cache")));
    m_profile->setPersistentCookiesPolicy(
        QWebEngineProfile::NoPersistentCookies);
#endif

    m_view = new QWebEngineView(this);
    m_view->setObjectName(
        QStringLiteral("ExtensionWebView"));
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    auto* page = new SafeExtensionWebPage(
        m_profile, m_rootDirectory, m_view);
#else
    auto* page = new SafeExtensionWebPage(
        m_rootDirectory, m_view);
#endif
    m_view->setPage(page);
    ExtensionRootRegistry::instance().add(
        extensionId, m_rootDirectory);
    QWebEngineProfile* activeProfile = page->profile();
    if (!activeProfile->findChild<ExtensionSchemeHandler*>()) {
        activeProfile->installUrlSchemeHandler(
            kExtensionScheme,
            new ExtensionSchemeHandler(activeProfile));
    }
    if (!activeProfile->findChild<ExtensionRequestInterceptor*>()) {
        activeProfile->setUrlRequestInterceptor(
            new ExtensionRequestInterceptor(activeProfile));
    }
    m_view->settings()->setAttribute(
        QWebEngineSettings::JavascriptEnabled, true);
    m_view->settings()->setAttribute(
        QWebEngineSettings::LocalContentCanAccessFileUrls, true);
    m_view->settings()->setAttribute(
        QWebEngineSettings::LocalContentCanAccessRemoteUrls, false);
    m_view->settings()->setAttribute(
        QWebEngineSettings::JavascriptCanOpenWindows, false);
    m_view->settings()->setAttribute(
        QWebEngineSettings::PluginsEnabled, false);
    m_view->settings()->setAttribute(
        QWebEngineSettings::WebGLEnabled, true);
    m_view->settings()->setAttribute(
        QWebEngineSettings::LocalStorageEnabled, true);
    m_view->setContextMenuPolicy(Qt::NoContextMenu);
    layout->addWidget(m_view);

    connect(
        page, &SafeExtensionWebPage::blockedNavigation,
        this, [this](const QUrl& url) {
            emit statusMessage(
                tr("插件尝试访问外部地址，已阻止：%1")
                    .arg(url.toString()));
        });
    connect(
        page, &SafeExtensionWebPage::blockedPermission,
        this, [this](const QUrl&) {
            emit statusMessage(
                tr("插件请求的浏览器权限已被拒绝。"));
        });

    m_bridge = new ExtensionBridge(permissions, this);
    m_bridge->setStorageDirectory(
        dataRoot.filePath(QStringLiteral("storage")));
    m_bridge->setCommandContext(
        commandId,
        documentAnchorPosition,
        documentSelectionStart,
        documentSelectionEnd);
    if (documentUrl.isLocalFile()) {
        const QString token =
            ExtensionRootRegistry::instance().addDocument(
                extensionId, documentUrl.toLocalFile());
        if (!token.isEmpty()) {
            QUrl localDocument;
            localDocument.setScheme(
                QString::fromLatin1(kExtensionScheme));
            localDocument.setHost(extensionId);
            localDocument.setPath(
                QStringLiteral("/__nebula_document__/%1/%2")
                    .arg(
                        token,
                        QString::fromLatin1(
                            QUrl::toPercentEncoding(
                                documentName.isEmpty()
                                    ? QFileInfo(
                                          documentUrl.toLocalFile())
                                          .fileName()
                                    : documentName))));
            m_bridge->setDocument(
                localDocument.toString(),
                documentName,
                documentUrl.toLocalFile());
            connect(
                this, &QObject::destroyed,
                [token] {
                    ExtensionRootRegistry::instance()
                        .removeDocument(token);
                });
        }
    }
    connect(
        m_bridge, &ExtensionBridge::saveFileRequested,
        this, &WebExtensionPage::saveFile);
    connect(
        m_bridge,
        &ExtensionBridge::markdownInsertionRequested,
        this, &WebExtensionPage::markdownInsertionRequested);
    connect(
        m_bridge,
        &ExtensionBridge::documentReplacementRequested,
        this, &WebExtensionPage::documentReplacementRequested);
    connect(
        m_bridge, &ExtensionBridge::titleChangeRequested,
        this, &WebExtensionPage::titleChanged);
    connect(
        m_bridge, &ExtensionBridge::statusMessage,
        this, &WebExtensionPage::statusMessage);
    installWebChannel();

    QString entryPath = entryUrl.path();
    while (entryPath.startsWith(QLatin1Char('/'))) {
        entryPath.remove(0, 1);
    }
    QFile entryFile(
        QDir(m_rootDirectory).filePath(entryPath));
    if (entryFile.open(QIODevice::ReadOnly)) {
        m_view->setHtml(
            QString::fromUtf8(entryFile.readAll()),
            entryUrl);
    } else {
        m_view->setUrl(entryUrl);
    }
}

void WebExtensionPage::focusContent()
{
    if (m_view) {
        m_view->setFocus();
    }
}

void WebExtensionPage::installWebChannel()
{
    auto* channel = new QWebChannel(m_view->page());
    channel->registerObject(
        QStringLiteral("nebula"), m_bridge);
    m_view->page()->setWebChannel(channel);

    QFile source(QStringLiteral(":/qtwebchannel/qwebchannel.js"));
    if (!source.open(QIODevice::ReadOnly)) {
        emit statusMessage(
            tr("无法加载 WebChannel 客户端，插件宿主能力将不可用。"));
        return;
    }
    QWebEngineScript script;
    script.setName(QStringLiteral("NebulaWebChannelClient"));
    script.setInjectionPoint(
        QWebEngineScript::DocumentCreation);
    script.setWorldId(QWebEngineScript::MainWorld);
    script.setRunsOnSubFrames(false);
    script.setSourceCode(QString::fromUtf8(source.readAll()));
    m_view->page()->scripts().insert(script);
}

void WebExtensionPage::saveFile(
    const QString& suggestedName,
    const QString& mimeType,
    const QByteArray& data)
{
    Q_UNUSED(mimeType)
    QString fileName =
        QFileInfo(suggestedName).fileName().trimmed();
    if (fileName.isEmpty()) {
        fileName = QStringLiteral("nebula-extension-export");
    }
    const QString path = QFileDialog::getSaveFileName(
        this, tr("保存插件导出文件"), fileName);
    if (path.isEmpty()) {
        return;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)
        || file.write(data) != data.size()
        || !file.commit()) {
        QMessageBox::warning(
            this, tr("保存失败"), file.errorString());
        return;
    }
    emit statusMessage(
        tr("插件文件已保存：%1").arg(path));
}

#include "WebExtensionPage.moc"
