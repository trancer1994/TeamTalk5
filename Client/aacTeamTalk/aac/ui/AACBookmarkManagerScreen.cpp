#include "AACBookmarkManagerScreen.h"
#include "AACPagedArea.h"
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
    }

    auto* clearButton = new AACKeyButton(QString(), m_aac, this);
    clearButton->setText(tr("Remove all bookmarks"));
    clearButton->setAccessibleName(tr("Remove all bookmarks"));
    connect(clearButton, &AACKeyButton::keyActivated, this, [this]() {
        const auto indices = m_recorder->bookmarkedEvents();
        for (int idx : indices)
            m_recorder->removeBookmark(idx);
        close();
    });
    root->addWidget(clearButton);

    auto* closeButton = new AACKeyButton(QString(), m_aac, this);
    closeButton->setText(tr("Close"));
    closeButton->setAccessibleName(tr("Close bookmark manager"));
    connect(closeButton, &AACKeyButton::keyActivated, this, [this]() {
        close();
    });
    root->addWidget(closeButton);

    root->addStretch(1);
}
