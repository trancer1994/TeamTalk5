#include "AACCommunicationMethodScreen.h"
#include "AACFramework.h"
#include "AACElementRegistry.h"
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
    };

    add(tr("Touch / Click"),
        tr("Touch or Click"),
        tr("Use touch or mouse click to control the AAC system."),
        tr("Select this if you will use touch or mouse to activate items."),
        CommMethod::TouchClick);

    add(tr("Gaze + Dwell"),
        tr("Eye Gaze with Dwell"),
        tr("Use eye tracking and dwell activation to control the AAC system."),
        tr("Select this if you will use eye gaze and dwell to activate items."),
        CommMethod::GazeDwell);

    add(tr("Switch Scanning"),
        tr("Switch Scanning"),
        tr("Use one or more switches to scan and activate items."),
        tr("Select this if you will use switch scanning to control the AAC system."),
        CommMethod::SwitchScanning);

    // ⭐ Push buttons upward but keep spacing natural
    layout->addStretch();
}
