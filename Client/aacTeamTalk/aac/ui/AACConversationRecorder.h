#pragma once
#include "aac/models/AACMessage.h"
#include "AACRecordingFile.h"

#include <QObject>
#include <QDateTime>
#include <QVector>
#include <QString>
#include <QByteArray>
#include <QList>
#include <functional>

class AACAccessibilityManager;

// Everything that happens in a conversation: messages, voices, channels and notices.
// There is one, AACAccessibilityManager::recorder().
//
// What happens is always listed, for as long as the app is open. The sound is only recorded
// between startRecording and stopRecording. It is everybody in the channel, mixed together,
// and is written to the disk as it goes, with a transcript beside it. A recording that the
// person has not saved or deleted is never lost: it is kept in the Recordings folder.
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

        int     id = -1;               // its place in events()
        bool    isPrivate = false;     // only for one person, so never in a transcript
        bool    heardInChannel = false; // a spoken message that everybody heard
        int     recording = 0;         // the recording it happened in, or 0
        qint64  audioAt = 0;           // where in that recording, in bytes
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
                                bool emergency = false,
                                bool heardInChannel = false);

    void recordAudioFromUser(const QString& userId,
                             const QString& channelId);

    void recordAudioToUser(const QString& userId,
                           const QString& channelId);

    void recordChannelJoin(const QString& channelId, const QString& name = QString());
    void recordChannelLeave(const QString& channelId, const QString& name = QString());

    void recordTransmitOn(const QString& channelId);
    void recordTransmitOff(const QString& channelId);

    void recordSystemNotification(const QString& text,
                                  const QString& channelId = QString());

    // --- The sound of the conversation ---
    // False if there is no room or no permission to write
    bool startRecording(const QString& channelName, int sampleRate, int channels);
    void stopRecording();
    bool isRecording() const { return m_file.isOpen(); }
    void recordAudio(const QByteArray& pcm);

    // The last recording, until another is started or it is deleted
    bool hasRecording() const { return !m_recording.path.isEmpty(); }
    bool isSaved() const { return m_recording.saved; }
    qint64 recordedSeconds() const;
    QString suggestedName() const;
    QString transcript() const;

    // Whether there is sound for this event, and if so, that part of the recording:
    // from the event to the next one that is at least a second later
    bool hasAudio(int index) const;
    // The loudest points of that part, from -1 to 1, for a picture of it
    QVector<float> loudness(int index, int points) const;

    using Finished = std::function<void(bool good)>;
    using Progress = std::function<void(int percent)>;
    // Copies the recording, or one event's part of it. The small copy takes a moment.
    void saveAudio(const QString& path, bool smaller, int event, Progress progress, Finished finished);
    void markSaved();
    void deleteRecording();

    // The folder where recordings are kept
    static QString recordingsFolder();
    // A file name that nothing in the folder has yet. The ending is without its dot.
    static QString freePath(const QString& folder, const QString& name, const QString& ending);
    static QString usableName(const QString& name);
    // Call these when the app opens and closes. Both keep recordings that were not saved,
    // also after a crash. The first says how many it found.
    int keepForgottenRecordings();
    void finish();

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

    // What happened, in words
    static QString describe(const Event& ev);

    // --- Playback. False if there is no sound to play. ---
    bool playConversationAudio();
    bool playFrom(int index);
    bool playEventAudio(int index);
    bool playLastAACMessage();
    bool playLastSpokenMessage();
    bool playLastAudioFrame();
    void stopConversationAudio();
    void pauseConversationAudio();
    void resumeConversationAudio();

    QString exportToText() const;

signals:
    void conversationUpdated(const QVector<Event>& events);
    // Started, stopped, saved or deleted
    void recordingChanged();
    // The recording had to stop by itself. What there is so far is safe.
    void recordingStopped(const QString& reason);

private:
    AACAccessibilityManager* m_aac = nullptr;
    QVector<Event> m_events;

    Event makeEvent(EventType type,
                    const QString& channelId,
                    const QString& userId = QString(),
                    const QString& text = QString()) const;
    void appendEvent(const Event& ev);

    struct Recording {
        int number = 0;
        QString path;         // where it is while the app is open
        QString transcriptPath;
        QString channel;
        QDateTime start;
        int sampleRate = 0;
        int channels = 0;
        qint64 bytes = 0;
        bool saved = false;
    };
    static QString workFolder();
    static QString nameFor(const QString& channel, const QDateTime& start);
    static bool keep(const QString& wav, const QString& transcript, const QString& name);
    QString transcriptLine(const Event& ev, QString* lastSpeaker) const;
    void letGoOfRecording();
    qint64 audioEnd(int index) const;
    bool play(qint64 start, qint64 length);

    Recording m_recording;
    int m_recordings = 0;
    AACRecordingFile m_file;
    QFile m_transcript;
    QString m_lastSpeaker;
};
