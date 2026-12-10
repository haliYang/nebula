#include "WindowChromeController.h"

#include "WindowChrome.h"
#include "../../shared/NativeWindowFrame.h"

#include <nebula/icons/IconCatalog.h>
#include <nebula/theme/widget/DesignThemeManager.h>

#include <QEvent>
#include <QMainWindow>
#include <QOperatingSystemVersion>
#include <QTimer>
#include <QToolButton>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <dwmapi.h>
#include <windows.h>

#endif

namespace {
QIcon themedIcon(const QString& name, int size)
{
    return Nebula::Icons::icon(
        name, size,
        DesignThemeManager::instance()->color(
            QStringLiteral("appTextMuted"),
            QColor(QStringLiteral("#9AA7B8"))));
}
} // namespace

WindowChromeController::WindowChromeController(
    QMainWindow* window,
    QToolButton* minimizeButton,
    QToolButton* maximizeButton,
    QToolButton* closeButton,
    QObject* parent)
    : QObject(parent)
    , m_window(window)
    , m_minimizeButton(minimizeButton)
    , m_maximizeButton(maximizeButton)
    , m_closeButton(closeButton)
{
    connect(m_minimizeButton, &QToolButton::clicked,
            m_window, &QWidget::showMinimized);
    connect(m_maximizeButton, &QToolButton::clicked,
            this, &WindowChromeController::toggleMaximized);
    connect(m_closeButton, &QToolButton::clicked,
            m_window, &QWidget::close);
    m_window->installEventFilter(this);
}

WindowChromeController::~WindowChromeController()
{
    delete m_shadow;
    m_shadow = nullptr;
}

void WindowChromeController::initialize()
{
    m_overlay = new MarkdownWindowBorderOverlay(m_window);
#ifdef Q_OS_WIN
    m_shadow = new MarkdownWindowShadow(m_window);
#endif
    updateOverlay();
    refreshIcons();
#ifdef Q_OS_WIN
    applyNativeAppearance();
#endif
}

bool WindowChromeController::eventFilter(
    QObject* watched, QEvent* event)
{
    if (watched == m_window) {
        switch (event->type()) {
        case QEvent::Move:
        case QEvent::Resize:
        case QEvent::Show:
        case QEvent::Hide:
        case QEvent::WindowActivate:
        case QEvent::WindowStateChange:
#ifdef Q_OS_WIN
            updateNativeShadow();
#endif
            break;
        default:
            break;
        }
    }
    return QObject::eventFilter(watched, event);
}

void WindowChromeController::setDarkTheme(bool dark)
{
    m_darkTheme = dark;
    if (m_overlay) {
        m_overlay->update();
        m_overlay->raise();
    }
#ifdef Q_OS_WIN
    applyNativeAppearance();
#endif
}

void WindowChromeController::refreshIcons()
{
    if (!m_minimizeButton || !m_maximizeButton || !m_closeButton) {
        return;
    }
    m_minimizeButton->setIcon(themedIcon(
        QStringLiteral("ic_fluent_subtract_20_regular"), 7));
    m_maximizeButton->setIcon(themedIcon(
        m_window->isMaximized()
            ? QStringLiteral("ic_fluent_square_multiple_20_regular")
            : QStringLiteral("ic_fluent_square_20_regular"),
        7));
    m_closeButton->setIcon(themedIcon(
        QStringLiteral("ic_fluent_dismiss_20_regular"), 7));
    m_maximizeButton->setToolTip(
        m_window->isMaximized() ? tr("还原") : tr("最大化"));
}

void WindowChromeController::updateOverlay()
{
    if (!m_overlay || !m_window) {
        return;
    }
    m_overlay->setGeometry(m_window->rect());
    m_overlay->show();
    m_overlay->raise();
}

void WindowChromeController::toggleMaximized()
{
    if (m_maximizeButton) {
        if (auto* titleBar = qobject_cast<MarkdownWindowTitleBar*>(
                m_maximizeButton->parentWidget())) {
            titleBar->toggleWindowMaximized();
            refreshIcons();
            return;
        }
    }
    if (m_window->isMaximized()) {
        m_window->showNormal();
    } else {
        m_window->showMaximized();
    }
    refreshIcons();
}

void WindowChromeController::handleChangeEvent()
{
    refreshIcons();
    updateOverlay();
#ifdef Q_OS_WIN
    applyNativeAppearance();
#endif
}

void WindowChromeController::handleResizeEvent()
{
    updateOverlay();
#ifdef Q_OS_WIN
    applyNativeAppearance();
#endif
}

void WindowChromeController::handleShowEvent()
{
#ifdef Q_OS_WIN
    applyNativeAppearance();
    QTimer::singleShot(50, this, [this] {
        applyNativeAppearance();
    });
#endif
}

#ifdef Q_OS_WIN
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
bool WindowChromeController::handleNativeEvent(
    const QByteArray& eventType, void* message, qintptr* result)
#else
bool WindowChromeController::handleNativeEvent(
    const QByteArray& eventType, void* message, long* result)
#endif
{
    Q_UNUSED(eventType)
    MSG* nativeMessage = static_cast<MSG*>(message);
    if (!nativeMessage || !result
        || nativeMessage->message != WM_NCHITTEST
        || m_window->isMaximized()) {
        return false;
    }

    const qreal scale =
        qMax<qreal>(1.0, m_window->devicePixelRatioF());
    const int nativeX =
        static_cast<short>(LOWORD(nativeMessage->lParam));
    const int nativeY =
        static_cast<short>(HIWORD(nativeMessage->lParam));
    const QPoint local = m_window->mapFromGlobal(QPoint(
        qRound(nativeX / scale), qRound(nativeY / scale)));
    constexpr int border = 7;
    const QRect bounds = m_window->rect();
    const bool left = local.x() >= 0 && local.x() < border;
    const bool right = local.x() <= bounds.width()
        && local.x() > bounds.width() - border;
    const bool top = local.y() >= 0 && local.y() < border;
    const bool bottom = local.y() <= bounds.height()
        && local.y() > bounds.height() - border;

    if (top && left) {
        *result = HTTOPLEFT;
    } else if (top && right) {
        *result = HTTOPRIGHT;
    } else if (bottom && left) {
        *result = HTBOTTOMLEFT;
    } else if (bottom && right) {
        *result = HTBOTTOMRIGHT;
    } else if (left) {
        *result = HTLEFT;
    } else if (right) {
        *result = HTRIGHT;
    } else if (top) {
        *result = HTTOP;
    } else if (bottom) {
        *result = HTBOTTOM;
    } else {
        return false;
    }
    return true;
}

void WindowChromeController::applyNativeAppearance()
{
    const HWND handle =
        reinterpret_cast<HWND>(m_window->winId());
    if (!handle) {
        return;
    }
    const QColor borderColor =
        DesignThemeManager::instance()->color(
            QStringLiteral("appBorderStrong"),
            m_darkTheme
                ? QColor(QStringLiteral("#4A586C"))
                : QColor(QStringLiteral("#C9CED7")));
    // Windows 11 的 DWM 负责圆角、边框和投影。自定义窗口区域会
    // 覆盖系统圆角，因此只在 Win10 使用窗口区域兜底。
    m_nativeDwmFrame =
        QOperatingSystemVersion::current()
        >= QOperatingSystemVersion(
            QOperatingSystemVersion::Windows, 10, 0, 22000);
    if (!m_nativeDwmFrame && !m_window->isMaximized()) {
        const qreal scale =
            qMax<qreal>(1.0, m_window->devicePixelRatioF());
        const int width = qRound(m_window->width() * scale);
        const int height = qRound(m_window->height() * scale);
        const int radius = qRound(12 * scale);
        SetWindowRgn(
            handle,
            CreateRoundRectRgn(
                0, 0, width + 1, height + 1, radius, radius),
            TRUE);
    } else {
        SetWindowRgn(handle, nullptr, TRUE);
    }
    if (m_overlay) {
        m_overlay->setVisible(
            !m_nativeDwmFrame && !m_window->isMaximized());
    }

    // 在设置 Win10 圆角区域后再次启用 DWM 非客户区渲染，
    // 让系统按新的窗口形状重新计算外阴影和边框。
    nebula::ui::applyNativeWindowFrame(
        reinterpret_cast<quintptr>(handle), borderColor);
    const BOOL dark = m_darkTheme ? TRUE : FALSE;
    DwmSetWindowAttribute(
        handle, DWMWA_USE_IMMERSIVE_DARK_MODE,
        &dark, sizeof(dark));
    updateNativeShadow();
}

void WindowChromeController::updateNativeShadow()
{
    if (!m_shadow) {
        return;
    }
    const bool visible =
        !m_nativeDwmFrame
        && m_window->isVisible()
        && !m_window->isMaximized()
        && !m_window->isMinimized();
    if (!visible) {
        m_shadow->hide();
        return;
    }

    constexpr int margin = 20;
    const QPoint topLeft =
        m_window->mapToGlobal(QPoint(0, 0))
        - QPoint(margin, margin);
    m_shadow->setGeometry(QRect(
        topLeft,
        m_window->size() + QSize(margin * 2, margin * 2)));
    m_shadow->show();
    m_shadow->raise();
    m_shadow->update();
}
#endif
