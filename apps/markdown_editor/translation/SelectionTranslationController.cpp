#include "SelectionTranslationController.h"

#include "../MarkdownTextEdit.h"

#include <QApplication>
#include <QClipboard>
#include <QEvent>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QRegularExpression>
#include <QScreen>
#include <QStyle>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

SelectionTranslationController::SelectionTranslationController(
    MarkdownTextEdit* editor,
    QWidget* window,
    ConfigProvider configProvider,
    QObject* parent)
    : QObject(parent)
    , m_editor(editor)
    , m_configProvider(std::move(configProvider))
    , m_translator(new Nebula::Translation::SelectionTranslator(this))
    , m_popup(new QFrame(
          window,
          Qt::Tool | Qt::FramelessWindowHint
              | Qt::WindowStaysOnTopHint))
{
    m_popup->setObjectName(
        QStringLiteral("SelectionTranslationPopup"));
    m_popup->setFrameShape(QFrame::NoFrame);
    m_popup->setAttribute(Qt::WA_ShowWithoutActivating);
    m_popup->setMinimumWidth(300);
    m_popup->setMaximumWidth(440);

    auto* layout = new QVBoxLayout(m_popup);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(8);

    auto* heading = new QHBoxLayout;
    heading->setContentsMargins(0, 0, 0, 0);
    auto* title = new QLabel(
        tr("英文翻译"), m_popup);
    title->setObjectName(
        QStringLiteral("SelectionTranslationTitle"));
    heading->addWidget(title);
    heading->addStretch();
    m_closeButton = new QToolButton(m_popup);
    m_closeButton->setObjectName(
        QStringLiteral("SelectionTranslationClose"));
    m_closeButton->setText(QStringLiteral("×"));
    m_closeButton->setAutoRaise(true);
    m_closeButton->setFixedSize(22, 22);
    heading->addWidget(m_closeButton);
    layout->addLayout(heading);

    m_sourceLabel = new QLabel(m_popup);
    m_sourceLabel->setObjectName(
        QStringLiteral("SelectionTranslationSource"));
    m_sourceLabel->setWordWrap(true);
    layout->addWidget(m_sourceLabel);

    auto* actions = new QHBoxLayout;
    actions->setContentsMargins(0, 0, 0, 0);
    m_translateButton = new QPushButton(
        tr("翻译成中文"), m_popup);
    m_translateButton->setObjectName(
        QStringLiteral("SelectionTranslationPrimary"));
    actions->addWidget(m_translateButton);
    actions->addStretch();
    m_copyButton = new QPushButton(
        tr("复制"), m_popup);
    m_copyButton->setObjectName(
        QStringLiteral("SelectionTranslationSecondary"));
    m_replaceButton = new QPushButton(
        tr("替换原文"), m_popup);
    m_replaceButton->setObjectName(
        QStringLiteral("SelectionTranslationSecondary"));
    m_copyButton->hide();
    m_replaceButton->hide();
    actions->addWidget(m_copyButton);
    actions->addWidget(m_replaceButton);
    layout->addLayout(actions);

    m_statusLabel = new QLabel(m_popup);
    m_statusLabel->setObjectName(
        QStringLiteral("SelectionTranslationStatus"));
    m_statusLabel->setWordWrap(true);
    m_statusLabel->hide();
    layout->addWidget(m_statusLabel);

    m_resultLabel = new QLabel(m_popup);
    m_resultLabel->setObjectName(
        QStringLiteral("SelectionTranslationResult"));
    m_resultLabel->setTextInteractionFlags(
        Qt::TextSelectableByMouse);
    m_resultLabel->setWordWrap(true);
    m_resultLabel->hide();
    layout->addWidget(m_resultLabel);

    connect(m_closeButton, &QToolButton::clicked,
            this, &SelectionTranslationController::dismiss);
    connect(m_translateButton, &QPushButton::clicked,
            this, &SelectionTranslationController::startTranslation);
    connect(m_copyButton, &QPushButton::clicked,
            this, &SelectionTranslationController::copyTranslation);
    connect(m_replaceButton, &QPushButton::clicked,
            this, &SelectionTranslationController::replaceSelection);
    connect(
        m_translator,
        &Nebula::Translation::SelectionTranslator::translationStarted,
        this,
        [this](const QString& source) {
            if (source != m_source) {
                return;
            }
            m_translation.clear();
            m_resultLabel->clear();
            m_resultLabel->hide();
            m_copyButton->hide();
            m_replaceButton->hide();
            m_translateButton->setEnabled(false);
            m_translateButton->setText(tr("翻译中..."));
            m_statusLabel->setText(tr("正在请求翻译服务..."));
            m_statusLabel->show();
        });
    connect(
        m_translator,
        &Nebula::Translation::SelectionTranslator::translationReady,
        this,
        [this](const QString& source, const QString& translation) {
            if (source != m_source) {
                return;
            }
            m_translation = translation;
            m_translateButton->setEnabled(true);
            m_translateButton->setText(tr("翻译成中文"));
            m_statusLabel->hide();
            m_copyButton->show();
            if (m_allowReplace) {
                m_replaceButton->show();
            }
            setResult(translation);
            m_popup->adjustSize();
            positionPopup();
        });
    connect(
        m_translator,
        &Nebula::Translation::SelectionTranslator::translationFailed,
        this,
        [this](const QString& source, const QString& message) {
            if (source != m_source) {
                return;
            }
            m_translateButton->setEnabled(true);
            m_translateButton->setText(tr("重试翻译"));
            setResult(message, true);
            m_popup->adjustSize();
            positionPopup();
        });
    connect(
        m_translator,
        &Nebula::Translation::SelectionTranslator::translationCanceled,
        this,
        [this](const QString& source) {
            if (source == m_source) {
                m_translateButton->setEnabled(true);
                m_translateButton->setText(tr("翻译成中文"));
                m_statusLabel->setText(tr("翻译已取消"));
                m_statusLabel->show();
            }
        });

    if (m_editor) {
        m_editor->viewport()->installEventFilter(this);
        m_editor->installEventFilter(this);
        connect(
            m_editor, &QPlainTextEdit::copyAvailable,
            this, [this](bool available) {
                if (!available) {
                    dismiss();
                }
            });
    }
    m_popup->hide();
}

void SelectionTranslationController::setEnabled(bool enabled)
{
    m_enabled = enabled;
    if (!enabled) {
        dismiss();
    }
}

bool SelectionTranslationController::isEnabled() const
{
    return m_enabled;
}

void SelectionTranslationController::dismiss()
{
    if (m_translator->isBusy()) {
        m_translator->cancel();
    }
    m_popup->hide();
    m_resultLabel->clear();
    m_resultLabel->hide();
    m_statusLabel->hide();
    m_copyButton->hide();
    m_replaceButton->hide();
    m_translateButton->setEnabled(true);
    m_translateButton->setText(tr("翻译成中文"));
    m_source.clear();
    m_translation.clear();
    m_selectionDocument.clear();
    m_externalPosition = QPoint();
    m_selectionStart = -1;
    m_selectionEnd = -1;
    m_allowReplace = false;
}

void SelectionTranslationController::showPopupForText(
    const QString& text,
    const QPoint& globalPosition,
    bool allowReplace)
{
    if (!m_enabled) {
        return;
    }
    const QString source = text.trimmed();
    if (!selectionContainsEnglish(source)
        || source.size() > 8000) {
        dismiss();
        return;
    }
    dismiss();
    m_externalPosition = globalPosition;
    m_selectionDocument.clear();
    m_selectionStart = -1;
    m_selectionEnd = -1;
    m_allowReplace = allowReplace && m_editor;
    m_source = source;
    m_translation.clear();
    m_sourceLabel->setText(
        tr("已选中 %1 个字符").arg(source.size()));
    m_resultLabel->clear();
    m_resultLabel->hide();
    m_statusLabel->hide();
    m_copyButton->hide();
    m_replaceButton->hide();
    m_translateButton->setEnabled(true);
    m_translateButton->setText(tr("翻译成中文"));
    positionPopup();
    m_popup->show();
    m_popup->raise();
}

bool SelectionTranslationController::eventFilter(
    QObject* watched, QEvent* event)
{
    if (!m_editor) {
        return QObject::eventFilter(watched, event);
    }
    if (watched == m_editor->viewport()
        && event->type() == QEvent::MouseButtonRelease) {
        auto* mouseEvent = static_cast<QMouseEvent*>(event);
        if (mouseEvent->button() == Qt::LeftButton) {
            QTimer::singleShot(
                0, this,
                &SelectionTranslationController::showForSelection);
        }
    } else if (watched == m_editor->viewport()
               && event->type() == QEvent::Wheel) {
        dismiss();
    } else if (watched == m_editor
               && event->type() == QEvent::KeyPress) {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        if (keyEvent->key() == Qt::Key_Escape) {
            dismiss();
        }
    }
    return QObject::eventFilter(watched, event);
}

void SelectionTranslationController::showForSelection()
{
    if (!m_enabled || !m_editor
        || !m_editor->textCursor().hasSelection()) {
        dismiss();
        return;
    }
    const QString source = selectedText();
    if (!selectionContainsEnglish(source)
        || source.size() > 8000) {
        dismiss();
        return;
    }

    dismiss();
    const QTextCursor cursor = m_editor->textCursor();
    m_selectionStart =
        qMin(cursor.anchor(), cursor.position());
    m_selectionEnd =
        qMax(cursor.anchor(), cursor.position());
    m_selectionDocument = m_editor->document();
    m_externalPosition = QPoint();
    m_allowReplace = true;
    m_source = source;
    m_translation.clear();
    m_sourceLabel->setText(
        tr("已选中 %1 个字符").arg(source.size()));
    m_resultLabel->clear();
    m_resultLabel->hide();
    m_statusLabel->hide();
    m_copyButton->hide();
    m_replaceButton->hide();
    m_translateButton->setEnabled(true);
    m_translateButton->setText(tr("翻译成中文"));
    positionPopup();
    m_popup->show();
    m_popup->raise();
}

void SelectionTranslationController::startTranslation()
{
    if (m_source.isEmpty() || !m_configProvider) {
        return;
    }
    m_translator->translate(
        m_source, m_configProvider());
}

void SelectionTranslationController::replaceSelection()
{
    if (!m_editor || m_translation.isEmpty()
        || !m_selectionDocument
        || m_editor->document() != m_selectionDocument
        || m_selectionStart < 0 || m_selectionEnd < 0) {
        return;
    }
    QTextCursor cursor(m_editor->document());
    cursor.setPosition(m_selectionStart);
    cursor.setPosition(
        m_selectionEnd, QTextCursor::KeepAnchor);
    QString current = cursor.selectedText();
    current.replace(
        QChar::ParagraphSeparator, QLatin1Char('\n'));
    if (current.trimmed() != m_source) {
        setResult(tr("原选区已经变化，无法替换。"), true);
        return;
    }
    cursor.insertText(m_translation);
    m_editor->setTextCursor(cursor);
    m_editor->setFocus();
    dismiss();
}

void SelectionTranslationController::copyTranslation()
{
    if (!m_translation.isEmpty()) {
        QApplication::clipboard()->setText(m_translation);
        m_statusLabel->setText(tr("译文已复制到剪贴板。"));
        m_statusLabel->show();
    }
}

void SelectionTranslationController::setResult(
    const QString& text, bool error)
{
    m_resultLabel->setProperty(
        "translationError", error);
    m_resultLabel->setText(text);
    m_resultLabel->show();
    m_resultLabel->style()->unpolish(m_resultLabel);
    m_resultLabel->style()->polish(m_resultLabel);
}

void SelectionTranslationController::positionPopup()
{
    if (!m_popup) {
        return;
    }
    QPoint position = m_externalPosition;
    if (position.isNull() && m_editor) {
        const QTextCursor cursor = m_editor->textCursor();
        const QRect rect = m_editor->cursorRect(cursor);
        position =
            m_editor->viewport()->mapToGlobal(
                rect.bottomRight() + QPoint(8, 8));
    }
    m_popup->adjustSize();
    QScreen* screen =
        QGuiApplication::screenAt(position);
    if (!screen && m_editor) {
        screen = m_editor->screen();
    }
    if (screen) {
        const QRect available = screen->availableGeometry();
        const QSize size = m_popup->sizeHint();
        position.setX(qBound(
            available.left() + 8,
            position.x(),
            available.right() - size.width() - 8));
        position.setY(qBound(
            available.top() + 8,
            position.y(),
            available.bottom() - size.height() - 8));
    }
    m_popup->move(position);
}

QString SelectionTranslationController::selectedText() const
{
    if (!m_editor) {
        return QString();
    }
    QString source = m_editor->textCursor().selectedText();
    source.replace(
        QChar::ParagraphSeparator, QLatin1Char('\n'));
    source.replace(
        QChar::LineSeparator, QLatin1Char('\n'));
    return source.trimmed();
}

bool SelectionTranslationController::selectionContainsEnglish(
    const QString& text) const
{
    static const QRegularExpression english(
        QStringLiteral("[A-Za-z]"));
    return english.match(text).hasMatch();
}
