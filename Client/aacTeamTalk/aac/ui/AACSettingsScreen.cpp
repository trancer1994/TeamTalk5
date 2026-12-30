#include "AACSettingsScreen.h"
#include "AACFramework.h"
#include "AACElementRegistry.h"
#include "AACKeyButton.h"
#include "AACToggle.h"
#include "AACSlider.h"
#include "AACComboBox.h"
#include "AACEarconRouter.h"
#include "AACFocusManager.h"
#include <QWheelEvent>
#include "backend/BackendAdapter.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QScopedValueRollback>

AACSettingsScreen::AACSettingsScreen(AACAccessibilityManager* aac,
                                     QWidget* parent)
    : AACScreenBase(aac, parent)
{
    setScreenTitle(tr("AAC Settings"));

    // The settings are on one long page. m_view shows as much of it as fits,
    // and Back, Up and Down stay below it.
    auto* screenLayout = new QVBoxLayout(this);
    screenLayout->setContentsMargins(0, 0, 0, 0);
    screenLayout->setSpacing(0);
    m_frame = new QWidget(this);
    m_frame->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    m_frame->installEventFilter(this);
    screenLayout->addWidget(m_frame, 1);
    m_view = new QWidget(m_frame);
    m_page = new QWidget(m_view);
    m_page->installEventFilter(this);
    m_alwaysThere = new QHBoxLayout();
    m_alwaysThere->setContentsMargins(12, 8, 12, 12);
    m_alwaysThere->setSpacing(12);
    screenLayout->addLayout(m_alwaysThere);

    m_rootLayout = new QVBoxLayout(m_page);
    m_rootLayout->setContentsMargins(12, 12, 12, 12);
    m_rootLayout->setSpacing(12);

    buildUI();
    syncFromManager();

    if (m_aac) {
        connect(m_aac, &AACAccessibilityManager::modesChanged,
                this, &AACSettingsScreen::onModesChanged);
        if (m_aac->focusManager()) {
            connect(m_aac->focusManager(), &AACFocusManager::focusChanged, this, [this](QWidget* control) {
                if (m_page->isAncestorOf(control))
                    showPart(partOf(control));
            });
        }
    }
}

// ------------------------------------------------------------
// Fitting every display size
// ------------------------------------------------------------

QBoxLayout* AACSettingsScreen::settingRow(int indent)
{
    auto* row = new QHBoxLayout();
    m_rows.append({row, indent});
    return row;
}

bool AACSettingsScreen::eventFilter(QObject* watched, QEvent* event)
{
    if ((watched == m_frame && event->type() == QEvent::Resize)
        || (watched == m_page && event->type() == QEvent::LayoutRequest)) {
        arrange();
    } else if (event->type() == QEvent::Wheel) {
        m_wheel += static_cast<QWheelEvent*>(event)->angleDelta().y();
        if (qAbs(m_wheel) >= 120) {
            const int part = m_part + (m_wheel > 0 ? -1 : 1);
            m_wheel = 0;
            if (part >= 0 && part < m_partTops.size())
                showPart(part);
        }
        return true;
    }
    return AACScreenBase::eventFilter(watched, event);
}

// Collects what must not be cut in half. A block's title stays with its first setting.
static void collectSettings(QLayout* layout, QVector<QRect>& settings, int& titleTop)
{
    for (int i = 0; i < layout->count(); ++i) {
        QLayoutItem* item = layout->itemAt(i);
        if (item->isEmpty())
            continue;
        if (auto* block = qobject_cast<QVBoxLayout*>(item->layout())) {
            collectSettings(block, settings, titleTop);
            continue;
        }
        QRect place = item->geometry();
        if (item->widget() && item->widget()->property("aacBlockTitle").toBool()) {
            if (titleTop < 0)
                titleTop = place.top();
            continue;
        }
        if (titleTop >= 0)
            place.setTop(titleTop);
        titleTop = -1;
        settings << place;
    }
}

// Splits the page into parts that fit the display. A setting is always in the same place
// in the same part, so people can learn where it is.
void AACSettingsScreen::arrange()
{
    const int width = m_frame->width();
    const int height = m_frame->height();
    if (m_arranging || width <= 0 || height <= 0)
        return;
    QScopedValueRollback<bool> arranging(m_arranging, true);
    QWidget* const wasShowing = firstShown();

    // Labels go beside their settings only when every row has room, so all rows match
    const QMargins margins = m_rootLayout->contentsMargins();
    int needed = 0;
    for (const SettingRow& row : std::as_const(m_rows)) {
        int rowWidth = row.indent;
        for (int i = 0; i < row.layout->count(); ++i) {
            QLayoutItem* item = row.layout->itemAt(i);
            auto* label = qobject_cast<QLabel*>(item->widget());
            rowWidth += (label ? label->fontMetrics().horizontalAdvance(label->text()) : item->sizeHint().width())
                + (i ? row.layout->spacing() : 0);
        }
        needed = qMax(needed, rowWidth);
    }
    const bool narrow = needed > width - margins.left() - margins.right();
    for (const SettingRow& row : std::as_const(m_rows)) {
        row.layout->setDirection(narrow ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
        row.layout->setContentsMargins(narrow ? 0 : row.indent, 0, 0, 0);
        auto* label = qobject_cast<QLabel*>(row.layout->itemAt(0)->widget());
        if (label && label->wordWrap() != narrow)
            label->setWordWrap(narrow);
    }

    const int pageWidth = qMax(width, m_rootLayout->totalMinimumSize().width());
    const int pageHeight = m_rootLayout->hasHeightForWidth()
        ? m_rootLayout->totalHeightForWidth(pageWidth) : m_rootLayout->totalSizeHint().height();
    m_page->resize(pageWidth, pageHeight);
    m_rootLayout->activate();

    QVector<QRect> settings;
    int titleTop = -1;
    collectSettings(m_rootLayout, settings, titleTop);
    m_partTops = {0};
    if (pageHeight > height) {
        for (const QRect& place : std::as_const(settings)) {
            if (place.bottom() >= m_partTops.last() + height && place.top() > m_partTops.last())
                m_partTops << place.top();
            while (place.bottom() >= m_partTops.last() + height) // taller than the display
                m_partTops << m_partTops.last() + height;
        }
    }

    QWidget* control = m_aac && m_aac->focusManager() ? m_aac->focusManager()->current() : nullptr;
    if (!control || !m_page->isAncestorOf(control))
        control = wasShowing;
    showPart(control ? partOf(control) : 0);
}

int AACSettingsScreen::partOf(QWidget* control) const
{
    const int top = control->mapTo(m_page, QPoint()).y();
    int part = 0;
    while (part + 1 < m_partTops.size() && m_partTops.at(part + 1) <= top)
        ++part;
    return part;
}

QWidget* AACSettingsScreen::firstShown() const
{
    for (QWidget* control : m_interactive)
        if (m_page->isAncestorOf(control) && !control->isHidden() && partOf(control) == m_part)
            return control;
    return nullptr;
}

// Nothing slides. The next part starts where this one ends, so no setting shows only partly.
void AACSettingsScreen::showPart(int part)
{
    if (m_partTops.isEmpty())
        return;
    m_part = qBound(0, part, int(m_partTops.size()) - 1);
    const int top = m_partTops.at(m_part);
    const int bottom = m_part + 1 < m_partTops.size() ? m_partTops.at(m_part + 1) : m_page->height();
    m_view->setGeometry(0, 0, m_frame->width(), qMin(bottom - top, m_frame->height()));
    m_page->move(0, -top);
}

// Up and Down leave AACFocus on the key, so it can be pressed again
void AACSettingsScreen::stepPart(int step)
{
    const int part = m_part + step;
    QString message;
    if (part < 0) {
        message = tr("Top of settings");
    } else if (part >= m_partTops.size()) {
        message = tr("Bottom of settings");
    } else {
        showPart(part);
        if (QWidget* first = firstShown()) {
            auto* button = qobject_cast<AACKeyButton*>(first);
            message = tr("Showing %1").arg(button && first->accessibleName().isEmpty() ? button->text() : first->accessibleName());
        }
    }
    if (m_aac && m_aac->focusManager())
        m_aac->focusManager()->announce(message);
}
QString AACSettingsScreen::contextualHelp() const
{
    return tr("AAC Settings. "
               "Choose how you control the app, with dwell, scanning, or sip and puff. "
               "Change large targets, high contrast, the app's sounds, and your transmit mode. "
               "Presets change several settings at once. "
               "Changes are kept straight away. "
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
    auto makeToggle = [this](const QString& words) {
        auto* toggle = new AACToggle(m_aac, this);
        toggle->setText(words);
        return toggle;
    };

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

    m_largeTargets = makeToggle(tr("Large targets"));
    accessBlock->addWidget(m_largeTargets);

    // High contrast (the look itself is in aac-highcontrast.qss)
    const QString highContrastHelp = tr("White words on black, with thick borders and big buttons.");
    m_highContrast = new AACToggle(m_aac, this);
    m_highContrast->setText(tr("High contrast"));
    m_highContrast->setAccessibleName(tr("High contrast"));
    m_highContrast->setAccessibleDescription(highContrastHelp);
    m_highContrast->setHelpText(highContrastHelp);
    if (m_aac && m_aac->registry()) {
        AACElementMetadata md;
        md.helpText = highContrastHelp;
        m_aac->registry()->setMetadata(m_highContrast, md);
    }
    accessBlock->addWidget(m_highContrast);

    m_dwell = makeToggle(tr("Dwell"));
    accessBlock->addWidget(m_dwell);

    // Dwell timing
    accessBlock->addSpacing(4);
    auto* dwellRow = settingRow(32);
    dwellRow->addWidget(new QLabel(tr("Dwell time (ms)"), this));
    m_dwellTime = new AACSlider(Qt::Horizontal, m_aac, this);
    m_dwellTime->setAccessibleName(tr("Dwell time (ms)"));
    m_dwellTime->setRange(300, 2000);
    m_dwellTime->setSingleStep(50);
    dwellRow->addWidget(m_dwellTime);
    accessBlock->addLayout(dwellRow);

    m_scanning = makeToggle(tr("Scanning"));
    accessBlock->addWidget(m_scanning);

// Step scanning toggle
m_stepScanning = makeToggle(tr("Step scanning (manual)"));
accessBlock->addWidget(m_stepScanning);

// Reduce scanning sound intensity
m_reduceScanSound = makeToggle(tr("Reduce scanning sound intensity"));
accessBlock->addWidget(m_reduceScanSound);

    // Scanning speed
    accessBlock->addSpacing(4);
    auto* scanRow = settingRow(32);
    scanRow->addWidget(new QLabel(tr("Scanning speed"), this));
    m_scanningSpeed = new AACSlider(Qt::Horizontal, m_aac, this);
    m_scanningSpeed->setAccessibleName(tr("Scanning speed"));
    m_scanningSpeed->setAccessibleDescription(tr("How fast scanning moves by itself. Higher is faster."));
    m_scanningSpeed->setToolTip(m_scanningSpeed->accessibleDescription());
    m_scanningSpeed->setRange(1, 10);
    if (m_aac->registry()) {
        AACElementMetadata md;
        md.label = m_scanningSpeed->accessibleName();
        md.helpText = m_scanningSpeed->accessibleDescription();
        m_aac->registry()->setMetadata(m_scanningSpeed, md);
    }
    scanRow->addWidget(m_scanningSpeed);
    accessBlock->addLayout(scanRow);

//
// ────────────────────────────────────────────────
//  ADVANCED ACCESS SETTINGS
// ────────────────────────────────────────────────
//

// ------------------------------------------------------------
// HOLDING THE SWITCH THAT MOVES, IN STEP SCANNING
// ------------------------------------------------------------
const QString repeatHelp = tr("In step scanning, holding the switch that moves goes on moving until you let go.");
m_repeatWhileHeld = makeToggle(tr("Repeat while held"));
m_repeatWhileHeld->setAccessibleDescription(repeatHelp);
m_repeatWhileHeld->setToolTip(repeatHelp);
if (m_aac->registry()) {
    AACElementMetadata md;
    md.label = tr("Repeat while held");
    md.helpText = repeatHelp;
    m_aac->registry()->setMetadata(m_repeatWhileHeld, md);
}
accessBlock->addWidget(m_repeatWhileHeld);

accessBlock->addSpacing(4);
auto* stepRow = settingRow(32);
stepRow->addWidget(new QLabel(tr("Step scanning speed"), this));

const QString stepHelp = tr("How fast step scanning moves while you hold the switch. Higher is faster.");
m_stepScanSpeed = new AACSlider(Qt::Horizontal, m_aac, this);
m_stepScanSpeed->setRange(1, 10);
m_stepScanSpeed->setSingleStep(1);
m_stepScanSpeed->setAccessibleName(tr("Step scanning speed"));
m_stepScanSpeed->setAccessibleDescription(stepHelp);
m_stepScanSpeed->setToolTip(stepHelp);
if (m_aac->registry()) {
    AACElementMetadata md;
    md.label = tr("Step scanning speed");
    md.helpText = stepHelp;
    md.speechText = tr("Step scanning speed");
    m_aac->registry()->setMetadata(m_stepScanSpeed, md);
}
stepRow->addWidget(m_stepScanSpeed);
accessBlock->addLayout(stepRow);


// ------------------------------------------------------------
// SIP-AND-PUFF THRESHOLDS
// ------------------------------------------------------------
accessBlock->addSpacing(4);
auto* sipRow = settingRow(32);
sipRow->addWidget(new QLabel(tr("Sip threshold"), this));

m_sipThreshold = new AACSlider(Qt::Horizontal, m_aac, this);
m_sipThreshold->setRange(1, 100);
m_sipThreshold->setValue(50);

m_sipThreshold->setAccessibleName(tr("Sip threshold"));
m_sipThreshold->setAccessibleDescription(tr("Adjust how strong a sip must be to activate."));
m_sipThreshold->setToolTip(tr("Lower values make sip activation easier."));

if (m_aac->registry()) {
    AACElementMetadata md;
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
auto* puffRow = settingRow(32);
puffRow->addWidget(new QLabel(tr("Puff threshold"), this));

m_puffThreshold = new AACSlider(Qt::Horizontal, m_aac, this);
m_puffThreshold->setRange(1, 100);
m_puffThreshold->setValue(50);

m_puffThreshold->setAccessibleName(tr("Puff threshold"));
m_puffThreshold->setAccessibleDescription(tr("Adjust how strong a puff must be to activate."));
m_puffThreshold->setToolTip(tr("Lower values make puff activation easier."));

if (m_aac->registry()) {
    AACElementMetadata md;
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
auto* sensRow = settingRow(32);
sensRow->addWidget(new QLabel(tr("Sip/Puff sensitivity"), this));

m_sipPuffSensitivity = new AACSlider(Qt::Horizontal, m_aac, this);
m_sipPuffSensitivity->setRange(1, 10);
m_sipPuffSensitivity->setValue(5);

m_sipPuffSensitivity->setAccessibleName(tr("Sip/Puff sensitivity"));
m_sipPuffSensitivity->setAccessibleDescription(tr("Adjust how responsive sip and puff detection is."));
m_sipPuffSensitivity->setToolTip(tr("Higher values make sip/puff detection more responsive."));

if (m_aac->registry()) {
    AACElementMetadata md;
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
auto* holdBehRow = settingRow(32);
holdBehRow->addWidget(new QLabel(tr("Sip/Puff hold behaviour"), this));

m_sipPuffHold = new AACComboBox(m_aac, this);
m_sipPuffHold->addItem(tr("None"), 0);
m_sipPuffHold->addItem(tr("Sip-hold = emergency stop"), 1);
m_sipPuffHold->addItem(tr("Puff-hold = cancel"), 2);

m_sipPuffHold->setAccessibleName(tr("Sip/Puff hold behaviour"));
m_sipPuffHold->setAccessibleDescription(tr("Choose what happens when sip or puff is held."));
m_sipPuffHold->setToolTip(tr("Useful for emergency stop or cancel actions."));

if (m_aac->registry()) {
    AACElementMetadata md;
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
m_sipPuffCalibrate->setAccessibleDescription(tr("Sets how strong a sip and a puff must be, from your own sips and puffs."));
m_sipPuffCalibrate->setToolTip(tr("Use this to calibrate sip and puff input for best accuracy."));

if (m_aac->registry()) {
    AACElementMetadata md;
    md.label = tr("Calibrate Sip-and-Puff");
    md.helpText = tr("Sets how strong a sip and a puff must be, from your own sips and puffs.");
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
    AACElementMetadata md;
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
auto* dualRow = settingRow(32);
dualRow->addWidget(new QLabel(tr("Dual switch assignment"), this));

m_dualSwitchAssign = new AACComboBox(m_aac, this);
m_dualSwitchAssign->addItem(tr("Next = Switch 1, Activate = Switch 2"), 0);
m_dualSwitchAssign->addItem(tr("Next = Switch 2, Activate = Switch 1"), 1);

m_dualSwitchAssign->setAccessibleName(tr("Dual switch assignment"));
m_dualSwitchAssign->setAccessibleDescription(tr("Choose which switch moves and which activates."));
m_dualSwitchAssign->setToolTip(tr("Useful for users with asymmetric motor ability."));

if (m_aac->registry()) {
    AACElementMetadata md;
    md.label = tr("Dual switch assignment");
    md.helpText = tr("Choose which switch moves and which activates.");
    md.speechText = tr("Dual switch assignment");
    m_aac->registry()->setMetadata(m_dualSwitchAssign, md);
}

dualRow->addWidget(m_dualSwitchAssign);
accessBlock->addLayout(dualRow);

// For switch boxes that type keys or click a mouse button
accessBlock->addSpacing(4);
m_learnSwitches = new AACKeyButton(tr("Set up switches"), m_aac, this);
const QString learnHelp = tr("Press your switches, so the app knows which ones they are. They work while scanning is on.");
m_learnSwitches->setAccessibleName(tr("Set up switches"));
m_learnSwitches->setAccessibleDescription(learnHelp);
m_learnSwitches->setToolTip(learnHelp);

if (m_aac->registry()) {
    AACElementMetadata md;
    md.label = tr("Set up switches");
    md.helpText = learnHelp;
    md.speechText = tr("Set up switches");
    m_aac->registry()->setMetadata(m_learnSwitches, md);
}

accessBlock->addWidget(m_learnSwitches);

    // Touch hold delay
    accessBlock->addSpacing(4);
    auto* holdRow = settingRow(32);
    holdRow->addWidget(new QLabel(tr("Touch hold delay"), this));
    m_touchHoldDelay = new AACSlider(Qt::Horizontal, m_aac, this);
    m_touchHoldDelay->setAccessibleName(tr("Touch hold delay"));
    m_touchHoldDelay->setRange(0, 2000);
    holdRow->addWidget(m_touchHoldDelay);
    accessBlock->addLayout(holdRow);

    m_oneHand = makeToggle(tr("One-hand mode"));
    m_oneHand->setAccessibleDescription(
        tr("On a wide display, keeps everything on one side, close to your hand. Phones stay the same."));
    accessBlock->addWidget(m_oneHand);

    // One-hand side
    accessBlock->addSpacing(4);
    auto* oneHandRow = settingRow(32);
    oneHandRow->addWidget(new QLabel(tr("One-hand side"), this));
    m_oneHandSide = new AACComboBox(m_aac, this);
    m_oneHandSide->setAccessibleName(tr("One-hand side"));
    m_oneHandSide->setAccessibleDescription(tr("Choose the side that everything moves to in One-hand mode."));
    m_oneHandSide->addItem(tr("Left"), AACModeFlags::OneHandLeft);
    m_oneHandSide->addItem(tr("Right"), AACModeFlags::OneHandRight);
    oneHandRow->addWidget(m_oneHandSide);
    accessBlock->addLayout(oneHandRow);

    m_ultraMinimal = makeToggle(tr("Ultra-minimal mode"));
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

    m_auditory = makeToggle(tr("Auditory feedback"));
    m_haptics  = makeToggle(tr("Haptic feedback"));
    feedbackBlock->addWidget(m_auditory);

    // How loud and how high the earcons are
    auto addEarconList = [&](const QString& name, const QString& help, const QStringList& choices) {
        auto* row = settingRow(32);
        row->addWidget(new QLabel(name, this));
        auto* list = new AACComboBox(m_aac, this);
        list->setAccessibleName(name);
        list->setAccessibleDescription(help);
        list->addItems(choices);
        if (m_aac && m_aac->registry()) {
            AACElementMetadata md = m_aac->registry()->metadata(list);
            md.helpText = help;
            m_aac->registry()->setMetadata(list, md);
        }
        row->addWidget(list);
        feedbackBlock->addSpacing(4);
        feedbackBlock->addLayout(row);
        return list;
    };
    m_earconVolume = addEarconList(tr("Sound volume"),
        tr("How loud the app's own sounds are. You hear each choice if Auditory feedback is on."),
        { tr("Very quiet"), tr("Quiet"), tr("Normal"), tr("Loud"), tr("Very loud") });
    m_earconPitch = addEarconList(tr("Sound pitch"),
        tr("How high the app's own sounds are. Choose lower if high sounds are hard to hear."),
        { tr("Very low"), tr("Low"), tr("Normal"), tr("High"), tr("Very high") });
    feedbackBlock->addSpacing(4);
    feedbackBlock->addWidget(m_haptics);

    feedbackBlock->addSpacing(4);
    auto* highlightRow = settingRow(0);
    highlightRow->addWidget(new QLabel(tr("Highlight style"), this));
    m_highlightStyle = new AACComboBox(m_aac, this);
    m_highlightStyle->setAccessibleName(tr("Highlight style"));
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

    m_predictive        = makeToggle(tr("Predictive strip"));
    m_coreSymbolsFirst  = makeToggle(tr("Core symbols first"));
    m_curatedStripDwell = makeToggle(tr("Dwell on core symbols"));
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
    auto* gridRow = settingRow(0);
    auto* gridLabel = new QLabel(tr("Grid size"), this);
    gridRow->addWidget(gridLabel);
    m_gridSize = new AACComboBox(m_aac, this);
    m_gridSize->setAccessibleName(tr("Grid size"));
    m_gridSize->addItem(tr("Large"), 0);
    m_gridSize->addItem(tr("Medium"), 1);
    m_gridSize->addItem(tr("Dense"), 2);
    gridRow->addWidget(m_gridSize);
    layoutBlock->addLayout(gridRow);
    for (QWidget* w : {static_cast<QWidget*>(layoutLabel), static_cast<QWidget*>(gridLabel),
                       static_cast<QWidget*>(m_gridSize)})
        w->setVisible(symbolGridShown()); // it is for the symbol grid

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
auto* txRow = settingRow(0);
txRow->addWidget(new QLabel(tr("Transmit mode"), this));

m_transmitMode = new AACComboBox(m_aac, this);
m_transmitMode->setAccessibleName(tr("Transmit mode"));

// Order is AAC‑friendly: simplest → most automatic
m_transmitMode->addItem(tr("Toggle transmit"),      (int)BackendAdapter::AACTransmitMode::TapToToggle);
m_transmitMode->addItem(tr("Continuous"),         (int)BackendAdapter::AACTransmitMode::Continuous);
m_transmitMode->addItem(tr("Voice activation"),   (int)BackendAdapter::AACTransmitMode::VoiceActivation);
m_transmitMode->addItem(tr("Auto‑silence"),       (int)BackendAdapter::AACTransmitMode::AutoSilence);

txRow->addWidget(m_transmitMode);
commBlock->addLayout(txRow);

auto* spRow = settingRow(0);
spRow->addWidget(new QLabel(tr("Sip and puff device"), this));

m_sipPuffTransport = new AACComboBox(m_aac, this);
m_sipPuffTransport->setAccessibleName(tr("Sip and puff device"));
m_sipPuffTransport->setAccessibleDescription(tr("Which one to use when more than one is connected. "
                                                "If the one you choose is not connected, the app uses another."));
m_sipPuffTransport->addItem(tr("Automatic"),       (int)SipPuffTransport::None);
m_sipPuffTransport->addItem(tr("Bluetooth"),       (int)SipPuffTransport::Ble);
#ifdef Q_OS_WIN // the only system where these can be read so far
m_sipPuffTransport->addItem(tr("Game controller"), (int)SipPuffTransport::QtDevice);
m_sipPuffTransport->addItem(tr("Joystick"),        (int)SipPuffTransport::Thread);
#endif
// USB (Hid) and Serial are left out until SipPuffManager has the numbers of the real devices

spRow->addWidget(m_sipPuffTransport);
commBlock->addLayout(spRow);

m_autoReconnect = makeToggle(tr("Reconnect automatically"));
commBlock->addWidget(m_autoReconnect);
m_speakIncoming = makeToggle(tr("Speak incoming messages"));
commBlock->addWidget(m_speakIncoming);
m_speakIntoChannel = makeToggle(tr("Speak into the channel too"));
m_speakIntoChannel->setAccessibleDescription(tr("When you press Speak, everybody in the channel hears your message. "
                                                "Private messages are only spoken on this device."));
commBlock->addWidget(m_speakIntoChannel);

const QString alwaysHelp = tr("Choosing the message box or a person opens the AAC keyboard straight away, "
                              "even with Enter on a real keyboard. "
                              "Turn this on if your switches type keys such as Tab and Enter.");
m_alwaysAACKeyboard = makeToggle(tr("Always open the AAC keyboard"));
m_alwaysAACKeyboard->setAccessibleDescription(alwaysHelp);
m_alwaysAACKeyboard->setToolTip(alwaysHelp);
if (m_aac->registry()) {
    AACElementMetadata md;
    md.label = tr("Always open the AAC keyboard");
    md.helpText = alwaysHelp;
    m_aac->registry()->setMetadata(m_alwaysAACKeyboard, md);
}
commBlock->addWidget(m_alwaysAACKeyboard);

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
        m_testButtons.append(btn);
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

    m_presetTouch        = new AACKeyButton(tr("Touch"), m_aac, this);
    m_presetEyeGaze      = new AACKeyButton(tr("Eye-gaze"), m_aac, this);
    m_presetSwitch       = new AACKeyButton(tr("Switch"), m_aac, this);
    m_presetCognitiveLow = new AACKeyButton(tr("Cognitive-low"), m_aac, this);
    m_presetRecommended  = new AACKeyButton(tr("Recommended"), m_aac, this);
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
    m_resetButton          = new AACKeyButton(tr("Reset to defaults"), m_aac, this);
    m_speechSettingsButton = new AACKeyButton(tr("Speech settings…"), m_aac, this);
    m_backButton           = new AACKeyButton(tr("Back"), m_aac, this);
    m_rootLayout->addWidget(m_resetButton);
    m_rootLayout->addSpacing(8);
    m_rootLayout->addWidget(m_speechSettingsButton);

    m_upButton   = new AACKeyButton(tr("Up"), m_aac, this);
    m_downButton = new AACKeyButton(tr("Down"), m_aac, this);
    m_upButton->setAccessibleDescription(tr("Shows the settings above."));
    m_downButton->setAccessibleDescription(tr("Shows the settings below."));
    for (AACKeyButton* key : {m_backButton, m_upButton, m_downButton}) {
        key->setMinimumHeight(80);
        key->setProperty("aacSharesRow", true);
        m_alwaysThere->addWidget(key, 1);
    }

    //
    // ────────────────────────────────────────────────
    //  INTERACTIVE LIST
    // ────────────────────────────────────────────────
    //
    // Top to bottom, as they are on the screen, so following AACFocus never jumps about
    m_interactive << m_largeTargets << m_highContrast << m_dwell << m_dwellTime
                  << m_scanning << m_stepScanning << m_reduceScanSound
                  << m_scanningSpeed;
    m_interactive << m_repeatWhileHeld << m_stepScanSpeed;
    m_interactive << m_sipThreshold << m_puffThreshold << m_sipPuffSensitivity
                  << m_sipPuffHold << m_sipPuffCalibrate << m_sipPuffSettingsButton
                  << m_dualSwitchAssign << m_learnSwitches << m_touchHoldDelay
                  << m_oneHand << m_oneHandSide << m_ultraMinimal
                  << m_auditory << m_earconVolume << m_earconPitch << m_haptics << m_highlightStyle
                  << m_predictive << m_coreSymbolsFirst << m_curatedStripDwell
                  << m_gridSize
                  << m_transmitMode << m_sipPuffTransport << m_autoReconnect << m_speakIncoming << m_speakIntoChannel
                  << m_alwaysAACKeyboard;
    for (AACKeyButton* btn : m_testButtons)
        m_interactive << btn;
    m_interactive << m_presetTouch << m_presetEyeGaze << m_presetSwitch
                  << m_presetCognitiveLow << m_presetRecommended << m_presetSipPuff
                  << m_resetButton << m_speechSettingsButton
                  << m_backButton << m_upButton << m_downButton;

    for (QWidget* control : std::as_const(m_interactive)) {
        if (auto* list = qobject_cast<AACComboBox*>(control))
            list->setWordWrap(true);
        else if (auto* button = qobject_cast<AACKeyButton*>(control); button && !m_testButtons.contains(button))
            button->setWordWrap(true);
        // Otherwise the mouse wheel would change a setting on its way past
        if (!qobject_cast<AACKeyButton*>(control))
            control->installEventFilter(this);
    }

    //
    // ────────────────────────────────────────────────
    //  CONNECTIONS
    // ────────────────────────────────────────────────
    //
    connect(m_largeTargets,   &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
    connect(m_highContrast, &AACToggle::toggled, this, [this](bool on) {
        if (!m_aac || m_syncing)
            return;
        AACModeFlags modes = m_aac->modes();
        modes.highContrast = on;
        m_aac->setModes(modes);
    });
    connect(m_dwell,          &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
    connect(m_scanning,       &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
connect(m_stepScanning, &AACToggle::toggled,
        this, &AACSettingsScreen::applyToManager);

connect(m_reduceScanSound, &AACToggle::toggled,
        this, &AACSettingsScreen::applyToManager);
    connect(m_auditory,       &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
    for (AACComboBox* list : {m_earconVolume, m_earconPitch}) {
        connect(list, &AACComboBox::currentIndexChanged, this, [this]() {
            if (!m_aac || m_syncing)
                return;
            applyToManager();
            if (m_aac->earcons())
                m_aac->earcons()->adjust(); // so the person hears their choice
        });
    }
    connect(m_haptics,        &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
    connect(m_ultraMinimal,   &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
    connect(m_oneHand,        &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
    connect(m_predictive,     &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);

    connect(m_coreSymbolsFirst,  &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
    connect(m_curatedStripDwell, &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
connect(m_autoReconnect, &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
connect(m_speakIncoming, &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
connect(m_speakIntoChannel, &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
connect(m_alwaysAACKeyboard, &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
    connect(m_gridSize,       &AACComboBox::currentIndexChanged, this, &AACSettingsScreen::onGridSizeChanged);
    connect(m_highlightStyle, &AACComboBox::currentIndexChanged, this, &AACSettingsScreen::onHighlightStyleChanged);
    connect(m_scanningSpeed,  &AACSlider::valueChanged,          this, &AACSettingsScreen::onScanningSpeedChanged);
    connect(m_touchHoldDelay, &AACSlider::valueChanged,          this, &AACSettingsScreen::onTouchHoldDelayChanged);
    connect(m_oneHandSide,    &AACComboBox::currentIndexChanged, this, &AACSettingsScreen::applyToManager);

    connect(m_dwellTime, &AACSlider::valueChanged,
            this, [this](int v) {
                if (!m_aac || m_syncing)
                    return;
                AACModeFlags m = m_aac->modes();
                m.dwellTimeMs = v;
                m_aac->setModes(m);
            });

connect(m_transmitMode, &AACComboBox::currentIndexChanged,
        this, [this](int index) {
            if (!m_aac || m_syncing)
                return;
            AACModeFlags m = m_aac->modes();
            m.transmitMode = index;
            m_aac->setModes(m);

            // Forward to whoever owns the backend (AACMainWindow or controller)
            emit transmitModeChanged(index);
        });

    connect(m_presetTouch,        &AACKeyButton::keyActivated, this, &AACSettingsScreen::applyPresetTouch);
    connect(m_presetEyeGaze,      &AACKeyButton::keyActivated, this, &AACSettingsScreen::applyPresetEyeGaze);
    connect(m_presetSwitch,       &AACKeyButton::keyActivated, this, &AACSettingsScreen::applyPresetSwitch);
    connect(m_presetCognitiveLow, &AACKeyButton::keyActivated, this, &AACSettingsScreen::applyPresetCognitiveLow);
    connect(m_presetRecommended,  &AACKeyButton::keyActivated, this, &AACSettingsScreen::applyRecommendedDefaults);
connect(m_presetSipPuff, &AACKeyButton::keyActivated,
        this, &AACSettingsScreen::applyPresetSipPuff);

    connect(m_resetButton, &AACKeyButton::keyActivated, this, &AACSettingsScreen::applyRecommendedDefaults);

    connect(m_speechSettingsButton, &AACKeyButton::keyActivated,
            this, &AACSettingsScreen::speechSettingsRequested);

    connect(m_upButton, &AACKeyButton::keyActivated, this, [this]() { stepPart(-1); });
    connect(m_downButton, &AACKeyButton::keyActivated, this, [this]() { stepPart(1); });
    connect(m_backButton, &AACKeyButton::keyActivated,
            this, &AACSettingsScreen::backRequested);
connect(m_sipPuffTransport, &AACComboBox::currentIndexChanged,
        this, &AACSettingsScreen::applyToManager);
connect(m_repeatWhileHeld, &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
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

connect(m_learnSwitches, &AACKeyButton::keyActivated,
        this, &AACSettingsScreen::learnSwitchesRequested);

connect(m_sipPuffCalibrate, &AACKeyButton::keyActivated,
        this, &AACSettingsScreen::calibrateRequested);

connect(m_sipPuffSettingsButton, &AACKeyButton::keyActivated,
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
    // Showing the settings must not send them back half way through
    QScopedValueRollback<bool> syncing(m_syncing, true);

    m_largeTargets->setChecked(modes.largeTargets);
    m_highContrast->setChecked(modes.highContrast);
    m_dwell->setChecked(modes.dwell);
    m_scanning->setChecked(modes.scanning);
    m_stepScanning->setChecked(modes.stepScanning);
    m_reduceScanSound->setChecked(modes.reduceScanningSoundIntensity);
    m_auditory->setChecked(modes.auditoryFeedback);
    m_earconVolume->setCurrentIndex(modes.earconVolume);
    m_earconPitch->setCurrentIndex(modes.earconPitch);
    m_haptics->setChecked(modes.hapticFeedback);
    m_ultraMinimal->setChecked(modes.ultraMinimal);
    m_oneHand->setChecked(modes.oneHandLayout);
    m_oneHandSide->setCurrentIndex(modes.oneHandSide);
    m_predictive->setChecked(modes.predictiveStrip);

    m_coreSymbolsFirst->setChecked(modes.coreSymbolsFirst);
    m_autoReconnect->setChecked(modes.autoReconnect);
    m_speakIncoming->setChecked(modes.speakIncomingMessages);
    m_speakIntoChannel->setChecked(modes.speakIntoChannel);
    m_alwaysAACKeyboard->setChecked(modes.alwaysAACKeyboard);
    m_transmitMode->setCurrentIndex(modes.transmitMode);
    m_curatedStripDwell->setChecked(modes.curatedStripDwell);

    m_dwellTime->setValue(modes.dwellTimeMs);

    // ⭐ Sip‑and‑Puff transport selector sync. One that is not in the list is Automatic.
    m_sipPuffTransport->setCurrentIndex(qMax(0, m_sipPuffTransport->findData((int)modes.sipPuffTransport)));

m_scanningSpeed->setValue(modes.autoScanSpeed);
m_repeatWhileHeld->setChecked(modes.repeatWhileHeld);
m_stepScanSpeed->setValue(modes.stepScanSpeed);

m_sipThreshold->setValue(modes.sipThreshold);
m_puffThreshold->setValue(modes.puffThreshold);
m_sipPuffSensitivity->setValue(modes.sipPuffSensitivity);

m_sipPuffHold->setCurrentIndex(modes.sipPuffHoldBehaviour);
m_dualSwitchAssign->setCurrentIndex(modes.dualSwitchAssignment);
}

void AACSettingsScreen::applyToManager()
{
    if (!m_aac || m_syncing)
        return;

    const AACModeFlags before = m_aac->modes();
    AACModeFlags modes = before;
    modes.largeTargets      = m_largeTargets->isChecked();
    modes.dwell             = m_dwell->isChecked();
    modes.scanning          = m_scanning->isChecked();
modes.stepScanning = m_stepScanning->isChecked();
modes.reduceScanningSoundIntensity = m_reduceScanSound->isChecked();
    modes.auditoryFeedback  = m_auditory->isChecked();
    modes.earconVolume      = m_earconVolume->currentIndex();
    modes.earconPitch       = m_earconPitch->currentIndex();
    modes.hapticFeedback    = m_haptics->isChecked();
    modes.ultraMinimal      = m_ultraMinimal->isChecked();
    modes.oneHandLayout     = m_oneHand->isChecked();
    modes.oneHandSide       = m_oneHandSide->currentIndex();
    modes.predictiveStrip   = m_predictive->isChecked();

    modes.coreSymbolsFirst  = m_coreSymbolsFirst->isChecked();
modes.autoReconnect = m_autoReconnect->isChecked();
modes.speakIncomingMessages = m_speakIncoming->isChecked();
modes.speakIntoChannel = m_speakIntoChannel->isChecked();
modes.alwaysAACKeyboard = m_alwaysAACKeyboard->isChecked();
    modes.curatedStripDwell = m_curatedStripDwell->isChecked();
modes.sipPuffTransport =
    (SipPuffTransport)m_sipPuffTransport->currentData().toInt();

modes.autoScanSpeed      = m_scanningSpeed->value();
modes.repeatWhileHeld = m_repeatWhileHeld->isChecked();
modes.stepScanSpeed  = m_stepScanSpeed->value();

modes.sipThreshold       = m_sipThreshold->value();
modes.puffThreshold      = m_puffThreshold->value();
modes.sipPuffSensitivity = m_sipPuffSensitivity->value();

modes.sipPuffHoldBehaviour = m_sipPuffHold->currentIndex();
modes.dualSwitchAssignment = m_dualSwitchAssign->currentIndex();

    // Dwell and scanning can't be on together. The one just turned on
    // wins, or its switch would go straight back off.
    if (modes.dwell && !before.dwell) {
        modes.scanning = false;
        modes.stepScanning = false;
    } else if ((modes.scanning && !before.scanning) || (modes.stepScanning && !before.stepScanning)) {
        modes.dwell = false;
    }

    m_aac->setModes(modes);
}

void AACSettingsScreen::applyPreset(const AACModeFlags& modes)
{
    if (!m_aac)
        return;

    // A preset is about how someone presses keys. It must not take away the
    // high contrast that they need to see them.
    AACModeFlags chosen = modes;
    chosen.highContrast = m_aac->modes().highContrast;
    // Nor turn the sounds on or off, or make them too quiet or too high to hear
    chosen.auditoryFeedback = m_aac->modes().auditoryFeedback;
    chosen.earconVolume = m_aac->modes().earconVolume;
    chosen.earconPitch = m_aac->modes().earconPitch;
    // Nor decide who hears them
    chosen.speakIntoChannel = m_aac->modes().speakIntoChannel;
    chosen.transmitMode = m_aac->modes().transmitMode;
    // Nor which keyboard they write with
    chosen.alwaysAACKeyboard = m_aac->modes().alwaysAACKeyboard;
    // Nor which hand they use
    chosen.oneHandSide = m_aac->modes().oneHandSide;
    // Nor whether a lost connection comes back by itself
    chosen.autoReconnect = m_aac->modes().autoReconnect;
    // Nor make scanning too fast for them to follow
    chosen.autoScanSpeed = m_aac->modes().autoScanSpeed;
    chosen.stepScanSpeed = m_aac->modes().stepScanSpeed;
    chosen.repeatWhileHeld = m_aac->modes().repeatWhileHeld;
    // Nor change what fits their body: how long they rest or hold, how strong
    // their sips and puffs are, and which switch does what
    chosen.dwellTimeMs = m_aac->modes().dwellTimeMs;
    chosen.touchHoldDelayMs = m_aac->modes().touchHoldDelayMs;
    chosen.sipThreshold = m_aac->modes().sipThreshold;
    chosen.puffThreshold = m_aac->modes().puffThreshold;
    chosen.sipPuffSensitivity = m_aac->modes().sipPuffSensitivity;
    chosen.sipPuffHoldBehaviour = m_aac->modes().sipPuffHoldBehaviour;
    chosen.dualSwitchAssignment = m_aac->modes().dualSwitchAssignment;
    chosen.moveSwitchKey = m_aac->modes().moveSwitchKey;
    chosen.chooseSwitchKey = m_aac->modes().chooseSwitchKey;
    // Nor change to another device
    chosen.sipPuffTransport = m_aac->modes().sipPuffTransport;

    m_aac->setModes(chosen);
    onModesChanged(m_aac->modes());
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
