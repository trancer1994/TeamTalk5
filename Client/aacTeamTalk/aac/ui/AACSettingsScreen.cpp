#include "AACSettingsScreen.h"
#include "AACFramework.h"
#include "AACElementRegistry.h"
#include "AACKeyButton.h"
#include "AACToggle.h"
#include "AACSlider.h"
#include "AACComboBox.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>

AACSettingsScreen::AACSettingsScreen(AACAccessibilityManager* aac,
                                     QWidget* parent)
    : AACScreenBase(parent)
    , m_aac(aac)
{
    setScreenTitle(tr("AAC Settings"));

    m_rootLayout = new QVBoxLayout();
    m_rootLayout->setContentsMargins(12, 12, 12, 12);
    m_rootLayout->setSpacing(12);

    buildUI();
    syncFromManager();

    if (m_aac) {
        connect(m_aac, &AACAccessibilityManager::modesChanged,
                this, &AACSettingsScreen::onModesChanged);
    }
}
QString AACSettingsScreen::contextualHelp() const
{
    return tr("AAC Settings. "
               "Press F2 for Speech Settings. "
               "Press F3 for App Settings. "
               "Press Escape to go back.");
}
// ------------------------------------------------------------
// AACScreenAdapter overrides
// ------------------------------------------------------------

QList<QWidget*> AACSettingsScreen::interactiveWidgets() const
{
    return m_interactive;
}

QList<QWidget*> AACSettingsScreen::primaryWidgets() const
{
    return m_interactive;
}

QLayout* AACSettingsScreen::rootLayout() const
{
    return m_rootLayout;
}
// ------------------------------------------------------------
// UI construction
// ------------------------------------------------------------

void AACSettingsScreen::buildUI()
{
    //
    // ────────────────────────────────────────────────
    //  ACCESS BLOCK
    // ────────────────────────────────────────────────
    //
    auto* accessBlock = new QVBoxLayout();
    accessBlock->setSpacing(4);
    accessBlock->setContentsMargins(0,0,0,0);

    auto* accessLabel = new QLabel(tr("Access"), this);
    accessLabel->setProperty("aacBlockTitle", true);
    accessBlock->addWidget(accessLabel);

    accessBlock->addWidget(m_largeTargets);
    accessBlock->addWidget(m_dwell);

    // Dwell timing
    accessBlock->addSpacing(4);
    auto* dwellRow = new QHBoxLayout();
    dwellRow->addSpacing(32);
    dwellRow->addWidget(new QLabel(tr("Dwell time (ms)"), this));
    m_dwellTime = new AACSlider(Qt::Horizontal, m_aac, this);
    m_dwellTime->setRange(300, 2000);
    m_dwellTime->setSingleStep(50);
    dwellRow->addWidget(m_dwellTime);
    accessBlock->addLayout(dwellRow);

    accessBlock->addWidget(m_scanning);

// Step scanning toggle
m_stepScanning = new AACToggle(tr("Step scanning (manual)"), this);
accessBlock->addWidget(m_stepScanning);

// Reduce scanning sound intensity
m_reduceScanSound = new AACToggle(tr("Reduce scanning sound intensity"), this);
accessBlock->addWidget(m_reduceScanSound);

    // Scanning speed
    accessBlock->addSpacing(4);
    auto* scanRow = new QHBoxLayout();
    scanRow->addSpacing(32);
    scanRow->addWidget(new QLabel(tr("Scanning speed"), this));
    m_scanningSpeed = new AACSlider(Qt::Horizontal, m_aac, this);
    m_scanningSpeed->setRange(1, 10);
    scanRow->addWidget(m_scanningSpeed);
    accessBlock->addLayout(scanRow);

//
// ────────────────────────────────────────────────
//  ADVANCED ACCESS SETTINGS
// ────────────────────────────────────────────────
//

// ------------------------------------------------------------
// AUTO-SCAN SPEED
// ------------------------------------------------------------
accessBlock->addSpacing(4);
auto* autoScanRow = new QHBoxLayout();
autoScanRow->addSpacing(32);
autoScanRow->addWidget(new QLabel(tr("Auto-scan speed"), this));

m_autoScanSpeed = new AACSlider(Qt::Horizontal, m_aac, this);
m_autoScanSpeed->setRange(1, 10);
m_autoScanSpeed->setSingleStep(1);

m_autoScanSpeed->setAccessibleName(tr("Auto-scan speed"));
m_autoScanSpeed->setAccessibleDescription(tr("Adjust how fast automatic scanning moves."));
m_autoScanSpeed->setToolTip(tr("Lower values slow scanning. Higher values speed it up."));

if (m_aac->registry()) {
    AACMetadata md;
    md.label = tr("Auto-scan speed");
    md.helpText = tr("Adjust how fast automatic scanning moves.");
    md.speechText = tr("Auto-scan speed");
    m_aac->registry()->setMetadata(m_autoScanSpeed, md);
}

autoScanRow->addWidget(m_autoScanSpeed);
accessBlock->addLayout(autoScanRow);


// ------------------------------------------------------------
// STEP SCANNING SPEED
// ------------------------------------------------------------
accessBlock->addSpacing(4);
auto* stepRow = new QHBoxLayout();
stepRow->addSpacing(32);
stepRow->addWidget(new QLabel(tr("Step scanning speed"), this));

m_stepScanSpeed = new AACSlider(Qt::Horizontal, m_aac, this);
m_stepScanSpeed->setRange(1, 10);
m_stepScanSpeed->setSingleStep(1);

m_stepScanSpeed->setAccessibleName(tr("Step scanning speed"));
m_stepScanSpeed->setAccessibleDescription(tr("Adjust how fast step scanning repeats when held."));
m_stepScanSpeed->setToolTip(tr("Controls repeat rate when holding the step switch."));

if (m_aac->registry()) {
    AACMetadata md;
    md.label = tr("Step scanning speed");
    md.helpText = tr("Adjust how fast step scanning repeats when held.");
    md.speechText = tr("Step scanning speed");
    m_aac->registry()->setMetadata(m_stepScanSpeed, md);
}

stepRow->addWidget(m_stepScanSpeed);
accessBlock->addLayout(stepRow);


// ------------------------------------------------------------
// SIP-AND-PUFF THRESHOLDS
// ------------------------------------------------------------
accessBlock->addSpacing(4);
auto* sipRow = new QHBoxLayout();
sipRow->addSpacing(32);
sipRow->addWidget(new QLabel(tr("Sip threshold"), this));

m_sipThreshold = new AACSlider(Qt::Horizontal, m_aac, this);
m_sipThreshold->setRange(1, 100);
m_sipThreshold->setValue(50);

m_sipThreshold->setAccessibleName(tr("Sip threshold"));
m_sipThreshold->setAccessibleDescription(tr("Adjust how strong a sip must be to activate."));
m_sipThreshold->setToolTip(tr("Lower values make sip activation easier."));

if (m_aac->registry()) {
    AACMetadata md;
    md.label = tr("Sip threshold");
    md.helpText = tr("Adjust how strong a sip must be to activate.");
    md.speechText = tr("Sip threshold");
    m_aac->registry()->setMetadata(m_sipThreshold, md);
}

sipRow->addWidget(m_sipThreshold);
accessBlock->addLayout(sipRow);


// ------------------------------------------------------------
// PUFF THRESHOLDS
// ------------------------------------------------------------
accessBlock->addSpacing(4);
auto* puffRow = new QHBoxLayout();
puffRow->addSpacing(32);
puffRow->addWidget(new QLabel(tr("Puff threshold"), this));

m_puffThreshold = new AACSlider(Qt::Horizontal, m_aac, this);
m_puffThreshold->setRange(1, 100);
m_puffThreshold->setValue(50);

m_puffThreshold->setAccessibleName(tr("Puff threshold"));
m_puffThreshold->setAccessibleDescription(tr("Adjust how strong a puff must be to activate."));
m_puffThreshold->setToolTip(tr("Lower values make puff activation easier."));

if (m_aac->registry()) {
    AACMetadata md;
    md.label = tr("Puff threshold");
    md.helpText = tr("Adjust how strong a puff must be to activate.");
    md.speechText = tr("Puff threshold");
    m_aac->registry()->setMetadata(m_puffThreshold, md);
}

puffRow->addWidget(m_puffThreshold);
accessBlock->addLayout(puffRow);


// ------------------------------------------------------------
// SIP-AND-PUFF SENSITIVITY
// ------------------------------------------------------------
accessBlock->addSpacing(4);
auto* sensRow = new QHBoxLayout();
sensRow->addSpacing(32);
sensRow->addWidget(new QLabel(tr("Sip/Puff sensitivity"), this));

m_sipPuffSensitivity = new AACSlider(Qt::Horizontal, m_aac, this);
m_sipPuffSensitivity->setRange(1, 10);
m_sipPuffSensitivity->setValue(5);

m_sipPuffSensitivity->setAccessibleName(tr("Sip/Puff sensitivity"));
m_sipPuffSensitivity->setAccessibleDescription(tr("Adjust how responsive sip and puff detection is."));
m_sipPuffSensitivity->setToolTip(tr("Higher values make sip/puff detection more responsive."));

if (m_aac->registry()) {
    AACMetadata md;
    md.label = tr("Sip/Puff sensitivity");
    md.helpText = tr("Adjust how responsive sip and puff detection is.");
    md.speechText = tr("Sip/Puff sensitivity");
    m_aac->registry()->setMetadata(m_sipPuffSensitivity, md);
}

sensRow->addWidget(m_sipPuffSensitivity);
accessBlock->addLayout(sensRow);


// ------------------------------------------------------------
// SIP-AND-PUFF HOLD BEHAVIOURS
// ------------------------------------------------------------
accessBlock->addSpacing(4);
auto* holdBehRow = new QHBoxLayout();
holdBehRow->addSpacing(32);
holdBehRow->addWidget(new QLabel(tr("Sip/Puff hold behaviour"), this));

m_sipPuffHold = new AACComboBox(m_aac, this);
m_sipPuffHold->addItem(tr("None"), 0);
m_sipPuffHold->addItem(tr("Sip-hold = emergency stop"), 1);
m_sipPuffHold->addItem(tr("Puff-hold = cancel"), 2);

m_sipPuffHold->setAccessibleName(tr("Sip/Puff hold behaviour"));
m_sipPuffHold->setAccessibleDescription(tr("Choose what happens when sip or puff is held."));
m_sipPuffHold->setToolTip(tr("Useful for emergency stop or cancel actions."));

if (m_aac->registry()) {
    AACMetadata md;
    md.label = tr("Sip/Puff hold behaviour");
    md.helpText = tr("Choose what happens when sip or puff is held.");
    md.speechText = tr("Sip/Puff hold behaviour");
    m_aac->registry()->setMetadata(m_sipPuffHold, md);
}

holdBehRow->addWidget(m_sipPuffHold);
accessBlock->addLayout(holdBehRow);


// ------------------------------------------------------------
// SIP-AND-PUFF CALIBRATION BUTTON
// ------------------------------------------------------------
accessBlock->addSpacing(4);
m_sipPuffCalibrate = new AACKeyButton(tr("Calibrate Sip-and-Puff"), m_aac, this);

m_sipPuffCalibrate->setAccessibleName(tr("Calibrate Sip-and-Puff"));
m_sipPuffCalibrate->setAccessibleDescription(tr("Run calibration to detect sip and puff strength."));
m_sipPuffCalibrate->setToolTip(tr("Use this to calibrate sip and puff input for best accuracy."));

if (m_aac->registry()) {
    AACMetadata md;
    md.label = tr("Calibrate Sip-and-Puff");
    md.helpText = tr("Run calibration to detect sip and puff strength.");
    md.speechText = tr("Calibrate Sip-and-Puff");
    m_aac->registry()->setMetadata(m_sipPuffCalibrate, md);
}

accessBlock->addWidget(m_sipPuffCalibrate);

// ------------------------------------------------------------
// SIP-AND-PUFF SETTINGS SCREEN BUTTON
// ------------------------------------------------------------
accessBlock->addSpacing(4);
m_sipPuffSettingsButton = new AACKeyButton(tr("Sip‑and‑Puff Settings…"), m_aac, this);

m_sipPuffSettingsButton->setAccessibleName(tr("Sip‑and‑Puff Settings"));
m_sipPuffSettingsButton->setAccessibleDescription(tr("Open detailed sip‑and‑puff configuration."));
m_sipPuffSettingsButton->setToolTip(tr("Open detailed sip‑and‑puff configuration."));

if (m_aac->registry()) {
    AACMetadata md;
    md.label = tr("Sip‑and‑Puff Settings");
    md.helpText = tr("Open detailed sip‑and‑puff configuration.");
    md.speechText = tr("Sip‑and‑Puff Settings");
    m_aac->registry()->setMetadata(m_sipPuffSettingsButton, md);
}

accessBlock->addWidget(m_sipPuffSettingsButton);

// ------------------------------------------------------------
// DUAL SWITCH ASSIGNMENT
// ------------------------------------------------------------
accessBlock->addSpacing(4);
auto* dualRow = new QHBoxLayout();
dualRow->addSpacing(32);
dualRow->addWidget(new QLabel(tr("Dual switch assignment"), this));

m_dualSwitchAssign = new AACComboBox(m_aac, this);
m_dualSwitchAssign->addItem(tr("Next = Switch 1, Activate = Switch 2"), 0);
m_dualSwitchAssign->addItem(tr("Next = Switch 2, Activate = Switch 1"), 1);

m_dualSwitchAssign->setAccessibleName(tr("Dual switch assignment"));
m_dualSwitchAssign->setAccessibleDescription(tr("Choose which switch moves and which activates."));
m_dualSwitchAssign->setToolTip(tr("Useful for users with asymmetric motor ability."));

if (m_aac->registry()) {
    AACMetadata md;
    md.label = tr("Dual switch assignment");
    md.helpText = tr("Choose which switch moves and which activates.");
    md.speechText = tr("Dual switch assignment");
    m_aac->registry()->setMetadata(m_dualSwitchAssign, md);
}

dualRow->addWidget(m_dualSwitchAssign);
accessBlock->addLayout(dualRow);

    // Touch hold delay
    accessBlock->addSpacing(4);
    auto* holdRow = new QHBoxLayout();
    holdRow->addSpacing(32);
    holdRow->addWidget(new QLabel(tr("Touch hold delay"), this));
    m_touchHoldDelay = new AACSlider(Qt::Horizontal, m_aac, this);
    m_touchHoldDelay->setRange(0, 2000);
    holdRow->addWidget(m_touchHoldDelay);
    accessBlock->addLayout(holdRow);

    accessBlock->addWidget(m_oneHand);

    // One-hand side
    accessBlock->addSpacing(4);
    auto* oneHandRow = new QHBoxLayout();
    oneHandRow->addSpacing(32);
    oneHandRow->addWidget(new QLabel(tr("One-hand side"), this));
    m_oneHandSide = new AACComboBox(m_aac, this);
    m_oneHandSide->addItem(tr("Left"), 0);
    m_oneHandSide->addItem(tr("Right"), 1);
    oneHandRow->addWidget(m_oneHandSide);
    accessBlock->addLayout(oneHandRow);

    accessBlock->addWidget(m_ultraMinimal);

    m_rootLayout->addLayout(accessBlock);
    m_rootLayout->addSpacing(12);


    //
    // ────────────────────────────────────────────────
    //  FEEDBACK BLOCK
    // ────────────────────────────────────────────────
    //
    auto* feedbackBlock = new QVBoxLayout();
    feedbackBlock->setSpacing(4);
    feedbackBlock->setContentsMargins(0,0,0,0);

    auto* feedbackLabel = new QLabel(tr("Feedback"), this);
    feedbackLabel->setProperty("aacBlockTitle", true);
    feedbackBlock->addWidget(feedbackLabel);

m_feedbackEnabled = new AACToggle(tr("Feedback enabled"), this);
feedbackBlock->addWidget(m_feedbackEnabled);
    feedbackBlock->addWidget(m_auditory);
    feedbackBlock->addWidget(m_haptics);

    feedbackBlock->addSpacing(4);
    auto* highlightRow = new QHBoxLayout();
    highlightRow->addWidget(new QLabel(tr("Highlight style"), this));
    m_highlightStyle = new AACComboBox(m_aac, this);
    m_highlightStyle->addItem(tr("Ring"), 0);
    m_highlightStyle->addItem(tr("Glow"), 1);
    m_highlightStyle->addItem(tr("High contrast"), 2);
    m_highlightStyle->addItem(tr("Invert"), 3);
    highlightRow->addWidget(m_highlightStyle);
    feedbackBlock->addLayout(highlightRow);

    m_rootLayout->addLayout(feedbackBlock);
    m_rootLayout->addSpacing(12);


    //
    // ────────────────────────────────────────────────
    //  PREDICTION BLOCK
    // ────────────────────────────────────────────────
    //
    auto* predictionBlock = new QVBoxLayout();
    predictionBlock->setSpacing(4);
    predictionBlock->setContentsMargins(0,0,0,0);

    auto* predictionLabel = new QLabel(tr("Prediction"), this);
    predictionLabel->setProperty("aacBlockTitle", true);
    predictionBlock->addWidget(predictionLabel);

    predictionBlock->addWidget(m_predictive);
    predictionBlock->addWidget(m_coreSymbolsFirst);
    predictionBlock->addWidget(m_curatedStripDwell);

    m_rootLayout->addLayout(predictionBlock);
    m_rootLayout->addSpacing(12);


    //
    // ────────────────────────────────────────────────
    //  LAYOUT BLOCK
    // ────────────────────────────────────────────────
    //
    auto* layoutBlock = new QVBoxLayout();
    layoutBlock->setSpacing(4);
    layoutBlock->setContentsMargins(0,0,0,0);

    auto* layoutLabel = new QLabel(tr("Layout"), this);
    layoutLabel->setProperty("aacBlockTitle", true);
    layoutBlock->addWidget(layoutLabel);

    layoutBlock->addSpacing(4);
    auto* gridRow = new QHBoxLayout();
    gridRow->addWidget(new QLabel(tr("Grid size"), this));
    m_gridSize = new AACComboBox(m_aac, this);
    m_gridSize->addItem(tr("Large"), 0);
    m_gridSize->addItem(tr("Medium"), 1);
    m_gridSize->addItem(tr("Dense"), 2);
    gridRow->addWidget(m_gridSize);
    layoutBlock->addLayout(gridRow);

    m_rootLayout->addLayout(layoutBlock);
    m_rootLayout->addSpacing(12);


//
// ────────────────────────────────────────────────
//  COMMUNICATION BLOCK
// ────────────────────────────────────────────────
//
auto* commBlock = new QVBoxLayout();
commBlock->setSpacing(4);
commBlock->setContentsMargins(0,0,0,0);

auto* commLabel = new QLabel(tr("Communication"), this);
commLabel->setProperty("aacBlockTitle", true);
commBlock->addWidget(commLabel);

// Transmit mode row
auto* txRow = new QHBoxLayout();
txRow->addWidget(new QLabel(tr("Transmit mode"), this));

m_transmitMode = new AACComboBox(m_aac, this);

auto* spRow = new QHBoxLayout();
spRow->addWidget(new QLabel(tr("Sip‑and‑Puff Input"), this));

m_sipPuffTransport = new AACComboBox(m_aac, this);
m_sipPuffTransport->addItem("Auto‑detect", (int)SipPuffTransport::None);
m_sipPuffTransport->addItem("HID",         (int)SipPuffTransport::Hid);
m_sipPuffTransport->addItem("Serial",      (int)SipPuffTransport::Serial);
m_sipPuffTransport->addItem("BLE",         (int)SipPuffTransport::Ble);
m_sipPuffTransport->addItem("Qt Device",   (int)SipPuffTransport::QtDevice);
m_sipPuffTransport->addItem("Thread",      (int)SipPuffTransport::Thread);

spRow->addWidget(m_sipPuffTransport);
commBlock->addLayout(spRow);

m_autoReconnect = new AACToggle(tr("Reconnect automatically"), this);
commBlock->addWidget(m_autoReconnect);
m_speakIncoming = new AACToggle(tr("Speak incoming messages"), this);
commBlock->addWidget(m_speakIncoming);

// Order is AAC‑friendly: simplest → most automatic
m_transmitMode->addItem(tr("Toggle transmit"),      (int)BackendAdapter::AACTransmitMode::TapToToggle);
m_transmitMode->addItem(tr("Continuous"),         (int)BackendAdapter::AACTransmitMode::Continuous);
m_transmitMode->addItem(tr("Voice activation"),   (int)BackendAdapter::AACTransmitMode::VoiceActivation);
m_transmitMode->addItem(tr("Auto‑silence"),       (int)BackendAdapter::AACTransmitMode::AutoSilence);

txRow->addWidget(m_transmitMode);
commBlock->addLayout(txRow);

m_rootLayout->addLayout(commBlock);
m_rootLayout->addSpacing(12);

    //
    // ────────────────────────────────────────────────
    //  ACCESS TEST AREA BLOCK
    // ────────────────────────────────────────────────
    //
    auto* testBlock = new QVBoxLayout();
    testBlock->setSpacing(4);
    testBlock->setContentsMargins(0,0,0,0);

    auto* testLabel = new QLabel(tr("Access Test Area"), this);
    testLabel->setProperty("aacBlockTitle", true);
    testBlock->addWidget(testLabel);

    testBlock->addSpacing(4);
    auto* testRow = new QHBoxLayout();
    for (int i = 0; i < 3; ++i) {
        auto* btn = new AACKeyButton(QString(), m_aac, this);
        btn->setText(QString::number(i + 1));
        btn->setMinimumSize(80, 80);
        testRow->addWidget(btn);
        m_interactive.append(btn);
    }
    testBlock->addLayout(testRow);

    m_rootLayout->addLayout(testBlock);
    m_rootLayout->addSpacing(12);


    //
    // ────────────────────────────────────────────────
    //  PRESETS BLOCK
    // ────────────────────────────────────────────────
    //
    auto* presetBlock = new QVBoxLayout();
    presetBlock->setSpacing(4);
    presetBlock->setContentsMargins(0,0,0,0);

    auto* presetLabel = new QLabel(tr("Presets"), this);
    presetLabel->setProperty("aacBlockTitle", true);
    presetBlock->addWidget(presetLabel);

    presetBlock->addWidget(m_presetTouch);
    presetBlock->addWidget(m_presetEyeGaze);
    presetBlock->addWidget(m_presetSwitch);
    presetBlock->addWidget(m_presetCognitiveLow);
    presetBlock->addWidget(m_presetRecommended);
m_presetSipPuff = new AACKeyButton(tr("Sip‑and‑Puff"), m_aac, this);
presetBlock->addWidget(m_presetSipPuff);

    m_rootLayout->addLayout(presetBlock);
    m_rootLayout->addSpacing(16);


    //
    // ────────────────────────────────────────────────
    //  NAVIGATION
    // ────────────────────────────────────────────────
    //
    m_rootLayout->addWidget(m_resetButton);
    m_rootLayout->addSpacing(8);
    m_rootLayout->addWidget(m_speechSettingsButton);
    m_rootLayout->addSpacing(8);
    m_rootLayout->addWidget(m_backButton);
}

    //
    // ────────────────────────────────────────────────
    //  INTERACTIVE LIST
    // ────────────────────────────────────────────────
    //
    m_interactive << m_largeTargets << m_dwell << m_scanning
              << m_stepScanning << m_reduceScanSound
<< m_feedbackEnabled
                  << m_auditory << m_haptics
                  << m_ultraMinimal << m_oneHand << m_predictive
                  << m_coreSymbolsFirst << m_curatedStripDwell
<< m_sipPuffTransport
<< m_autoScanSpeed << m_stepScanSpeed
<< m_sipThreshold << m_puffThreshold << m_sipPuffSensitivity
<< m_sipPuffHold << m_dualSwitchAssign
<< m_sipPuffCalibrate << m_sipPuffSettingsButton
                << m_autoReconnect
<< m_speakIncoming
                  << m_gridSize << m_highlightStyle
                  << m_scanningSpeed << m_touchHoldDelay << m_dwellTime
                  << m_oneHandSide
                  << m_presetTouch << m_presetEyeGaze << m_presetSwitch
                  << m_presetCognitiveLow << m_presetRecommended << m_presetSipPuff

                  << m_resetButton << m_speechSettingsButton << m_backButton;

    //
    // ────────────────────────────────────────────────
    //  CONNECTIONS
    // ────────────────────────────────────────────────
    //
    connect(m_largeTargets,   &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
    connect(m_dwell,          &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
    connect(m_scanning,       &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
connect(m_stepScanning, &AACToggle::toggled,
        this, &AACSettingsScreen::applyToManager);

connect(m_reduceScanSound, &AACToggle::toggled,
        this, &AACSettingsScreen::applyToManager);
connect(m_feedbackEnabled, &AACToggle::toggled,
        this, &AACSettingsScreen::applyToManager);
    connect(m_auditory,       &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
    connect(m_haptics,        &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
    connect(m_ultraMinimal,   &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
    connect(m_oneHand,        &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
    connect(m_predictive,     &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);

    connect(m_coreSymbolsFirst,  &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
    connect(m_curatedStripDwell, &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
connect(m_autoReconnect, &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
connect(m_speakIncoming, &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
    connect(m_gridSize,       &AACComboBox::currentIndexChanged, this, &AACSettingsScreen::onGridSizeChanged);
    connect(m_highlightStyle, &AACComboBox::currentIndexChanged, this, &AACSettingsScreen::onHighlightStyleChanged);
    connect(m_scanningSpeed,  &AACSlider::valueChanged,          this, &AACSettingsScreen::onScanningSpeedChanged);
    connect(m_touchHoldDelay, &AACSlider::valueChanged,          this, &AACSettingsScreen::onTouchHoldDelayChanged);
    connect(m_oneHandSide,    &AACComboBox::currentIndexChanged, this, &AACSettingsScreen::applyToManager);

    connect(m_dwellTime, &AACSlider::valueChanged,
            this, [this](int v) {
                if (!m_aac)
                    return;
                AACModeFlags m = m_aac->modes();
                m.dwellTimeMs = v;
                m_aac->setModes(m);
            });

connect(m_transmitMode, &AACComboBox::currentIndexChanged,
        this, [this](int index) {
            if (!m_aac)
                return;

            // Forward to whoever owns the backend (AACMainWindow or controller)
            emit transmitModeChanged(index);
        });

    connect(m_presetTouch,        &AACKeyButton::clicked, this, &AACSettingsScreen::applyPresetTouch);
    connect(m_presetEyeGaze,      &AACKeyButton::clicked, this, &AACSettingsScreen::applyPresetEyeGaze);
    connect(m_presetSwitch,       &AACKeyButton::clicked, this, &AACSettingsScreen::applyPresetSwitch);
    connect(m_presetCognitiveLow, &AACKeyButton::clicked, this, &AACSettingsScreen::applyPresetCognitiveLow);
    connect(m_presetRecommended,  &AACKeyButton::clicked, this, &AACSettingsScreen::applyRecommendedDefaults);
connect(m_presetSipPuff, &AACKeyButton::clicked,
        this, &AACSettingsScreen::applyPresetSipPuff);

    connect(m_resetButton, &AACKeyButton::clicked, this, &AACSettingsScreen::applyRecommendedDefaults);

    connect(m_speechSettingsButton, &AACKeyButton::clicked,
            this, &AACSettingsScreen::speechSettingsRequested);

    connect(m_backButton, &AACKeyButton::clicked,
            this, &AACSettingsScreen::backRequested);
connect(m_autoScanSpeed, &AACSlider::valueChanged,
        this, &AACSettingsScreen::applyToManager);
connect(m_stepScanSpeed, &AACSlider::valueChanged,
        this, &AACSettingsScreen::applyToManager);

connect(m_sipThreshold, &AACSlider::valueChanged,
        this, &AACSettingsScreen::applyToManager);
connect(m_puffThreshold, &AACSlider::valueChanged,
        this, &AACSettingsScreen::applyToManager);
connect(m_sipPuffSensitivity, &AACSlider::valueChanged,
        this, &AACSettingsScreen::applyToManager);

connect(m_sipPuffHold, &AACComboBox::currentIndexChanged,
        this, &AACSettingsScreen::applyToManager);

connect(m_dualSwitchAssign, &AACComboBox::currentIndexChanged,
        this, &AACSettingsScreen::applyToManager);

connect(m_sipPuffCalibrate, &AACKeyButton::clicked,
        this, [this]() {
            // TODO: hook into your calibration routine
        });

connect(m_sipPuffSettingsButton, &AACKeyButton::clicked,
        this, &AACSettingsScreen::sipPuffSettingsRequested);
}

// ------------------------------------------------------------
// Sync with manager
// ------------------------------------------------------------

void AACSettingsScreen::syncFromManager()
{
    if (!m_aac)
        return;

    const AACModeFlags modes = m_aac->modes();
    onModesChanged(modes);
}

void AACSettingsScreen::onModesChanged(const AACModeFlags& modes)
{
    m_largeTargets->setChecked(modes.largeTargets);
    m_dwell->setChecked(modes.dwell);
    m_scanning->setChecked(modes.scanning);
    m_stepScanning->setChecked(modes.stepScanning);
    m_reduceScanSound->setChecked(modes.reduceScanningSoundIntensity);
    m_feedbackEnabled->setChecked(modes.feedbackEnabled);
    m_auditory->setChecked(modes.auditoryFeedback);
    m_haptics->setChecked(modes.hapticFeedback);
    m_ultraMinimal->setChecked(modes.ultraMinimal);
    m_oneHand->setChecked(modes.oneHandLayout);
    m_predictive->setChecked(modes.predictiveStrip);

    m_coreSymbolsFirst->setChecked(modes.coreSymbolsFirst);
    m_autoReconnect->setChecked(modes.autoReconnect);
    m_speakIncoming->setChecked(modes.speakIncomingMessages);
    m_curatedStripDwell->setChecked(modes.curatedStripDwell);

    m_dwellTime->setValue(modes.dwellTimeMs);

    // ⭐ Sip‑and‑Puff transport selector sync
    int idx = m_sipPuffTransport->findData((int)modes.sipPuffTransport);
    if (idx >= 0)
        m_sipPuffTransport->setCurrentIndex(idx);

m_autoScanSpeed->setValue(modes.autoScanSpeed);
m_stepScanSpeed->setValue(modes.stepScanSpeed);

m_sipThreshold->setValue(modes.sipThreshold);
m_puffThreshold->setValue(modes.puffThreshold);
m_sipPuffSensitivity->setValue(modes.sipPuffSensitivity);

m_sipPuffHold->setCurrentIndex(modes.sipPuffHoldBehaviour);
m_dualSwitchAssign->setCurrentIndex(modes.dualSwitchAssignment);
}

void AACSettingsScreen::applyToManager()
{
    if (!m_aac)
        return;

    AACModeFlags modes = m_aac->modes();
    modes.largeTargets      = m_largeTargets->isChecked();
    modes.dwell             = m_dwell->isChecked();
    modes.scanning          = m_scanning->isChecked();
modes.stepScanning = m_stepScanning->isChecked();
modes.reduceScanningSoundIntensity = m_reduceScanSound->isChecked();
modes.feedbackEnabled = m_feedbackEnabled->isChecked();
    modes.auditoryFeedback  = m_auditory->isChecked();
    modes.hapticFeedback    = m_haptics->isChecked();
    modes.ultraMinimal      = m_ultraMinimal->isChecked();
    modes.oneHandLayout     = m_oneHand->isChecked();
    modes.predictiveStrip   = m_predictive->isChecked();

    modes.coreSymbolsFirst  = m_coreSymbolsFirst->isChecked();
modes.autoReconnect = m_autoReconnect->isChecked();
modes.speakIncomingMessages = m_speakIncoming->isChecked();
    modes.curatedStripDwell = m_curatedStripDwell->isChecked();
modes.sipPuffTransport =
    (SipPuffTransport)m_sipPuffTransport->currentData().toInt();

modes.autoScanSpeed      = m_autoScanSpeed->value();
modes.stepScanSpeed      = m_stepScanSpeed->value();

modes.sipThreshold       = m_sipThreshold->value();
modes.puffThreshold      = m_puffThreshold->value();
modes.sipPuffSensitivity = m_sipPuffSensitivity->value();

modes.sipPuffHoldBehaviour = m_sipPuffHold->currentIndex();
modes.dualSwitchAssignment = m_dualSwitchAssign->currentIndex();

    m_aac->setModes(modes);
}

void AACSettingsScreen::applyPreset(const AACModeFlags& modes)
{
    if (!m_aac)
        return;

    m_aac->setModes(modes);
    onModesChanged(modes);
}

void AACSettingsScreen::applyRecommendedDefaults()
{
    AACModeFlags modes;

    modes.coreSymbolsFirst  = true;
    modes.curatedStripDwell = true;

    applyPreset(modes);
}

void AACSettingsScreen::applyPresetTouch()
{
    AACModeFlags modes;
    modes.largeTargets      = true;
    modes.dwell             = false;
    modes.scanning          = false;
    modes.predictiveStrip   = true;

    modes.coreSymbolsFirst  = false;
    modes.curatedStripDwell = false;

    applyPreset(modes);
}

void AACSettingsScreen::applyPresetEyeGaze()
{
    AACModeFlags modes;
    modes.largeTargets      = true;
    modes.dwell             = true;
    modes.scanning          = false;

    modes.coreSymbolsFirst  = false;
    modes.curatedStripDwell = false;

    applyPreset(modes);
}

void AACSettingsScreen::applyPresetSwitch()
{
    AACModeFlags modes;
    modes.largeTargets      = true;
    modes.dwell             = false;
    modes.scanning          = true;

    modes.coreSymbolsFirst  = true;
    modes.curatedStripDwell = true;

    applyPreset(modes);
}

void AACSettingsScreen::applyPresetCognitiveLow()
{
    AACModeFlags modes;
    modes.largeTargets      = true;
    modes.ultraMinimal      = true;

    modes.coreSymbolsFirst  = true;
    modes.curatedStripDwell = true;

    applyPreset(modes);
}

void AACSettingsScreen::applyPresetSipPuff()
{
    AACModeFlags modes;

    //
    // Sip‑and‑Puff is a binary activation modality.
    // It is NOT scanning, NOT dwell, NOT eye‑gaze.
    //
    modes.sipPuffTransport = SipPuffTransport::AutoDetect;
    modes.scanning         = false;
    modes.stepScanning     = false;
    modes.dwell            = false;

    //
    // Layout / usability
    //
    modes.largeTargets     = true;   // easier target acquisition
    modes.ultraMinimal     = false;  // optional, but usually not needed
    modes.oneHandLayout    = false;  // sip‑and‑puff users don't need one‑hand bias

    //
    // Prediction / strip behaviour
    //
    modes.predictiveStrip   = true;   // reduces effort
    modes.coreSymbolsFirst  = true;   // high‑value row first
    modes.curatedStripDwell = false;  // sip‑and‑puff users do NOT dwell

    applyPreset(modes);
}
// ------------------------------------------------------------
// Extra controls
// ------------------------------------------------------------

void AACSettingsScreen::onGridSizeChanged(int index)
{
    Q_UNUSED(index);
    applyToManager();
}

void AACSettingsScreen::onHighlightStyleChanged(int index)
{
    Q_UNUSED(index);
    applyToManager();
}

void AACSettingsScreen::onScanningSpeedChanged(int value)
{
    Q_UNUSED(value);
    applyToManager();
}

void AACSettingsScreen::onTouchHoldDelayChanged(int value)
{
    Q_UNUSED(value);
    applyToManager();
}
