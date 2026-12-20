#include "DockVisibilityAnimator.h"

#include <QDockWidget>
#include <QEasingCurve>
#include <QPropertyAnimation>
#include <QWidget>

#include <algorithm>

namespace {
constexpr int kDockTransitionDuration = 60;
}

DockVisibilityAnimator::DockVisibilityAnimator(QObject* parent)
    : QObject(parent)
{
}

void DockVisibilityAnimator::setVisible(
    QDockWidget* dock,
    bool visible,
    bool animated)
{
    if (!dock) {
        return;
    }

    State& state = stateFor(dock);
    const bool wasAnimating = isAnimating(dock);
    const bool alreadyAtTarget =
        !wasAnimating && state.targetVisible == visible;

    if (!animated
        || !dock->window()
        || !dock->window()->isVisible()) {
        stopAnimation(dock, state);
        state.targetVisible = visible;
        dock->setMinimumWidth(state.minimumWidth);
        dock->setMaximumWidth(QWIDGETSIZE_MAX);
        if (visible) {
            dock->show();
        } else {
            dock->hide();
        }
        return;
    }

    if (alreadyAtTarget) {
        if (visible && dock->isHidden()) {
            dock->show();
        }
        return;
    }

    if (!wasAnimating && visible && dock->isVisible()) {
        state.targetVisible = true;
        state.expandedWidth = std::max(
            state.minimumWidth, dock->width());
        return;
    }

    if (!wasAnimating && !visible && !dock->isVisible()) {
        state.targetVisible = false;
        return;
    }

    const int currentWidth = wasAnimating
        ? std::max(0, dock->maximumWidth())
        : std::max(0, dock->width());
    if (!wasAnimating && dock->isVisible()) {
        state.expandedWidth = std::max(
            state.minimumWidth, dock->width());
    }
    stopAnimation(dock, state);
    state.targetVisible = visible;
    dock->setMinimumWidth(0);

    if (visible) {
        if (dock->isHidden()) {
            dock->setMaximumWidth(0);
            dock->show();
        } else {
            dock->setMaximumWidth(currentWidth);
        }
    } else {
        dock->setMaximumWidth(currentWidth);
    }
    startAnimation(dock, state);
}

bool DockVisibilityAnimator::targetVisible(
    const QDockWidget* dock) const
{
    if (!dock) {
        return false;
    }
    const auto it = m_states.constFind(
        const_cast<QDockWidget*>(dock));
    return it == m_states.cend()
        ? !dock->isHidden() : it->targetVisible;
}

bool DockVisibilityAnimator::isAnimating(
    const QDockWidget* dock) const
{
    if (!dock) {
        return false;
    }
    const auto it = m_states.constFind(
        const_cast<QDockWidget*>(dock));
    return it != m_states.cend()
        && it->animation
        && it->animation->state()
            == QAbstractAnimation::Running;
}

DockVisibilityAnimator::State&
DockVisibilityAnimator::stateFor(QDockWidget* dock)
{
    State& state = m_states[dock];
    if (!state.initialized) {
        state.initialized = true;
        state.minimumWidth = std::max(0, dock->minimumWidth());
        const int naturalWidth = dock->isHidden()
            ? dock->sizeHint().width() : dock->width();
        const int windowThird = std::max(
            state.minimumWidth,
            dock->window() ? dock->window()->width() / 3 : 0);
        state.expandedWidth = std::max(
            state.minimumWidth,
            std::min(std::max(naturalWidth, state.minimumWidth),
                     windowThird));
        state.targetVisible = !dock->isHidden();
        connect(dock, &QObject::destroyed, this,
                [this, dock] { m_states.remove(dock); });
    }
    return state;
}

void DockVisibilityAnimator::stopAnimation(
    QDockWidget* dock,
    State& state)
{
    Q_UNUSED(dock);
    if (state.animation) {
        state.animation->stop();
        state.animation->deleteLater();
        state.animation.clear();
    }
}

void DockVisibilityAnimator::finish(
    QDockWidget* dock,
    bool visible)
{
    const auto it = m_states.find(dock);
    if (it == m_states.end()) {
        return;
    }
    State& state = it.value();
    state.animation.clear();
    if (visible) {
        dock->setMinimumWidth(state.minimumWidth);
        dock->setMaximumWidth(QWIDGETSIZE_MAX);
    } else {
        dock->hide();
        dock->setMaximumWidth(QWIDGETSIZE_MAX);
        dock->setMinimumWidth(state.minimumWidth);
    }
}

void DockVisibilityAnimator::startAnimation(
    QDockWidget* dock,
    State& state)
{
    const int currentWidth = std::max(0, dock->maximumWidth());
    const int targetWidth = state.targetVisible
        ? state.expandedWidth : 0;
    auto* animation = new QPropertyAnimation(
        dock, "maximumWidth", dock);
    animation->setObjectName(
        QStringLiteral("NebulaDockVisibilityAnimation"));
    animation->setDuration(kDockTransitionDuration);
    animation->setEasingCurve(QEasingCurve::OutCubic);
    animation->setStartValue(currentWidth);
    animation->setEndValue(targetWidth);
    state.animation = animation;

    const bool visible = state.targetVisible;
    connect(
        animation, &QPropertyAnimation::finished,
        this, [this, dock, visible] {
            const auto it = m_states.find(dock);
            if (it == m_states.end()
                || it->targetVisible != visible) {
                return;
            }
            finish(dock, visible);
        });

    if (currentWidth == targetWidth) {
        finish(dock, visible);
        animation->deleteLater();
        return;
    }
    animation->start(QAbstractAnimation::DeleteWhenStopped);
}
