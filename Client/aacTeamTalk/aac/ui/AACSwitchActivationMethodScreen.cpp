#include "AACSwitchActivationMethodScreen.h"
#include "AACElementRegistry.h"
#include "AACFramework.h"
#include "AACKeyButton.h"
#include "AACPagedArea.h"
#include <QVBoxLayout>

AACSwitchActivationMethodScreen::AACSwitchActivationMethodScreen(AACAccessibilityManager* aac,
                                                                 QWidget* parent)
    : AACScreenBase(aac, parent)
{
    setScreenTitle(tr("How do you use your switch?"));

    // What does not fit is on the next screenful, so the keys stay big on every display
    QVBoxLayout* layout = AACPagedArea::fill(this, aac);
    layout->setSpacing(24);

    auto add = [&](const QString& text, const QString& helpText) {
        auto* btn = new AACKeyButton(text, aac, this);
        btn->setWordWrap(true);
        btn->setAccessibleDescription(helpText);
        btn->setToolTip(helpText);
        if (aac->registry()) {
            AACElementMetadata md;
            md.label = text;
            md.helpText = helpText;
            aac->registry()->setMetadata(btn, md);
        }
        btn->setMinimumHeight(140);
        layout->addWidget(btn);
        registerInteractive(btn, true);
        return btn;
    };
    auto addMethod = [&](const QString& text, const QString& helpText, SwitchActivationMethod method) {
        connect(add(text, helpText), &AACKeyButton::keyActivated, this, [this, method]() {
            emit activationMethodChosen(method);
        });
    };

    addMethod(tr("One switch"),
              tr("The app moves by itself, and your switch chooses. A sip or a puff works too. The next screen asks you to press it."),
              SwitchActivationMethod::AutoScan);
    addMethod(tr("One switch, hold to choose"),
              tr("You go at your own pace. A short press moves, and holding your switch chooses. The next screen lets you try it."),
              SwitchActivationMethod::StepScan);
    addMethod(tr("Two switches"),
              tr("One switch moves, and the other chooses. The next screen asks you to press them."),
              SwitchActivationMethod::DualSwitch);
    addMethod(tr("Sip and puff"),
              tr("A sip moves, and a puff chooses."),
              SwitchActivationMethod::SipAndPuff);

    // Back is last
    connect(add(tr("Back"), tr("Select this to return to the previous screen.")),
            &AACKeyButton::keyActivated, this, [this]() { goBack(); });
    layout->addStretch();
}
