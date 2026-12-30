#include "AACBookmarkManagerScreen.h"
#include "AACPagedArea.h"
#include "AACFocusManager.h"
#include "AACFramework.h"
#include <QAccessible>
#include <QLabel>
#include <QVBoxLayout>

AACBookmarkManagerScreen::AACBookmarkManagerScreen(
        AACConversationRecorder* recorder,
        AACAccessibilityManager* aac,
        QWidget* parent)
    : AACScreenBase(aac, parent)
    , m_recorder(recorder)
{
    setScreenTitle(tr("Bookmarks"));

    auto* root = AACPagedArea::fill(this, m_aac);
    root->setSpacing(8);
    root->setContentsMargins(12, 12, 12, 12);

    const auto indices = m_recorder->bookmarkedEvents();
    const auto& events = m_recorder->events();

    m_empty = new QLabel(tr("No bookmarks"), this);
    m_empty->setWordWrap(true);
    root->addWidget(m_empty);

    for (int idx : indices) {
        if (idx < 0 || idx >= events.size())
            continue;
        const auto& ev = events[idx];

        auto* row = new AACKeyButton(QString(), m_aac, this);
        row->setText(tr("%1 — %2")
                     .arg(ev.timestamp.toString("hh:mm:ss"))
                     .arg(AACConversationRecorder::describe(ev)));
        row->setAccessibleName(tr("%1, %2").arg(AACConversationRecorder::describe(ev), ev.timestamp.toString("hh:mm:ss")));
        connect(row, &AACKeyButton::keyActivated, this, [this, idx]() {
            emit requestJumpToIndex(idx);
        });
        root->addWidget(row);
        m_rows << row;
    }

    m_clear = new AACKeyButton(tr("Remove all bookmarks"), m_aac, this);
    connect(m_clear, &AACKeyButton::keyActivated, this, &AACBookmarkManagerScreen::removeAll);
    root->addWidget(m_clear);

    // Until they leave
    m_putBackKey = new AACKeyButton(tr("Put them back"), m_aac, this);
    m_putBackKey->setAccessibleDescription(tr("Brings back the bookmarks you removed."));
    connect(m_putBackKey, &AACKeyButton::keyActivated, this, &AACBookmarkManagerScreen::putBack);
    root->addWidget(m_putBackKey);
    showWhatIsLeft();

    auto* closeButton = new AACKeyButton(QString(), m_aac, this);
    closeButton->setText(tr("Close"));
    closeButton->setAccessibleName(tr("Close bookmark manager"));
    connect(closeButton, &AACKeyButton::keyActivated, this, [this]() {
        close();
    });
    root->addWidget(closeButton);

    root->addStretch(1);
}

// Nobody is asked if they are sure, because they can be put back
void AACBookmarkManagerScreen::removeAll()
{
    m_removed.clear();
    for (int index : m_recorder->bookmarkedEvents()) {
        m_removed.append({index, m_recorder->events().at(index).bookmarkNote});
        m_recorder->removeBookmark(index);
    }
    showWhatIsLeft();
    m_aac->focusManager()->focusOn(m_putBackKey);
    m_aac->focusManager()->controlsChanged();
    if (m_aac->speechEngine() && (!m_aac->modes().fatigueMode || QAccessible::isActive()))
        m_aac->speechEngine()->speakNotification(tr("Bookmarks removed. You can put them back."));
}

void AACBookmarkManagerScreen::putBack()
{
    for (const auto& [index, note] : std::as_const(m_removed))
        m_recorder->addBookmark(index, note);
    m_removed.clear();
    showWhatIsLeft();
    m_aac->focusManager()->focusOn(m_rows.value(0));
    m_aac->focusManager()->controlsChanged();
    if (m_aac->speechEngine() && (!m_aac->modes().fatigueMode || QAccessible::isActive()))
        m_aac->speechEngine()->speakNotification(tr("Your bookmarks are back"));
}

void AACBookmarkManagerScreen::showWhatIsLeft()
{
    const bool any = !m_rows.isEmpty() && m_removed.isEmpty();
    for (AACKeyButton* row : std::as_const(m_rows))
        row->setVisible(any);
    m_empty->setVisible(!any);
    m_clear->setVisible(any);
    m_putBackKey->setVisible(!m_removed.isEmpty());
}
