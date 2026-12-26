#pragma once
#include "AACKeyButton.h"
#include "AACConversationRecorder.h"

class AACConversationRecorderItem : public AACKeyButton
{
    Q_OBJECT

public:
    AACConversationRecorderItem(const AACConversationRecorder::Event& ev,
                                AACAccessibilityManager* aac,
                                QWidget* parent = nullptr);

    const AACConversationRecorder::Event& event() const { return m_event; }
    using AACKeyButton::event; // Qt's own, for its events
    void setBookmarked(bool on);

signals:
    void requestPlay();
    void requestDetails(const AACConversationRecorder::Event& ev);
    void requestExport();

private:
    void showLabel();

    AACConversationRecorder::Event m_event;
    QString m_timestamp;
    bool m_bookmarked = false;
};
