#include "AACSettingsScreen.h"
#include <algorithm>
#include "AACInputController.h"
#include "AACFramework.h"
#include "backend/AACSoundSession.h"
#include "AACElementRegistry.h"
#include "AACKeepSettingScreen.h"
#include "AACKeyButton.h"
#include "AACToggle.h"
#include "AACSlider.h"
#include "AACComboBox.h"
#include "AACEarconRouter.h"
#include "AACFocusManager.h"
#include "AACKeyboardLanguages.h"
#include <QWheelEvent>
#include "backend/BackendAdapter.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QStyle>
#include <QLabel>
#include <QScopedValueRollback>

AACSettingsScreen::AACSettingsScreen(AACAccessibilityManager* aac,
                                     QWidget* parent)
    : AACScreenBase(aac, parent)
{
    setScreenTitle(tr("AAC Settings"));

    // One section is open at a time. m_view shows as much of it as fits, and Up, Down and Back
    // are always there, below it or at the side.
    m_outer = new QBoxLayout(QBoxLayout::TopToBottom, this);
    m_outer->setContentsMargins(0, 0, 0, 0);
    m_outer->setSpacing(0);
    m_frame = new QWidget(this);
    m_frame->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
    m_frame->installEventFilter(this);
    m_outer->addWidget(m_frame, 1);
    m_view = new QWidget(m_frame);
    m_page = new QWidget(m_view);
    m_page->installEventFilter(this);
    m_movers = new QWidget(this);
    m_moversLayout = new QBoxLayout(QBoxLayout::LeftToRight, m_movers);
    m_moversLayout->setContentsMargins(12, 8, 12, 12);
    m_moversLayout->setSpacing(12);
    m_outer->addWidget(m_movers);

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
    auto* cell = new QWidget(m_page);
    auto* row = new QBoxLayout(QBoxLayout::LeftToRight, cell);
    row->setContentsMargins(0, 0, 0, 0);
    m_rows.append({row, indent});
    return row;
}

void AACSettingsScreen::resizeEvent(QResizeEvent* event)
{
    AACScreenBase::resizeEvent(event);
    placeMovers();
    arrange();
}

void AACSettingsScreen::showEvent(QShowEvent* event)
{
    AACScreenBase::showEvent(event); // gives the controls their size
    placeMovers();
    arrange();
}

void AACSettingsScreen::changeEvent(QEvent* event)
{
    AACScreenBase::changeEvent(event);
    if (event->type() != QEvent::StyleChange || !isVisible())
        return;
    // High contrast was turned on or off here. Waits until every control has its new size.
    QMetaObject::invokeMethod(this, [this]() {
        placeMovers();
        arrange();
    }, Qt::QueuedConnection);
}

// Up, Down and Back are below the settings on an upright display. A wide one is short, so there
// they go at the side, one above the other, or with Up beside Down if even that is too tall.
void AACSettingsScreen::placeMovers()
{
    m_wide = width() > height() && width() >= 560;
    const bool highContrast = m_aac && m_aac->highContrastEnabled();
    const std::initializer_list<const AACKeyButton*> keys = {m_upButton, m_downButton, m_backButton};
    const auto wordOf = [](const AACKeyButton* key) {
        return key->fontMetrics().horizontalAdvance(key->text()) + 10; // and the border
    };
    int words = 0;
    for (const AACKeyButton* key : keys)
        words += wordOf(key);
    // On a small phone long words need some of the space around the keys
    const bool tight = !m_wide && words > width() - 4 * 12;
    const int side = tight ? 4 : 12;
    m_moversLayout->setContentsMargins(side, highContrast ? 8 - KeySpaceInHighContrast : 8,
                                       side, highContrast ? 8 - KeySpaceInHighContrast : 12);
    m_moversLayout->setSpacing(tight ? 8 : 12);
    m_upDown->setSpacing(tight ? 8 : 12);
    const QMargins margins = m_moversLayout->contentsMargins();
    int stacked = margins.top() + margins.bottom() + 2 * m_moversLayout->spacing();
    for (const AACKeyButton* key : keys)
        stacked += qMax(key->minimumHeight(), key->sizeHint().height());

    const auto turn = [](QBoxLayout* layout, QBoxLayout::Direction direction) {
        if (layout->direction() != direction)
            layout->setDirection(direction);
    };
    // Below the settings they are equally wide, unless one needs some of the others' room for its word
    // Up and Down share two thirds, less the space between them
    const int room = width() - margins.left() - margins.right() - m_moversLayout->spacing();
    const int each = (room * 2 / 3 - m_upDown->spacing()) / 2;
    const bool equal = m_wide || std::all_of(keys.begin(), keys.end(), [&](const AACKeyButton* key) {
        return wordOf(key) <= each;
    });
    turn(m_outer, m_wide ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
    turn(m_moversLayout, m_wide ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    turn(m_upDown, m_wide && stacked <= height() ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    // At the side the space goes above them, so Back is always at the bottom
    const int up = equal ? 1 : wordOf(m_upButton);
    const int down = equal ? 1 : wordOf(m_downButton);
    // Each has room for its word if there is enough for all three. Without a minimum here, each
    // would ask for more than there is.
    const bool wordsFit = !equal && words <= room - m_upDown->spacing();
    for (AACKeyButton* key : {m_upButton, m_downButton, m_backButton})
        key->setMinimumWidth(wordsFit ? qMax(AAC_MIN_TARGET, wordOf(key)) : AAC_MIN_TARGET);
    m_upDown->setStretch(0, up);
    m_upDown->setStretch(1, down);
    m_moversLayout->setStretch(1, m_wide ? 0 : up + down);
    m_moversLayout->setStretch(2, m_wide ? 0 : equal ? 1 : wordOf(m_backButton));
    int wide = 0;
    if (m_wide) {
        for (const AACKeyButton* key : keys)
            wide = qMax(wide, qMax(AAC_MIN_TARGET, key->sizeHint().width()));
        if (m_upDown->direction() == QBoxLayout::LeftToRight)
            wide = 2 * wide + m_upDown->spacing();
        wide = qMax(wide, 120) + margins.left() + margins.right();
    }
    m_movers->setMinimumWidth(wide);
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

// How much of the space above and below a setting is already part of it
int AACSettingsScreen::ownSpace(const QWidget* cell) const
{
    const bool highContrast = m_aac && m_aac->highContrastEnabled();
    return highContrast && qobject_cast<const AACKeyButton*>(cell) ? KeySpaceInHighContrast : 0;
}

static int heightOf(const QWidget* cell, int width)
{
    const int wanted = cell->hasHeightForWidth() ? cell->heightForWidth(width) : cell->sizeHint().height();
    return qMax(qMax(wanted, cell->minimumHeight()), AAC_MIN_TARGET);
}

// Puts the open section in one or two columns, and splits it into parts that fit the display.
// A setting is always in the same place in the same part, so people can learn where it is.
void AACSettingsScreen::arrange(bool again)
{
    const int width = m_frame->width();
    const int height = m_frame->height();
    if (m_arranging || m_sections.isEmpty() || width <= 0 || height <= 0)
        return;
    QScopedValueRollback<bool> arranging(m_arranging, true);
    QWidget* const wasShowing = firstShown();
    const QList<QWidget*>& cells = m_sections.at(m_section).cells;

    // A label has words as big as its setting. In high contrast the stylesheet sizes them.
    QVector<SettingRow> rows;
    for (const SettingRow& row : std::as_const(m_rows)) {
        if (!cells.contains(row.layout->parentWidget()))
            continue;
        rows << row;
        QWidget* label = row.layout->itemAt(0)->widget();
        const QWidget* control = row.layout->itemAt(1)->widget();
        const QVariant large = control->property("aacLargeTarget"); // for aac-highcontrast.qss
        if (label->property("aacLargeTarget") != large) {
            label->setProperty("aacLargeTarget", large);
            label->style()->unpolish(label);
            label->style()->polish(label);
        }
        if (!m_aac->highContrastEnabled() && label->font() != control->font())
            label->setFont(control->font());
    }

    constexpr int margin = 12;
    constexpr int gap = 8;
    const int room = width - 2 * margin;
    int columns = m_wide && cells.size() > 1 ? 2 : 1;
    int cellWidth = (room - (columns - 1) * margin) / columns;

    // Labels go beside their settings only when every row has room, so all rows match
    const auto fitLabels = [&]() {
        int needed = 0;
        for (const SettingRow& row : std::as_const(rows)) {
            const auto* label = qobject_cast<QLabel*>(row.layout->itemAt(0)->widget());
            needed = qMax(needed, (columns == 1 ? row.indent : 0) + row.layout->spacing()
                          + label->fontMetrics().horizontalAdvance(label->text())
                          + row.layout->itemAt(1)->sizeHint().width());
        }
        const bool narrow = needed > cellWidth;
        for (const SettingRow& row : std::as_const(rows)) {
            const auto direction = narrow ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight;
            if (row.layout->direction() != direction)
                row.layout->setDirection(direction);
            const QMargins indent(narrow || columns > 1 ? 0 : row.indent, 0, 0, 0);
            if (row.layout->contentsMargins() != indent)
                row.layout->setContentsMargins(indent);
            auto* label = qobject_cast<QLabel*>(row.layout->itemAt(0)->widget());
            if (label->wordWrap() != narrow)
                label->setWordWrap(narrow);
        }
    };
    fitLabels();
    if (columns == 2) {
        for (const QWidget* cell : cells) {
            if (cell->minimumSizeHint().width() > cellWidth) { // big words need the whole width
                columns = 1;
                cellWidth = room;
                fitLabels();
                break;
            }
        }
    }

    // The space that is seen between two settings is always the gap, also in high contrast
    const bool highContrast = m_aac && m_aac->highContrastEnabled();
    m_partTops = {0};
    int top = 0;
    int spaceBelow = 0; // that the row above already has
    for (int i = 0; i < cells.size(); i += columns) {
        int rowHeight = 0;
        int space = gap;
        for (int j = i; j < qMin(i + columns, int(cells.size())); ++j) {
            rowHeight = qMax(rowHeight, heightOf(cells.at(j), cellWidth));
            space = qMin(space, ownSpace(cells.at(j)));
        }
        const int above = i > 0 ? gap - spaceBelow - space : highContrast ? gap - space : margin;
        top += above;
        if (i > 0 && top + rowHeight > m_partTops.last() + height)
            m_partTops << top - above;
        while (top + rowHeight > m_partTops.last() + height) // taller than the display
            m_partTops << m_partTops.last() + height;
        for (int j = i; j < qMin(i + columns, int(cells.size())); ++j) {
            const QRect place(margin + (j - i) * (cellWidth + margin), top, cellWidth, rowHeight);
            cells.at(j)->setGeometry(QStyle::visualRect(layoutDirection(), QRect(0, 0, width, 0), place));
        }
        top += rowHeight;
        spaceBelow = space;
    }
    m_page->resize(width, top + margin);

    // Up and Down are only there when something does not fit
    for (AACKeyButton* key : {m_upButton, m_downButton})
        if (key->isHidden() == (m_partTops.size() > 1))
            key->setVisible(m_partTops.size() > 1);

    QWidget* control = m_aac && m_aac->focusManager() ? m_aac->focusManager()->current() : nullptr;
    if (!control || !m_page->isAncestorOf(control) || !control->isVisibleTo(m_page))
        control = wasShowing;
    showPart(control ? partOf(control) : 0);

    // Up and Down can change the room, such as when a tablet is turned. Then the parts are for
    // the old room, and a setting would be cut off.
    if (again && m_frame->size() != QSize(width, height)) {
        m_arranging = false;
        arrange(false);
    }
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
        if (m_page->isAncestorOf(control) && control->isVisibleTo(m_page) && partOf(control) == m_part)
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
        //: %1 is the name of the screen. Said when nothing more is above.
        message = tr("Top of %1").arg(m_title);
    } else if (part >= m_partTops.size()) {
        //: %1 is the name of the screen. Said when nothing more is below.
        message = tr("Bottom of %1").arg(m_title);
    } else {
        showPart(part);
        if (QWidget* first = firstShown()) {
            auto* button = qobject_cast<AACKeyButton*>(first);
            //: %1 is the first setting that can be seen now
            message = tr("Showing %1").arg(button && first->accessibleName().isEmpty() ? button->text() : first->accessibleName());
        }
    }
    if (m_aac && m_aac->focusManager())
        m_aac->focusManager()->announce(message);
}

// ------------------------------------------------------------
// Sections
// ------------------------------------------------------------

void AACSettingsScreen::showList()
{
    if (m_section != 0)
        openSection(0);
}

bool AACSettingsScreen::goBack()
{
    if (m_section != 0)
        openSection(0);
    else
        emit backRequested();
    return true;
}

void AACSettingsScreen::openSection(int section)
{
    const int from = m_section;
    m_section = section;
    for (int i = 0; i < m_sections.size(); ++i)
        for (QWidget* cell : std::as_const(m_sections.at(i).cells))
            cell->setVisible(i == section);
    setScreenTitle(m_sections.at(section).name);
    m_part = 0;

    auto* focus = m_aac->focusManager();
    if (!isVisible()) {
        focus->forgetScreen(this);
        return;
    }
    m_aac->layoutEngine()->applyLayout(this);
    placeMovers();
    arrange();
    emitInitialTitle();
    if (section != 0) // on the way back, the key they are on again is enough
        m_aac->speechEngine()->speakNotification(m_title, SpeechPriority::System);
    focus->focusOn(section != 0 ? m_sections.at(section).controls.first() : m_sections.at(from).opener);
}

QString AACSettingsScreen::contextualHelp() const
{
    const Section& open = m_sections.at(m_section);
    if (m_section != 0)
        //: %1 is a group of settings, %2 is a sentence about it
        return tr("%1. %2 Changes are kept straight away. "
                  "Press Escape to go back to AAC Settings.").arg(open.name, open.help);
    return tr("AAC Settings. "
               "Each key opens its own settings. "
               "Large targets and high contrast are in the first one. "
               "Changes are kept straight away. "
               "Press F2 for Speech Settings. "
               "Press F3 for App Settings. "
               "Press Escape to go back.");
}

QString AACSettingsScreen::screenLevelHelp() const
{
    const Section& open = m_sections.at(m_section);
    //: %1 is a group of settings, %2 is a sentence about it
    return tr("%1. %2").arg(open.name, open.help);
}

QString AACSettingsScreen::contextualHelpForElement(const QString& id) const
{
    for (const Section& section : m_sections)
        if (section.opener && section.opener->objectName() == id)
            return section.help;
    for (const AACKeyButton* key : {m_presetTouch, m_presetEyeGaze, m_presetSwitch, m_presetCognitiveLow, m_presetSipPuff, m_resetButton, m_putBackKey})
        if (key->objectName() == id)
            return key->accessibleDescription();
    return QString();
}

// ------------------------------------------------------------
// AACScreenAdapter overrides
// ------------------------------------------------------------

// Only the open section, so nothing in the others is scaled, scanned or reached
QList<QWidget*> AACSettingsScreen::interactiveWidgets() const
{
    if (m_sections.isEmpty())
        return {};
    return m_sections.at(m_section).controls + QList<QWidget*>{m_upButton, m_downButton, m_backButton};
}

QList<QWidget*> AACSettingsScreen::primaryWidgets() const
{
    return interactiveWidgets();
}

// arrange() places everything itself
QLayout* AACSettingsScreen::rootLayout() const
{
    return nullptr;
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


    m_largeTargets = makeToggle(tr("Large targets"));

    // High contrast (the look itself is in aac-highcontrast.qss)
    const QString highContrastHelp = tr("White words on black, with thick borders and big buttons.");
    m_highContrast = new AACToggle(m_aac, this);
    m_highContrast->setText(tr("High contrast"));
    //: Colours that are easier to see, as in Windows
    m_highContrast->setAccessibleName(tr("High contrast"));
    m_highContrast->setAccessibleDescription(highContrastHelp);
    m_highContrast->setHelpText(highContrastHelp);
    if (m_aac && m_aac->registry()) {
        AACElementMetadata md;
        md.helpText = highContrastHelp;
        m_aac->registry()->setMetadata(m_highContrast, md);
    }

    //: Choosing something by keeping the mouse or eye gaze on it. Use the word that AAC users know.
    m_dwell = makeToggle(tr("Dwell"));

    // Dwell timing
    auto* dwellRow = settingRow(32);
    dwellRow->addWidget(new QLabel(tr("Dwell time (ms)"), this));
    m_dwellTime = new AACSlider(Qt::Horizontal, m_aac, this);
    m_dwellTime->setAccessibleName(tr("Dwell time (ms)"));
    m_dwellTime->setRange(300, 2000);
    m_dwellTime->setSingleStep(50);
    dwellRow->addWidget(m_dwellTime);

    //: The app goes from one control to the next, and a switch chooses. Not scanning a picture or a QR code.
    m_scanning = makeToggle(tr("Scanning"));

// Step scanning toggle
m_stepScanning = makeToggle(tr("Step scanning (manual)"));

// Reduce scanning sound intensity
m_reduceScanSound = makeToggle(tr("Reduce scanning sound intensity"));

    // Scanning speed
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

// ------------------------------------------------------------
// STEP SCANNING WITH ONE SWITCH
// ------------------------------------------------------------
const QString holdHelp = tr("Step scanning with one switch. A short press moves, and holding your switch chooses. "
                            "You try it before it is turned on. While it is on, \"Repeat while held\" does nothing, "
                            "and on controllers and joysticks \"Sip/Puff hold behaviour\" does nothing.");
m_holdToChoose = makeToggle(tr("Hold to choose"));
m_holdToChoose->setAsksFirst(true);
m_holdToChoose->setAccessibleDescription(holdHelp);
m_holdToChoose->setToolTip(holdHelp);
if (m_aac->registry()) {
    AACElementMetadata md;
    md.label = tr("Hold to choose");
    md.helpText = holdHelp;
    m_aac->registry()->setMetadata(m_holdToChoose, md);
}

auto* holdTimeRow = settingRow(32);
holdTimeRow->addWidget(new QLabel(tr("Hold time (ms)"), this));
const QString holdTimeHelp = tr("How long you hold your switch before it chooses. 1000 is one second.");
m_holdTime = new AACSlider(Qt::Horizontal, m_aac, this);
m_holdTime->setRange(500, 3000);
m_holdTime->setSingleStep(250);
m_holdTime->setPageStep(250);
m_holdTime->setAccessibleName(tr("Hold time (ms)"));
m_holdTime->setAccessibleDescription(holdTimeHelp);
m_holdTime->setToolTip(holdTimeHelp);
if (m_aac->registry()) {
    AACElementMetadata md;
    md.label = tr("Hold time (ms)");
    md.helpText = holdTimeHelp;
    m_aac->registry()->setMetadata(m_holdTime, md);
}
holdTimeRow->addWidget(m_holdTime);


// ------------------------------------------------------------
// SIP-AND-PUFF THRESHOLDS
// ------------------------------------------------------------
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


// ------------------------------------------------------------
// PUFF THRESHOLDS
// ------------------------------------------------------------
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


// ------------------------------------------------------------
// SIP-AND-PUFF SENSITIVITY
// ------------------------------------------------------------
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


// ------------------------------------------------------------
// SIP-AND-PUFF HOLD BEHAVIOURS
// ------------------------------------------------------------
auto* holdBehRow = settingRow(32);
holdBehRow->addWidget(new QLabel(tr("Sip/Puff hold behaviour"), this));

m_sipPuffHold = new AACComboBox(m_aac, this);
//: Holding a sip or a puff does nothing extra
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


// ------------------------------------------------------------
// SIP-AND-PUFF CALIBRATION BUTTON
// ------------------------------------------------------------
m_sipPuffCalibrate = new AACKeyButton(tr("Calibrate Sip-and-Puff"), m_aac, this);

//: Sip and puff is using a device by breathing in and out through a tube
m_sipPuffCalibrate->setAccessibleName(tr("Calibrate Sip-and-Puff"));
m_sipPuffCalibrate->setAccessibleDescription(tr("Learns your sips and puffs: which buttons they are, or how strong they must be."));
m_sipPuffCalibrate->setToolTip(tr("Use this when a sip or a puff does nothing, or the wrong thing."));

if (m_aac->registry()) {
    AACElementMetadata md;
    md.label = tr("Calibrate Sip-and-Puff");
    md.helpText = tr("Learns your sips and puffs: which buttons they are, or how strong they must be.");
    md.speechText = tr("Calibrate Sip-and-Puff");
    m_aac->registry()->setMetadata(m_sipPuffCalibrate, md);
}


// ------------------------------------------------------------
// SIP-AND-PUFF SETTINGS SCREEN BUTTON
// ------------------------------------------------------------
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


// ------------------------------------------------------------
// DUAL SWITCH ASSIGNMENT
// ------------------------------------------------------------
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

// For switch boxes that type keys or click a mouse button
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


    // Touch hold delay
    auto* holdRow = settingRow(32);
    holdRow->addWidget(new QLabel(tr("Touch hold delay"), this));
    m_touchHoldDelay = new AACSlider(Qt::Horizontal, m_aac, this);
    m_touchHoldDelay->setAccessibleName(tr("Touch hold delay"));
    m_touchHoldDelay->setRange(0, 2000);
    m_touchHoldDelay->setSingleStep(50); // the same as dwell time
    m_touchHoldDelay->setPageStep(50);
    const QString touchHoldHelp = tr("How long to hold your finger on a key before it counts. 1000 is one second. 0 means straight away.");
    m_touchHoldDelay->setAccessibleDescription(touchHoldHelp);
    m_touchHoldDelay->setToolTip(touchHoldHelp);
    if (m_aac->registry()) {
        AACElementMetadata md;
        md.label = tr("Touch hold delay");
        md.helpText = touchHoldHelp;
        m_aac->registry()->setMetadata(m_touchHoldDelay, md);
    }
    holdRow->addWidget(m_touchHoldDelay);

    m_oneHand = makeToggle(tr("One-hand mode"));
    m_oneHand->setAccessibleDescription(
        tr("On a wide display, keeps everything on one side, close to your hand. Phones stay the same."));

    // One-hand side
    auto* oneHandRow = settingRow(32);
    oneHandRow->addWidget(new QLabel(tr("One-hand side"), this));
    m_oneHandSide = new AACComboBox(m_aac, this);
    m_oneHandSide->setAccessibleName(tr("One-hand side"));
    m_oneHandSide->setAccessibleDescription(tr("Choose the side that everything moves to in One-hand mode."));
    //: The left side of the screen, for one hand
    m_oneHandSide->addItem(tr("Left"), AACModeFlags::OneHandLeft);
    //: The right side of the screen, for one hand
    m_oneHandSide->addItem(tr("Right"), AACModeFlags::OneHandRight);
    oneHandRow->addWidget(m_oneHandSide);

    m_ultraMinimal = makeToggle(tr("Ultra-minimal mode"));


    //
    // ────────────────────────────────────────────────
    //  FEEDBACK BLOCK
    // ────────────────────────────────────────────────
    //


    m_auditory = makeToggle(tr("Auditory feedback"));
    //: Vibration
    m_haptics  = makeToggle(tr("Haptic feedback"));
    m_scanVibration = makeToggle(tr("Vibrate when scanning moves"));
    const QString scanVibrationHelp = tr("One soft tap for each step of scanning. It needs Haptic feedback, and a device that can vibrate.");
    m_scanVibration->setAccessibleDescription(scanVibrationHelp);
    m_scanVibration->setToolTip(scanVibrationHelp);
    if (m_aac->registry()) {
        AACElementMetadata md = m_aac->registry()->metadata(m_scanVibration);
        md.helpText = scanVibrationHelp;
        m_aac->registry()->setMetadata(m_scanVibration, md);
    }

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
        return list;
    };
    m_earconVolume = addEarconList(tr("Sound volume"),
        tr("How loud the app's own sounds are. You hear each choice if Auditory feedback is on."),
        { tr("Very quiet"), /*: How loud the app's sounds are */ tr("Quiet"), /*: How loud, or how high, the app's sounds are */ tr("Normal"), tr("Loud"), tr("Very loud") });
    m_earconPitch = addEarconList(tr("Sound pitch"),
        tr("How high the app's own sounds are. Choose lower if high sounds are hard to hear."),
        { tr("Very low"), /*: How high the app's sounds are. A low sound is deep, not quiet. */ tr("Low"), tr("Normal"), /*: How high the app's sounds are, not how loud */ tr("High"), tr("Very high") });

    auto* highlightRow = settingRow(0);
    highlightRow->addWidget(new QLabel(tr("Highlight style"), this));
    m_highlightStyle = new AACComboBox(m_aac, this);
    m_highlightStyle->setAccessibleName(tr("Highlight style"));
    //: A line around the control they are on. Not the sound of a telephone.
    m_highlightStyle->addItem(tr("Ring"), 0);
    //: A soft light around the control they are on
    m_highlightStyle->addItem(tr("Glow"), 1);
    m_highlightStyle->addItem(tr("High contrast"), 2);
    //: The control they are on swaps its light and dark colours
    m_highlightStyle->addItem(tr("Invert"), 3);
    highlightRow->addWidget(m_highlightStyle);


    //
    // ────────────────────────────────────────────────
    //  PREDICTION BLOCK
    // ────────────────────────────────────────────────
    //


    //: A row of keys that suggests words
    m_predictive        = makeToggle(tr("Predictive strip"));
    m_coreSymbolsFirst  = makeToggle(tr("Core symbols first"));
    m_curatedStripDwell = makeToggle(tr("Dwell on core symbols"));


    //
    // ────────────────────────────────────────────────
    //  LAYOUT BLOCK
    // ────────────────────────────────────────────────
    //


    auto* gridRow = settingRow(0);
    auto* gridLabel = new QLabel(tr("Grid size"), this);
    gridRow->addWidget(gridLabel);
    m_gridSize = new AACComboBox(m_aac, this);
    m_gridSize->setAccessibleName(tr("Grid size"));
    //: How big the squares of the grid are
    m_gridSize->addItem(tr("Large"), 0);
    m_gridSize->addItem(tr("Medium"), 1);
    //: Many small squares, close together
    m_gridSize->addItem(tr("Dense"), 2);
    gridRow->addWidget(m_gridSize);


//
// ────────────────────────────────────────────────
//  COMMUNICATION BLOCK
// ────────────────────────────────────────────────
//


// Transmit mode row
auto* txRow = settingRow(0);
//: How their microphone is turned on for other people
txRow->addWidget(new QLabel(tr("Transmit mode"), this));

m_transmitMode = new AACComboBox(m_aac, this);
m_transmitMode->setAccessibleName(tr("Transmit mode"));

// Order is AAC‑friendly: simplest → most automatic
//: Pressing once turns the microphone on, and pressing again turns it off
m_transmitMode->addItem(tr("Toggle transmit"),      (int)BackendAdapter::AACTransmitMode::TapToToggle);
//: The microphone is always on
m_transmitMode->addItem(tr("Continuous"),         (int)BackendAdapter::AACTransmitMode::Continuous);
//: The microphone turns on when they talk
m_transmitMode->addItem(tr("Voice activation"),   (int)BackendAdapter::AACTransmitMode::VoiceActivation);
//: The microphone turns off by itself when it is quiet
m_transmitMode->addItem(tr("Auto‑silence"),       (int)BackendAdapter::AACTransmitMode::AutoSilence);

txRow->addWidget(m_transmitMode);

auto* spRow = settingRow(0);
spRow->addWidget(new QLabel(tr("Sip and puff device"), this));

m_sipPuffTransport = new AACComboBox(m_aac, this);
m_sipPuffTransport->setAccessibleName(tr("Sip and puff device"));
m_sipPuffTransport->setAccessibleDescription(tr("Which one to use when more than one is connected. "
                                                "If the one you choose is not connected, the app uses another."));
m_sipPuffTransport->addItem(tr("Automatic"),       (int)SipPuffTransport::None);
if (breathOnlyDevicesShown())
    m_sipPuffTransport->addItem(tr("Bluetooth"),   (int)SipPuffTransport::Ble);
#ifdef Q_OS_WIN // the only system where these can be read so far
m_sipPuffTransport->addItem(tr("Game controller"), (int)SipPuffTransport::QtDevice);
m_sipPuffTransport->addItem(tr("Joystick"),        (int)SipPuffTransport::Thread);
#endif
// USB (Hid) and Serial are left out for the same reason as Bluetooth

spRow->addWidget(m_sipPuffTransport);

const QString swapHelp = tr("Turn this on if a sip does what a puff should do. "
                            "It is for devices that are the wrong way round.");
m_swapSipPuff = makeToggle(tr("Swap sip and puff"));
m_swapSipPuff->setAccessibleDescription(swapHelp);
m_swapSipPuff->setToolTip(swapHelp);
if (m_aac->registry()) {
    AACElementMetadata md;
    md.label = tr("Swap sip and puff");
    md.helpText = swapHelp;
    m_aac->registry()->setMetadata(m_swapSipPuff, md);
}

    if (deviceHasEarpiece()) {
        //: The small speaker at the top of a phone, which is held to the ear
        m_useEarpiece = makeToggle(tr("Use the earpiece"));
        m_useEarpiece->setAccessibleDescription(
            tr("Hold the phone to your ear to hear the channel and the app's voice. When this is off, "
               "they come out of the loudspeaker. Headphones are used when they are connected."));
    }

m_autoReconnect = makeToggle(tr("Reconnect automatically"));
m_speakIncoming = makeToggle(tr("Speak incoming messages"));
m_speakIncoming->setAccessibleDescription(tr("Reads out who wrote, and the whole message. While your microphone is on, "
                                             "it only says who wrote you a private message."));
m_speakIntoChannel = makeToggle(tr("Speak into the channel too"));
m_speakIntoChannel->setAccessibleDescription(tr("When you press Speak, everybody in the channel hears your message. "
                                                "Private messages are only spoken on this device."));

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

auto* languageRow = settingRow(0);
languageRow->addWidget(new QLabel(tr("Keyboard language"), this));
m_keyboardLanguage = new AACComboBox(m_aac, this);
m_keyboardLanguage->setAccessibleName(tr("Keyboard language"));
m_keyboardLanguage->setAccessibleDescription(tr("The letters and accents on the AAC keyboard. This computer's language gives %1.")
                                                 .arg(AACKeyboardLanguages::ofComputer().name));
m_keyboardLanguage->addItem(tr("Same as this computer"), QString());
for (const AACKeyboardLanguage& language : AACKeyboardLanguages::all())
    m_keyboardLanguage->addItem(language.name, language.code);
languageRow->addWidget(m_keyboardLanguage);


    //
    // ────────────────────────────────────────────────
    //  ACCESS TEST AREA BLOCK
    // ────────────────────────────────────────────────
    //


    auto* testKeys = new QWidget(this);
    auto* testRow = new QHBoxLayout(testKeys);
    testRow->setContentsMargins(0, 0, 0, 0);
    for (int i = 0; i < 3; ++i) {
        auto* btn = new AACKeyButton(QString(), m_aac, this);
        btn->setText(QString::number(i + 1));
        btn->setMinimumSize(80, 80);
        testRow->addWidget(btn);
        m_testButtons.append(btn);
    }


    //
    // ────────────────────────────────────────────────
    //  PRESETS BLOCK
    // ────────────────────────────────────────────────
    //


    //: Settings for people who use a touch screen
    m_presetTouch        = new AACKeyButton(tr("Touch"), m_aac, this);
    m_presetEyeGaze      = new AACKeyButton(tr("Eye-gaze"), m_aac, this);
    //: Settings for people who use a switch, which is a big button that they press to use the app
    m_presetSwitch       = new AACKeyButton(tr("Switch"), m_aac, this);
    //: Settings that ask less thinking and remembering. Please choose a respectful word.
    m_presetCognitiveLow = new AACKeyButton(tr("Cognitive-low"), m_aac, this);
m_presetSipPuff = new AACKeyButton(tr("Sip‑and‑Puff"), m_aac, this);


    //
    // ────────────────────────────────────────────────
    //  NAVIGATION
    // ────────────────────────────────────────────────
    //
    m_resetButton          = new AACKeyButton(tr("Reset to defaults"), m_aac, this);
    m_putBackKey = new AACKeyButton(tr("Put it back"), m_aac, this);
    const auto helpFor = [](AACKeyButton* key, const char* id, const QString& help) {
        key->setObjectName(QLatin1String(id));
        key->setAccessibleDescription(help);
    };
    helpFor(m_presetTouch, "presetTouch", tr("Large targets and the predictive strip on. Dwell and scanning off."));
    helpFor(m_presetEyeGaze, "presetEyeGaze", tr("Large targets and dwell on. Scanning and the predictive strip off."));
    helpFor(m_presetSwitch, "presetSwitch", tr("Large targets and scanning on. Dwell and the predictive strip off. Step scanning stays on if you use it."));
    helpFor(m_presetCognitiveLow, "presetCognitiveLow", tr("Large targets and ultra-minimal mode on. Dwell, scanning and the predictive strip off."));
    helpFor(m_ultraMinimal, "ultraMinimal", tr("Shows fewer controls. Choose More on a screen to see the others."));
    helpFor(m_presetSipPuff, "presetSipPuff", tr("Large targets and the predictive strip on. Dwell and scanning off, so your sip and puff move and choose."));
    helpFor(m_resetButton, "resetToDefaults", tr("Dwell, scanning and most other settings go back to how they started. "
                                                 "High contrast, sounds, speeds and what the app has learned stay."));
    helpFor(m_putBackKey, "putSettingsBack", tr("Brings back your settings from before the reset."));
    m_speechSettingsButton = new AACKeyButton(tr("Speech settings…"), m_aac, this);
    m_backButton           = new AACKeyButton(tr("Back"), m_aac, this);

    //: A key that shows the settings above
    m_upButton   = new AACKeyButton(tr("Up"), m_aac, this);
    //: A key that shows the settings below
    m_downButton = new AACKeyButton(tr("Down"), m_aac, this);
    m_upButton->setAccessibleDescription(tr("Shows the settings above."));
    m_downButton->setAccessibleDescription(tr("Shows the settings below."));
    for (AACKeyButton* key : {m_backButton, m_upButton, m_downButton}) {
        key->setMinimumHeight(80);
        key->setProperty("aacSharesRow", true);
    }
    m_upDown = new QBoxLayout(QBoxLayout::LeftToRight);
    m_upDown->setSpacing(12);
    m_upDown->addWidget(m_upButton, 1);
    m_upDown->addWidget(m_downButton, 1);
    m_moversLayout->addSpacerItem(new QSpacerItem(0, 0, QSizePolicy::Expanding, QSizePolicy::Expanding));
    m_moversLayout->addLayout(m_upDown, 2);
    m_moversLayout->addWidget(m_backButton, 1);

    //
    // ────────────────────────────────────────────────
    //  INTERACTIVE LIST
    // ────────────────────────────────────────────────
    //
    // Seeing comes first, so somebody who needs bigger or clearer words finds them straight away
    m_sections.append({tr("AAC Settings"), tr("Choose what to change."), nullptr, {}, {}});
    addSection(tr("Seeing and touch"), tr("Large targets, high contrast, touch and one-hand mode."),
               {m_largeTargets, m_highContrast, m_ultraMinimal, m_touchHoldDelay, m_oneHand, m_oneHandSide});
    addSection(tr("Dwell and scanning"), tr("Dwell, scanning, and what your switches do."),
               {m_dwell, m_dwellTime, m_scanning, m_scanningSpeed, m_stepScanning, m_stepScanSpeed,
                m_repeatWhileHeld, m_holdToChoose, m_holdTime, m_reduceScanSound, m_dualSwitchAssign, m_learnSwitches});
    QList<QWidget*> sipAndPuff{m_sipThreshold, m_puffThreshold, m_sipPuffSensitivity, m_sipPuffHold, m_sipPuffTransport,
                               m_swapSipPuff, m_sipPuffCalibrate, m_sipPuffSettingsButton};
    if (m_sipPuffTransport->count() < 2) { // nothing to choose, such as on an iPad
        sipAndPuff.removeOne(m_sipPuffTransport);
        m_sipPuffTransport->parentWidget()->hide();
    }
    addSection(tr("Sip and puff"), tr("How strong a sip and a puff must be, what holding one does, and your device."),
               sipAndPuff);
    addSection(tr("Sounds and vibration"), tr("The app's sounds, vibration, and how the control you are on is shown."),
               {m_auditory, m_earconVolume, m_earconPitch, m_haptics, m_scanVibration, m_highlightStyle});
    //: The settings for writing: the keyboard and word suggestions
    addSection(tr("Writing"), tr("Your keyboard, and word suggestions while you write."),
               {m_keyboardLanguage, m_alwaysAACKeyboard, m_predictive, m_coreSymbolsFirst, m_curatedStripDwell});
    if (symbolGridShown())
        addSection(tr("Layout"), tr("How big the symbols are."), {m_gridSize});
    else
        m_gridSize->parentWidget()->hide();
    QList<QWidget*> communication{m_transmitMode, m_autoReconnect, m_speakIncoming, m_speakIntoChannel};
    if (m_useEarpiece)
        communication.insert(1, m_useEarpiece);
    addSection(tr("Communication"), tr("Your microphone, reconnecting, and what is spoken."),
               communication);
    addSection(tr("Test area"), tr("Three keys to practise on. They change nothing."),
               {m_testButtons.at(0), m_testButtons.at(1), m_testButtons.at(2)});
    addSection(tr("Presets and Reset"), tr("Change several settings at once, or put them back."),
               {m_presetTouch, m_presetEyeGaze, m_presetSwitch, m_presetCognitiveLow, m_presetSipPuff,
                m_resetButton, m_putBackKey});

    // The list itself: a key for each section, then Speech settings, which has its own screen
    Section& list = m_sections.first();
    for (int i = 1; i < m_sections.size(); ++i)
        list.controls << m_sections.at(i).opener;
    list.controls << m_speechSettingsButton;
    list.cells = list.controls;

    for (const Section& section : std::as_const(m_sections)) {
        for (QWidget* cell : section.cells) {
            cell->setParent(m_page);
            cell->setVisible(&section == &m_sections.first());
        }
        for (QWidget* control : section.controls) {
            m_interactive << control;
            control->setMinimumHeight(qMax(control->minimumHeight(), AAC_MIN_TARGET));
        }
    }
    m_interactive << m_upButton << m_downButton << m_backButton;
    showPutBack(false);

    for (QWidget* control : std::as_const(m_interactive)) {
        if (auto* list = qobject_cast<AACComboBox*>(control))
            list->setWordWrap(true);
        else if (auto* button = qobject_cast<AACKeyButton*>(control); button && !m_testButtons.contains(button))
            button->setWordWrap(true);
        // For dwell. The mouse wheel would also change a setting on its way past.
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
    connect(m_scanVibration,  &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
    connect(m_ultraMinimal,   &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
    connect(m_oneHand,        &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
    connect(m_predictive,     &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);

    connect(m_coreSymbolsFirst,  &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
    connect(m_curatedStripDwell, &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
connect(m_autoReconnect, &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
connect(m_speakIncoming, &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
connect(m_speakIntoChannel, &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
connect(m_alwaysAACKeyboard, &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
    if (m_useEarpiece)
        connect(m_useEarpiece, &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
    // Going through the list with the arrow keys changes it each time, so this waits until they stop
    m_voiceTimer.setSingleShot(true);
    m_voiceTimer.setInterval(1500);
    connect(m_keyboardLanguage, &AACComboBox::currentIndexChanged, this, [this]() {
        if (!m_aac || m_syncing)
            return;
        applyToManager();
        m_voiceTimer.start();
    });
    connect(&m_voiceTimer, &QTimer::timeout, this, &AACSettingsScreen::tellAboutVoice);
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
connect(m_presetSipPuff, &AACKeyButton::keyActivated,
        this, &AACSettingsScreen::applyPresetSipPuff);

    connect(m_resetButton, &AACKeyButton::keyActivated, this, &AACSettingsScreen::resetToDefaults);

    connect(m_putBackKey, &AACKeyButton::keyActivated, this, &AACSettingsScreen::putSettingsBack);

    connect(m_speechSettingsButton, &AACKeyButton::keyActivated,
            this, &AACSettingsScreen::speechSettingsRequested);

    connect(m_upButton, &AACKeyButton::keyActivated, this, [this]() { stepPart(-1); });
    connect(m_downButton, &AACKeyButton::keyActivated, this, [this]() { stepPart(1); });
    connect(m_backButton, &AACKeyButton::keyActivated, this, [this]() {
        if (m_section != 0 && m_aac->earcons())
            m_aac->earcons()->navBack(); // leaving the screen has its own
        goBack();
    });
connect(m_sipPuffTransport, &AACComboBox::currentIndexChanged,
        this, &AACSettingsScreen::applyToManager);
connect(m_swapSipPuff, &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
connect(m_repeatWhileHeld, &AACToggle::toggled, this, &AACSettingsScreen::applyToManager);
connect(m_stepScanning, &AACToggle::changeRequested, this, &AACSettingsScreen::stepScanningRequested);
connect(m_holdToChoose, &AACToggle::changeRequested, this, [this](bool on) {
    if (on) {
        emit holdToChooseRequested();
        return;
    }
    AACModeFlags modes = m_aac->modes();
    modes.holdToChoose = false;
    // With one switch, step scanning could only choose now, and never move
    const bool movesByItself = modes.stepScanning && !modes.moveSwitchKey && !modes.keylessSwitchMoves;
    if (movesByItself) {
        modes.stepScanning = false;
        modes.scanning = true;
    }
    m_aac->setModes(modes);
    if (m_aac->earcons())
        m_aac->earcons()->adjust();
    // A screen reader says itself that the toggle is off
    QStringList words;
    if (!QAccessible::isActive())
        words << (movesByItself ? tr("Hold to choose off.") : tr("Hold to choose off"));
    if (movesByItself)
        words << tr("Scanning moves by itself now.");
    if (m_aac->speechEngine() && !words.isEmpty())
        m_aac->speechEngine()->speakNotification(words.join(QLatin1Char(' ')));
});
connect(m_holdTime, &AACSlider::valueChanged, this, &AACSettingsScreen::applyToManager);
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

void AACSettingsScreen::addSection(const QString& name, const QString& help, const QList<QWidget*>& controls)
{
    const int number = int(m_sections.size());
    auto* opener = new AACKeyButton(name, m_aac, m_page);
    opener->setObjectName(QStringLiteral("settingsSection%1").arg(number));
    opener->setAccessibleDescription(help);
    connect(opener, &AACKeyButton::keyActivated, this, [this, number]() {
        if (m_aac->earcons())
            m_aac->earcons()->navForward();
        openSection(number);
    });

    // A setting with a label, and keys that share a row, are placed as one
    QList<QWidget*> cells;
    for (QWidget* control : controls) {
        QWidget* const around = control->parentWidget();
        QWidget* const cell = around && around != this && around != m_page ? around : control;
        if (!cells.contains(cell))
            cells << cell;
    }
    m_sections.append({name, help, opener, cells, controls});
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
    m_changedSinceReset = true;
    // Showing the settings must not send them back half way through
    QScopedValueRollback<bool> syncing(m_syncing, true);

    m_largeTargets->setChecked(modes.largeTargets);
    m_highContrast->setChecked(modes.highContrast);
    m_dwell->setChecked(modes.dwell);
    m_scanning->setChecked(modes.scanning);
    m_stepScanning->setChecked(modes.stepScanning);
    // Somebody scanning with one switch would have nothing to move with, so it is tried first.
    // The main window knows whether a device they showed before is still connected.
    m_stepScanning->setAsksFirst(!modes.stepScanning && !modes.holdToChoose && !modes.moveSwitchKey
                                 && (modes.chooseSwitchKey || modes.scanning || modes.keylessSwitchMoves));
    m_reduceScanSound->setChecked(modes.reduceScanningSoundIntensity);
    m_auditory->setChecked(modes.auditoryFeedback);
    m_earconVolume->setCurrentIndex(modes.earconVolume);
    m_earconPitch->setCurrentIndex(modes.earconPitch);
    m_haptics->setChecked(modes.hapticFeedback);
    m_scanVibration->setChecked(modes.vibrateOnScanStep);
    m_ultraMinimal->setChecked(modes.ultraMinimal);
    m_oneHand->setChecked(modes.oneHandLayout);
    m_oneHandSide->setCurrentIndex(modes.oneHandSide);
    m_predictive->setChecked(modes.predictiveStrip);

    m_coreSymbolsFirst->setChecked(modes.coreSymbolsFirst);
    m_autoReconnect->setChecked(modes.autoReconnect);
    m_speakIncoming->setChecked(modes.speakIncomingMessages);
    m_speakIntoChannel->setChecked(modes.speakIntoChannel);
    m_alwaysAACKeyboard->setChecked(modes.alwaysAACKeyboard);
    if (m_useEarpiece)
        m_useEarpiece->setChecked(modes.useEarpiece);
    m_keyboardLanguage->setCurrentIndex(qMax(0, m_keyboardLanguage->findData(modes.keyboardLanguage)));
    m_transmitMode->setCurrentIndex(modes.transmitMode);
    m_curatedStripDwell->setChecked(modes.curatedStripDwell);

    m_dwellTime->setValue(modes.dwellTimeMs);
    m_touchHoldDelay->setValue(modes.touchHoldDelayMs);

    // ⭐ Sip‑and‑Puff transport selector sync. One that is not in the list is Automatic.
    m_sipPuffTransport->setCurrentIndex(qMax(0, m_sipPuffTransport->findData((int)modes.sipPuffTransport)));

m_scanningSpeed->setValue(modes.autoScanSpeed);
m_repeatWhileHeld->setChecked(modes.repeatWhileHeld);
m_holdToChoose->setChecked(modes.holdToChoose);
m_holdTime->setValue(modes.holdToChooseMs);
m_stepScanSpeed->setValue(modes.stepScanSpeed);

m_sipThreshold->setValue(modes.sipThreshold);
m_puffThreshold->setValue(modes.puffThreshold);
m_sipPuffSensitivity->setValue(modes.sipPuffSensitivity);

m_sipPuffHold->setCurrentIndex(modes.sipPuffHoldBehaviour);
m_swapSipPuff->setChecked(modes.breaths.swapped);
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
    modes.vibrateOnScanStep = m_scanVibration->isChecked();
    modes.ultraMinimal      = m_ultraMinimal->isChecked();
    modes.oneHandLayout     = m_oneHand->isChecked();
    modes.oneHandSide       = m_oneHandSide->currentIndex();
    modes.predictiveStrip   = m_predictive->isChecked();

    modes.coreSymbolsFirst  = m_coreSymbolsFirst->isChecked();
modes.autoReconnect = m_autoReconnect->isChecked();
modes.speakIncomingMessages = m_speakIncoming->isChecked();
modes.speakIntoChannel = m_speakIntoChannel->isChecked();
modes.alwaysAACKeyboard = m_alwaysAACKeyboard->isChecked();
    if (m_useEarpiece)
        modes.useEarpiece = m_useEarpiece->isChecked();
modes.keyboardLanguage = m_keyboardLanguage->currentData().toString();
    modes.curatedStripDwell = m_curatedStripDwell->isChecked();
modes.sipPuffTransport =
    (SipPuffTransport)m_sipPuffTransport->currentData().toInt();

modes.autoScanSpeed      = m_scanningSpeed->value();
modes.repeatWhileHeld = m_repeatWhileHeld->isChecked();
modes.holdToChooseMs = m_holdTime->value();
modes.touchHoldDelayMs = m_touchHoldDelay->value();
modes.stepScanSpeed  = m_stepScanSpeed->value();

modes.sipThreshold       = m_sipThreshold->value();
modes.puffThreshold      = m_puffThreshold->value();
modes.sipPuffSensitivity = m_sipPuffSensitivity->value();

modes.sipPuffHoldBehaviour = m_sipPuffHold->currentIndex();
modes.dualSwitchAssignment = m_dualSwitchAssign->currentIndex();

AACBreathSettings breaths = before.breaths;
breaths.swapped = m_swapSipPuff->isChecked();
if (!(breaths == before.breaths))
    modes.useBreaths(breaths, m_aac->inputController()->breathDevice());

    // Dwell and scanning can't be on together. The one just turned on
    // wins, or its switch would go straight back off.
    if (modes.dwell && !before.dwell) {
        modes.scanning = false;
        modes.stepScanning = false;
    } else if ((modes.scanning && !before.scanning) || (modes.stepScanning && !before.stepScanning)) {
        modes.dwell = false;
    }

    if (AACKeepSettingScreen::losesAccess(before, modes)) {
        m_resetAsked.reset();
        emit accessLossRequested(modes, QString());
    } else {
        m_aac->setModes(modes);
    }
}

// A preset is about how someone presses keys, and how much is on the screen. Everything else is
// theirs: what they need to see, hear and feel, who hears them, what fits their body, how tired
// they are, and which device they use.
void AACSettingsScreen::applyPreset(const AACModeFlags& modes, const QString& name)
{
    if (!m_aac)
        return;

    AACModeFlags chosen = m_aac->modes();
    chosen.largeTargets      = modes.largeTargets;
    chosen.dwell             = modes.dwell;
    chosen.scanning          = modes.scanning;
    chosen.stepScanning      = modes.stepScanning;
    chosen.ultraMinimal      = modes.ultraMinimal;
    chosen.predictiveStrip   = modes.predictiveStrip;
    chosen.coreSymbolsFirst  = modes.coreSymbolsFirst;
    chosen.curatedStripDwell = modes.curatedStripDwell;
    m_resetAsked.reset();
    //: A preset is a group of settings turned on together. %1 is its name, such as "Touch".
    useTogether(chosen, tr("%1 preset on").arg(name));
}

void AACSettingsScreen::useTogether(const AACModeFlags& modes, const QString& words)
{
    if (AACKeepSettingScreen::losesAccess(m_aac->modes(), modes)) {
        emit accessLossRequested(modes, words);
        return;
    }
    m_aac->setModes(modes);
    onModesChanged(m_aac->modes());
    if (m_aac->earcons())
        m_aac->earcons()->adjust();
    if (m_aac->speechEngine())
        m_aac->speechEngine()->speakNotification(words);
    emit presetUsed(words);
}

// It is only in its section while there is something to put back, so it leaves no gap
void AACSettingsScreen::showPutBack(bool show)
{
    Section& section = m_sections.last();
    if (section.cells.contains(m_putBackKey) == show)
        return;
    if (show) {
        section.cells << m_putBackKey;
        section.controls << m_putBackKey;
    } else {
        section.cells.removeAll(m_putBackKey);
        section.controls.removeAll(m_putBackKey);
    }
    m_putBackKey->setVisible(show && m_section == m_sections.size() - 1);
    if (isVisible()) {
        m_aac->layoutEngine()->applyLayout(this);
        placeMovers();
        arrange();
        m_aac->focusManager()->controlsChanged();
    }
}

void AACSettingsScreen::hideEvent(QHideEvent* event)
{
    if (!event->spontaneous()) {
        m_beforeReset.reset();
        showPutBack(false);
    }
    AACScreenBase::hideEvent(event);
}

void AACSettingsScreen::resetWasKept()
{
    if (!m_resetAsked)
        return;
    m_beforeReset = std::exchange(m_resetAsked, std::nullopt);
    m_changedSinceReset = false;
    showPutBack(true);
}

void AACSettingsScreen::putSettingsBack()
{
    if (!m_beforeReset)
        return;
    const AACModeFlags before = *std::exchange(m_beforeReset, std::nullopt);
    m_aac->focusManager()->focusOn(m_resetButton);
    showPutBack(false);
    m_resetAsked.reset();
    useTogether(before, tr("Your settings are back"));
}

// The keyboard can write in a language that their voice does not know
void AACSettingsScreen::tellAboutVoice()
{
    AACSpeechEngine* speech = m_aac ? m_aac->speechEngine() : nullptr;
    const AACKeyboardLanguage& language = AACKeyboardLanguages::chosen();
    const QString problem = speech ? speech->voiceProblem(language.code, language.name) : QString();
    if (problem.isEmpty())
        return;
    speech->speakNotification(problem + QStringLiteral(". ") + speech->voiceAdvice(language.code));
    emit voiceDoesNotFit(problem);
}

void AACSettingsScreen::resetToDefaults()
{
    if (!m_aac)
        return;

    const AACModeFlags now = m_aac->modes();
    AACModeFlags chosen;
    chosen.coreSymbolsFirst  = true;
    chosen.curatedStripDwell = true;

    // It must not take away the high contrast that they need to see the keys.
    chosen.highContrast = now.highContrast;
    // Nor turn the sounds on or off, or make them too quiet or too high to hear
    chosen.auditoryFeedback = now.auditoryFeedback;
    chosen.earconVolume = now.earconVolume;
    chosen.earconPitch = now.earconPitch;
    // Nor decide who hears them
    chosen.speakIntoChannel = now.speakIntoChannel;
    chosen.useEarpiece = now.useEarpiece;
    chosen.transmitMode = now.transmitMode;
    // Nor which keyboard they write with
    chosen.alwaysAACKeyboard = now.alwaysAACKeyboard;
    chosen.keyboardLanguage = now.keyboardLanguage;
    // Nor which hand they use
    chosen.oneHandSide = now.oneHandSide;
    // Nor whether a lost connection comes back by itself
    chosen.autoReconnect = now.autoReconnect;
    // Nor make scanning too fast for them to follow
    chosen.autoScanSpeed = now.autoScanSpeed;
    chosen.stepScanSpeed = now.stepScanSpeed;
    chosen.vibrateOnScanStep = now.vibrateOnScanStep;
    chosen.repeatWhileHeld = now.repeatWhileHeld;
    chosen.holdToChoose = now.holdToChoose;
    chosen.holdToChooseMs = now.holdToChooseMs;
    // Nor change what fits their body: how long they rest or hold, how strong
    // their sips and puffs are, and which switch does what
    chosen.dwellTimeMs = now.dwellTimeMs;
    chosen.touchHoldDelayMs = now.touchHoldDelayMs;
    chosen.sipThreshold = now.sipThreshold;
    chosen.puffThreshold = now.puffThreshold;
    chosen.sipPuffSensitivity = now.sipPuffSensitivity;
    chosen.sipPuffHoldBehaviour = now.sipPuffHoldBehaviour;
    chosen.dualSwitchAssignment = now.dualSwitchAssignment;
    chosen.moveSwitchKey = now.moveSwitchKey;
    chosen.chooseSwitchKey = now.chooseSwitchKey;
    chosen.keylessSwitchMoves = now.keylessSwitchMoves;
    chosen.breaths = now.breaths;
    // Nor change to another device
    chosen.sipPuffTransport = now.sipPuffTransport;

    // Pressing it twice must not lose what they had
    const AACModeFlags mine = m_beforeReset && !m_changedSinceReset ? *m_beforeReset : now;
    const bool asks = AACKeepSettingScreen::losesAccess(now, chosen);
    if (asks)
        m_resetAsked = mine;
    useTogether(chosen, asks ? tr("Settings are back to the defaults")
                             : tr("Settings are back to the defaults. You can put yours back."));
    if (!asks) {
        m_beforeReset = mine;
        m_changedSinceReset = false;
        showPutBack(true);
    }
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

    applyPreset(modes, m_presetTouch->text());
}

void AACSettingsScreen::applyPresetEyeGaze()
{
    AACModeFlags modes;
    modes.largeTargets      = true;
    modes.dwell             = true;
    modes.scanning          = false;

    modes.coreSymbolsFirst  = false;
    modes.curatedStripDwell = false;

    applyPreset(modes, m_presetEyeGaze->text());
}

void AACSettingsScreen::applyPresetSwitch()
{
    AACModeFlags modes;
    modes.largeTargets      = true;
    modes.dwell             = false;
    // Somebody who moves with their own switch goes on doing that
    modes.stepScanning      = m_aac->modes().stepScanning;
    modes.scanning          = !modes.stepScanning || m_aac->modes().scanning;

    modes.coreSymbolsFirst  = true;
    modes.curatedStripDwell = true;

    applyPreset(modes, m_presetSwitch->text());
}

void AACSettingsScreen::applyPresetCognitiveLow()
{
    AACModeFlags modes;
    modes.largeTargets      = true;
    modes.ultraMinimal      = true;

    modes.coreSymbolsFirst  = true;
    modes.curatedStripDwell = true;

    applyPreset(modes, m_presetCognitiveLow->text());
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

    applyPreset(modes, m_presetSipPuff->text());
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
