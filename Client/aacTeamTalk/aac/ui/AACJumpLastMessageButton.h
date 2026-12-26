#pragma once
#include "AACKeyButton.h"

class AACJumpLastMessageButton : public AACKeyButton
{
    Q_OBJECT

public:
    explicit AACJumpLastMessageButton(AACAccessibilityManager* aac, QWidget* parent = nullptr);

signals:
    void jumpToLastAACMessage();
};
