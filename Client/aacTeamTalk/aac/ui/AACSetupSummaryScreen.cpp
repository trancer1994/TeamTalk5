#include "AACSetupSummaryScreen.h"
#include "AACToggle.h"
#include "AACFramework.h"
#include "AACEarconRouter.h"
#include "AACElementRegistry.h"
#include "AACFocusManager.h"
#include "AACKeyButton.h"
#include "AACPagedArea.h"
#include <QVBoxLayout>
#include <QLabel>

AACSetupSummaryScreen::AACSetupSummaryScreen(AACAccessibilityManager* aac, QWidget* parent)
    : AACScreenBase(aac, parent)
{
    setScreenTitle(tr("Summary"));

    // What does not fit is on the next screenful, so the keys stay big on every display
    m_column = AACPagedArea::fill(this, aac);
    QVBoxLayout* layout = m_column;

    // Not in a stylesheet, which would stop Large targets from enlarging the words
    auto setSize = [](QLabel* label, qreal points, bool bold = false) {
        QFont font = label->font();
        font.setPointSizeF(points);
        font.setBold(bold);
        label->setFont(font);
    };
    layout->setSpacing(30);

    // --- Summary labels (filled in by setConfig) ---
    m_summaryComm = new QLabel(this);
    m_summaryTyping = new QLabel(this);
    m_summaryVocab = new QLabel(this);

    for (QLabel* label : {m_summaryComm, m_summaryTyping, m_summaryVocab}) {
        setSize(label, 15);
        label->setWordWrap(true);
        layout->addWidget(label);
    }

    // --- Speed, for scanning and dwell ---
    m_speed = new QLabel(this);
    setSize(m_speed, 15);
    m_speed->setWordWrap(true);
    layout->addWidget(m_speed);
    for (const int step : {-1, 1}) {
        auto* key = new AACKeyButton(step < 0 ? tr("Slower") : tr("Faster"), aac, this);
        key->setMinimumHeight(120);
        connect(key, &AACKeyButton::keyActivated, this, [this, step]() { changeSpeed(step); });
        layout->addWidget(key);
        registerInteractive(key, true);
        (step < 0 ? m_slowerKey : m_fasterKey) = key;
    }
    showSpeed();
    connect(aac, &AACAccessibilityManager::modesChanged, this, &AACSetupSummaryScreen::showSpeed);

    // --- Help Mode section ---
    auto* helpLabel = new QLabel(tr("Help & Guidance"), this);
    setSize(helpLabel, 18, true);
    helpLabel->setProperty("aacBlockTitle", true); // for aac-highcontrast.qss
    helpLabel->setWordWrap(true);
    layout->addWidget(helpLabel);

    m_helpModeToggle = new AACToggle(aac, this);
    m_helpModeToggle->setText(tr("Speak help when entering screens"));
    m_helpModeToggle->setMinimumHeight(60);
    m_helpModeToggle->setAccessibleName(tr("Help Mode"));
    m_helpModeToggle->setAccessibleDescription(
        tr("Enable this to automatically speak guidance when entering screens.")
    );
    layout->addWidget(m_helpModeToggle);
    registerInteractive(m_helpModeToggle);

    auto* helpSublabel = new QLabel(
        tr("Automatically speaks guidance when entering screens."),
        this
    );
    helpSublabel->setWordWrap(true);
    setSize(helpSublabel, 10.5);
    layout->addWidget(helpSublabel);

    // --- Learn more ---
    auto* helpInfo = new AACKeyButton(tr("Learn more about Help Mode"), aac, this);
    helpInfo->setMinimumHeight(120);
    helpInfo->setAccessibleName(tr("Learn more about Help Mode"));
    helpInfo->setAccessibleDescription(
        tr("Explains how Help Mode provides spoken guidance.")
    );
    layout->addWidget(helpInfo);
    registerInteractive(helpInfo);

    if (aac->registry()) {
        AACElementMetadata md;
        md.label = tr("Learn more about Help Mode");
        md.helpText = tr("Explains how Help Mode provides spoken guidance.");
        md.speechText = tr("Learn more about Help Mode");
        aac->registry()->setMetadata(helpInfo, md);
    }

    connect(helpInfo, &AACKeyButton::keyActivated, this, [this]() {
        const QString about = tr("Help Mode automatically speaks guidance when entering screens. "
                                 "Press Shift+F12 at any time to hear contextual help.");
        if (m_aac->speechEngine())
            m_aac->speechEngine()->speakNotification(about);
    });

    // --- Finish button ---
    m_finishButton = new AACKeyButton(tr("Finish"), aac, this);
    m_finishButton->setMinimumHeight(140);
    m_finishButton->setAccessibleName(tr("Finish Setup"));
    layout->addWidget(m_finishButton);
    registerInteractive(m_finishButton, true);

    if (aac->registry()) {
        AACElementMetadata md;
        md.label = tr("Finish Setup");
        md.helpText = tr("Completes setup and starts the AAC system.");
        md.speechText = tr("Finish Setup");
        aac->registry()->setMetadata(m_finishButton, md);
    }

    connect(m_finishButton, &AACKeyButton::keyActivated, this, [this]() {
        m_cfg.helpMode = m_helpModeToggle->isChecked();
        // The main window says that setup is complete, together with what has changed.
        // A message from here would be cut off by that one.
        emit setupComplete(m_cfg);
    });

    // Back is last
    auto* backBtn = new AACKeyButton(tr("Back"), aac, this);
    backBtn->setAccessibleName(tr("Back"));
    backBtn->setAccessibleDescription(tr("Go back to the previous screen."));
    backBtn->setMinimumHeight(140);
    if (aac->registry()) {
        AACElementMetadata md;
        md.label      = tr("Back");
        md.helpText   = tr("Select this to return to the previous screen.");
        md.speechText = tr("Back");
        aac->registry()->setMetadata(backBtn, md);
    }
    layout->addWidget(backBtn);
    registerInteractive(backBtn, true);
    connect(backBtn, &AACKeyButton::keyActivated, this, [this]() { goBack(); });

    layout->addStretch();
}

QLayout* AACSetupSummaryScreen::rootLayout() const
{
    return m_column;
}

QString AACSetupSummaryScreen::screenLevelHelp() const
{
    QStringList chosen;
    for (const QLabel* label : {m_summaryComm, m_speed, m_summaryTyping, m_summaryVocab})
        if (!label->text().isEmpty())
            chosen << label->text();
    return chosen.join(QStringLiteral(". ")) + QStringLiteral(". ")
           + tr("Choose Finish to complete setup.");
}

QString AACSetupSummaryScreen::speedText() const
{
    const AACModeFlags modes = m_aac->modes();
    const bool scans = modes.scanning && !modes.stepScanning;
    if (!scans && !modes.dwell)
        return QString();
    const int ms = scans ? AACModeFlags::scanStepMs(modes.autoScanSpeed) : modes.dwellTimeMs;
    const QString seconds = locale().toString(ms / 1000.0, 'g', 3);
    if (ms == 1000)
        return scans ? tr("Moves every second") : tr("Chooses after 1 second");
    // Parts of a second, such as 1.5, go with the form for 2 in languages that have more than two
    const int form = ms % 1000 ? 2 : ms / 1000;
    return (scans ? tr("Moves every %1 seconds", nullptr, form)
                  : tr("Chooses after %1 seconds", nullptr, form)).arg(seconds);
}

void AACSetupSummaryScreen::showSpeed()
{
    const QString text = speedText();
    m_speed->setText(text);
    if (m_speed->isHidden() == text.isEmpty())
        return;
    for (QWidget* w : {static_cast<QWidget*>(m_speed), static_cast<QWidget*>(m_slowerKey),
                       static_cast<QWidget*>(m_fasterKey)})
        w->setVisible(!text.isEmpty());
    if (isVisible())
        m_aac->focusManager()->controlsChanged();
}

void AACSetupSummaryScreen::changeSpeed(int step)
{
    AACModeFlags modes = m_aac->modes();
    if (modes.dwell)
        modes.dwellTimeMs = qBound(300, modes.dwellTimeMs - step * 200, 2000);
    else
        modes.autoScanSpeed = qBound(1, modes.autoScanSpeed + step, 10);
    const QString before = speedText();
    m_aac->tryModes(modes);
    QString text = speedText();
    if (text == before)
        //: %1 is how fast scanning is, and it cannot be slower
        text = step < 0 ? tr("%1, the slowest").arg(text) : /*: %1 is how fast scanning is, and it cannot be faster */ tr("%1, the fastest").arg(text);
    else if (m_aac->earcons())
        m_aac->earcons()->adjust();
    if (m_aac->speechEngine())
        m_aac->speechEngine()->speakNotification(text);
}

bool AACSetupSummaryScreen::helpMode() const
{
    return m_helpModeToggle->isChecked();
}

void AACSetupSummaryScreen::setConfig(const AACSetupConfig& cfg)
{
    m_cfg = cfg;
    m_helpModeToggle->setChecked(cfg.helpMode);

    // --- Fill in summary labels ---
    QString comm;
    switch (cfg.commMethod) {
        case CommMethod::TouchClick:   comm = tr("Communication: Touch / Click"); break;
        case CommMethod::GazeDwell:    comm = tr("Communication: Gaze + Dwell"); break;
        case CommMethod::SwitchScanning:
            switch (cfg.switchMethod) {
                case SwitchActivationMethod::StepScan: comm = tr("Communication: One switch, hold to choose"); break;
                case SwitchActivationMethod::DualSwitch: comm = tr("Communication: Two switches"); break;
                case SwitchActivationMethod::SipAndPuff: comm = tr("Communication: Sip and puff"); break;
                default: comm = tr("Communication: Switch Scanning, one switch"); break;
            }
            break;
    }

    QString typing;
    switch (cfg.typingMethod) {
        case TypingMethod::KeyboardOnly: typing = tr("Typing: Keyboard Only"); break;
        case TypingMethod::SymbolGrid:   typing = tr("Typing: Symbol Grid Only"); break;
        case TypingMethod::Both:         typing = tr("Typing: Keyboard + Symbol Grid"); break;
    }

    QString vocab;
    //: Core vocabulary is the few words that people use most. Use the word that AAC users know.
    if (cfg.vocabId == "core")   vocab = tr("Vocabulary: Core");
    if (cfg.vocabId == "topic")  vocab = tr("Vocabulary: Topic");
    if (cfg.vocabId == "custom") vocab = tr("Vocabulary: Custom");

    if (!symbolGridShown()) { // these were not asked about
        typing.clear();
        vocab.clear();
    }
    m_summaryTyping->setVisible(!typing.isEmpty());
    m_summaryVocab->setVisible(!vocab.isEmpty());

    m_summaryComm->setText(comm);
    m_summaryTyping->setText(typing);
    m_summaryVocab->setText(vocab);

    // Screen readers say what was chosen before anybody finishes
    QStringList chosen{comm, typing, vocab, tr("Complete setup and start using the AAC system.")};
    chosen.removeAll(QString());
    m_finishButton->setAccessibleDescription(chosen.join(QStringLiteral(". ")));
}
