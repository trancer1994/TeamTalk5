#pragma once

#include "AACScreenBase.h"
#include <optional>
#include <QTimer>

class QBoxLayout;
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
    QString screenLevelHelp() const override;
    QString contextualHelpForElement(const QString& id) const override;
    // From a section to the list of sections, and from there to where they came from
    bool goBack() override;
    // Settings opened again start at the list
    void showList();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void changeEvent(QEvent* event) override;
    void hideEvent(QHideEvent* event) override;

signals:
    // Dwell or scanning would be turned off, and nobody has said yet that they can do without
    // it. The preset is empty when they turned it off by itself.
    void accessLossRequested(const AACModeFlags& modes, const QString& preset);
    void presetUsed(const QString& words);
    void voiceDoesNotFit(const QString& words); // the language on the keyboard
    void transmitModeChanged(int modeIndex);
    void backRequested();
    void speechSettingsRequested();
    void sipPuffSettingsRequested();
    void calibrateRequested();
    void learnSwitchesRequested();
    void stepScanningRequested(); // the same, for one switch or two
    void holdToChooseRequested(); // it is tried first, and turned on if that works

public slots:
    // They said yes to "Keep this setting?"
    void resetWasKept();

private slots:
    void onModesChanged(const AACModeFlags& modes);
    void applyToManager();

    void resetToDefaults();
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
    void applyPreset(const AACModeFlags& modes, const QString& name);
    void useTogether(const AACModeFlags& modes, const QString& words);
    void showPutBack(bool show);
    void tellAboutVoice();
    void putSettingsBack();

    // The first section is the list, with a key that opens each of the others
    struct Section {
        QString name;
        QString help;
        AACKeyButton* opener;
        QList<QWidget*> cells;    // what is placed: a control, or a row with its label
        QList<QWidget*> controls; // what AACFocus goes to
    };
    void addSection(const QString& name, const QString& help, const QList<QWidget*>& controls);
    void openSection(int section);

    // Fitting every display size
    struct SettingRow {
        QBoxLayout* layout;
        int indent;
    };
    QBoxLayout* settingRow(int indent);
    void placeMovers();
    static constexpr int KeySpaceInHighContrast = 4; // the margin of a key in aac-highcontrast.qss
    int ownSpace(const QWidget* cell) const;
    void arrange(bool again = true);
    int partOf(QWidget* control) const;
    QWidget* firstShown() const;
    void showPart(int part);
    void stepPart(int step);

    // AACScreenAdapter overrides
    QList<QWidget*> interactiveWidgets() const override;
    QList<QWidget*> primaryWidgets() const override;
    QLayout* rootLayout() const override;

private:
    QVector<Section> m_sections;
    int m_section = 0;
    bool m_syncing = false;

    QWidget* m_frame = nullptr; // the space beside or above Up, Down and Back
    QWidget* m_view = nullptr;  // the part of the section being shown
    QWidget* m_page = nullptr;  // every setting. Only those of the open section are visible.
    QBoxLayout* m_outer = nullptr;
    QWidget* m_movers = nullptr; // Up, Down and Back
    QBoxLayout* m_moversLayout = nullptr;
    QBoxLayout* m_upDown = nullptr;
    bool m_wide = false;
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
    AACToggle* m_holdToChoose = nullptr;
    AACSlider* m_holdTime = nullptr;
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
    AACToggle* m_scanVibration  = nullptr;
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
    AACToggle* m_useEarpiece = nullptr; // only on iPhones
    AACComboBox* m_keyboardLanguage = nullptr;
    QTimer m_voiceTimer;
AACComboBox* m_transmitMode = nullptr;
    //
AACComboBox* m_sipPuffTransport = nullptr;
AACToggle*   m_swapSipPuff = nullptr;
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
    AACKeyButton* m_presetSipPuff        = nullptr;

    //
    // NAVIGATION
    //
    AACKeyButton* m_resetButton          = nullptr;
    AACKeyButton* m_putBackKey           = nullptr; // after Reset, until they leave
    std::optional<AACModeFlags> m_beforeReset;
    std::optional<AACModeFlags> m_resetAsked; // before a Reset that "Keep this setting?" asks about
    bool m_changedSinceReset = false;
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
