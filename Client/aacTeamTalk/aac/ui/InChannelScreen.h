#pragma once

#include "AACScreenBase.h"
#include <QVBoxLayout>
#include <QLabel>
#include <QSet>
#include <QList>
#include <QStringList>

#include "AACFramework.h"      // AACScreenAdapter, AACAccessibilityManager
#include "AACKeyButton.h"
#include "backend/BackendAdapter.h"

class AACToggle;
class UserListWidget;
class AACMessageLog;
class AACPagedArea;
class AACMessageHistoryViewer;

struct OtherUserVoiceEvent;

class InChannelScreen : public AACScreenBase
{
    Q_OBJECT
public:
    explicit InChannelScreen(AACAccessibilityManager* aac,
                             BackendAdapter* backend,
                             QWidget* parent = nullptr);

    // AACScreenAdapter overrides
    QList<QWidget*> interactiveWidgets() const override;
    QList<QWidget*> primaryWidgets() const override;
    QLayout* rootLayout() const override;
    QWidget* predictiveStripContainer() const override;

    QString contextualHelp() const override;
    QString keyboardHelp() const override;
    QString shortHelp() const override;

    void setChannelName(const QString& name);
    // For when the person joins, such as "Anna and Ben are here."
    QString whoIsHere() const;

    // Who the message box is for. Without a name, the channel.
    int recipientId() const { return m_toUserId; }
    QString recipientName() const { return m_currentUserRecipient; }
    void sendToChannel();

    bool isHistoryOpen() const { return m_historyContainer->isVisible(); }
    void openHistory();
    void closeHistory();
    bool isSendToPanelOpen() const { return m_sendToPanel->isVisible(); }
    void closeSendToPanel();

    // Says what this key asks for with Shift. False if it is not one of them.
    bool speakStatus(int key);

signals:
    void leaveChannelRequested();
    void switchAccountRequested();
    void shareRequested();
    // Without a name, to the channel
    void writeRequested(int userId, const QString& username);
    void transmitToggled(bool enabled);
    void recordingToggled(bool on);

protected:
    void keyPressEvent(QKeyEvent* e) override;
    bool eventFilter(QObject* obj, QEvent* event) override;

public slots:
    void updateSelfVoiceState(const SelfVoiceEvent& event);
    void updateOtherUserVoiceState(const OtherUserVoiceEvent& event);
    void setEventMessage(const QString& msg);
    void setUsers(const QList<ChannelUser>& users);
    void onUserJoined(const QString& username);
    void onUserLeft(const QString& username);
    void setTransmitStatus(bool enabled);
    void toggleTransmit(); // F8 and the microphone switch
    void setRecording(bool on);
    // Also for our own messages. The server sends those to the channel back to us.
    void onAACMessageReceived(const AACMessage& msg);
    void setTransmitModeLabel(BackendAdapter::AACTransmitMode mode);
    static QString transmitModeText(BackendAdapter::AACTransmitMode mode);

private slots:
    void onLeaveClicked();
    void onSendToClicked();

private:
    void updatePresenceSummary();
    void updateSpeakingLabel();
    void changeListeningVolume(int step);
    void updateSendToButtonLabel();
    void chooseRecipient(int userId, const QString& username);
    void updateSendToPanel(const QList<ChannelUser>& users);
    QVector<QVector<QWidget*>> sendToRows() const;
    void messagesRead();

    AACAccessibilityManager* m_aac = nullptr;
    BackendAdapter* m_backend = nullptr;

    AACKeyButton* m_menuButton = nullptr;
    AACPagedArea* m_area = nullptr;
    QVBoxLayout* m_rootLayout = nullptr; // the column in it

    QLabel* m_channelLabel = nullptr;
    QLabel* m_eventLabel = nullptr;
    QLabel* m_speakingLabel = nullptr;
    QLabel* m_presenceLabel = nullptr;
    QLabel* m_transmitModeLabel = nullptr;
    QLabel* m_transmitStatusLabel = nullptr;

    UserListWidget* m_userList = nullptr;

QLabel* m_newMessageIndicator = nullptr;
    AACMessageLog* m_messageLog = nullptr;
QWidget* m_sendToPanel = nullptr;

    AACKeyButton* m_messageBoxButton = nullptr;
    AACKeyButton* m_sendToButton = nullptr;
    AACKeyButton* m_sendToChannelButton = nullptr;
    QVBoxLayout* m_sendToUsersLayout = nullptr;
    struct SendToUser { int id; AACKeyButton* button; };
    QList<SendToUser> m_sendToUsers;
    AACKeyButton* m_closeSendToPanelButton = nullptr;
    AACKeyButton* m_accountButton = nullptr;
    AACKeyButton* m_shareButton = nullptr;
    AACKeyButton* m_leaveButton = nullptr;
    AACToggle* m_microphone = nullptr;
    AACKeyButton* m_volDownButton = nullptr;
    AACKeyButton* m_volUpButton = nullptr;
    AACKeyButton* m_setNormalButton = nullptr;

    QSet<int> m_activeSpeakers;
    QStringList m_usernames;

    int m_toUserId = 0;
    QString m_currentUserRecipient; // empty for the channel
int m_newMessageCount = 0;
    AACMessageHistoryViewer* m_historyViewer = nullptr;
AACKeyButton* m_closeHistoryButton = nullptr;
QWidget* m_historyContainer = nullptr;
AACKeyButton* m_historyButton = nullptr;
    AACToggle* m_recording = nullptr;
};
