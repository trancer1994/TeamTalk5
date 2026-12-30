#include "AACBookmarkManagerScreen.h"

AACBookmarkManagerScreen::AACBookmarkManagerScreen(
        AACConversationRecorder* recorder,
        AACAccessibilityManager* aac,
        QWidget* parent)
    : AACEventKeysScreen(tr("Bookmarks"), aac, parent)
    , m_recorder(recorder)
{
    const auto& events = m_recorder->events();
    for (int idx : m_recorder->bookmarkedEvents()) {
        if (idx >= 0 && idx < events.size())
            addEvent(idx, events[idx]);
    }
    addClearKey(tr("Remove all"), tr("Remove all bookmarks"), tr("Brings back the bookmarks you removed."));
    finish(tr("No bookmarks"), tr("Close bookmark manager"));
}

void AACBookmarkManagerScreen::clearAll()
{
    m_removed.clear();
    for (int index : m_recorder->bookmarkedEvents()) {
        m_removed.append({index, m_recorder->events().at(index).bookmarkNote});
        m_recorder->removeBookmark(index);
    }
}

void AACBookmarkManagerScreen::putBack()
{
    for (const auto& [index, note] : std::as_const(m_removed))
        m_recorder->addBookmark(index, note);
    m_removed.clear();
}
