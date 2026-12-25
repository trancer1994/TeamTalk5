#pragma once

#include "AACScreenBase.h"

class QVBoxLayout;
class QHBoxLayout;
class AACComboBox;
class AACSlider;
class QLabel;
class AACAccessibilityManager;
class AACToggle;
class AACKeyButton;

class AACSettingsScreen : public AACScreenBase
{
    Q_OBJECT

public:
    explicit AACSettingsScreen(AACAccessibilityManager* aac,
                               QWidget* parent = nullptr);

signals:
    void transmitModeChanged(int modeIndex);
    void backRequested();
    void speechSettingsRequested();
    void sipPuffSettingsRequested();

private slots:
    void onModesChanged(const AACModeFlags& modes);
    void applyToManager();

    void applyRecommendedDefaults();
    void applyPresetTouch();
    void applyPresetEyeGaze();
    void applyPresetSwitch();
    void applyPresetCognitiveLow();

    void onGridSizeChanged(int index);
    void onHighlightStyleChanged(int index);
    void onScanningSpeedChanged(int value);
    void onTouchHoldDelayChanged(int value);

private:
    void buildUI();
    void syncFromManager();
    void applyPreset(const AACModeFlags& modes);

    // AACScreenAdapter overrides
    QList<QWidget*> interactiveWidgets() const override;
    QList<QWidget*> primaryWidgets() const override;
    QLayout* rootLayout() const override;

private:
    AACAccessibilityManager* m_aac = nullptr;

    QVBoxLayout* m_rootLayout = nullptr;

    //
    // ACCESS
    //
    AACToggle* m_largeTargets   = nullptr;
    AACToggle* m_dwell          = nullptr;
    AACToggle* m_scanning       = nullptr;
    AACToggle* m_oneHand        = nullptr;
    AACToggle* m_ultraMinimal   = nullptr;

    // Access timing controls (indented)
    AACSlider*   m_dwellTime      = nullptr;
    AACSlider*   m_scanningSpeed  = nullptr;
    AACSlider*   m_touchHoldDelay = nullptr;

    // One‑hand side selector
    AACComboBox* m_oneHandSide    = nullptr;

    //
    // FEEDBACK
    //
    AACToggle* m_auditory       = nullptr;
    AACToggle* m_haptics        = nullptr;
    AACComboBox* m_highlightStyle = nullptr;

    //
    // PREDICTION
    //
    AACToggle* m_predictive        = nullptr;
    AACToggle* m_coreSymbolsFirst  = nullptr;
    AACToggle* m_curatedStripDwell = nullptr;

    //
    // LAYOUT
    //
    AACComboBox* m_gridSize       = nullptr;

    //
    // Communication
    //

AACToggle* m_autoReconnect = nullptr;
AACToggle* m_speakIncoming = nullptr;
AACComboBox* m_transmitMode = nullptr;
    //
AACComboBox* m_sipPuffTransport;
    // ACCESS TEST AREA
    //
    QVector<AACKeyButton*> m_testButtons;

    //
    // PRESETS
    //
    AACKeyButton* m_presetTouch          = nullptr;
    AACKeyButton* m_presetEyeGaze        = nullptr;
    AACKeyButton* m_presetSwitch         = nullptr;
    AACKeyButton* m_presetCognitiveLow   = nullptr;
    AACKeyButton* m_presetRecommended    = nullptr;

    //
    // NAVIGATION
    //
    AACKeyButton* m_resetButton          = nullptr;
    AACKeyButton* m_speechSettingsButton = nullptr;
    AACKeyButton* m_backButton           = nullptr;

    //
    // INTERACTIVE LIST
    //
    QVector<QWidget*> m_interactive;

// --- Advanced Access ---
AACSlider*   m_autoScanSpeed      = nullptr;
AACSlider*   m_stepScanSpeed      = nullptr;

AACSlider*   m_sipThreshold       = nullptr;
AACSlider*   m_puffThreshold      = nullptr;
AACSlider*   m_sipPuffSensitivity = nullptr;

AACComboBox* m_sipPuffHold        = nullptr;
AACKeyButton* m_sipPuffCalibrate  = nullptr;

AACComboBox* m_dualSwitchAssign   = nullptr;

AACKeyButton* m_sipPuffSettingsButton = nullptr;
};
