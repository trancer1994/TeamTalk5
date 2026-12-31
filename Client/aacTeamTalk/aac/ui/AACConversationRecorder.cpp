#include "AACConversationRecorder.h"
#include "AACAudioEngine.h"
#include "AACFramework.h"
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTextStream>

AACConversationRecorder::AACConversationRecorder(AACAccessibilityManager* aac, QObject* parent)
    : QObject(parent)
    , m_aac(aac)
{
}

AACConversationRecorder::Event AACConversationRecorder::makeEvent(
        EventType type,
        const QString& channelId,
        const QString& userId,
        const QString& text) const
{
    Event ev;
    ev.type      = type;
    ev.timestamp = QDateTime::currentDateTime(); // shown to people, so the time where they are
    ev.userId    = userId;
    ev.channelId = channelId;
    ev.text      = text;
    return ev;
}

void AACConversationRecorder::appendEvent(const Event& ev)
{
    m_events << ev;
    Event& added = m_events.last();
    added.id = int(m_events.size()) - 1;
    if (isRecording()) {
        added.recording = m_recording.number;
        added.audioAt = m_file.bytes();
        // Straight to the disk, like the sound
        const QString line = transcriptLine(added, &m_lastSpeaker);
        if (!line.isEmpty()) {
            m_transcript.write(line.toUtf8());
            m_transcript.flush();
        }
    }
    emit conversationUpdated(m_events);
}

// --- Recording ---

void AACConversationRecorder::recordAACMessageSent(
        const AACMessage& msg,
        const QString& channelId,
        const QString& userId,
        const QString& role,
        bool emergency)
{
    Event ev = makeEvent(EventType::AACMessageSent, channelId, userId, msg.text);
    ev.semanticTag = msg.semanticTag;
    ev.role        = role;
    ev.emergency   = emergency;
    ev.isPrivate   = msg.isPrivate;
    appendEvent(ev);
}

void AACConversationRecorder::recordAACMessageSpoken(
        const AACMessage& msg,
        const QString& channelId,
        const QString& userId,
        const QString& role,
        bool emergency,
        bool heardInChannel)
{
    Event ev = makeEvent(EventType::AACMessageSpoken, channelId, userId, msg.text);
    ev.heardInChannel = heardInChannel;
    ev.semanticTag = msg.semanticTag;
    ev.role        = role;
    ev.emergency   = emergency;
    ev.isPrivate   = msg.isPrivate;
    appendEvent(ev);
}

void AACConversationRecorder::recordAudioFromUser(const QString& userId, const QString& channelId)
{
    appendEvent(makeEvent(EventType::AudioFromUser, channelId, userId));
}

void AACConversationRecorder::recordAudioToUser(const QString& userId, const QString& channelId)
{
    appendEvent(makeEvent(EventType::AudioToUser, channelId, userId));
}

void AACConversationRecorder::recordChannelJoin(const QString& channelId, const QString& name)
{
    appendEvent(makeEvent(EventType::ChannelJoin, channelId, QString(), name));
}

void AACConversationRecorder::recordChannelLeave(const QString& channelId, const QString& name)
{
    appendEvent(makeEvent(EventType::ChannelLeave, channelId, QString(), name));
}

void AACConversationRecorder::recordTransmitOn(const QString& channelId)
{
    appendEvent(makeEvent(EventType::TransmitOn, channelId));
}

void AACConversationRecorder::recordTransmitOff(const QString& channelId)
{
    appendEvent(makeEvent(EventType::TransmitOff, channelId));
}

void AACConversationRecorder::recordSystemNotification(const QString& text, const QString& channelId)
{
    Event ev = makeEvent(EventType::SystemNotification, channelId, QString(), text);
    ev.semanticTag = QStringLiteral("system");
    appendEvent(ev);
}

// --- Search / filter / jump ---

QList<int> AACConversationRecorder::searchText(const QString& query) const
{
    QList<int> out;
    if (query.isEmpty())
        return out;

    for (int i = 0; i < m_events.size(); ++i) {
        if (m_events[i].text.contains(query, Qt::CaseInsensitive))
            out << i;
    }
    return out;
}

QList<int> AACConversationRecorder::filterByTag(const QString& tag) const
{
    QList<int> out;
    for (int i = 0; i < m_events.size(); ++i) {
        if (m_events[i].semanticTag == tag)
            out << i;
    }
    return out;
}

QList<int> AACConversationRecorder::filterByType(EventType type) const
{
    QList<int> out;
    for (int i = 0; i < m_events.size(); ++i) {
        if (m_events[i].type == type)
            out << i;
    }
    return out;
}

QList<int> AACConversationRecorder::filterByDirection(bool toUser) const
{
    QList<int> out;
    for (int i = 0; i < m_events.size(); ++i) {
        const auto& ev = m_events[i];
        if (toUser && ev.type == EventType::AudioToUser)
            out << i;
        else if (!toUser && ev.type == EventType::AudioFromUser)
            out << i;
    }
    return out;
}

int AACConversationRecorder::nextEventWithTag(const QString& tag, int fromIndex) const
{
    for (int i = qMax(0, fromIndex); i < m_events.size(); ++i) {
        if (m_events[i].semanticTag == tag)
            return i;
    }
    return -1;
}

int AACConversationRecorder::nextEmergencyEvent(int fromIndex) const
{
    for (int i = qMax(0, fromIndex); i < m_events.size(); ++i) {
        if (m_events[i].emergency)
            return i;
    }
    return -1;
}

int AACConversationRecorder::nextAACMessage(int fromIndex) const
{
    for (int i = qMax(0, fromIndex); i < m_events.size(); ++i) {
        if (m_events[i].type == EventType::AACMessageSent ||
            m_events[i].type == EventType::AACMessageSpoken)
            return i;
    }
    return -1;
}

int AACConversationRecorder::nextAudioEvent(int fromIndex) const
{
    for (int i = qMax(0, fromIndex); i < m_events.size(); ++i) {
        if (m_events[i].type == EventType::AudioFromUser ||
            m_events[i].type == EventType::AudioToUser)
            return i;
    }
    return -1;
}

int AACConversationRecorder::firstEventOfType(EventType type) const
{
    for (int i = 0; i < m_events.size(); ++i) {
        if (m_events[i].type == type)
            return i;
    }
    return -1;
}

int AACConversationRecorder::lastEventOfType(EventType type) const
{
    for (int i = m_events.size() - 1; i >= 0; --i) {
        if (m_events[i].type == type)
            return i;
    }
    return -1;
}

// --- Bookmarks ---

bool AACConversationRecorder::isBookmarked(int index) const
{
    if (index < 0 || index >= m_events.size())
        return false;
    return m_events[index].bookmarked;
}

void AACConversationRecorder::addBookmark(int index, const QString& note)
{
    if (index < 0 || index >= m_events.size())
        return;
    m_events[index].bookmarked   = true;
    m_events[index].bookmarkNote = note;
    emit conversationUpdated(m_events);
}

void AACConversationRecorder::removeBookmark(int index)
{
    if (index < 0 || index >= m_events.size())
        return;
    m_events[index].bookmarked   = false;
    m_events[index].bookmarkNote = QString();
    emit conversationUpdated(m_events);
}

QList<int> AACConversationRecorder::bookmarkedEvents() const
{
    QList<int> out;
    for (int i = 0; i < m_events.size(); ++i) {
        if (m_events[i].bookmarked)
            out << i;
    }
    return out;
}

// --- The sound of the conversation ---

QString AACConversationRecorder::recordingsFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
        + QStringLiteral("/TeamTalk Recordings");
}

// Where a recording is until it has been saved
QString AACConversationRecorder::workFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
        + QStringLiteral("/unsaved recordings");
}

QString AACConversationRecorder::usableName(const QString& name)
{
    // What Windows, Android, Linux or a USB stick does not allow in a file name
    static const QRegularExpression notAllowed(QStringLiteral("[<>:\"/\\\\|?*\\x00-\\x1f]"));
    static const QRegularExpression reserved(QStringLiteral("^(con|prn|aux|nul|com\\d|lpt\\d)(\\.|$)"),
                                             QRegularExpression::CaseInsensitiveOption);
    QString usable = name;
    usable.replace(notAllowed, QStringLiteral(" "));
    usable = usable.simplified().left(100);
    while (usable.endsWith(QLatin1Char('.')) || usable.endsWith(QLatin1Char(' ')))
        usable.chop(1);
    while (usable.startsWith(QLatin1Char('.')))
        usable.remove(0, 1);
    if (reserved.match(usable).hasMatch())
        usable.prepend(QLatin1Char('_'));
    return usable;
}

QString AACConversationRecorder::freePath(const QString& folder, const QString& name, const QString& ending)
{
    const QString start = folder + QLatin1Char('/') + name;
    QString path = start + QLatin1Char('.') + ending;
    for (int i = 2; QFileInfo::exists(path); ++i)
        path = QStringLiteral("%1 (%2).%3").arg(start).arg(i).arg(ending);
    return path;
}

QString AACConversationRecorder::nameFor(const QString& channel, const QDateTime& start)
{
    // The day in words, because a screen reader reads a row of numbers badly
    const QString when = QLocale().toString(start, QStringLiteral("d MMMM yyyy, HH.mm"));
    return usableName(channel.isEmpty() ? when : channel + QLatin1Char(' ') + when);
}

QString AACConversationRecorder::suggestedName() const
{
    return nameFor(m_recording.channel, m_recording.start);
}

bool AACConversationRecorder::startRecording(const QString& channelName, int sampleRate, int channels)
{
    if (isRecording())
        return true;
    if (m_aac && m_aac->audioEngine())
        m_aac->audioEngine()->stop();
    letGoOfRecording();

    const QDateTime now = QDateTime::currentDateTime();
    const QString name = nameFor(channelName, now);
    if (!QDir().mkpath(workFolder()))
        return false;
    const QString path = freePath(workFolder(), name, QStringLiteral("wav"));
    if (!m_file.open(path, sampleRate, channels)) {
        m_file.close();
        QFile::remove(path);
        return false;
    }
    m_recording = Recording();
    m_recording.number = ++m_recordings;
    m_recording.path = path;
    m_recording.transcriptPath = path.chopped(3) + QStringLiteral("txt");
    m_recording.channel = channelName;
    m_recording.start = now;
    m_recording.sampleRate = sampleRate;
    m_recording.channels = channels;

    m_lastSpeaker.clear();
    m_transcript.setFileName(m_recording.transcriptPath);
    if (m_transcript.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        m_transcript.write((name + QStringLiteral("\n\n")).toUtf8());
        m_transcript.flush();
    }
    emit recordingChanged();
    return true;
}

void AACConversationRecorder::stopRecording()
{
    if (!isRecording())
        return;
    m_recording.bytes = m_file.bytes();
    m_file.close();
    m_transcript.close();
    // Nothing was heard, so there is nothing to keep
    if (m_recording.bytes == 0) {
        deleteRecording();
        return;
    }
    emit recordingChanged();
}

void AACConversationRecorder::recordAudio(const QByteArray& pcm)
{
    if (!isRecording() || pcm.isEmpty())
        return;
    if (m_file.write(pcm))
        return;
    const bool full = m_file.isFull();
    stopRecording();
    emit recordingStopped(full
        ? tr("The recording is as long as it can be, so it has stopped. Start another to go on.")
        : tr("The recording has stopped, because there is no room left on this device."));
}

qint64 AACConversationRecorder::recordedSeconds() const
{
    if (!hasRecording() || m_recording.sampleRate <= 0)
        return 0;
    const qint64 bytes = isRecording() ? m_file.bytes() : m_recording.bytes;
    return bytes / (qint64(m_recording.sampleRate) * m_recording.channels * 2);
}

bool AACConversationRecorder::keep(const QString& wav, const QString& transcript, const QString& name)
{
    if (!QDir().mkpath(recordingsFolder()))
        return false;
    // The transcript keeps the same name as its sound
    const QString to = freePath(recordingsFolder(), name, QStringLiteral("wav"));
    if (!QFile::rename(wav, to))
        return false;
    if (QFileInfo::exists(transcript))
        QFile::rename(transcript, freePath(recordingsFolder(), QFileInfo(to).completeBaseName(),
                                           QStringLiteral("txt")));
    return true;
}

// Before another recording, or when the app closes
void AACConversationRecorder::letGoOfRecording()
{
    stopRecording();
    if (!hasRecording())
        return;
    if (m_recording.saved) {
        deleteRecording();
        return;
    }
    // If it can't be moved, it stays where it is and is tried again next time
    keep(m_recording.path, m_recording.transcriptPath, suggestedName());
    m_recording = Recording();
    emit recordingChanged();
}

void AACConversationRecorder::finish()
{
    if (m_aac && m_aac->audioEngine())
        m_aac->audioEngine()->stop();
    letGoOfRecording();
}

int AACConversationRecorder::keepForgottenRecordings()
{
    int kept = 0;
    const QFileInfoList left = QDir(workFolder()).entryInfoList({QStringLiteral("*.wav")}, QDir::Files);
    for (const QFileInfo& file : left) {
        if (file.absoluteFilePath() == QFileInfo(m_recording.path).absoluteFilePath())
            continue;
        const QString transcript = file.absoluteFilePath().chopped(3) + QStringLiteral("txt");
        if (file.size() <= AACRecordingFile::HeaderSize) {
            QFile::remove(file.absoluteFilePath());
            QFile::remove(transcript);
            continue;
        }
        AACRecordingFile::repair(file.absoluteFilePath());
        if (keep(file.absoluteFilePath(), transcript, file.completeBaseName()))
            ++kept;
    }
    return kept;
}

void AACConversationRecorder::markSaved()
{
    if (!hasRecording() || m_recording.saved)
        return;
    m_recording.saved = true;
    emit recordingChanged();
}

void AACConversationRecorder::deleteRecording()
{
    if (!hasRecording())
        return;
    if (m_aac && m_aac->audioEngine())
        m_aac->audioEngine()->stop();
    m_file.close();
    m_transcript.close();
    QFile::remove(m_recording.path);
    QFile::remove(m_recording.transcriptPath);
    m_recording = Recording();
    emit recordingChanged();
}

void AACConversationRecorder::saveAudio(const QString& path, bool smaller, int event,
                                        Progress progress, Finished finished)
{
    qint64 start = 0;
    qint64 end = -1;
    if (event >= 0 && hasAudio(event)) {
        start = m_events[event].audioAt;
        end = audioEnd(event);
    }
    if (isRecording() || !hasRecording() || (event >= 0 && !hasAudio(event))) {
        finished(false);
        return;
    }
    if (!smaller) {
        finished(AACRecordingFile::copyPart(m_recording.path, path, start, end));
        return;
    }

    // One event is cut out first, and then made small
    QString from = m_recording.path;
    const bool part = event >= 0;
    if (part) {
        from = path + QStringLiteral(".cut");
        if (!AACRecordingFile::copyPart(m_recording.path, from, start, end)) {
            QFile::remove(from);
            finished(false);
            return;
        }
    }
    auto* copy = new AACSmallCopy(this);
    if (progress)
        connect(copy, &AACSmallCopy::progress, copy, progress);
    connect(copy, &AACSmallCopy::finished, this, [copy, part, from, finished](bool good) {
        copy->deleteLater();
        if (part)
            QFile::remove(from);
        finished(good);
    });
    copy->start(from, path);
}

// --- Playback, through the app's one audio engine ---

bool AACConversationRecorder::hasAudio(int index) const
{
    return index >= 0 && index < m_events.size() && hasRecording() && !isRecording()
        && m_events[index].recording == m_recording.number && m_events[index].audioAt < m_recording.bytes;
}

qint64 AACConversationRecorder::audioEnd(int index) const
{
    const qint64 second = qint64(m_recording.sampleRate) * m_recording.channels * 2;
    const Event& ev = m_events[index];
    for (int i = index + 1; i < m_events.size(); ++i)
        if (m_events[i].recording == ev.recording && m_events[i].audioAt >= ev.audioAt + second)
            return qMin(m_events[i].audioAt, m_recording.bytes);
    return m_recording.bytes;
}

QVector<float> AACConversationRecorder::loudness(int index, int points) const
{
    QVector<float> out;
    QFile file(m_recording.path);
    if (!hasAudio(index) || points <= 0 || !file.open(QIODevice::ReadOnly))
        return out;
    const qint64 frame = m_recording.channels * 2;
    const qint64 start = m_events[index].audioAt;
    const qint64 frames = (audioEnd(index) - start) / frame;
    points = int(qMin<qint64>(points, frames));
    for (int i = 0; i < points; ++i) {
        // A short piece at each point is enough, also for a very long recording
        file.seek(AACRecordingFile::HeaderSize + start + frames * i / points * frame);
        const QByteArray piece = file.read(qMin<qint64>(2048, qMax<qint64>(1, frames / points)) * frame);
        const auto* pcm = reinterpret_cast<const qint16*>(piece.constData());
        float loudest = 0;
        for (qsizetype k = 0; k < piece.size() / 2; ++k)
            if (qAbs(pcm[k] / 32768.0f) > qAbs(loudest))
                loudest = pcm[k] / 32768.0f;
        out << loudest;
    }
    return out;
}

bool AACConversationRecorder::play(qint64 start, qint64 length)
{
    if (!hasRecording() || isRecording() || !m_aac || !m_aac->audioEngine())
        return false;
    return m_aac->audioEngine()->playFile(m_recording.path, start, length, m_aac->modes().fatigueMode);
}

bool AACConversationRecorder::playConversationAudio()
{
    return play(0, -1);
}

bool AACConversationRecorder::playFrom(int index)
{
    return hasAudio(index) && play(m_events[index].audioAt, -1);
}

bool AACConversationRecorder::playEventAudio(int index)
{
    return hasAudio(index) && play(m_events[index].audioAt, audioEnd(index) - m_events[index].audioAt);
}

bool AACConversationRecorder::playLastAACMessage()
{
    return playEventAudio(qMax(lastEventOfType(EventType::AACMessageSent),
                               lastEventOfType(EventType::AACMessageSpoken)));
}

bool AACConversationRecorder::playLastSpokenMessage()
{
    return playEventAudio(lastEventOfType(EventType::AACMessageSpoken));
}

bool AACConversationRecorder::playLastAudioFrame()
{
    return playEventAudio(qMax(lastEventOfType(EventType::AudioFromUser),
                               lastEventOfType(EventType::AudioToUser)));
}

void AACConversationRecorder::stopConversationAudio()
{
    if (m_aac && m_aac->audioEngine())
        m_aac->audioEngine()->stop();
}

void AACConversationRecorder::pauseConversationAudio()
{
    if (m_aac && m_aac->audioEngine())
        m_aac->audioEngine()->pause();
}

void AACConversationRecorder::resumeConversationAudio()
{
    if (m_aac && m_aac->audioEngine())
        m_aac->audioEngine()->resume();
}

// --- In words ---

QString AACConversationRecorder::describe(const Event& ev)
{
    //: Used when it is not known who did something, such as "Somebody talked"
    const QString who = ev.userId.isEmpty() ? tr("Somebody") : ev.userId;
    switch (ev.type) {
    case EventType::AACMessageSent:
        //: %1 is the person who wrote it, %2 is their private message
        return ev.isPrivate ? tr("%1, private: %2").arg(who, ev.text) : /*: %1 is the person who wrote it, %2 is their message */ tr("%1: %2").arg(who, ev.text);
    case EventType::AACMessageSpoken:
        //: %1 is the person whose device said it aloud, %2 is the message
        return ev.heardInChannel ? tr("%1, spoken: %2").arg(who, ev.text)
                                 //: %1 is a person, %2 is a message that nobody else heard
                                 : tr("%1, spoken on their own device: %2").arg(who, ev.text);
    case EventType::AudioFromUser:
    case EventType::AudioToUser:
        //: %1 is a person who used their microphone
        return tr("%1 talked").arg(who);
    case EventType::ChannelJoin:
        return ev.text.isEmpty() ? tr("Joined the channel") : /*: The person using the app went into a channel. %1 is its name. */ tr("Joined %1").arg(ev.text);
    case EventType::ChannelLeave:
        return ev.text.isEmpty() ? tr("Left the channel") : /*: The person using the app went out of a channel. %1 is its name. Not the direction. */ tr("Left %1").arg(ev.text);
    case EventType::TransmitOn:
        return tr("Microphone on");
    case EventType::TransmitOff:
        return tr("Microphone off");
    case EventType::SystemNotification:
        break;
    }
    //: Something that happened, in the list of a recording, when there are no better words for it
    return ev.text.isEmpty() ? tr("Event") : ev.text;
}

// Nothing for private messages, for the microphone, or for somebody who is still talking
QString AACConversationRecorder::transcriptLine(const Event& ev, QString* lastSpeaker) const
{
    if (ev.isPrivate || ev.type == EventType::TransmitOn || ev.type == EventType::TransmitOff)
        return QString();
    const bool voice = ev.type == EventType::AudioFromUser || ev.type == EventType::AudioToUser;
    if (voice && ev.userId == *lastSpeaker)
        return QString();
    *lastSpeaker = voice ? ev.userId : QString();

    const qint64 second = qint64(m_recording.sampleRate) * m_recording.channels * 2;
    const qint64 at = second > 0 ? ev.audioAt / second : 0;
    // Where it is in the recording, so that it can be found there
    return QStringLiteral("%1:%2:%3  %4\n")
        .arg(at / 3600).arg(at / 60 % 60, 2, 10, QLatin1Char('0')).arg(at % 60, 2, 10, QLatin1Char('0'))
        .arg(describe(ev));
}

QString AACConversationRecorder::transcript() const
{
    if (!hasRecording())
        return QString();
    QString out = suggestedName() + QStringLiteral("\n\n");
    QString lastSpeaker;
    for (const Event& ev : m_events)
        if (ev.recording == m_recording.number)
            out += transcriptLine(ev, &lastSpeaker);
    return out;
}

// --- Text export ---

QString AACConversationRecorder::exportToText() const
{
    QString out;
    QTextStream lines(&out);

    for (const auto& ev : m_events) {
        lines << ev.timestamp.toString(Qt::ISODate) << " | ";

        switch (ev.type) {
        case EventType::AACMessageSent:      lines << "AAC_SENT"; break;
        case EventType::AACMessageSpoken:    lines << "AAC_SPOKEN"; break;
        case EventType::AudioFromUser:       lines << "AUDIO_FROM_USER"; break;
        case EventType::AudioToUser:         lines << "AUDIO_TO_USER"; break;
        case EventType::ChannelJoin:         lines << "CHANNEL_JOIN"; break;
        case EventType::ChannelLeave:        lines << "CHANNEL_LEAVE"; break;
        case EventType::TransmitOn:          lines << "TRANSMIT_ON"; break;
        case EventType::TransmitOff:         lines << "TRANSMIT_OFF"; break;
        case EventType::SystemNotification:  lines << "SYSTEM"; break;
        }

        if (!ev.channelId.isEmpty())
            lines << " | ch=" << ev.channelId;
        if (!ev.userId.isEmpty())
            lines << " | user=" << ev.userId;
        if (!ev.semanticTag.isEmpty())
            lines << " | tag=" << ev.semanticTag;
        if (!ev.role.isEmpty())
            lines << " | role=" << ev.role;
        if (ev.emergency)
            lines << " | EMERGENCY";

        if (!ev.text.isEmpty())
            lines << " | \"" << ev.text << "\"";

        lines << "\n";
    }

    return out;
}
