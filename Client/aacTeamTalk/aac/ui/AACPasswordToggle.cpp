#include "AACPasswordToggle.h"
#include "AACElementRegistry.h"
#include "AACFramework.h"
#include "AACTextField.h"

AACPasswordToggle::AACPasswordToggle(AACTextField* box, AACAccessibilityManager* aac, QWidget* parent)
    : AACToggle(aac, parent)
{
    const QString help = tr("The app says each key as you reach it, and what you type and delete. "
                            "People near you may hear it, so headphones are safer. The channel never does. "
                            "It turns off by itself when you leave the password.");
    setText(tr("Say password keys"));
    setObjectName("passwordToggle");
    setAccessibleDescription(help);
    setToolTip(help);
    setHelpText(help);
    setAsksFirst(true);
    if (aac->registry()) {
        AACElementMetadata md;
        md.label = tr("Say password keys");
        md.helpText = help;
        aac->registry()->setMetadata(this, md);
    }

    connect(this, &AACToggle::changeRequested, this, [box, aac](bool on) {
        aac->setPasswordSaid(on ? box : nullptr);
    });
    connect(aac, &AACAccessibilityManager::passwordSaidChanged, this, [this, box, aac]() {
        setChecked(aac->passwordSaid() == box);
    });
}
