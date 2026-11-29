#pragma once

#include <QObject>
#include <QString>

class LivePreviewBridge final : public QObject
{
    Q_OBJECT

public:
    explicit LivePreviewBridge(QObject* parent = nullptr);

public slots:
    void editorReady();
    void contentChanged(
        const QString& stateId, const QString& text);
    void cursorChanged(int line, int column);

signals:
    void ready();
    void textChanged(
        const QString& stateId, const QString& text);
    void cursorMoved(int line, int column);
};
