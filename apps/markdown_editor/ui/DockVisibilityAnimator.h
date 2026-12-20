#pragma once

#include <QHash>
#include <QObject>
#include <QPointer>

class QDockWidget;
class QPropertyAnimation;

// Animates the width that QMainWindow reserves for a dock while keeping the
// dock's normal size constraints intact once the transition has finished.
class DockVisibilityAnimator final : public QObject
{
public:
    explicit DockVisibilityAnimator(QObject* parent = nullptr);

    void setVisible(
        QDockWidget* dock,
        bool visible,
        bool animated = true);
    bool targetVisible(const QDockWidget* dock) const;
    bool isAnimating(const QDockWidget* dock) const;

private:
    struct State
    {
        QPointer<QPropertyAnimation> animation;
        int minimumWidth = 0;
        int expandedWidth = 0;
        bool targetVisible = false;
        bool initialized = false;
    };

    State& stateFor(QDockWidget* dock);
    void stopAnimation(QDockWidget* dock, State& state);
    void finish(QDockWidget* dock, bool visible);
    void startAnimation(QDockWidget* dock, State& state);

    QHash<QDockWidget*, State> m_states;
};
