#pragma once

#include <nebula/settings/AppSettings.h>
#include <nebula/skills/SkillRuntime.h>

#include <QObject>

class ProviderRuntime;

class DocumentSkillController final : public QObject
{
    Q_OBJECT

public:
    explicit DocumentSkillController(
        QString applicationDirectory,
        QObject* parent = nullptr);

    bool process(
        const AppConfig& config,
        const Nebula::Skills::Skill& skill,
        const Nebula::Skills::EditorAction& action,
        const QString& documentName,
        const QString& markdown,
        QString* error = nullptr);
    void cancel();
    bool isBusy() const;

signals:
    void started();
    void contentDelta(const QString& text);
    void finished(const QString& content);
    void failed(const QString& error);
    void canceled();

private:
    ProviderRuntime* m_client = nullptr;
    QString m_output;
};
