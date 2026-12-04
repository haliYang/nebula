#pragma once

#include <nebula/translation/SelectionTranslator.h>

#include <QObject>
#include <QPointer>

#include <functional>

class QFrame;
class QLabel;
class QPushButton;
class QTextDocument;
class QToolButton;
class MarkdownTextEdit;

class SelectionTranslationController final : public QObject
{
    Q_OBJECT

public:
    using ConfigProvider = std::function<
        Nebula::Translation::SelectionTranslationConfig()>;

    SelectionTranslationController(
        MarkdownTextEdit* editor,
        QWidget* window,
        ConfigProvider configProvider,
        QObject* parent = nullptr);

    void setEnabled(bool enabled);
    bool isEnabled() const;
    void dismiss();
    void showPopupForText(
        const QString& text,
        const QPoint& globalPosition,
        bool allowReplace = false);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void showForSelection();
    void startTranslation();
    void replaceSelection();
    void copyTranslation();
    void setResult(const QString& text, bool error = false);
    void positionPopup();
    QString selectedText() const;
    bool selectionContainsEnglish(const QString& text) const;

    MarkdownTextEdit* m_editor = nullptr;
    ConfigProvider m_configProvider;
    Nebula::Translation::SelectionTranslator* m_translator = nullptr;
    QFrame* m_popup = nullptr;
    QLabel* m_sourceLabel = nullptr;
    QLabel* m_resultLabel = nullptr;
    QLabel* m_statusLabel = nullptr;
    QPushButton* m_translateButton = nullptr;
    QPushButton* m_copyButton = nullptr;
    QPushButton* m_replaceButton = nullptr;
    QToolButton* m_closeButton = nullptr;
    QPointer<QTextDocument> m_selectionDocument;
    QPoint m_externalPosition;
    QString m_source;
    QString m_translation;
    int m_selectionStart = -1;
    int m_selectionEnd = -1;
    bool m_enabled = false;
    bool m_allowReplace = false;
};
