#pragma once

#include "AACScreenBase.h"

class QVBoxLayout;
class QBoxLayout;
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

    QString contextualHelp() const override;
    bool goBack() override { emit backRequested(); return true; }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

signals:
    void transmitModeChanged(int modeIndex);
    void backRequested();
    void speechSettingsRequested();
    void sipPuffSettingsRequested();
    void calibrateRequested();
    void learnSwitchesRequested();

private slots:
    void onModesChanged(const AACModeFlags& modes);
    void applyToManager();

    void applyRecommendedDefaults();
    void applyPresetTouch();
    void applyPresetEyeGaze();
    void applyPresetSwitch();
    void applyPresetCognitiveLow();
    void applyPresetSipPuff();

    void onGridSizeChanged(int index);
    void onHighlightStyleChanged(int index);
    void onScanningSpeedChanged(int value);
    void onTouchHoldDelayChanged(int value);

private:
    void buildUI();
    void syncFromManager();
    void applyPreset(const AACModeFlags& modes);

    // Fitting every display size
    struct SettingRow {
        QBoxLayout* layout;
        int indent;
    };
    QBoxLayout* settingRow(int indent);
    void arrange();
    int partOf(QWidget* control) const;
    QWidget* firstShown() const;
    void showPart(int part);
    void stepPart(int step);

    // AACScreenAdapter overrides
    QList<QWidget*> interactiveWidgets() const override;
    QList<QWidget*> primaryWidgets() const override;
    QLayout* rootLayout() const override;

private:
    QVBoxLayout* m_rootLayout = nullptr;
    bool m_syncing = false;

    QWidget* m_frame = nullptr; // the space above Back, Up and Down
    QWidget* m_view = nullptr;  // the part of the page being shown
    QWidget* m_page = nullptr;  // every setting, in one column
    QHBoxLayout* m_alwaysThere = nullptr;
    QVector<SettingRow> m_rows;
    QVector<int> m_partTops;
    int m_part = 0;
    int m_wheel = 0;
    bool m_arranging = false;

    //
    // ACCESS
    //
    AACToggle* m_largeTargets   = nullptr;
    AACToggle* m_highContrast   = nullptr;
    AACToggle* m_dwell          = nullptr;
    AACToggle* m_scanning       = nullptr;
    AACToggle* m_stepScanning   = nullptr;
    AACToggle* m_repeatWhileHeld = nullptr;
    AACToggle* m_reduceScanSound = nullptr;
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
    AACComboBox* m_earconVolume = nullptr;
    AACComboBox* m_earconPitch  = nullptr;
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
AACToggle* m_speakIntoChannel = nullptr;
AACToggle* m_alwaysAACKeyboard = nullptr;
AACComboBox* m_transmitMode = nullptr;
    //
AACComboBox* m_sipPuffTransport = nullptr;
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
    AACKeyButton* m_presetSipPuff        = nullptr;

    //
    // NAVIGATION
    //
    AACKeyButton* m_resetButton          = nullptr;
    AACKeyButton* m_speechSettingsButton = nullptr;
    AACKeyButton* m_backButton           = nullptr;
    AACKeyButton* m_upButton             = nullptr;
    AACKeyButton* m_downButton           = nullptr;

    //
    // INTERACTIVE LIST
    //
    QVector<QWidget*> m_interactive;

// --- Advanced Access ---
AACSlider*   m_stepScanSpeed      = nullptr;

AACSlider*   m_sipThreshold       = nullptr;
AACSlider*   m_puffThreshold      = nullptr;
AACSlider*   m_sipPuffSensitivity = nullptr;

AACComboBox* m_sipPuffHold        = nullptr;
AACKeyButton* m_sipPuffCalibrate  = nullptr;

AACComboBox* m_dualSwitchAssign   = nullptr;
AACKeyButton* m_learnSwitches = nullptr;

AACKeyButton* m_sipPuffSettingsButton = nullptr;
};
