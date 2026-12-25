#pragma once
#include "AACScreenBase.h"
#include "AACFramework.h"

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
