#include "AACConversationRecorderViewer.h"
#include "AACAudioEngine.h"
#include "AACBookmarkManagerScreen.h"
#include "AACConversationSummaryScreen.h"
#include "AACElementRegistry.h"
#include "AACEventMetadataScreen.h"
#include "AACEventSeekButton.h"
#include "AACExportOptionsScreen.h"
#include "AACFocusManager.h"
#include "AACJumpHistoryScreen.h"
#include "AACJumpLastAudioFrameButton.h"
#include "AACJumpLastMessageButton.h"
#include "AACKeyButton.h"
#include "AACPagedArea.h"
#include "AACReplayLastNScreen.h"
#include "AACSaveScreen.h"
#include "AACSemanticTimelineScreen.h"
#include "AACTextField.h"
#include "AACToggle.h"

#include <QAccessible>
#include <QFile>
#include <QLabel>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>

using EventType = AACConversationRecorder::EventType;

AACConversationRecorderViewer::AACConversationRecorderViewer(
        AACConversationRecorder* recorder,
        AACAccessibilityManager* aac,
        QWidget* parent)
    : AACScreenBase(aac, parent)
    , m_recorder(recorder)
{
    setScreenTitle(tr("Conversation Recorder"));

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    m_area = new AACPagedArea(m_aac, this);
    outer->addWidget(m_area);

    m_status = new QLabel(this);
    m_status->setWordWrap(true);
    m_area->column()->addWidget(m_status);

    m_record = new AACToggle(m_aac, this);
    //: A setting that is on while the conversation is being recorded
    m_record->setText(tr("Recording"));
    m_record->setAsksFirst(true);
    AACElementMetadata md;
    md.label = m_record->text();
    m_aac->registry()->setMetadata(m_record, md);
    connect(m_record, &AACToggle::changeRequested, this, [this](bool on) {
        if (on)
            emit requestStartRecording();
        else
            emit requestStopRecording();
    });
    m_play = new AACKeyButton(QString(), m_aac, this);
    connect(m_play, &AACKeyButton::keyActivated, this, [this]() {
        if (m_aac->audioEngine()->isPlaying())
            m_recorder->stopConversationAudio();
        else
            play(m_recorder->playConversationAudio());
    });
    m_pause = new AACKeyButton(QString(), m_aac, this);
    connect(m_pause, &AACKeyButton::keyActivated, this, [this]() {
        if (m_aac->audioEngine()->isPaused())
            m_recorder->resumeConversationAudio();
        else
            m_recorder->pauseConversationAudio();
    });
    m_save = new AACKeyButton(tr("Save recording"), m_aac, this);
    connect(m_save, &AACKeyButton::keyActivated, this, [this]() { saveRecording(); });
    m_back = new AACKeyButton(tr("Back"), m_aac, this);
    connect(m_back, &AACKeyButton::keyActivated, this, [this]() { close(); });

    m_area->addKeys({m_record, m_play});
    m_area->addKeys({m_pause, m_save});
    m_area->column()->addWidget(m_back);

    buildTools();

    m_earlier = new AACKeyButton(tr("Show earlier events"), m_aac, this);
    connect(m_earlier, &AACKeyButton::keyActivated, this, &AACConversationRecorderViewer::showEarlier);
    m_area->column()->addWidget(m_earlier);

    m_statusTimer = new QTimer(this);
    m_statusTimer->setInterval(1000);
    connect(m_statusTimer, &QTimer::timeout, this, &AACConversationRecorderViewer::showStatus);

    // Several things can happen at once, such as when joining a channel
    m_updateTimer = new QTimer(this);
    m_updateTimer->setSingleShot(true);
    m_updateTimer->setInterval(50);
    connect(m_updateTimer, &QTimer::timeout, this, &AACConversationRecorderViewer::showNewEvents);
    connect(m_recorder, &AACConversationRecorder::conversationUpdated,
            m_updateTimer, qOverload<>(&QTimer::start));
    connect(m_recorder, &AACConversationRecorder::recordingChanged,
            this, &AACConversationRecorderViewer::onRecordingChanged);
    connect(m_aac->audioEngine(), &AACAudioEngine::playingChanged,
            this, &AACConversationRecorderViewer::onRecordingChanged);

    showAllEvents();
    onRecordingChanged();
}

AACKeyButton* AACConversationRecorderViewer::tool(const QString& text, const std::function<void()>& press)
{
    auto* key = new AACKeyButton(text, m_aac, this);
    connect(key, &AACKeyButton::keyActivated, this, press);
    return key;
}

// Some languages have more than two forms, so each text is given its number as well
static QString eventsFound(int count)
{
    return count == 0 ? AACConversationRecorderViewer::tr("No events found")
         : count == 1 ? AACConversationRecorderViewer::tr("%n event found", nullptr, count)
                      : AACConversationRecorderViewer::tr("%n events found", nullptr, count);
}

void AACConversationRecorderViewer::buildTools()
{
    // --- Search and filters ---
    m_search = new AACTextField(m_aac, this);
    m_search->setAccessibleName(tr("Search"));
    m_search->setHint(tr("Search"));
    const auto search = [this]() {
        const QList<int> found = m_recorder->searchText(m_search->text());
        showEvents(found);
        tell(eventsFound(found.size()));
    };
    connect(m_search, &AACTextField::enterPressed, this, search);
    m_area->column()->addWidget(m_search);
    m_area->addKeys({tool(tr("Write what to search for"), [this]() { emit requestTyping(m_search, tr("Search")); }),
                    tool(tr("Search"), search)});

    const auto show = [this](const QList<int>& found) {
        showEvents(found);
        tell(eventsFound(found.size()));
    };
    m_showAll = tool(tr("Show all events"), [this]() {
        showAllEvents();
        tell(tr("Showing all events"));
    });
    m_area->addKeys({tool(tr("Show asking for help"), [this, show]() { show(m_recorder->filterByTag("need_help")); }),
                    tool(tr("Show bookmarks"), [this, show]() { show(m_recorder->bookmarkedEvents()); })});
    m_area->column()->addWidget(m_showAll);

    // --- Jumps ---
    const auto firstOf = [this](EventType a, EventType b) {
        const int one = m_recorder->firstEventOfType(a);
        const int two = m_recorder->firstEventOfType(b);
        return one < 0 ? two : two < 0 ? one : qMin(one, two);
    };
    const auto lastOf = [this](EventType a, EventType b) {
        return qMax(m_recorder->lastEventOfType(a), m_recorder->lastEventOfType(b));
    };
    m_area->addKeys({tool(tr("Jump to first event"), [this]() { scrollToIndex(0); }),
                    tool(tr("Jump to last event"), [this]() { scrollToIndex(int(m_recorder->events().size()) - 1); })});
    m_area->addKeys({tool(tr("Jump to first AAC message"), [this, firstOf]() {
                        scrollToIndex(firstOf(EventType::AACMessageSent, EventType::AACMessageSpoken)); }),
                    tool(tr("Jump to last AAC message"), [this, lastOf]() {
                        scrollToIndex(lastOf(EventType::AACMessageSent, EventType::AACMessageSpoken)); })});
    m_area->addKeys({tool(tr("Jump to first audio event"), [this, firstOf]() {
                        scrollToIndex(firstOf(EventType::AudioFromUser, EventType::AudioToUser)); }),
                    tool(tr("Jump to last audio event"), [this, lastOf]() {
                        scrollToIndex(lastOf(EventType::AudioFromUser, EventType::AudioToUser)); })});
    m_area->addKeys({tool(tr("Jump to next sad event"), [this]() {
                        // After the last one, it starts again at the first
                        int next = m_recorder->nextEventWithTag("emotion_sad", m_lastJump + 1);
                        if (next < 0)
                            next = m_recorder->nextEventWithTag("emotion_sad", 0);
                        scrollToIndex(next); }),
                    tool(tr("Jump history"), [this]() {
                        auto* screen = new AACJumpHistoryScreen(m_jumpHistory, m_recorder->events(), m_aac);
                        connect(screen, &AACJumpHistoryScreen::requestJumpToIndex,
                                this, [this, screen](int index) { jumpFrom(screen, index); });
                        connect(screen, &AACJumpHistoryScreen::requestClearHistory,
                                this, [this]() { m_jumpHistory.clear(); });
                        connect(screen, &AACJumpHistoryScreen::requestPutBack,
                                this, [this](const QVector<int>& history) { m_jumpHistory = history; });
                        emit requestOpen(screen); })});

    // --- Sound of the last ones ---
    m_jumpLastMessage = new AACJumpLastMessageButton(m_aac, this);
    connect(m_jumpLastMessage, &AACJumpLastMessageButton::jumpToLastAACMessage,
            this, [this]() { play(m_recorder->playLastAACMessage()); });
    m_jumpLastAudioFrame = new AACJumpLastAudioFrameButton(m_aac, this);
    connect(m_jumpLastAudioFrame, &AACJumpLastAudioFrameButton::jumpToLastAudioFrame,
            this, [this]() { play(m_recorder->playLastAudioFrame()); });
    m_area->addKeys({m_jumpLastMessage, m_jumpLastAudioFrame});

    // --- More screens ---
    m_area->addKeys({tool(tr("Replay options"), [this]() {
                        auto* screen = new AACReplayLastNScreen(m_recorder, m_aac);
                        connect(screen, &AACReplayLastNScreen::replayed, this, &AACConversationRecorderViewer::play);
                        connect(screen, &AACReplayLastNScreen::requestReplayEvents,
                                this, [this](const QVector<AACConversationRecorder::Event>& events) {
                            // From the first of them that has sound
                            for (const auto& ev : events)
                                if (m_recorder->playFrom(ev.id))
                                    return;
                            play(false);
                        });
                        emit requestOpen(screen); }),
                    tool(tr("Export options"), [this]() {
                        auto* screen = new AACExportOptionsScreen(m_recorder, m_aac);
                        connect(screen, &AACExportOptionsScreen::requestExportTranscript, this, [this](const QString& text) {
                            saveText(tr("Save transcript"), tr("Transcript"), "txt", text.toUtf8()); });
                        connect(screen, &AACExportOptionsScreen::requestExportEventList, this, [this](const QByteArray& json) {
                            saveText(tr("Save event list"), tr("Event list"), "json", json); });
                        connect(screen, &AACExportOptionsScreen::requestExportSummary, this, [this](const QString& text) {
                            saveText(tr("Save summary"), tr("Summary"), "txt", text.toUtf8()); });
                        emit requestOpen(screen); })});
    m_area->addKeys({tool(tr("Show conversation summary"), [this]() {
                        auto* screen = new AACConversationSummaryScreen(m_recorder->events(), m_aac);
                        connect(screen, &AACConversationSummaryScreen::requestReplayConversation,
                                this, [this]() { play(m_recorder->playConversationAudio()); });
                        connect(screen, &AACConversationSummaryScreen::requestExportConversation,
                                this, [this]() { saveRecording(); });
                        emit requestOpen(screen); }),
                    tool(tr("Semantic timeline"), [this]() {
                        auto* screen = new AACSemanticTimelineScreen(m_recorder, m_aac);
                        connect(screen, &AACSemanticTimelineScreen::requestJumpToIndex,
                                this, [this, screen](int index) { jumpFrom(screen, index); });
                        emit requestOpen(screen); })});
    m_area->column()->addWidget(tool(tr("Manage bookmarks"), [this]() {
        auto* screen = new AACBookmarkManagerScreen(m_recorder, m_aac);
        connect(screen, &AACBookmarkManagerScreen::requestJumpToIndex,
                this, [this, screen](int index) { jumpFrom(screen, index); });
        emit requestOpen(screen);
    }));
}

// --- Recording, playing and saving ---

static QString inWords(qint64 seconds)
{
    const int minutes = int(seconds / 60);
    const int left = int(seconds % 60);
    const QString rest = left == 1 ? AACConversationRecorderViewer::tr("%n second", nullptr, left)
                                   : AACConversationRecorderViewer::tr("%n seconds", nullptr, left);
    if (minutes == 0)
        return rest;
    return (minutes == 1 ? AACConversationRecorderViewer::tr("%n minute", nullptr, minutes)
                         : AACConversationRecorderViewer::tr("%n minutes", nullptr, minutes)) + QLatin1Char(' ') + rest;
}

void AACConversationRecorderViewer::showStatus()
{
    const QString length = inWords(m_recorder->recordedSeconds());
    //: It is recording now. %1 is how long, such as "2 minutes"
    m_status->setText(m_recorder->isRecording() ? tr("Recording, %1").arg(length)
        : !m_recorder->hasRecording() ? tr("Nothing is being recorded.")
        //: A finished recording. %1 is how long it is, such as "2 minutes"
        : m_recorder->isSaved() ? tr("Recording of %1, saved").arg(length)
                                //: A finished recording. %1 is how long it is, such as "2 minutes"
                                : tr("Recording of %1, not saved yet").arg(length));
}

void AACConversationRecorderViewer::onRecordingChanged()
{
    const bool recording = m_recorder->isRecording();
    const bool playing = m_aac->audioEngine()->isPlaying();
    const bool ready = m_recorder->hasRecording() && !recording;
    m_record->setChecked(recording);
    m_play->setText(playing ? tr("Stop playing") : tr("Play recording"));
    m_pause->setText(m_aac->audioEngine()->isPaused() ? tr("Go on playing") : tr("Pause"));

    // Keys stay in their places, so that people can learn where they are
    m_play->setEnabled(ready);
    m_save->setEnabled(ready);
    m_pause->setEnabled(playing);
    if (recording)
        m_statusTimer->start();
    else
        m_statusTimer->stop();
    showStatus();
    refreshRows();
    m_aac->focusManager()->controlsChanged();
}

void AACConversationRecorderViewer::play(bool started)
{
    if (started)
        return;
    tell(m_recorder->isRecording() ? tr("Turn Recording off first, and then you can play it.")
         : m_recorder->hasRecording() ? tr("That was not recorded, so there is no sound for it.")
                                      : tr("There is no recording to play."), true);
}

void AACConversationRecorderViewer::saveRecording(int event)
{
    if (m_recorder->isRecording() || !m_recorder->hasRecording()
        || (event >= 0 && !m_recorder->hasAudio(event))) {
        play(false);
        return;
    }
    auto* screen = saveScreen(m_recorder, m_aac, event);
    connect(screen, &AACSaveScreen::requestTyping, this, &AACConversationRecorderViewer::requestTyping);
    emit requestOpen(screen);
}

AACSaveScreen* AACConversationRecorderViewer::saveScreen(AACConversationRecorder* from,
                                                         AACAccessibilityManager* aac, int event)
{
    QPointer<AACConversationRecorder> recorder(from);
    AACSaveJob job;
    job.title = event < 0 ? tr("Save recording") : tr("Save this part of the recording");
    job.name = recorder->suggestedName();
    const QString ending = AACSmallCopy::suffix();
    if (!ending.isEmpty())
        //: A kind of sound file. %1 is its short name, such as MP3.
        job.kinds << AACSaveJob::Kind{tr("Smaller file (%1)").arg(ending.toUpper()), ending};
    job.kinds << AACSaveJob::Kind{tr("Best quality (WAV)"), QStringLiteral("wav")};
    const QVector<AACSaveJob::Kind> kinds = job.kinds;
    job.write = [recorder, kinds, event](const QString& path, int kind, auto progress, auto finished) {
        if (recorder)
            recorder->saveAudio(path, kinds.at(kind).ending != QLatin1String("wav"), event, progress, finished);
        else
            finished(false);
    };
    if (event < 0) {
        job.transcript = recorder->transcript();
        job.saved = [recorder]() {
            if (recorder)
                recorder->markSaved();
        };
        job.remove = [recorder]() {
            if (recorder)
                recorder->deleteRecording();
        };
    }
    return new AACSaveScreen(job, aac);
}

void AACConversationRecorderViewer::saveText(const QString& title, const QString& name,
                                             const QString& ending, const QByteArray& text)
{
    AACSaveJob job;
    job.title = title;
    job.name = name + QLatin1Char(' ') + QLocale().toString(QDateTime::currentDateTime(),
                                                            QStringLiteral("d MMMM yyyy, HH.mm"));
    job.kinds << AACSaveJob::Kind{ending.toUpper(), ending};
    job.write = [text](const QString& path, int, auto, auto finished) {
        QFile file(path);
        finished(file.open(QIODevice::WriteOnly) && file.write(text) == text.size() && file.flush());
    };
    auto* screen = new AACSaveScreen(job, m_aac);
    connect(screen, &AACSaveScreen::requestTyping, this, &AACConversationRecorderViewer::requestTyping);
    emit requestOpen(screen);
}

void AACConversationRecorderViewer::tell(const QString& text, bool problem)
{
    if (m_aac->speechEngine() && (problem || !m_aac->modes().fatigueMode || QAccessible::isActive()))
        m_aac->speechEngine()->speakAsked(text);
}

// --- What happened ---

void AACConversationRecorderViewer::clearRows()
{
    for (QWidget* row : std::as_const(m_rowWidgets)) {
        row->hide();
        row->deleteLater();
    }
    m_rowWidgets.clear();
    m_items.clear();
    m_seekButtons.clear();
}

void AACConversationRecorderViewer::showEvents(const QList<int>& indices)
{
    clearRows();
    m_filtered = true;
    m_indices = indices;
    m_firstRow = qMax(0, int(m_indices.size()) - RowsAtATime);
    for (int i = m_firstRow; i < m_indices.size(); ++i)
        addRowFor(m_indices.at(i));
    m_earlier->setVisible(m_firstRow > 0);
    m_showAll->setEnabled(true);
    m_aac->focusManager()->controlsChanged();
}

void AACConversationRecorderViewer::showAllEvents()
{
    QList<int> all;
    for (int i = 0; i < m_recorder->events().size(); ++i)
        all << i;
    showEvents(all);
    m_filtered = false;
    m_showAll->setEnabled(false);
}

void AACConversationRecorderViewer::showEarlier()
{
    const int from = qMax(0, m_firstRow - RowsAtATime);
    for (int i = m_firstRow - 1; i >= from; --i)
        addRowFor(m_indices.at(i), 0);
    m_firstRow = from;
    m_earlier->setVisible(m_firstRow > 0);
    m_aac->focusManager()->controlsChanged();
}

void AACConversationRecorderViewer::addRowFor(int index, int at)
{
    const auto ev = m_recorder->events().at(index);
    auto* row = new QWidget(this);
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);

    auto* item = new AACConversationRecorderItem(ev, m_aac, row);
    connect(item, &AACConversationRecorderItem::requestPlay,
            this, [this]() { play(m_recorder->playConversationAudio()); });
    connect(item, &AACConversationRecorderItem::requestDetails,
            this, &AACConversationRecorderViewer::showDetails);
    connect(item, &AACConversationRecorderItem::requestExport, this, [this]() { saveRecording(); });

    auto* seek = new AACEventSeekButton(ev, index, m_aac, row);
    connect(seek, &AACEventSeekButton::seekToEvent,
            this, [this](int event) { play(m_recorder->playFrom(event)); });
    connect(seek, &AACEventSeekButton::showEventDetails,
            this, &AACConversationRecorderViewer::showDetails);
    seek->setVisible(m_recorder->hasAudio(index));

    layout->addWidget(item, 3);
    layout->addWidget(seek, 1);

    // The rows are the last thing on the page
    QVBoxLayout* column = m_area->column();
    const int first = column->indexOf(m_earlier) + 1;
    if (at < 0)
        at = int(m_rowWidgets.size());
    column->insertWidget(first > 0 ? first + at : -1, row);
    m_rowWidgets.insert(at, row);
    m_items.insert(at, item);
    m_seekButtons.insert(at, seek);
}

void AACConversationRecorderViewer::refreshRows()
{
    for (int i = 0; i < m_items.size(); ++i) {
        const int index = m_items.at(i)->event().id;
        m_items.at(i)->setBookmarked(m_recorder->isBookmarked(index));
        m_seekButtons.at(i)->setVisible(m_recorder->hasAudio(index));
    }
}

// New events go at the end, so nothing moves away from the person. A search stays as it is.
void AACConversationRecorderViewer::showNewEvents()
{
    if (!m_filtered && m_recorder->events().size() - m_indices.size() > RowsAtATime) {
        showAllEvents();
    } else if (!m_filtered) {
        for (int i = int(m_indices.size()); i < m_recorder->events().size(); ++i) {
            m_indices << i;
            addRowFor(i);
        }
        // With nobody going through them, the oldest rows make room
        while (m_items.size() > 2 * RowsAtATime
               && !m_rowWidgets.first()->isAncestorOf(m_aac->focusManager()->current())) {
            m_rowWidgets.first()->hide();
            m_rowWidgets.takeFirst()->deleteLater();
            m_items.removeFirst();
            m_seekButtons.removeFirst();
            ++m_firstRow;
        }
        m_earlier->setVisible(m_firstRow > 0);
    }
    refreshRows();
    m_aac->focusManager()->controlsChanged();
}

void AACConversationRecorderViewer::scrollToIndex(int index)
{
    if (index < 0 || index >= m_recorder->events().size()) {
        tell(tr("There is none."));
        return;
    }
    if (!m_indices.contains(index))
        showAllEvents();
    const int place = int(m_indices.indexOf(index));
    while (place < m_firstRow)
        showEarlier();

    m_jumpHistory.removeAll(index);
    m_jumpHistory.prepend(index);
    m_lastJump = index;
    m_aac->focusManager()->controlsChanged();
    // Once the new rows are on the screen
    QTimer::singleShot(0, this, [this, index]() {
        for (auto* item : std::as_const(m_items))
            if (item->event().id == index)
                m_aac->focusManager()->focusOn(item);
    });
}

void AACConversationRecorderViewer::scrollToEvent(const AACConversationRecorder::Event& ev)
{
    scrollToIndex(ev.id);
}

// This screen has to be back first
void AACConversationRecorderViewer::jumpFrom(AACScreenBase* screen, int index)
{
    screen->close();
    QTimer::singleShot(0, this, [this, index]() { scrollToIndex(index); });
}

void AACConversationRecorderViewer::showDetails(const AACConversationRecorder::Event& ev)
{
    auto* screen = new AACEventMetadataScreen(ev, m_aac);
    connect(screen, &AACEventMetadataScreen::requestJumpToEvent,
            this, [this, screen](const AACConversationRecorder::Event& event) { jumpFrom(screen, event.id); });
    connect(screen, &AACEventMetadataScreen::requestToggleBookmark,
            this, &AACConversationRecorderViewer::toggleBookmarkForEvent);
    connect(screen, &AACEventMetadataScreen::requestReplayEvent,
            this, [this](const AACConversationRecorder::Event& event) { play(m_recorder->playEventAudio(event.id)); });
    connect(screen, &AACEventMetadataScreen::requestExportEvent,
            this, [this](const AACConversationRecorder::Event& event) { saveRecording(event.id); });
    emit requestOpen(screen);
}

void AACConversationRecorderViewer::toggleBookmarkForEvent(const AACConversationRecorder::Event& ev)
{
    if (m_recorder->isBookmarked(ev.id))
        m_recorder->removeBookmark(ev.id);
    else
        m_recorder->addBookmark(ev.id);
}

// --- For AACFocus, scanning and dwell ---

QList<QWidget*> AACConversationRecorderViewer::interactiveWidgets() const
{
    // In the order they are on the page, without what is hidden just now
    QList<QWidget*> there;
    for (QWidget* control : AACFocusManager::controlsIn(m_area->column()->parentWidget()))
        if (!control->isHidden() && !m_rowWidgets.contains(control->parentWidget()))
            there << control;
    for (int i = 0; i < m_items.size(); ++i) {
        there << m_items.at(i);
        if (!m_seekButtons.at(i)->isHidden())
            there << m_seekButtons.at(i);
    }
    // Back and the first keys were made before the tools, but controlsIn goes by when each was added
    std::stable_sort(there.begin(), there.end(), [this](QWidget* a, QWidget* b) {
        const QWidget* page = m_area->column()->parentWidget();
        const QPoint one = a->mapTo(page, QPoint());
        const QPoint two = b->mapTo(page, QPoint());
        return one.y() != two.y() ? one.y() < two.y() : one.x() < two.x();
    });
    return there;
}

QList<QWidget*> AACConversationRecorderViewer::primaryWidgets() const
{
    return interactiveWidgets();
}

QString AACConversationRecorderViewer::shortHelp() const
{
    return m_recorder->isRecording()
        ? tr("Recorder. It is recording. Turn Recording off to stop and save it.")
        : tr("Recorder. Turn Recording on to record everybody in the channel. Press an event for its details.");
}

QString AACConversationRecorderViewer::contextualHelp() const
{
    return tr(
        "Recorder. "
        "Turn Recording on to record everybody in the channel, and turn it off to stop and save it. "
        "Below are ways to search and jump, and then everything that happened. "
        "Press an event for its details. "
        "Press Escape to go back. Recording goes on until you stop it."
    );
}
