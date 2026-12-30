#pragma once
class QLabel;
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
    void removeAll();
    void putBack();
    void showWhatIsLeft();

    AACConversationRecorder* m_recorder = nullptr;
    QVBoxLayout* m_layout = nullptr;
    QLabel* m_empty = nullptr;
    QList<AACKeyButton*> m_rows;
    AACKeyButton* m_clear = nullptr;
    AACKeyButton* m_putBackKey = nullptr;
    QList<QPair<int, QString>> m_removed; // the events, and the notes of their bookmarks
};
