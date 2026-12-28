#pragma once
#include "AACScreenBase.h"
#include "core/AACSetupConfig.h"

class AACTypingMethodScreen : public AACScreenBase
{
    Q_OBJECT
public:
    explicit AACTypingMethodScreen(AACAccessibilityManager* aac, QWidget* parent = nullptr);

    bool goBack() override { emit backRequested(); return true; }

signals:
    void backRequested();
    void typingMethodChosen(TypingMethod method);
};
