#include "AACSwitchActivationMethodScreen.h"
#include "AACFramework.h"
#include "AACElementRegistry.h"
#include "AACKeyButton.h"
#include <QVBoxLayout>

AACSwitchActivationMethodScreen::AACSwitchActivationMethodScreen(AACAccessibilityManager* aac,
                                                                 QWidget* parent)
    : AACScreenBase(aac, parent)
{
    setScreenTitle(tr("How will you activate the switch?"));

    auto* layout = new QVBoxLayout(this);

    auto add = [&](const QString& text,
                   const QString& accessibleName,
                   const QString& accessibleDescription,
                   const QString& helpText,
                   SwitchActivationMethod method)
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

        connect(btn, &AACKeyButton::keyActivated, this, [this, method]() {
            emit activationMethodChosen(method);
        });
    };

    // --- Auto-scan (single switch) ---
    add(tr("Auto-scan (single switch)"),
        tr("Auto-scan"),
        tr("Use one switch to activate items while the system scans automatically."),
        tr("Select this if you have one switch and want the system to move automatically."),
        SwitchActivationMethod::AutoScan);

    // --- Dual switch (next + activate) ---
    add(tr("Dual switches (next + activate)"),
        tr("Dual switches"),
        tr("Use two switches: one to move to the next item, and one to activate."),
        tr("Select this if you have two switches and want manual control of scanning."),
        SwitchActivationMethod::DualSwitch);

    // --- Step scanning ---
    add(tr("Step scanning"),
        tr("Step scanning"),
        tr("Use a single switch to manually step through items one at a time."),
        tr("Select this if you want full manual control of scanning movement."),
        SwitchActivationMethod::StepScan);

    // --- Sip-and-puff ---
    add(tr("Sip-and-puff"),
        tr("Sip and Puff"),
        tr("Use sip and puff actions to move and activate items."),
        tr("Select this if you use a sip-and-puff device to control scanning."),
        SwitchActivationMethod::SipAndPuff);

    // --- Sip only ---
    add(tr("Sip only"),
        tr("Sip only"),
        tr("Use sip actions to activate items."),
        tr("Select this if you only use sip actions for activation."),
        SwitchActivationMethod::SipOnly);

    // --- Puff only ---
    add(tr("Puff only"),
        tr("Puff only"),
        tr("Use puff actions to activate items."),
        tr("Select this if you only use puff actions for activation."),
        SwitchActivationMethod::PuffOnly);

    setLayout(layout);
}
