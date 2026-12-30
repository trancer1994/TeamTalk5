#pragma once
#include "AACEventKeysScreen.h"

class AACBookmarkManagerScreen : public AACEventKeysScreen
{
    Q_OBJECT
public:
    AACBookmarkManagerScreen(AACConversationRecorder* recorder,
                             AACAccessibilityManager* aac,
                             QWidget* parent = nullptr);

protected:
    void clearAll() override;
    void putBack() override;
    QString clearedWords() const override { return tr("Bookmarks removed. You can put them back."); }
    QString backWords() const override { return tr("Your bookmarks are back"); }

private:
    AACConversationRecorder* m_recorder = nullptr;
    QList<QPair<int, QString>> m_removed; // the events, and the notes of their bookmarks
};
