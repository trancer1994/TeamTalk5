#include "AACConversationSummaryScreen.h"
#include "AACPagedArea.h"
#include "AACSemanticLook.h"
#include <QVBoxLayout>

AACConversationSummaryScreen::AACConversationSummaryScreen(
        const QVector<AACConversationRecorder::Event>& events,
        AACAccessibilityManager* aac,
        QWidget* parent)
    : AACScreenBase(aac, parent)
    , m_events(events)
{
    setScreenTitle(tr("Conversation Summary"));

    auto* root = AACPagedArea::fill(this, m_aac);
    root->setSpacing(12);

    const int total = int(events.size());
    int aacSent = 0;
    int aacSpoken = 0;
    int audioToUser = 0;
    int audioFromUser = 0;

    QDateTime firstTime, lastTime;
    bool haveTime = false;

    for (const auto& ev : events) {
        switch (ev.type) {
        case AACConversationRecorder::EventType::AACMessageSent:     aacSent++; break;
        case AACConversationRecorder::EventType::AACMessageSpoken:   aacSpoken++; break;
        case AACConversationRecorder::EventType::AudioToUser:        audioToUser++; break;
        case AACConversationRecorder::EventType::AudioFromUser:      audioFromUser++; break;
        default: break;
        }

        if (!haveTime) {
            firstTime = ev.timestamp;
            lastTime = ev.timestamp;
            haveTime = true;
        } else {
            if (ev.timestamp < firstTime) firstTime = ev.timestamp;
            if (ev.timestamp > lastTime) lastTime = ev.timestamp;
        }
    }

    const int durationSec = haveTime ? int(firstTime.secsTo(lastTime)) : 0;
    const QString durationText = !haveTime ? tr("Unknown")
        : durationSec == 1 ? tr("%n second", nullptr, durationSec)
                           : tr("%n seconds", nullptr, durationSec);

    //
    // Summary labels
    //
    m_labelTotal = new AACKeyButton(QString(), m_aac, this);
    m_labelTotal->setText(tr("Total events: %1").arg(total));
    root->addWidget(m_labelTotal);

    m_labelAACSent = new AACKeyButton(QString(), m_aac, this);
    m_labelAACSent->setText(tr("AAC messages sent: %1").arg(aacSent));
    root->addWidget(m_labelAACSent);

    m_labelAACSpoken = new AACKeyButton(QString(), m_aac, this);
    m_labelAACSpoken->setText(tr("AAC messages spoken: %1").arg(aacSpoken));
    root->addWidget(m_labelAACSpoken);

    m_labelAudioToUser = new AACKeyButton(QString(), m_aac, this);
    //: How many times other people were heard talking
    m_labelAudioToUser->setText(tr("Audio to user: %1").arg(audioToUser));
    root->addWidget(m_labelAudioToUser);

    m_labelAudioFromUser = new AACKeyButton(QString(), m_aac, this);
    //: How many times the person using the app talked
    m_labelAudioFromUser->setText(tr("Audio from user: %1").arg(audioFromUser));
    root->addWidget(m_labelAudioFromUser);

    m_labelDuration = new AACKeyButton(QString(), m_aac, this);
    //: %1 is a length of time, such as "2 minutes"
    m_labelDuration->setText(tr("Total duration: %1").arg(durationText));
    root->addWidget(m_labelDuration);

const QString style = semanticStyle(QString(), false, m_aac->highContrastEnabled());
m_labelTotal->setStyleSheet(style);
m_labelAACSent->setStyleSheet(style);
m_labelAACSpoken->setStyleSheet(style);
m_labelAudioToUser->setStyleSheet(style);
m_labelAudioFromUser->setStyleSheet(style);
m_labelDuration->setStyleSheet(style);

    //
    // Action buttons
    //
    m_buttonReplay = new AACKeyButton(QString(), m_aac, this);
    m_buttonReplay->setText(tr("Replay entire conversation"));
    connect(m_buttonReplay, &AACKeyButton::keyActivated, this, [this]() {
        emit requestReplayConversation();
    });
    root->addWidget(m_buttonReplay);

    m_buttonExport = new AACKeyButton(QString(), m_aac, this);
    m_buttonExport->setText(tr("Export conversation audio"));
    connect(m_buttonExport, &AACKeyButton::keyActivated, this, [this]() {
        emit requestExportConversation();
    });
    root->addWidget(m_buttonExport);

    m_buttonClose = new AACKeyButton(QString(), m_aac, this);
    m_buttonClose->setText(tr("Close"));
    connect(m_buttonClose, &AACKeyButton::keyActivated, this, [this]() {
        close();
    });
    root->addWidget(m_buttonClose);

    root->addStretch(1);
}

QList<QWidget*> AACConversationSummaryScreen::interactiveWidgets() const
{
    return {
        m_labelTotal,
        m_labelAACSent,
        m_labelAACSpoken,
        m_labelAudioToUser,
        m_labelAudioFromUser,
        m_labelDuration,
        m_buttonReplay,
        m_buttonExport,
        m_buttonClose
    };
}

QList<QWidget*> AACConversationSummaryScreen::primaryWidgets() const
{
    return interactiveWidgets();
}
