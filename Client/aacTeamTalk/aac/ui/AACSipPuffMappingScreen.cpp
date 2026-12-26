#include "AACSipPuffMappingScreen.h"
#include "AACFramework.h"
#include "AACElementRegistry.h"
#include "AACKeyButton.h"
#include <QVBoxLayout>

AACSipPuffMappingScreen::AACSipPuffMappingScreen(AACAccessibilityManager* aac,
                                                 QWidget* parent)
    : AACScreenBase(aac, parent)
{
    setScreenTitle(tr("Sip-and-Puff Mapping"));

    auto* layout = new QVBoxLayout(this);

    auto add = [&](const QString& text,
                   const QString& accessibleName,
                   const QString& accessibleDescription,
                   const QString& helpText,
                   SipPuffMapping mapping)
    {
        auto* btn = new AACKeyButton(text, aac, this);

        // --- AAC-native accessibility (safe: no Qt focus) ---
        btn->setAccessibleName(accessibleName);
        btn->setAccessibleDescription(accessibleDescription);
        btn->setToolTip(helpText);

        // --- AAC metadata registry (speech + help mode) ---
        if (aac->registry()) {
            AACElementMetadata md;
            md.label = accessibleName;     // spoken when focused
            md.helpText = helpText;        // spoken in help mode
            md.speechText = accessibleName;
            aac->registry()->setMetadata(btn, md);
        }

        layout->addWidget(btn);

        connect(btn, &AACKeyButton::keyActivated, this, [this, mapping]() {
            emit mappingChosen(mapping);
        });
    };

    // --- Option 1: Sip = next, Puff = activate ---
    add(tr("Sip = next, Puff = activate"),
        tr("Sip next, Puff activate"),
        tr("Sip moves to the next item. Puff activates the item."),
        tr("Choose this if you want sip to move and puff to activate."),
        SipPuffMapping::SipNext_PuffActivate);

    // --- Option 2: Sip = activate, Puff = cancel ---
    add(tr("Sip = activate, Puff = cancel"),
        tr("Sip activate, Puff cancel"),
        tr("Sip activates the item. Puff cancels or backs out."),
        tr("Choose this if you want sip to activate and puff to cancel."),
        SipPuffMapping::SipActivate_PuffCancel);

    setLayout(layout);
}
