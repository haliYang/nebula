#pragma once

#include <QObject>

class MarkdownWindowBorderOverlay;
class QMainWindow;
class QShowEvent;
class QResizeEvent;
class QToolButton;

class WindowChromeController final : public QObject
{
    Q_OBJECT

public:
    WindowChromeController(
        QMainWindow* window,
        QToolButton* minimizeButton,
        QToolButton* maximizeButton,
        QToolButton* closeButton,
        QObject* parent = nullptr);

    void initialize();
    void setDarkTheme(bool dark);
    void refreshIcons();
    void updateOverlay();
    void toggleMaximized();
    void handleChangeEvent();
    void handleResizeEvent();
    void handleShowEvent();

#ifdef Q_OS_WIN
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    bool handleNativeEvent(
        const QByteArray& eventType,
        void* message,
        qintptr* result);
#else
    bool handleNativeEvent(
        const QByteArray& eventType,
        void* message,
        long* result);
#endif
#endif

private:
#ifdef Q_OS_WIN
    void applyNativeAppearance();
#endif

    QMainWindow* m_window = nullptr;
    QToolButton* m_minimizeButton = nullptr;
    QToolButton* m_maximizeButton = nullptr;
    QToolButton* m_closeButton = nullptr;
    MarkdownWindowBorderOverlay* m_overlay = nullptr;
    bool m_darkTheme = true;
};
