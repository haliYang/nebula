#include "NewNoteDialog.h"

#include "../document/DocumentTypes.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

NewNoteDialog::NewNoteDialog(
    const QString& suggestedName, QWidget* parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("NewNoteDialog"));
    setWindowTitle(tr("新建笔记"));
    setModal(true);
    resize(440, 190);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(22, 20, 22, 18);
    layout->setSpacing(16);

    auto* description = new QLabel(
        tr("选择笔记类型。源码高亮、预览方式和文件扩展名会随类型变化。"),
        this);
    description->setWordWrap(true);
    description->setObjectName(QStringLiteral("NewNoteDescription"));
    layout->addWidget(description);

    auto* form = new QFormLayout;
    form->setHorizontalSpacing(14);
    form->setVerticalSpacing(12);

    m_nameEdit = new QLineEdit(suggestedName, this);
    m_nameEdit->setObjectName(QStringLiteral("NewNoteName"));
    m_nameEdit->selectAll();
    form->addRow(tr("名称"), m_nameEdit);

    m_typeCombo = new QComboBox(this);
    m_typeCombo->setObjectName(QStringLiteral("NewNoteType"));
    m_typeCombo->addItem(
        tr("Markdown 笔记 (.md)"),
        static_cast<int>(DocumentWorkspace::Type::Markdown));
    m_typeCombo->addItem(
        tr("HTML 页面 (.html)"),
        static_cast<int>(DocumentWorkspace::Type::Html));
    m_typeCombo->addItem(
        tr("纯文本 (.txt)"),
        static_cast<int>(DocumentWorkspace::Type::Text));
    m_typeCombo->addItem(
        tr("JSON 文档 (.json)"),
        static_cast<int>(DocumentWorkspace::Type::Json));
    m_typeCombo->addItem(
        tr("XML 文档 (.xml)"),
        static_cast<int>(DocumentWorkspace::Type::Xml));
    form->addRow(tr("类型"), m_typeCombo);
    layout->addLayout(form);
    layout->addStretch(1);

    auto* buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("创建"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("取消"));
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted,
            this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected,
            this, &QDialog::reject);
    connect(m_typeCombo,
            QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this] { updateExtensionForType(); });
    m_nameEdit->setFocus();
}

QString NewNoteDialog::noteName() const
{
    return DocumentTypes::normalizedFileName(
        m_nameEdit->text(), noteType());
}

DocumentWorkspace::Type NewNoteDialog::noteType() const
{
    return static_cast<DocumentWorkspace::Type>(
        m_typeCombo->currentData().toInt());
}

bool NewNoteDialog::getNoteInfo(
    QWidget* parent,
    QString* name,
    DocumentWorkspace::Type* type,
    const QString& suggestedName)
{
    NewNoteDialog dialog(suggestedName, parent);
    if (dialog.exec() != QDialog::Accepted
        || dialog.m_nameEdit->text().trimmed().isEmpty()) {
        return false;
    }
    if (name) {
        *name = dialog.noteName();
    }
    if (type) {
        *type = dialog.noteType();
    }
    return true;
}

void NewNoteDialog::updateExtensionForType()
{
    const QString current = m_nameEdit->text().trimmed();
    if (current.isEmpty()) {
        return;
    }
    const QString normalized =
        DocumentTypes::normalizedFileName(current, noteType());
    if (normalized != current) {
        m_nameEdit->setText(normalized);
        m_nameEdit->setCursorPosition(
            qMax(0, normalized.size()
                        - DocumentTypes::extension(noteType()).size()));
    }
}
