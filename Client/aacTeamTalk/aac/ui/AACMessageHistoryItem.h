#pragma once

#include <QList>
#include <QWidget>

#include "AACMessageHistoryEvent.h"
#include "AACKeyButton.h"

class QBoxLayout;
class QLabel;

// One message in the history: who and when, the message itself, and what can be done with it.
// Pressing the message replays it. For AACFocus it is one row, so Up and Down go from
// message to message, and Left and Right go through the keys of one message.
class AACMessageHistoryItem : public QWidget
{
    Q_OBJECT

public:
    explicit AACMessageHistoryItem(const AACMessageHistoryEvent& ev,
                                   AACAccessibilityManager* aac,
                                   QWidget* parent = nullptr);

    const AACMessageHistoryEvent& event() const { return m_event; }

    AACKeyButton* messageKey() const { return m_messageKey; }
    AACKeyButton* replayButton() const { return m_replayBtn; }
    AACKeyButton* speakButton() const { return m_speakBtn; }
    AACKeyButton* copyButton() const { return m_copyBtn; }
    AACKeyButton* deleteButton() const { return m_deleteBtn; }

    // Keys that go below each other when the display is too narrow. See AACPagedArea.
    QList<QBoxLayout*> keyRows() const { return m_keyRows; }
    // Who and when, beside the message where there is room
    QBoxLayout* messageRow() const { return m_messageRow; }

signals:
    void requestReplay(const AACMessageHistoryEvent& ev);
    void requestSpeak(const AACMessageHistoryEvent& ev);
    void requestCopy(const AACMessageHistoryEvent& ev);
    void requestDelete(const AACMessageHistoryEvent& ev);

private:
    AACMessageHistoryEvent m_event;

    QLabel* m_infoLabel = nullptr;
    QLabel* m_semanticLabel = nullptr;

    AACKeyButton* m_messageKey = nullptr;
    AACKeyButton* m_replayBtn = nullptr;
    AACKeyButton* m_speakBtn = nullptr;
    AACKeyButton* m_copyBtn = nullptr;
    AACKeyButton* m_deleteBtn = nullptr;

    QList<QBoxLayout*> m_keyRows;
    QBoxLayout* m_messageRow = nullptr;
};
