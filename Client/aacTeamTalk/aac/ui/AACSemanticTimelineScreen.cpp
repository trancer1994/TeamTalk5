#include "AACSemanticTimelineScreen.h"
#include "AACPagedArea.h"
#include <QVBoxLayout>

AACSemanticTimelineScreen::AACSemanticTimelineScreen(
        AACConversationRecorder* recorder,
        AACAccessibilityManager* aac,
        QWidget* parent)
    : AACScreenBase(aac, parent)
{
    setScreenTitle(tr("Semantic timeline"));

    auto* root = AACPagedArea::fill(this, m_aac);
    root->setSpacing(8);
    root->setContentsMargins(12, 12, 12, 12);

    const auto& events = recorder->events();

    for (int i = 0; i < events.size(); ++i) {
        const auto& ev = events[i];
        if (ev.semanticTag.isEmpty())
            continue;

        auto* row = new AACKeyButton(QString(), m_aac, this);
        row->setText(tr("%1 — %2 (%3)")
                     .arg(ev.timestamp.toString("hh:mm:ss"))
                     .arg(ev.semanticTag)
                     .arg(AACConversationRecorder::describe(ev)));
        row->setAccessibleName(tr("%1, %2, %3")
                               .arg(AACConversationRecorder::describe(ev), ev.semanticTag,
                                    ev.timestamp.toString("hh:mm:ss")));
        connect(row, &AACKeyButton::keyActivated, this, [this, i]() {
            emit requestJumpToIndex(i);
        });
        root->addWidget(row);
    }

    auto* closeButton = new AACKeyButton(QString(), m_aac, this);
    closeButton->setText(tr("Close"));
    closeButton->setAccessibleName(tr("Close semantic timeline"));
    connect(closeButton, &AACKeyButton::keyActivated, this, [this]() {
        close();
    });
    root->addWidget(closeButton);

    root->addStretch(1);
}
