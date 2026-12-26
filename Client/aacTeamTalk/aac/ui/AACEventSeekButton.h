#pragma once
#include "AACKeyButton.h"
#include "AACConversationRecorder.h"

class AACEventSeekButton : public AACKeyButton
{
    Q_OBJECT

public:
AACEventSeekButton(const AACConversationRecorder::Event& ev,
                       int index,
                       AACAccessibilityManager* aac,
                       QWidget* parent = nullptr);

signals:
    void seekToEvent(int index);
    void showEventDetails(const AACConversationRecorder::Event& ev);

private:
AACConversationRecorder::Event m_event;
    int m_index;
};
