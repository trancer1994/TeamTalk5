#include "AACSetupSummaryScreen.h"
#include "AACToggle.h"
#include "AACFramework.h"
#include "AACElementRegistry.h"
#include "AACKeyButton.h"
#include <QVBoxLayout>
#include <QLabel>

AACSetupSummaryScreen::AACSetupSummaryScreen(AACAccessibilityManager* aac, QWidget* parent)
    : AACScreenBase(aac, parent)
{
    setScreenTitle(tr("Summary"));

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(40, 40, 40, 40);
    layout->setSpacing(30);

    // --- Summary labels (filled in by setConfig) ---
    m_summaryComm = new QLabel(this);
    m_summaryTyping = new QLabel(this);
    m_summaryVocab = new QLabel(this);

    m_summaryComm->setStyleSheet("font-size: 20px;");
    m_summaryTyping->setStyleSheet("font-size: 20px;");
    m_summaryVocab->setStyleSheet("font-size: 20px;");

    layout->addWidget(m_summaryComm);
    layout->addWidget(m_summaryTyping);
    layout->addWidget(m_summaryVocab);

    // --- Help Mode section ---
    auto* helpLabel = new QLabel(tr("Help & Guidance"), this);
    helpLabel->setStyleSheet("font-size: 24px; font-weight: bold;");
    layout->addWidget(helpLabel);

    m_helpModeToggle = new AACToggle(tr("Speak help when entering screens"), this);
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
    helpSublabel->setStyleSheet("font-size: 14px;");
    // The colour is separate, so that aac-highcontrast.qss can change it
    QPalette helpColor = helpSublabel->palette();
    helpColor.setColor(QPalette::WindowText, QColor("#666666"));
    helpSublabel->setPalette(helpColor);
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
        if (m_accessibility->speechEngine())
            m_accessibility->speechEngine()->speak(
                tr("Help Mode automatically speaks guidance when entering screens. "
                   "Press F12 at any time to hear contextual help.")
            );
    });

    // --- Finish button ---
    auto* finishBtn = new AACKeyButton(tr("Finish"), aac, this);
    finishBtn->setMinimumHeight(140);
    finishBtn->setAccessibleName(tr("Finish Setup"));
    finishBtn->setAccessibleDescription(
        tr("Complete setup and start using the AAC system.")
    );
    layout->addWidget(finishBtn);

    if (aac->registry()) {
        AACElementMetadata md;
        md.label = tr("Finish Setup");
        md.helpText = tr("Completes setup and starts the AAC system.");
        md.speechText = tr("Finish Setup");
        aac->registry()->setMetadata(finishBtn, md);
    }

    connect(finishBtn, &AACKeyButton::keyActivated, this, [this]() {
        m_cfg.helpMode = m_helpModeToggle->isChecked();
    if (m_accessibility->speechEngine()) {
        m_accessibility->speechEngine()->speak(
            tr("Setup complete. You can start communicating now.")
        );
    }
        emit setupComplete(m_cfg);
    });

    layout->addStretch();
    setLayout(layout);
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
        case CommMethod::SwitchScanning: comm = tr("Communication: Switch Scanning"); break;
    }

    QString typing;
    switch (cfg.typingMethod) {
        case TypingMethod::KeyboardOnly: typing = tr("Typing: Keyboard Only"); break;
        case TypingMethod::SymbolGrid:   typing = tr("Typing: Symbol Grid Only"); break;
        case TypingMethod::Both:         typing = tr("Typing: Keyboard + Symbol Grid"); break;
    }

    QString vocab;
    if (cfg.vocabId == "core")   vocab = tr("Vocabulary: Core");
    if (cfg.vocabId == "topic")  vocab = tr("Vocabulary: Topic");
    if (cfg.vocabId == "custom") vocab = tr("Vocabulary: Custom");

    m_summaryComm->setText(comm);
    m_summaryTyping->setText(typing);
    m_summaryVocab->setText(vocab);
}
