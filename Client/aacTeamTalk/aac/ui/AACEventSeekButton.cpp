#include "AACEventSeekButton.h"
#include "AACFramework.h"
#include "AACSemanticLook.h"

AACEventSeekButton::AACEventSeekButton(
        const AACConversationRecorder::Event& ev,
        int index,
        AACAccessibilityManager* aac,
        QWidget* parent)
    : AACKeyButton(tr("Play from here"), aac, parent)
    , m_event(ev)
    , m_index(index)
{
    //: Plays a recording from one event on. %1 is that event.
    setAccessibleName(tr("Play from here, %1").arg(AACConversationRecorder::describe(ev)));
    setStyleSheet(semanticStyle(ev.semanticTag, ev.emergency, aac->highContrastEnabled()));

    connect(this, &AACKeyButton::keyActivated, this, [this]() {
        emit seekToEvent(m_index);
    });

    connect(this, &AACKeyButton::doubleActivated, this, [this]() {
        emit showEventDetails(m_event);
    });
}
