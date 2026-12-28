#include "AACTypingMethodScreen.h"
#include "AACFramework.h"
#include "AACElementRegistry.h"
#include "AACKeyButton.h"
#include "AACPagedArea.h"
#include <QVBoxLayout>

AACTypingMethodScreen::AACTypingMethodScreen(AACAccessibilityManager* aac,
                                             QWidget* parent)
    : AACScreenBase(aac, parent)
{
    setScreenTitle(tr("How do you type?"));

    // What does not fit is on the next screenful, so the keys stay big on every display
    QVBoxLayout* lay = AACPagedArea::fill(this, aac);
    lay->setSpacing(30);

    auto add = [&](const QString& text,
                   const QString& accessibleName,
                   const QString& accessibleDescription,
                   const QString& helpText,
                   TypingMethod m)
    {
        auto* btn = new AACKeyButton(text, aac, this);

        // --- AAC-native accessibility ---
        btn->setAccessibleName(accessibleName);
        btn->setAccessibleDescription(accessibleDescription);
        btn->setToolTip(helpText);

        // --- AAC metadata registry ---
        if (aac->registry()) {
            AACElementMetadata md;
            md.label      = accessibleName;
            md.helpText   = helpText;
            md.speechText = accessibleName;
            aac->registry()->setMetadata(btn, md);
        }

        // --- AAC-friendly hit target ---
        btn->setMinimumHeight(140);

        lay->addWidget(btn);
        registerInteractive(btn, true);

        connect(btn, &AACKeyButton::keyActivated, this, [this, m]() {
            emit typingMethodChosen(m);
        });
    };

    add(tr("Keyboard Only"),
        tr("Keyboard Only"),
        tr("Use the on-screen keyboard to type."),
        tr("Select this if you prefer typing with the keyboard."),
        TypingMethod::KeyboardOnly);

    add(tr("Symbol Grid Only"),
        tr("Symbol Grid Only"),
        tr("Use the symbol grid to type using pictures and categories."),
        tr("Select this if you prefer typing with symbols."),
        TypingMethod::SymbolGrid);

    add(tr("Keyboard + Symbol Grid"),
        tr("Keyboard and Symbol Grid"),
        tr("Use both the keyboard and symbol grid."),
        tr("Select this if you want both typing methods available."),
        TypingMethod::Both);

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
    lay->addWidget(backBtn);
    registerInteractive(backBtn, true);
    connect(backBtn, &AACKeyButton::keyActivated, this, [this]() { goBack(); });

    lay->addStretch();
}
