#pragma once
#include "AACEventKeysScreen.h"

// Everything with a meaning, in the order it happened
class AACSemanticTimelineScreen : public AACEventKeysScreen
{
    Q_OBJECT
public:
    AACSemanticTimelineScreen(AACConversationRecorder* recorder,
                              AACAccessibilityManager* aac,
                              QWidget* parent = nullptr);
};
