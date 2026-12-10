#pragma once

#include <QObject>
#include <QPointer>
#include <QString>

class ClosableListWidget;
class ConversationController;
class QListWidgetItem;
class QPlainTextEdit;
class QPushButton;
class QToolButton;
class QWidget;

class ConversationPanel final : public QObject
{
    Q_OBJECT

public:
    explicit ConversationPanel(
        ConversationController* controller,
        QObject* parent = nullptr);
    ~ConversationPanel() override;

    QWidget* historyWidget() const;
    QWidget* composerWidget() const;
    QString inputText() const;
    void setInputText(const QString& text);
    void clearInput();
    void focusInput();
    void applyTheme();

signals:
    void newConversationRequested();
    void conversationSelected(const QString& conversationId);
    void deleteConversationRequested(int index);
    void sendRequested();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void refreshHistory();
    void updateBusyState(bool busy);

    ConversationController* m_controller = nullptr;
    QPointer<QWidget> m_historyWidget;
    QPointer<QWidget> m_composerWidget;
    QPushButton* m_newConversationButton = nullptr;
    ClosableListWidget* m_historyList = nullptr;
    QPlainTextEdit* m_input = nullptr;
    QToolButton* m_sendButton = nullptr;
    bool m_refreshingHistory = false;
};
