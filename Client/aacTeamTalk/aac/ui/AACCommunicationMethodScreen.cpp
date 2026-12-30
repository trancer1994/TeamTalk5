#include "AACCommunicationMethodScreen.h"
#include "AACFramework.h"
#include "AACElementRegistry.h"
#include "AACInputController.h"
#include "AACKeyButton.h"
#include "AACPagedArea.h"
#include <QVBoxLayout>

AACCommunicationMethodScreen::AACCommunicationMethodScreen(AACAccessibilityManager* aac,
                                                           QWidget* parent)
    : AACScreenBase(aac, parent)
{
    setScreenTitle(tr("How do you communicate?"));

    // What does not fit is on the next screenful, so the keys stay big on every display
    QVBoxLayout* layout = AACPagedArea::fill(this, aac);
    layout->setSpacing(24);                 // ⭐ breathing room between buttons

    auto add = [&](const QString& text,
                   const QString& accessibleName,
                   const QString& accessibleDescription,
                   const QString& helpText,
                   CommMethod m)
    {
        auto* btn = new AACKeyButton(text, aac, this);
        btn->setWordWrap(true);

        // --- AAC-native accessibility (safe: no Qt focus) ---
        btn->setAccessibleName(accessibleName);
        btn->setAccessibleDescription(accessibleDescription);
        btn->setToolTip(helpText);

        // --- AAC metadata registry (speech + help mode) ---
        if (aac->registry()) {
            AACElementMetadata md;
            md.label      = accessibleName;   // spoken when focused
            md.helpText   = helpText;         // spoken in help mode
            md.speechText = accessibleName;
            aac->registry()->setMetadata(btn, md);
        }

        // ⭐ Large AAC-friendly hit target
        btn->setMinimumHeight(140);

        layout->addWidget(btn);
        registerInteractive(btn, true);

        connect(btn, &AACKeyButton::keyActivated, this, [this, m]() {
            emit communicationMethodChosen(m);
        });
        return btn;
    };

    add(tr("Touch / Click"),
        tr("Touch or Click"),
        tr("Use touch or mouse click to control the AAC system."),
        tr("Select this if you will use touch or mouse to activate items."),
        CommMethod::TouchClick);

    m_gazeKey = add(tr("Gaze + Dwell"),
        tr("Eye Gaze with Dwell"),
        tr("Use eye tracking and dwell activation to control the AAC system."),
        tr("Select this if you will use eye gaze and dwell to activate items. While dwell is off, rest on it for 3 seconds."),
        CommMethod::GazeDwell);

    add(tr("Switch Scanning"),
        tr("Switch Scanning"),
        tr("Use one or more switches to scan and activate items."),
        tr("Select this if you will use switch scanning to control the AAC system."),
        CommMethod::SwitchScanning);

    // ⭐ Push buttons upward but keep spacing natural
    layout->addStretch();
}

// Dwell is not on yet, so this is the one key that somebody who dwells can choose
void AACCommunicationMethodScreen::showEvent(QShowEvent* event)
{
    m_gazeKey->setText(m_aac->modes().dwell ? tr("Gaze + Dwell")
                                            : tr("Gaze + Dwell: rest here for 3 seconds"));
    m_aac->inputController()->offerDwellOn(m_gazeKey, GazeMs);
    AACScreenBase::showEvent(event);
}

void AACCommunicationMethodScreen::hideEvent(QHideEvent* event)
{
    m_aac->inputController()->offerDwellOn(nullptr);
    AACScreenBase::hideEvent(event);
}
