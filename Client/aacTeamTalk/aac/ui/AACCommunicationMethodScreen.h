#pragma once
#include "AACScreenBase.h"
#include "core/AACSetupConfig.h"

class AACCommunicationMethodScreen : public AACScreenBase
{
    Q_OBJECT
public:
    AACCommunicationMethodScreen(AACAccessibilityManager* aac, QWidget* parent = nullptr);

signals:
    void communicationMethodChosen(CommMethod method);
};
