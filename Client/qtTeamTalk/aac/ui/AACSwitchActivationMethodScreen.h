#pragma once
#include "AACScreenBase.h"

enum class SwitchActivationMethod {
    AutoScan,
    DualSwitch,
    StepScan,
    SipAndPuff,
    SipOnly,
    PuffOnly
};

class AACSwitchActivationMethodScreen : public AACScreenBase
{
    Q_OBJECT
public:
    explicit AACSwitchActivationMethodScreen(AACAccessibilityManager* aac,
                                             QWidget* parent = nullptr);

signals:
    void activationMethodChosen(SwitchActivationMethod method);
};
