#pragma once
#include "AACScreenBase.h"
#include "AACConversationRecorder.h"
#include "AACKeyButton.h"

class AACSemanticTimelineScreen : public AACScreenBase
{
    Q_OBJECT
public:
    AACSemanticTimelineScreen(AACConversationRecorder* recorder,
                              AACAccessibilityManager* aac,
                              QWidget* parent = nullptr);

signals:
    void requestJumpToIndex(int index);
};
