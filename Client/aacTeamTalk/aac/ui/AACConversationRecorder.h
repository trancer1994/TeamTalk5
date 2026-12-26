#pragma once
#include "aac/models/AACMessage.h"

#include <QObject>
#include <QDateTime>
#include <QVector>
#include <QString>
#include <QByteArray>
#include <QList>

class AACAccessibilityManager;

// Everything that happens in a conversation: messages, voices, channels and notices.
// There is one, AACAccessibilityManager::recorder().
class AACConversationRecorder : public QObject
{
    Q_OBJECT

public:
    enum class EventType {
        AACMessageSent,
        AACMessageSpoken,
        AudioFromUser,
        AudioToUser,
        ChannelJoin,
        ChannelLeave,
        TransmitOn,
        TransmitOff,
        SystemNotification
    };

    struct Event {
        EventType type;
        QDateTime timestamp;

        QString userId;
        QString channelId;
        QString text;
        QString semanticTag;  // such as "need_help" or "emotion_happy"
        QString role;         // such as "need", "emotion" or "social"
        bool    emergency = false;

        bool    bookmarked = false;
        QString bookmarkNote;

        QByteArray audioPcm;
        int        audioSampleRate = 0;
        int        audioChannels   = 0;
    };

    explicit AACConversationRecorder(AACAccessibilityManager* aac,
                                              QObject* parent = nullptr);

    // --- Recording. A message brings its own semantic tag. ---
    void recordAACMessageSent(const AACMessage& msg,
                              const QString& channelId,
                              const QString& userId,
                              const QString& role = QString(),
                              bool emergency = false);

    void recordAACMessageSpoken(const AACMessage& msg,
                                const QString& channelId,
                                const QString& userId,
                                const QString& role = QString(),
                                bool emergency = false);

    void recordAudioFromUser(const QString& userId,
                             const QString& channelId);

    void recordAudioToUser(const QString& userId,
                           const QString& channelId);

    void recordAudioFrame(const QString& userId,
                          const QString& channelId,
                          const QByteArray& pcm,
                          int sampleRate,
                          int channels);

    void recordChannelJoin(const QString& channelId);
    void recordChannelLeave(const QString& channelId);

    void recordTransmitOn(const QString& channelId);
    void recordTransmitOff(const QString& channelId);

    void recordSystemNotification(const QString& text,
                                  const QString& channelId = QString());

    // --- Event access ---
    const QVector<Event>& events() const { return m_events; }
    bool isEmpty() const { return m_events.isEmpty(); }

    // --- Search / filter / jump ---
    QList<int> searchText(const QString& query) const;
    QList<int> filterByTag(const QString& tag) const;
    QList<int> filterByType(EventType type) const;
    QList<int> filterByDirection(bool toUser) const;

    int nextEventWithTag(const QString& tag, int fromIndex) const;
    int nextEmergencyEvent(int fromIndex) const;
    int nextAACMessage(int fromIndex) const;
    int nextAudioEvent(int fromIndex) const;

    int firstEventOfType(EventType type) const;
    int lastEventOfType(EventType type) const;

    // --- Bookmarks ---
    bool isBookmarked(int index) const;
    void addBookmark(int index, const QString& note = QString());
    void removeBookmark(int index);
    QList<int> bookmarkedEvents() const;

    // --- Audio export / playback ---
    QByteArray exportConversationAudioWav() const;

    void playConversationAudio();
    void playEventAudio(int index);
    void playLastAACMessage();
    void playLastSpokenMessage();
    void playLastAudioFrame();
    void stopConversationAudio();
    void pauseConversationAudio();
    void resumeConversationAudio();

    QString exportToText() const;

signals:
    void conversationUpdated(const QVector<Event>& events);

private:
    AACAccessibilityManager* m_aac = nullptr;
    QVector<Event> m_events;

    Event makeEvent(EventType type,
                    const QString& channelId,
                    const QString& userId = QString(),
                    const QString& text = QString()) const;
    void appendEvent(const Event& ev);

    void play(const QByteArray& pcm, int sampleRate, int channels);
    // All the audio so far, put together only when it is played or exported
    QByteArray wholeAudio(int& sampleRate, int& channels) const;
};
