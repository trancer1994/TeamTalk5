#pragma once

#include "AACScreenBase.h"

class AACTextField;
class AACComboBox;

class AACKeyButton;
class AACToggle;

// Top-level App Settings screen (AAC-native):
// - Nickname
// - Auto-reconnect
// - Theme
// - Language
class AppSettingsScreen : public AACScreenBase {
    Q_OBJECT
public:
    explicit AppSettingsScreen(AACAccessibilityManager* aac,
                               QWidget* parent = nullptr);

    bool goBack() override { emit backRequested(); return true; }

signals:
    void backRequested();

private slots:
    void applySettings();

private:
    // --- Interactive fields ---
    AACTextField* m_nickname      = nullptr;

    AACToggle*  m_autoReconnect = nullptr;
AACToggle* m_helpMode = nullptr;

    AACComboBox* m_theme         = nullptr;
    AACComboBox* m_language      = nullptr;

    // --- Action buttons ---
    AACKeyButton*  m_saveButton    = nullptr;
    AACKeyButton*  m_backButton    = nullptr;

    // --- AACScreenBase overrides ---
    QVector<QWidget*> interactiveWidgets() const override;
    void focusFirstInteractive() override;
    QLayout* rootLayout() const override;   // ⭐ ADD THIS LINE
};
