#include "AACConversationRecorder.h"
#include "AACAudioEngine.h"
#include "AACFramework.h"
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
    appendEvent(ev);
}

void AACConversationRecorder::recordAACMessageSpoken(
        const AACMessage& msg,
        const QString& channelId,
        const QString& userId,
        const QString& role,
        bool emergency)
{
    Event ev = makeEvent(EventType::AACMessageSpoken, channelId, userId, msg.text);
    ev.semanticTag = msg.semanticTag;
    ev.role        = role;
    ev.emergency   = emergency;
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

void AACConversationRecorder::recordAudioFrame(
        const QString& userId,
        const QString& channelId,
        const QByteArray& pcm,
        int sampleRate,
        int channels)
{
    Event ev = makeEvent(EventType::AudioFromUser, channelId, userId);
    ev.audioPcm        = pcm;
    ev.audioSampleRate = sampleRate;
    ev.audioChannels   = channels;
    appendEvent(ev);
}

void AACConversationRecorder::recordChannelJoin(const QString& channelId)
{
    appendEvent(makeEvent(EventType::ChannelJoin, channelId));
}

void AACConversationRecorder::recordChannelLeave(const QString& channelId)
{
    appendEvent(makeEvent(EventType::ChannelLeave, channelId));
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

// --- Audio ---

QByteArray AACConversationRecorder::wholeAudio(int& sampleRate, int& channels) const
{
    QByteArray pcm;
    for (const auto& ev : m_events) {
        if (!ev.audioPcm.isEmpty()) {
            pcm.append(ev.audioPcm);
            sampleRate = ev.audioSampleRate;
            channels   = ev.audioChannels;
        }
    }
    return pcm;
}

// --- WAV export ---

QByteArray AACConversationRecorder::exportConversationAudioWav() const
{
    int sampleRate = 0;
    int channels   = 0;
    const QByteArray pcm = wholeAudio(sampleRate, channels);
    if (pcm.isEmpty() || sampleRate <= 0 || channels <= 0)
        return QByteArray();

    QByteArray out;
    out.reserve(pcm.size() + 44);

    auto writeLE32 = [&](quint32 v) {
        out.append(char(v & 0xFF));
        out.append(char((v >> 8) & 0xFF));
        out.append(char((v >> 16) & 0xFF));
        out.append(char((v >> 24) & 0xFF));
    };

    auto writeLE16 = [&](quint16 v) {
        out.append(char(v & 0xFF));
        out.append(char((v >> 8) & 0xFF));
    };

    // RIFF header
    out.append("RIFF", 4);
    writeLE32(36 + pcm.size()); // file size - 8
    out.append("WAVE", 4);

    // fmt chunk
    out.append("fmt ", 4);
    writeLE32(16);                      // PCM
    writeLE16(1);                       // format tag = PCM
    writeLE16(quint16(channels));
    writeLE32(quint32(sampleRate));
    quint16 bitsPerSample = 16;
    quint32 byteRate      = sampleRate * channels * bitsPerSample / 8;
    quint16 blockAlign    = channels * bitsPerSample / 8;
    writeLE32(byteRate);
    writeLE16(blockAlign);
    writeLE16(bitsPerSample);

    // data chunk
    out.append("data", 4);
    writeLE32(pcm.size());
    out.append(pcm);

    return out;
}

// --- Playback, through the app's one audio engine ---

void AACConversationRecorder::play(const QByteArray& pcm, int sampleRate, int channels)
{
    if (pcm.isEmpty() || sampleRate <= 0 || channels <= 0 || !m_aac || !m_aac->audioEngine())
        return;
    m_aac->audioEngine()->playPcm(pcm, sampleRate, channels, m_aac->modes().fatigueMode);
}

void AACConversationRecorder::playConversationAudio()
{
    int sampleRate = 0;
    int channels   = 0;
    const QByteArray pcm = wholeAudio(sampleRate, channels);
    play(pcm, sampleRate, channels);
}

void AACConversationRecorder::playEventAudio(int index)
{
    if (index < 0 || index >= m_events.size())
        return;

    const auto& ev = m_events[index];
    play(ev.audioPcm, ev.audioSampleRate, ev.audioChannels);
}

void AACConversationRecorder::playLastAACMessage()
{
    int idx = lastEventOfType(EventType::AACMessageSent);
    if (idx < 0)
        idx = lastEventOfType(EventType::AACMessageSpoken);
    if (idx >= 0)
        playEventAudio(idx);
}

void AACConversationRecorder::playLastSpokenMessage()
{
    int idx = lastEventOfType(EventType::AACMessageSpoken);
    if (idx >= 0)
        playEventAudio(idx);
}

void AACConversationRecorder::playLastAudioFrame()
{
    int idx = lastEventOfType(EventType::AudioFromUser);
    if (idx < 0)
        idx = lastEventOfType(EventType::AudioToUser);
    if (idx >= 0)
        playEventAudio(idx);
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
