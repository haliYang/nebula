#pragma once

#include <QObject>

/**
 * @brief WebEngine 页面与 Qt 能力之间的最小桥接对象。
 *
 * JavaScript 只能访问这里显式暴露的复制和通知方法，不暴露任意文件、
 * 网络或 QObject 方法。
 */
class WebMarkdownBridge : public QObject
{
    Q_OBJECT

public:
    explicit WebMarkdownBridge(QObject* parent = nullptr);

public slots:
    void copyCode(const QString& text);
    void notifyContentChanged();

signals:
    void contentChanged();
};


