#include "AACJumpLastAudioFrameButton.h"

AACJumpLastAudioFrameButton::AACJumpLastAudioFrameButton(AACAccessibilityManager* aac, QWidget* parent)
    : AACKeyButton(QString(), aac, parent)
{
    setText(tr("Play last voice"));
    setAccessibleName(tr("Play last voice"));

    connect(this, &AACKeyButton::keyActivated, this, [this]() {
        emit jumpToLastAudioFrame();
    });
}
