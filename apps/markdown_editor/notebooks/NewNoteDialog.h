#pragma once

#include "../document/DocumentWorkspace.h"

#include <QDialog>

class QComboBox;
class QLineEdit;

class NewNoteDialog final : public QDialog
{
    Q_OBJECT

public:
    explicit NewNoteDialog(
        const QString& suggestedName = QStringLiteral("新笔记"),
        QWidget* parent = nullptr);

    QString noteName() const;
    DocumentWorkspace::Type noteType() const;

    static bool getNoteInfo(
        QWidget* parent,
        QString* name,
        DocumentWorkspace::Type* type,
        const QString& suggestedName = QStringLiteral("新笔记"));

private:
    void updateExtensionForType();

    QLineEdit* m_nameEdit = nullptr;
    QComboBox* m_typeCombo = nullptr;
};
