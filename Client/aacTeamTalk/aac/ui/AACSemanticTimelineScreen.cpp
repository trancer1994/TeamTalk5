#include "AACSemanticTimelineScreen.h"
#include "AACPredictionEngine.h"

AACSemanticTimelineScreen::AACSemanticTimelineScreen(
        AACConversationRecorder* recorder,
        AACAccessibilityManager* aac,
        QWidget* parent)
    : AACEventKeysScreen(tr("Semantic timeline"), aac, parent)
{
    const auto& events = recorder->events();
    for (int i = 0; i < events.size(); ++i) {
        if (!events[i].semanticTag.isEmpty())
            addEvent(i, events[i], AACPredictionEngine::meaningInWords(events[i].semanticTag));
    }
    finish(tr("Nothing in the timeline"), tr("Close semantic timeline"));
}
