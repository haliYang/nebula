#include "WebExtensionPage.h"

#include <QLabel>
#include <QVBoxLayout>

WebExtensionPage::WebExtensionPage(
    const QString& extensionId,
    const QString& title,
    const QUrl&,
    const QString&,
    const QString&,
    const QStringList&,
    QWidget* parent)
    : QWidget(parent)
    , m_extensionId(extensionId)
{
    setObjectName(
        QStringLiteral("WebExtensionPage_%1").arg(extensionId));
    setWindowTitle(title);
    auto* layout = new QVBoxLayout(this);
    auto* notice = new QLabel(
        tr("当前版本未包含 WebEngine，无法运行 Web 插件。\n"
           "请使用完整版 Nebula Markdown Editor。"),
        this);
    notice->setAlignment(Qt::AlignCenter);
    notice->setWordWrap(true);
    layout->addWidget(notice);
}

void WebExtensionPage::focusContent()
{
    setFocus();
}
