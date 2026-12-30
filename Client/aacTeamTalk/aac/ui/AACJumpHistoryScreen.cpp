#include "AACJumpHistoryScreen.h"

AACJumpHistoryScreen::AACJumpHistoryScreen(
        const QVector<int>& history,
        const QVector<AACConversationRecorder::Event>& events,
        AACAccessibilityManager* aac,
        QWidget* parent)
    : AACEventKeysScreen(tr("Jump history"), aac, parent)
    , m_history(history)
{
    for (int idx : history) {
        if (idx >= 0 && idx < events.size())
            addEvent(idx, events[idx]);
    }
    addClearKey(tr("Clear history"), tr("Clear jump history"), tr("Brings back the jumps you cleared."));
    finish(tr("No jumps"), tr("Close jump history"));
}
