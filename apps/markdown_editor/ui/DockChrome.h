#pragma once

#include <QDockWidget>
#include <QSizePolicy>
#include <QWidget>

inline void hideDockTitleBar(QDockWidget* dock)
{
    if (!dock) {
        return;
    }
    auto* titleBar = new QWidget(dock);
    titleBar->setObjectName(QStringLiteral("HiddenDockTitleBar"));
    titleBar->setAttribute(Qt::WA_TransparentForMouseEvents);
    titleBar->setFixedHeight(0);
    titleBar->setSizePolicy(
        QSizePolicy::Expanding, QSizePolicy::Fixed);
    dock->setTitleBarWidget(titleBar);
}
