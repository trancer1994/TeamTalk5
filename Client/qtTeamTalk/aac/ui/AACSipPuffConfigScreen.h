#pragma once
#include "AACScreenBase.h"

enum class SipPuffMapping {
    SipNext_PuffActivate,
    SipActivate_PuffCancel,
    SipNext_PuffCancel,
    SipActivate_PuffActivate
};

class AACSipPuffConfigScreen : public AACScreenBase
{
    Q_OBJECT
public:
    explicit AACSipPuffConfigScreen(AACAccessibilityManager* aac,
                                    QWidget* parent = nullptr);

signals:
    void sipPuffConfigured(int sipThreshold,
                           int puffThreshold,
                           SipPuffMapping mapping);
};
