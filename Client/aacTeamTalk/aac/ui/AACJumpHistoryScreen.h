#pragma once
#include "AACEventKeysScreen.h"

// The places somebody has jumped to in the recording, to go back to them
class AACJumpHistoryScreen : public AACEventKeysScreen
{
    Q_OBJECT
public:
    AACJumpHistoryScreen(const QVector<int>& history, // the newest first
                         const QVector<AACConversationRecorder::Event>& events,
                         AACAccessibilityManager* aac,
                         QWidget* parent = nullptr);

signals:
    void requestClearHistory();
    void requestPutBack(const QVector<int>& history);

protected:
    void clearAll() override { emit requestClearHistory(); }
    void putBack() override { emit requestPutBack(m_history); }
    QString clearedWords() const override { return tr("Jump history cleared. You can put it back."); }
    QString backWords() const override { return tr("Your jump history is back"); }

private:
    const QVector<int> m_history;
};
