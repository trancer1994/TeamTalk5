#include "AACReplayLastNScreen.h"
#include "AACPagedArea.h"
#include <QVBoxLayout>

AACReplayLastNScreen::AACReplayLastNScreen(
        AACConversationRecorder* recorder,
        AACAccessibilityManager* aac,
        QWidget* parent)
    : AACScreenBase(aac, parent)
    , m_recorder(recorder)
{
    setScreenTitle(tr("Replay Options"));

    auto* root = AACPagedArea::fill(this, m_aac);
    root->setSpacing(12);

    const auto events = recorder->events();

    //
    // Helper lambda to slice last N events
    //
    auto sliceLast = [events](int n) {
        QVector<AACConversationRecorder::Event> out;
        const int start = qMax(0, int(events.size()) - n);
        for (int i = start; i < events.size(); ++i)
            out << events[i];
        return out;
    };

    //
    // Replay last 3
    //
    m_buttonLast3 = new AACKeyButton(QString(), m_aac, this);
    m_buttonLast3->setText(tr("Replay last 3 events"));
    connect(m_buttonLast3, &AACKeyButton::keyActivated, this, [this, sliceLast]() {
        emit requestReplayEvents(sliceLast(3));
    });
    root->addWidget(m_buttonLast3);

    //
    // Replay last 5
    //
    m_buttonLast5 = new AACKeyButton(QString(), m_aac, this);
    m_buttonLast5->setText(tr("Replay last 5 events"));
    connect(m_buttonLast5, &AACKeyButton::keyActivated, this, [this, sliceLast]() {
        emit requestReplayEvents(sliceLast(5));
    });
    root->addWidget(m_buttonLast5);

    //
    // Replay last 10
    //
    m_buttonLast10 = new AACKeyButton(QString(), m_aac, this);
    m_buttonLast10->setText(tr("Replay last 10 events"));
    connect(m_buttonLast10, &AACKeyButton::keyActivated, this, [this, sliceLast]() {
        emit requestReplayEvents(sliceLast(10));
    });
    root->addWidget(m_buttonLast10);

    //
    // Replay last spoken message
    //
    m_buttonLastSpoken = new AACKeyButton(QString(), m_aac, this);
    m_buttonLastSpoken->setText(tr("Replay last spoken message"));
    connect(m_buttonLastSpoken, &AACKeyButton::keyActivated, this, [this]() {
        emit replayed(m_recorder->playLastSpokenMessage());
    });
    root->addWidget(m_buttonLastSpoken);

    //
    // Replay last AAC message
    //
    m_buttonLastAAC = new AACKeyButton(QString(), m_aac, this);
    m_buttonLastAAC->setText(tr("Replay last AAC message"));
    connect(m_buttonLastAAC, &AACKeyButton::keyActivated, this, [this]() {
        emit replayed(m_recorder->playLastAACMessage());
    });
    root->addWidget(m_buttonLastAAC);

    //
    // Replay last voice
    //
    m_buttonLastAudioFrame = new AACKeyButton(QString(), m_aac, this);
    m_buttonLastAudioFrame->setText(tr("Replay last voice"));
    connect(m_buttonLastAudioFrame, &AACKeyButton::keyActivated, this, [this]() {
        emit replayed(m_recorder->playLastAudioFrame());
    });
    root->addWidget(m_buttonLastAudioFrame);

    //
    // Close
    //
    m_buttonClose = new AACKeyButton(QString(), m_aac, this);
    m_buttonClose->setText(tr("Close"));
    connect(m_buttonClose, &AACKeyButton::keyActivated, this, [this]() {
        close();
    });
    root->addWidget(m_buttonClose);

    root->addStretch(1);
}

QList<QWidget*> AACReplayLastNScreen::interactiveWidgets() const
{
    return {
        m_buttonLast3,
        m_buttonLast5,
        m_buttonLast10,
        m_buttonLastSpoken,
        m_buttonLastAAC,
        m_buttonLastAudioFrame,
        m_buttonClose
    };
}

QList<QWidget*> AACReplayLastNScreen::primaryWidgets() const
{
    return interactiveWidgets();
}
