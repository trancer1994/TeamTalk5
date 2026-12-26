#include "AACJumpHistoryScreen.h"
#include "AACPagedArea.h"
#include <QVBoxLayout>

AACJumpHistoryScreen::AACJumpHistoryScreen(
        const QVector<int>& history,
        const QVector<AACConversationRecorder::Event>& events,
        AACAccessibilityManager* aac,
        QWidget* parent)
    : AACScreenBase(aac, parent)
{
    setScreenTitle(tr("Jump history"));

    auto* root = AACPagedArea::fill(this, m_aac);
    root->setSpacing(8);
    root->setContentsMargins(12, 12, 12, 12);

    for (int idx : history) {
        if (idx < 0 || idx >= events.size())
            continue;
        const auto& ev = events[idx];

        auto* row = new AACKeyButton(QString(), m_aac, this);
        row->setText(tr("Jumped to %1 — %2")
                     .arg(ev.timestamp.toString("hh:mm:ss"))
                     .arg(AACConversationRecorder::describe(ev)));
        row->setAccessibleName(tr("%1, %2").arg(AACConversationRecorder::describe(ev), ev.timestamp.toString("hh:mm:ss")));
        connect(row, &AACKeyButton::keyActivated, this, [this, idx]() {
            emit requestJumpToIndex(idx);
        });
        root->addWidget(row);
    }

    auto* clearButton = new AACKeyButton(QString(), m_aac, this);
    clearButton->setText(tr("Clear history"));
    clearButton->setAccessibleName(tr("Clear jump history"));
    connect(clearButton, &AACKeyButton::keyActivated, this, [this]() {
        emit requestClearHistory();
        close();
    });
    root->addWidget(clearButton);

    auto* closeButton = new AACKeyButton(QString(), m_aac, this);
    closeButton->setText(tr("Close"));
    closeButton->setAccessibleName(tr("Close jump history"));
    connect(closeButton, &AACKeyButton::keyActivated, this, [this]() {
        close();
    });
    root->addWidget(closeButton);

    root->addStretch(1);
}
