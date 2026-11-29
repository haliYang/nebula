#pragma once

#include "nebula/chat/ChatTypes.h"

#include <QObject>
#include <QVariantList>
#include <QVariantMap>

class QmlMessageModel;

/**
 * @brief 将 Widget 主窗口的当前会话同步给单个 QML 消息流。
 *
 * 该适配器不拥有网络或会话数据，只把 MainWindow 已经维护的消息转换为
 * QmlMessageModel，并提供主题颜色、背景图和复制/重试请求。
 */
class QmlChatFeedAdapter : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject* messagesModel READ messagesModel CONSTANT)
    Q_PROPERTY(QVariantMap themeColors READ themeColors NOTIFY themeChanged)
    Q_PROPERTY(QString backgroundImageSource READ backgroundImageSource NOTIFY themeChanged)
    Q_PROPERTY(bool hasBackgroundImage READ hasBackgroundImage NOTIFY themeChanged)
    Q_PROPERTY(qreal backgroundImageOpacity READ backgroundImageOpacity NOTIFY themeChanged)
    Q_PROPERTY(QString backgroundImageFit READ backgroundImageFit NOTIFY themeChanged)
    Q_PROPERTY(QString sansFamily READ sansFamily NOTIFY themeChanged)
    Q_PROPERTY(QString monoFamily READ monoFamily NOTIFY themeChanged)
    Q_PROPERTY(int bodyPointSize READ bodyPointSize NOTIFY themeChanged)
    Q_PROPERTY(int codePointSize READ codePointSize NOTIFY themeChanged)
    Q_PROPERTY(int markdownBodyPixelSize READ markdownBodyPixelSize NOTIFY themeChanged)
    Q_PROPERTY(int markdownCodePixelSize READ markdownCodePixelSize NOTIFY themeChanged)
    Q_PROPERTY(int radiusCard READ radiusCard NOTIFY themeChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
    Q_PROPERTY(int messageRevision READ messageRevision NOTIFY messageRevisionChanged)
    Q_PROPERTY(int messageCount READ messageCount NOTIFY messageRevisionChanged)

public:
    explicit QmlChatFeedAdapter(QObject* parent = nullptr);

    QObject* messagesModel() const;
    QVariantMap themeColors() const;
    QString backgroundImageSource() const;
    bool hasBackgroundImage() const;
    qreal backgroundImageOpacity() const;
    QString backgroundImageFit() const;
    QString sansFamily() const;
    QString monoFamily() const;
    int bodyPointSize() const;
    int codePointSize() const;
    int markdownBodyPixelSize() const;
    int markdownCodePixelSize() const;
    int radiusCard() const;
    bool busy() const;
    QString statusMessage() const;
    int messageRevision() const;
    int messageCount() const;

    void setMessages(const ChatMessages& messages, int streamingIndex);
    void updateMessage(int index, const ChatMessage& message, bool streaming);
    void setBusy(bool busy, const QString& status);
    void notifyThemeChanged();

    Q_INVOKABLE void copyText(const QString& text);
    Q_INVOKABLE void openExternalLink(const QString& url);
    Q_INVOKABLE void requestRegenerate();
    Q_INVOKABLE void setFollowing(bool following);

signals:
    void themeChanged();
    void busyChanged();
    void statusMessageChanged();
    void messageRevisionChanged();
    void regenerateRequested();
    void followingChanged(bool following);

private:
    int tokenPointSize(const QString& path, int fallback) const;
    int tokenPixelSize(const QString& path, int fallback) const;

    QmlMessageModel* m_model;
    bool m_busy = false;
    QString m_statusMessage = QStringLiteral("就绪");
    int m_messageRevision = 0;
};

