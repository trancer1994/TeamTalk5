#pragma once
#include "AACScreenBase.h"

enum class SipPuffMapping {
    SipNext_PuffActivate,
    SipActivate_PuffCancel
};

class AACSipPuffMappingScreen : public AACScreenBase
{
    Q_OBJECT
public:
    explicit AACSipPuffMappingScreen(AACAccessibilityManager* aac,
                                     QWidget* parent = nullptr);

signals:
    void mappingChosen(SipPuffMapping mapping);
};
