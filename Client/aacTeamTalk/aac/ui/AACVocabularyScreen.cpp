#include "AACVocabularyScreen.h"
#include "AACFramework.h"
#include "AACElementRegistry.h"
#include "AACKeyButton.h"
#include "AACPagedArea.h"
#include <QVBoxLayout>

AACVocabularyScreen::AACVocabularyScreen(AACAccessibilityManager* aac, QWidget* parent)
    : AACScreenBase(aac, parent)
{
    setScreenTitle(tr("Which vocabulary set do you want for the grid?"));

    // What does not fit is on the next screenful, so the keys stay big on every display
    QVBoxLayout* layout = AACPagedArea::fill(this, aac);
    layout->setSpacing(30);                       // ⭐ breathing room

    struct V {
        QString id;
        QString label;
        QString accessibleName;
        QString accessibleDescription;
        QString helpText;
    };

    const QList<V> sets = {
        {
            "core",
            tr("Core vocabulary"),
            //: The few words that people use most. Use the word that AAC users know.
            tr("Core vocabulary"),
            tr("A small set of high‑frequency words used for everyday communication."),
            tr("Select this if you want a core vocabulary grid with common everyday words.")
        },
        {
            "topic",
            tr("Topic vocabulary"),
            tr("Topic vocabulary"),
            tr("Vocabulary organised by topics such as food, places, people, and activities."),
            tr("Select this if you want vocabulary grouped by topics.")
        },
        {
            "custom",
            tr("Custom vocabulary"),
            tr("Custom vocabulary"),
            tr("A grid you can customise with your own categories and symbols."),
            tr("Select this if you want to build your own vocabulary grid.")
        }
    };

    for (const auto& v : sets) {
        auto* btn = new AACKeyButton(v.label, aac, this);

        // --- AAC-native accessibility ---
        btn->setAccessibleName(v.accessibleName);
        btn->setAccessibleDescription(v.accessibleDescription);
        btn->setToolTip(v.helpText);

        // --- AAC metadata registry ---
        if (aac->registry()) {
            AACElementMetadata md;
            md.label      = v.accessibleName;
            md.helpText   = v.helpText;
            md.speechText = v.accessibleName;
            aac->registry()->setMetadata(btn, md);
        }

        // --- AAC-friendly hit target ---
        btn->setMinimumHeight(140);

        layout->addWidget(btn);
        registerInteractive(btn, true);

        connect(btn, &AACKeyButton::keyActivated, this, [this, v]() {
            emit vocabularyChosen(v.id);
        });
    }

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

    layout->addStretch();   // ⭐ keeps layout balanced on large screens
}
