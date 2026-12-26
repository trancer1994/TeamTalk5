#include "AACJumpLastMessageButton.h"

AACJumpLastMessageButton::AACJumpLastMessageButton(AACAccessibilityManager* aac, QWidget* parent)
    : AACKeyButton(QString(), aac, parent)
{
    setText(tr("Play last AAC message"));
    setAccessibleName(tr("Play last AAC message"));

    connect(this, &AACKeyButton::keyActivated, this, [this]() {
        emit jumpToLastAACMessage();
    });
}
