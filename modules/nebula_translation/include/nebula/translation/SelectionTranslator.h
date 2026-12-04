#pragma once

#include <QHash>
#include <QObject>
#include <QUrl>

class ChatClient;

namespace Nebula::Translation {

struct SelectionTranslationConfig
{
    QUrl endpoint;
    QString apiKey;
    QString model;
};

class SelectionTranslator final : public QObject
{
    Q_OBJECT

public:
    explicit SelectionTranslator(
        QObject* parent = nullptr);

    void translate(
        const QString& english,
        const SelectionTranslationConfig& config);
    void cancel();
    bool isBusy() const;

    static QString systemPrompt();
    static QString normalizedResult(const QString& result);

signals:
    void translationStarted(const QString& source);
    void translationReady(
        const QString& source,
        const QString& translation);
    void translationFailed(
        const QString& source,
        const QString& message);
    void translationCanceled(const QString& source);

private:
    QString cacheKey(
        const QString& source,
        const SelectionTranslationConfig& config) const;

    ChatClient* m_client = nullptr;
    QString m_source;
    QString m_accumulated;
    QString m_cacheKey;
    QHash<QString, QString> m_cache;
};

} // namespace Nebula::Translation
