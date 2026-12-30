#pragma once

#include "AACScreenBase.h"
#include "AACConversationRecorder.h"
#include "AACConversationRecorderItem.h"

class AACEventSeekButton;
class AACJumpLastAudioFrameButton;
class AACJumpLastMessageButton;
class AACPagedArea;
class AACSaveScreen;
class AACTextField;
class AACToggle;
class QLabel;
class QTimer;
struct AACSaveJob;

// Where people record a conversation, play it, save it, and look through what happened.
class AACConversationRecorderViewer : public AACScreenBase
{
    Q_OBJECT

public:
    explicit AACConversationRecorderViewer(AACConversationRecorder* recorder,
                                           AACAccessibilityManager* aac,
                                           QWidget* parent = nullptr);

    QList<QWidget*> interactiveWidgets() const override;
    QList<QWidget*> primaryWidgets() const override;
    QString contextualHelp() const override;
    QString shortHelp() const override;

    // Opens the save screen for the recording, or for one event's part of it
    void saveRecording(int event = -1);
    static AACSaveScreen* saveScreen(AACConversationRecorder* recorder, AACAccessibilityManager* aac, int event = -1);
    // For screen readers, or in the app's own voice without one
    void tell(const QString& text, bool problem = false);

signals:
    // The main window knows whether this channel may be recorded
    void requestStartRecording();
    void requestStopRecording();
    // Shows a screen on top of this one until it closes
    void requestOpen(AACScreenBase* screen);
    void requestTyping(AACTextField* field, const QString& title);

private slots:
    void showNewEvents();
    void onRecordingChanged();
    void showStatus();

private:
    void buildTools();
    void showEvents(const QList<int>& indices);
    void showAllEvents();
    void showEarlier();
    void addRowFor(int index, int at = -1);
    void clearRows();
    void refreshRows();

    void play(bool started);
    void scrollToIndex(int index);
    void scrollToEvent(const AACConversationRecorder::Event& ev);
    void jumpFrom(AACScreenBase* screen, int index);
    void showDetails(const AACConversationRecorder::Event& ev);
    void toggleBookmarkForEvent(const AACConversationRecorder::Event& ev);
    void saveText(const QString& title, const QString& name, const QString& ending, const QByteArray& text);
    AACKeyButton* tool(const QString& text, const std::function<void()>& press);

    // So many rows at a time. The rest are one key away, however long the conversation is.
    static constexpr int RowsAtATime = 40;

    AACConversationRecorder* m_recorder = nullptr;

    AACPagedArea* m_area = nullptr;
    QLabel* m_status = nullptr;
    QTimer* m_statusTimer = nullptr;
    QTimer* m_updateTimer = nullptr;
    AACToggle* m_record = nullptr;
    AACKeyButton* m_play = nullptr;
    AACKeyButton* m_pause = nullptr;
    AACKeyButton* m_save = nullptr;
    AACKeyButton* m_back = nullptr;
    AACTextField* m_search = nullptr;
    AACKeyButton* m_showAll = nullptr;
    AACKeyButton* m_earlier = nullptr;
    AACJumpLastMessageButton* m_jumpLastMessage = nullptr;
    AACJumpLastAudioFrameButton* m_jumpLastAudioFrame = nullptr;

    // The events shown, oldest first. A search or filter shows only what it found.
    QList<int> m_indices;
    bool m_filtered = false;
    int m_firstRow = 0; // the place in m_indices of the first row
    QList<QWidget*> m_rowWidgets;
    QList<AACConversationRecorderItem*> m_items;
    QList<AACEventSeekButton*> m_seekButtons;

    QVector<int> m_jumpHistory; // each place once, the newest first
    int m_lastJump = -1;
};
