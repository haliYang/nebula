#pragma once

#include "nebula/settings/AppSettings.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QFontComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QStackedWidget;
struct ThemeStyleOptions;

/**
 * @brief Codex 风格的分栏设置窗口。
 *
 * 左侧是设置类别，右侧只显示当前类别的选项。除模型连接参数外，窗口还
 * 提供主题外观编辑器，可把当前主题的颜色、字体、圆角和背景图保存为
 * 新的用户主题。
 */
class SettingsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit SettingsDialog(const AppConfig& config, QWidget* parent = nullptr);

    /**
     * @brief 把同一套设置内容切换为主窗口内嵌页面。
     *
     * 内嵌模式不会调用 QDialog::accept/reject 隐藏窗口，而是发送独立信号，
     * 由宿主决定是否返回对话页。这样弹出设置和嵌入式设置可以共享全部控件。
     */
    void setEmbeddedMode(bool embedded);

    /// Detach a configured page so an editor-specific settings shell can
    /// reuse its controls while this dialog remains the value controller.
    QWidget* takePage(int index);
    void refreshAppearance();

    /// 将控件值收集为一份新的配置；对话框对象销毁后仍可安全使用。
    AppConfig config() const;

signals:
    void embeddedAccepted();
    void embeddedCanceled();
    void configChanged();

protected:
    void accept() override;
    void reject() override;

private:
    QWidget* createConnectionPage();
    QWidget* createConversationPage();
    QWidget* createMarkdownPage();
    QWidget* createAppearancePage();
    void populateFromConfig(const AppConfig& config);
    void populateAppearance();
    void onProviderChanged();
    void setModelSuggestions(const QString& provider, const QString& selected);
    void chooseColor(QPushButton* button, const QString& label);
    void setColorButton(QPushButton* button, const QColor& color);
    QColor colorButtonValue(const QPushButton* button) const;
    void browseBackgroundImage();
    void clearBackgroundImage();
    void updateImagePreview();
    ThemeStyleOptions appearanceOptions() const;
    void saveThemeChanges();
    void createNewTheme();
    void deleteCurrentTheme();
    void emitConfigChanged();

    QListWidget* m_categoryList;
    QStackedWidget* m_pages;

    QComboBox* m_provider;
    QLineEdit* m_endpoint;
    QComboBox* m_model;
    QComboBox* m_language;
    QComboBox* m_markdownRenderer;
    QLineEdit* m_apiKey;
    QCheckBox* m_rememberKey;
    QPlainTextEdit* m_systemPrompt;
    QCheckBox* m_stream;
    QDoubleSpinBox* m_temperature;
    QSpinBox* m_maxTokens;

    QLabel* m_currentThemeLabel;
    QLineEdit* m_themeName;
    QPushButton* m_backgroundColor;
    QPushButton* m_sidebarColor;
    QPushButton* m_surfaceColor;
    QPushButton* m_userSurfaceColor;
    QPushButton* m_codeSurfaceColor;
    QPushButton* m_textColor;
    QPushButton* m_accentColor;
    QPushButton* m_successColor;
    QPushButton* m_errorColor;
    QFontComboBox* m_sansFont;
    QFontComboBox* m_monoFont;
    QSpinBox* m_bodySize;
    QSpinBox* m_codeSize;
    QSpinBox* m_titleSize;
    QSpinBox* m_radiusSmall;
    QSpinBox* m_radiusCard;
    QSpinBox* m_radiusPill;
    QLineEdit* m_backgroundImage;
    QComboBox* m_backgroundFit;
    QSpinBox* m_backgroundImageOpacity;
    QSpinBox* m_backgroundImageBlur;
    QSpinBox* m_panelOpacity;
    QLabel* m_imagePreview;
    QPushButton* m_saveThemeButton;
    QPushButton* m_newThemeButton;
    QPushButton* m_deleteThemeButton;

    bool m_populating = false;
    bool m_embedded = false;
};


