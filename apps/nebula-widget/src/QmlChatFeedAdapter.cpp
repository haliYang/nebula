#include "QmlChatFeedAdapter.h"

#include "QmlMessageModel.h"
#include "nebula/theme/widget/DesignThemeManager.h"

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QFile>
#include <QUrl>

QmlChatFeedAdapter::QmlChatFeedAdapter(QObject* parent)
    : QObject(parent)
    , m_model(new QmlMessageModel(this))
{
}

QObject* QmlChatFeedAdapter::messagesModel() const
{
    return m_model;
}

QVariantMap QmlChatFeedAdapter::themeColors() const
{
    DesignThemeManager* theme = DesignThemeManager::instance();
    const QStringList names = {
        QStringLiteral("appBackground"), QStringLiteral("appSurface"),
        QStringLiteral("appSurfaceRaised"), QStringLiteral("appText"),
        QStringLiteral("appTextMuted"), QStringLiteral("appTextFaint"),
        QStringLiteral("appBorder"), QStringLiteral("appBorderStrong"),
        QStringLiteral("appAccent"), QStringLiteral("appAccentText"),
        QStringLiteral("appUserSurface"), QStringLiteral("appUserBorder"),
        QStringLiteral("appSelection"), QStringLiteral("appCodeSurface"),
        QStringLiteral("appCodeText"), QStringLiteral("appError"),
        QStringLiteral("appErrorSurface"), QStringLiteral("appSuccess"),
        QStringLiteral("appSuccessSurface")
    };
    QVariantMap result;
    for (const QString& name : names) {
        result.insert(name, theme->color(name));
    }
    return result;
}

QString QmlChatFeedAdapter::backgroundImageSource() const
{
    const QString path = DesignThemeManager::instance()->backgroundImagePath();
    if (path.isEmpty() || !QFile::exists(path)) {
        return QString();
    }
    return path.startsWith(QStringLiteral(":/"))
        ? QStringLiteral("qrc") + path
        : QUrl::fromLocalFile(path).toString();
}

bool QmlChatFeedAdapter::hasBackgroundImage() const
{
    return DesignThemeManager::instance()->hasBackgroundImage();
}

qreal QmlChatFeedAdapter::backgroundImageOpacity() const
{
    return DesignThemeManager::instance()->backgroundImageOpacity() / 100.0;
}

QString QmlChatFeedAdapter::backgroundImageFit() const
{
    return DesignThemeManager::instance()->backgroundImageFit();
}

QString QmlChatFeedAdapter::sansFamily() const
{
    return DesignThemeManager::instance()->stringValue(
        QStringLiteral("typography.familySans"),
        QStringLiteral("Microsoft YaHei UI"));
}

QString QmlChatFeedAdapter::monoFamily() const
{
    return DesignThemeManager::instance()->stringValue(
        QStringLiteral("typography.familyMono"),
        QStringLiteral("Consolas"));
}

int QmlChatFeedAdapter::bodyPointSize() const
{
    return tokenPointSize(QStringLiteral("typography.sizeBody"), 10);
}

int QmlChatFeedAdapter::codePointSize() const
{
    return tokenPointSize(QStringLiteral("typography.sizeCode"), 10);
}

int QmlChatFeedAdapter::markdownBodyPixelSize() const
{
    const int points = bodyPointSize();
    return qMax(1, qRound(points * 4.0 / 3.0));
}

int QmlChatFeedAdapter::markdownCodePixelSize() const
{
    const int points = codePointSize();
    return qMax(1, qRound(points * 4.0 / 3.0));
}

int QmlChatFeedAdapter::radiusCard() const
{
    return tokenPixelSize(QStringLiteral("dimension.radiusCard"), 14);
}

bool QmlChatFeedAdapter::busy() const
{
    return m_busy;
}

QString QmlChatFeedAdapter::statusMessage() const
{
    return m_statusMessage;
}

int QmlChatFeedAdapter::messageRevision() const
{
    return m_messageRevision;
}

int QmlChatFeedAdapter::messageCount() const
{
    return m_model->rowCount();
}

void QmlChatFeedAdapter::setMessages(
    const ChatMessages& messages, int streamingIndex)
{
    m_model->setMessages(messages, streamingIndex);
    ++m_messageRevision;
    emit messageRevisionChanged();
}

void QmlChatFeedAdapter::updateMessage(
    int index, const ChatMessage& message, bool streaming)
{
    m_model->updateMessage(index, message, streaming);
    ++m_messageRevision;
    emit messageRevisionChanged();
}

void QmlChatFeedAdapter::setBusy(bool busy, const QString& status)
{
    if (m_busy != busy) {
        m_busy = busy;
        emit busyChanged();
    }
    const QString value = status.isEmpty()
        ? (busy ? QStringLiteral("处理中") : QStringLiteral("就绪"))
        : status;
    if (m_statusMessage != value) {
        m_statusMessage = value;
        emit statusMessageChanged();
    }
}

void QmlChatFeedAdapter::notifyThemeChanged()
{
    emit themeChanged();
}

void QmlChatFeedAdapter::copyText(const QString& text)
{
    QApplication::clipboard()->setText(text);
}

void QmlChatFeedAdapter::openExternalLink(const QString& link)
{
    const QUrl url(link);
    if (url.scheme() == QStringLiteral("http")
        || url.scheme() == QStringLiteral("https")) {
        QDesktopServices::openUrl(url);
    }
}

void QmlChatFeedAdapter::requestRegenerate()
{
    emit regenerateRequested();
}

void QmlChatFeedAdapter::setFollowing(bool following)
{
    emit followingChanged(following);
}

int QmlChatFeedAdapter::tokenPointSize(
    const QString& path, int fallback) const
{
    QString value = DesignThemeManager::instance()->stringValue(path);
    value.remove(QStringLiteral("pt"), Qt::CaseInsensitive);
    bool ok = false;
    const int result = value.trimmed().toInt(&ok);
    return ok ? result : fallback;
}

int QmlChatFeedAdapter::tokenPixelSize(
    const QString& path, int fallback) const
{
    QString value = DesignThemeManager::instance()->stringValue(path);
    value.remove(QStringLiteral("px"), Qt::CaseInsensitive);
    bool ok = false;
    const int result = value.trimmed().toInt(&ok);
    return ok ? result : fallback;
}



