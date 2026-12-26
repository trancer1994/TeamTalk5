#pragma once
#include "AACKeyButton.h"

class AACJumpLastAudioFrameButton : public AACKeyButton
{
    Q_OBJECT

public:
    explicit AACJumpLastAudioFrameButton(AACAccessibilityManager* aac, QWidget* parent = nullptr);

signals:
    void jumpToLastAudioFrame();
};
