#pragma once

#include <QObject>

class MarkdownWindowBorderOverlay;
class MarkdownWindowShadow;
class QMainWindow;
class QEvent;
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
    ~WindowChromeController() override;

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

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
#ifdef Q_OS_WIN
    void applyNativeAppearance();
    void updateNativeShadow();
#endif

    QMainWindow* m_window = nullptr;
    QToolButton* m_minimizeButton = nullptr;
    QToolButton* m_maximizeButton = nullptr;
    QToolButton* m_closeButton = nullptr;
    MarkdownWindowBorderOverlay* m_overlay = nullptr;
    MarkdownWindowShadow* m_shadow = nullptr;
    bool m_darkTheme = true;
    bool m_nativeDwmFrame = true;
};
