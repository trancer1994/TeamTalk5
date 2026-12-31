#include "AACConversationRecorderItem.h"
#include "AACFramework.h"
#include "AACSemanticLook.h"

AACConversationRecorderItem::AACConversationRecorderItem(
        const AACConversationRecorder::Event& ev,
        AACAccessibilityManager* aac,
        QWidget* parent)
    : AACKeyButton(QString(), aac, parent)
    , m_event(ev)
    , m_timestamp(ev.timestamp.toString("hh:mm:ss"))
    , m_bookmarked(ev.bookmarked)
{
    showLabel();
    setStyleSheet(semanticStyle(ev.semanticTag, ev.emergency, aac->highContrastEnabled()));

    //
    // AACKeyButton activation semantics:
    // - keyActivated     = primary action (details)
    // - longPressed      = replay audio
    // - doubleActivated  = export conversation
    //

    connect(this, &AACKeyButton::keyActivated, this, [this]() {
        emit requestDetails(m_event);
    });

    connect(this, &AACKeyButton::longPressed, this, [this]() {
        emit requestPlay();
    });

    connect(this, &AACKeyButton::doubleActivated, this, [this]() {
        emit requestExport();
    });
}

void AACConversationRecorderItem::setBookmarked(bool on)
{
    if (on == m_bookmarked)
        return;
    m_bookmarked = on;
    showLabel();
}

// What happened comes first. The icons are only for the eyes.
void AACConversationRecorderItem::showLabel()
{
    const QString what = AACConversationRecorder::describe(m_event);
    setText(QStringLiteral("%1 %2%3  [%4]").arg(semanticIconForTag(m_event.semanticTag, m_event.emergency),
        m_bookmarked ? QStringLiteral("⭐ ") : QString(), what, m_timestamp));
    QString name = what + QStringLiteral(", ") + m_timestamp;
    if (m_event.emergency)
        //: Said before a message that asks for urgent help. Keep the space at the end.
        name.prepend(tr("Emergency. "));
    if (m_bookmarked)
        //: Said after an event that has a bookmark. Keep the comma and space at the start.
        name += tr(", bookmarked");
    setAccessibleName(name);
}
