#pragma once

#include "AACScreenBase.h"

class AACTextField;
class AACComboBox;

class AACKeyButton;
class AACToggle;
class QVBoxLayout;

// Top-level App Settings screen (AAC-native):
// - Nickname
// - Auto-reconnect
// - Help Mode
// - Theme
// - Language (hidden, see languageShown)
// The toggles work at once, as they do in AAC Settings. Save keeps the rest.
class AppSettingsScreen : public AACScreenBase {
    Q_OBJECT
public:
    explicit AppSettingsScreen(AACAccessibilityManager* aac,
                               QWidget* parent = nullptr);

    QString contextualHelp() const override;
    QString shortHelp() const override;
    QLayout* rootLayout() const override; // the labels too, so that Large targets enlarges them
    bool goBack() override { emit backRequested(); return true; }

signals:
    void backRequested();

protected:
    void showEvent(QShowEvent* event) override;

private slots:
    void applySettings();
    void applyToggles();
    void showToggles();

private:
    QVBoxLayout* m_column = nullptr;
    bool m_changing = false; // one of these is being changed on a screen of its own

    // --- Interactive fields ---
    AACTextField* m_nickname      = nullptr;

    AACToggle*  m_autoReconnect = nullptr;
    AACToggle*  m_helpMode      = nullptr;

    AACComboBox* m_theme         = nullptr;
    AACComboBox* m_language      = nullptr;

    // --- Action buttons ---
    AACKeyButton*  m_saveButton    = nullptr;
    AACKeyButton*  m_backButton    = nullptr;
};
