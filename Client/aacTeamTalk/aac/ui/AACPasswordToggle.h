#pragma once
#include "AACToggle.h"

class AACTextField;

// "Say password keys", next to a password box. For somebody who can't see the keys and has no
// screen reader. The app then says each key as they reach it, and what goes in and out of the box.
//
// It is never saved. AACMainWindow turns it off when they leave the box or the app, pauses the
// microphone meanwhile, and says what has changed.
class AACPasswordToggle : public AACToggle
{
    Q_OBJECT
public:
    AACPasswordToggle(AACTextField* box, AACAccessibilityManager* aac, QWidget* parent = nullptr);
};
