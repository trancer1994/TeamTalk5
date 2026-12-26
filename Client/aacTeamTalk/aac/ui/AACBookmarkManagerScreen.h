#pragma once
class QVBoxLayout;
#include "AACScreenBase.h"
#include "AACConversationRecorder.h"
#include "AACKeyButton.h"

class AACBookmarkManagerScreen : public AACScreenBase
{
    Q_OBJECT
public:
    AACBookmarkManagerScreen(AACConversationRecorder* recorder,
                             AACAccessibilityManager* aac,
                             QWidget* parent = nullptr);

signals:
    void requestJumpToIndex(int index);

private:
    AACConversationRecorder* m_recorder = nullptr;
    QVBoxLayout* m_layout = nullptr;
};
