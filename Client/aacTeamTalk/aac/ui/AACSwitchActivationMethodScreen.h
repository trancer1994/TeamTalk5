#pragma once
#include "AACScreenBase.h"
#include "core/AACSetupConfig.h"

// In setup, after Switch Scanning: how many switches there are, and what they do
class AACSwitchActivationMethodScreen : public AACScreenBase
{
    Q_OBJECT
public:
    explicit AACSwitchActivationMethodScreen(AACAccessibilityManager* aac,
                                             QWidget* parent = nullptr);

    bool goBack() override { emit backRequested(); return true; }

signals:
    void activationMethodChosen(SwitchActivationMethod method);
    void backRequested();
};
