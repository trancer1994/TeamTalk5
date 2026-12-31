#include "AACEventMetadataScreen.h"
#include "AACFramework.h"
#include "AACPagedArea.h"
#include "AACSemanticLook.h"
#include <QVBoxLayout>

AACEventMetadataScreen::AACEventMetadataScreen(
        const AACConversationRecorder::Event& ev,
        AACAccessibilityManager* aac,
        QWidget* parent)
    : AACScreenBase(aac, parent)
    , m_event(ev)
{
    m_isBookmarked = aac->recorder()->isBookmarked(ev.id);
    setScreenTitle(tr("Event Details"));

    auto* root = AACPagedArea::fill(this, m_aac);
    root->setSpacing(12);
root->setContentsMargins(12, 12, 12, 12);

    //
    // Timestamp
    //
    m_labelTimestamp = new AACKeyButton(QString(), m_aac, this);
    m_labelTimestamp->setText(tr("Timestamp: %1")
                              .arg(ev.timestamp.toString("hh:mm:ss")));
    root->addWidget(m_labelTimestamp);

    //
    // Event type
    //
    QString typeText;
    switch (ev.type) {
    case AACConversationRecorder::EventType::AACMessageSent:
        typeText = tr("AAC message sent");
        break;
    case AACConversationRecorder::EventType::AACMessageSpoken:
        typeText = tr("AAC message spoken");
        break;
    case AACConversationRecorder::EventType::AudioFromUser:
        typeText = tr("Audio from user");
        break;
    case AACConversationRecorder::EventType::AudioToUser:
        typeText = tr("Audio to user");
        break;
    default:
        typeText = tr("Event");
        break;
    }

    m_labelType = new AACKeyButton(QString(), m_aac, this);
    m_labelType->setText(tr("Type: %1").arg(typeText));
    root->addWidget(m_labelType);

    //
    // Text content
    //
    m_labelText = new AACKeyButton(QString(), m_aac, this);
    m_labelText->setText(tr("Content: %1").arg(ev.text.isEmpty()
                                               ? tr("(none)")
                                               : ev.text));
    root->addWidget(m_labelText);

    //
    // Direction
    //
    QString directionText;
    if (ev.type == AACConversationRecorder::EventType::AudioToUser)
        directionText = tr("Audio to user");
    else if (ev.type == AACConversationRecorder::EventType::AudioFromUser)
        directionText = tr("Audio from user");
    else
        directionText = tr("Not applicable");

    m_labelDirection = new AACKeyButton(QString(), m_aac, this);
    //: Whether something was sent or received
    m_labelDirection->setText(tr("Direction: %1").arg(directionText));
    root->addWidget(m_labelDirection);

QString icon = semanticIconForTag(ev.semanticTag, ev.emergency);

m_labelTimestamp->setText(icon + " " +
    tr("Timestamp: %1").arg(ev.timestamp.toString("hh:mm:ss")));

m_labelType->setText(icon + " " +
    tr("Type: %1").arg(typeText));

m_labelText->setText(icon + " " +
    tr("Content: %1").arg(ev.text.isEmpty() ? tr("(none)") : ev.text));

m_labelDirection->setText(icon + " " +
    tr("Direction: %1").arg(directionText));

QColor fg = semanticColorForTag(ev.semanticTag, ev.emergency);
QColor bd = semanticBorderForTag(ev.semanticTag, ev.emergency);
const bool highContrast = m_aac->highContrastEnabled();
const QString labelStyle = semanticStyle(ev.semanticTag, ev.emergency, highContrast);
// The icon is only for the eyes
for (AACKeyButton* label : {m_labelTimestamp, m_labelType, m_labelText, m_labelDirection})
    label->setAccessibleName(label->text().mid(icon.size() + 1));

m_labelTimestamp->setStyleSheet(labelStyle);
m_labelType->setStyleSheet(labelStyle);
m_labelText->setStyleSheet(labelStyle);
m_labelDirection->setStyleSheet(labelStyle);

m_waveform = new AACWaveformPreview(this);

// semantic tag colour
m_waveform->setForegroundColor(fg);

// background stays black for contrast
m_waveform->setBackgroundColor(Qt::black);
m_waveform->setStyleSheet(QString("border: 2px solid %1; border-radius: 6px")
                          .arg(bd.name()));

const QVector<float> samples = m_aac->recorder()->loudness(ev.id, 400);
m_waveform->setSamples(samples);
m_waveform->setVisible(!samples.isEmpty());

root->addWidget(m_waveform);

    //
    // Replay button
    //
    m_buttonReplay = new AACKeyButton(QString(), m_aac, this);
    m_buttonReplay->setText(tr("Replay event audio"));
    m_buttonReplay->setAccessibleName(tr("Replay event audio"));
    connect(m_buttonReplay, &AACKeyButton::keyActivated, this, [this]() {
        emit requestReplayEvent(m_event);
    });
    root->addWidget(m_buttonReplay);

    //
    // Export button
    //
    m_buttonExport = new AACKeyButton(QString(), m_aac, this);
    m_buttonExport->setText(tr("Export event audio"));
    m_buttonExport->setAccessibleName(tr("Export event audio"));
    connect(m_buttonExport, &AACKeyButton::keyActivated, this, [this]() {
        emit requestExportEvent(m_event);
    });
    root->addWidget(m_buttonExport);

    //
    // Close button
    //
    m_buttonClose = new AACKeyButton(QString(), m_aac, this);
    m_buttonClose->setText(tr("Close"));
    m_buttonClose->setAccessibleName(tr("Close event details"));
    connect(m_buttonClose, &AACKeyButton::keyActivated, this, [this]() {
        close();
    });
    root->addWidget(m_buttonClose);

auto* jumpToBookmarkButton = new AACKeyButton(QString(), m_aac, this);
jumpToBookmarkButton->setText(tr("Jump to this bookmark"));
jumpToBookmarkButton->setAccessibleName(tr("Jump to this bookmark"));
connect(jumpToBookmarkButton, &AACKeyButton::keyActivated, this, [this]() {
    emit requestJumpToEvent(m_event);
});

// ⭐ Store the pointer here
m_jumpToBookmarkButton = jumpToBookmarkButton;
root->addWidget(jumpToBookmarkButton);

// ⭐ Bookmark toggle (stateful)
m_bookmarkToggleButton = new AACKeyButton(QString(), m_aac, this);

auto updateBookmarkToggleUI = [this]() {
    if (m_isBookmarked) {
        m_bookmarkToggleButton->setText(QStringLiteral("❌ ") + tr("Remove bookmark"));
        m_bookmarkToggleButton->setAccessibleName(tr("Remove bookmark from this event"));
    } else {
        m_bookmarkToggleButton->setText(QStringLiteral("⭐ ") + tr("Add bookmark"));
        m_bookmarkToggleButton->setAccessibleName(tr("Add bookmark to this event"));
    }
};

updateBookmarkToggleUI();

connect(m_bookmarkToggleButton, &AACKeyButton::keyActivated, this, [this, updateBookmarkToggleUI]() {
    emit requestToggleBookmark(m_event);
    m_isBookmarked = !m_isBookmarked;
    updateBookmarkToggleUI();
});

root->addWidget(m_bookmarkToggleButton);


    root->addStretch(1);
}

QList<QWidget*> AACEventMetadataScreen::interactiveWidgets() const
{
    return {
        m_labelTimestamp,
        m_labelType,
        m_labelText,
        m_labelDirection,
m_buttonReplay,
        m_buttonExport,
        m_buttonClose,
        m_jumpToBookmarkButton,
        m_bookmarkToggleButton
    };
}

QList<QWidget*> AACEventMetadataScreen::primaryWidgets() const
{
    return interactiveWidgets();
}
