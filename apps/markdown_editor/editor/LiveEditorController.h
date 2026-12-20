#pragma once

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QVariant>

namespace Nebula::WebEngineSuite {
class LiveEditorBackend;
}

class QWidget;

class LiveEditorController final : public QObject
{
    Q_OBJECT

public:
    explicit LiveEditorController(
        QWidget* viewParent,
        QObject* parent = nullptr);

    QWidget* widget() const;
    bool isReady() const;
    void setDocument(
        const QString& stateId,
        const QString& text,
        const QUrl& baseUrl,
        const QJsonObject& theme);
    void setTheme(const QJsonObject& theme);
    void focus();
    void scrollToSourceLine(int line, int lineCount);
    void applyCommand(
        const QString& command,
        const QVariant& argument = QVariant());
    void flush();
    void removeState(const QString& stateId);

signals:
    void ready();
    void textChanged(
        const QString& stateId, const QString& text);
    void cursorMoved(int line, int column);
    void selectionChanged(
        int anchor, int head, int popupX, int popupY);
    void historyChanged(bool canUndo, bool canRedo);
    void hostCommandRequested(
        const QString& command, const QVariant& argument);
    void imagePasted(
        const QString& mimeType, const QString& base64);
    void wikiLinkActivated(const QString& target);
    void documentLinkActivated(const QString& target);

private:
    void connectBackendSignals();

    Nebula::WebEngineSuite::LiveEditorBackend* m_backend = nullptr;
};
