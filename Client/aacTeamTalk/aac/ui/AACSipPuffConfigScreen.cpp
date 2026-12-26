#include "AACSipPuffConfigScreen.h"
#include "AACElementRegistry.h"
#include "AACKeyButton.h"
#include "AACSlider.h"
#include <QVBoxLayout>
#include <QLabel>

AACSipPuffConfigScreen::AACSipPuffConfigScreen(AACAccessibilityManager* aac,
                                               QWidget* parent)
    : AACScreenBase(aac, parent)
{
    setScreenTitle(tr("Sip-and-Puff Settings"));

    auto* layout = new QVBoxLayout(this);

    // --- SIP THRESHOLD SLIDER ---
    auto* sipLabel = new QLabel(tr("Sip sensitivity"), this);
    layout->addWidget(sipLabel);

    auto* sipSlider = new AACSlider(Qt::Horizontal, aac, this);
    sipSlider->setRange(1, 100);
    sipSlider->setValue(50);

    sipSlider->setAccessibleName(tr("Sip sensitivity"));
    sipSlider->setAccessibleDescription(tr("Adjust how strong a sip must be to activate."));
    sipSlider->setToolTip(tr("Lower values make sip activation easier."));

    if (aac->registry()) {
        AACElementMetadata md;
        md.label = tr("Sip sensitivity");
        md.helpText = tr("Adjust how strong a sip must be to activate.");
        md.speechText = tr("Sip sensitivity");
        aac->registry()->setMetadata(sipSlider, md);
    }

    layout->addWidget(sipSlider);

    // --- PUFF THRESHOLD SLIDER ---
    auto* puffLabel = new QLabel(tr("Puff sensitivity"), this);
    layout->addWidget(puffLabel);

    auto* puffSlider = new AACSlider(Qt::Horizontal, aac, this);
    puffSlider->setRange(1, 100);
    puffSlider->setValue(50);

    puffSlider->setAccessibleName(tr("Puff sensitivity"));
    puffSlider->setAccessibleDescription(tr("Adjust how strong a puff must be to activate."));
    puffSlider->setToolTip(tr("Lower values make puff activation easier."));

    if (aac->registry()) {
        AACElementMetadata md;
        md.label = tr("Puff sensitivity");
        md.helpText = tr("Adjust how strong a puff must be to activate.");
        md.speechText = tr("Puff sensitivity");
        aac->registry()->setMetadata(puffSlider, md);
    }

    layout->addWidget(puffSlider);

    // --- MAPPING OPTIONS ---
    auto addMapping = [&](const QString& text,
                          const QString& accessibleName,
                          const QString& accessibleDescription,
                          const QString& helpText,
                          SipPuffMapping mapping)
    {
        auto* btn = new AACKeyButton(text, aac, this);

        btn->setAccessibleName(accessibleName);
        btn->setAccessibleDescription(accessibleDescription);
        btn->setToolTip(helpText);

        if (aac->registry()) {
            AACElementMetadata md;
            md.label = accessibleName;
            md.helpText = helpText;
            md.speechText = accessibleName;
            aac->registry()->setMetadata(btn, md);
        }

        layout->addWidget(btn);

        connect(btn, &AACKeyButton::keyActivated, this, [this, sipSlider, puffSlider, mapping]() {
            emit sipPuffConfigured(sipSlider->value(),
                                   puffSlider->value(),
                                   mapping);
        });
    };

    addMapping(tr("Sip = next, Puff = activate"),
               tr("Sip next, Puff activate"),
               tr("Sip moves to the next item. Puff activates the item."),
               tr("Choose this if you want sip to move and puff to activate."),
               SipPuffMapping::SipNext_PuffActivate);

    addMapping(tr("Sip = activate, Puff = cancel"),
               tr("Sip activate, Puff cancel"),
               tr("Sip activates the item. Puff cancels or backs out."),
               tr("Choose this if you want sip to activate and puff to cancel."),
               SipPuffMapping::SipActivate_PuffCancel);

    addMapping(tr("Sip = next, Puff = cancel"),
               tr("Sip next, Puff cancel"),
               tr("Sip moves to the next item. Puff cancels or backs out."),
               tr("Choose this if you want sip to move and puff to cancel."),
               SipPuffMapping::SipNext_PuffCancel);

    addMapping(tr("Sip = activate, Puff = activate"),
               tr("Sip activate, Puff activate"),
               tr("Both sip and puff activate the item."),
               tr("Choose this if you want both sip and puff to activate."),
               SipPuffMapping::SipActivate_PuffActivate);

    setLayout(layout);
}
