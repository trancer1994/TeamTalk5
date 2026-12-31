#pragma once

#include <QMainWindow>
#include <QStackedWidget>
#include <QHash>
#include <QPointer>
#include <QSet>
#include <functional>
#include "AACLearnSwitchesScreen.h"
#include "backend/BackendAdapter.h"
#include "core/AACSetupConfig.h"

class QHBoxLayout;
class QVBoxLayout;
class AACTitleBar;
class AACEarconRouter;
class AACConversationRecorderViewer;
class AACScreenBase;
struct AACHelpPage;
class AACScreenAdapter;
class AACStrengthGuard;
class AACFramework;
class AACAccessibilityManager;
class SipPuffManager;
class AACServerDiscovery;
class ServerService;
struct ConnectDetails;

class AACCommunicationMethodScreen;
class AACTypingMethodScreen;
class AACVocabularyScreen;
class AACSetupSummaryScreen;
class AACSetupHelp;
class AACSwitchActivationMethodScreen;
class ConnectionHubScreen; // forward declare
class AACServerDiscoveryScreen;
class QRScannerScreen;
class ConnectScreen;
class ChannelListScreen;
class ChannelPasswordScreen;
class InChannelScreen;
class AACMainScreen;
class StateMachine;
class AACKeyboardScreen;
class AACSymbolGridScreen;
class AACSettingsScreen;
class AACTextField;
class AACSpeechSettingsScreen;
class AppSettingsScreen;


struct AACMessage;

class AACMainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit AACMainWindow(AACFramework* framework,
                        BackendAdapter* backend,
                        AACServerDiscovery* discovery,
                        ServerService* serverService,
                        QWidget* parent = nullptr);
    ~AACMainWindow() override;

    // The same order as createScreens() adds them
    enum ScreenId {
Screen_AACCommMethod,
Screen_AACSwitchMethod,
Screen_AACTypingMethod,
Screen_AACVocabulary,
Screen_AACSummary,
Screen_ConnectionHub,
Screen_AACServerDiscovery,
Screen_QRScanner,
        Screen_Connect,
        Screen_ChannelList,
        Screen_ChannelPassword,
        Screen_InChannel,
        Screen_AACMain,
        Screen_AACKeyboard,
        Screen_AACSymbolGrid,
        Screen_Settings,
        Screen_SpeechSettings,
        Screen_AppSettings
    };

    void showScreen(ScreenId id);
    // To the last server that let them in, on the connect screen, so they see which one it is
    void reconnect();
    // A tt:// link from another program. It is shown on the connect screen, and nothing happens
    // until they choose Connect, because a link can lead anywhere.
    void openLink(const QString& link); // from AACLinkReceiver, so it can also be a .tt file

protected:
    void closeEvent(QCloseEvent* event) override;
    void keyPressEvent(QKeyEvent* e) override;
    void resizeEvent(QResizeEvent* e) override;
    void useSavedTransmitMode();
    void stopReconnecting();
    bool m_transmitModeUsed = false; // since the app started
    bool nativeEvent(const QByteArray& type, void* message, qintptr* result) override;

private:
void applyHighContrast(bool on);
void onSendToChannel(const AACMessage& msg);
bool finishSending(bool sent, const AACMessage& msg);
void onAACMessageReceived(const AACMessage& aac);
enum class AACInput { Keyboard, SymbolGrid };
// Opens the AAC keyboard or symbols for a message to somebody, or to the channel without a name
void startWriting(int userId, const QString& username, AACInput input);
void onMessageNotSent(const AACMessage& msg);
void onSendToUser(const AACMessage& msg);
void onSpeakMessage(const AACMessage& msg);
void recordSpokenMessage(const AACMessage& msg, bool heardInChannel);

    // The conversation recorder
    void showConversationRecorder();
    void startRecording();
    void stopRecording();
    void onRecordingEnded(const QString& reason);
    // What it lists besides the messages
    void onSelfVoiceEvent(const SelfVoiceEvent& ev);
    void onOtherVoiceEvent(const OtherUserVoiceEvent& ev);
    void onChannelEvent(const ChannelEvent& ev);
    void onChannelForcedLeave(const QString& reason);
    void onConnectionStateChanged(BackendAdapter::ConnectionState st);
    void onTransmitStateChanged(bool enabled);
    // People who are talking now, so that each time is listed once
    QSet<QString> m_talking;

    // Screens that are only made when they are needed, such as the save screen. Each one goes
    // on top of the screen before it, and gives it back when it closes.
    void openOnTop(AACScreenBase* screen);
    void giveBack(AACScreenBase* screen);
    void showNow(QWidget* screen);
    struct OnTop {
        AACScreenBase* screen;
        QWidget* under;
    };
    QList<OnTop> m_onTop;

    // The AAC keyboard and symbols write here instead of in the message, while this is set
    void startTyping(AACTextField* field, const QString& title);
    void finishTyping();
    AACTextField* stopTyping(); // the keyboard is for the message again
    void leaveTyping();         // for another screen, with what they wrote kept in the box
    void sayTyping();
    // Somebody has asked to hear a password, or it has ended
    void onPasswordSaid();
    void endPasswordSaid();
    bool m_passwordEnding = false; // by itself
    bool m_passwordTyped = false;  // on a real keyboard, in the box itself
    QPointer<QObject> m_passwordWatch;
    void writeIn(QWidget* textBox);
    // A real keyboard, while the AAC keyboard is open. False if the key is for moving or choosing.
    bool takeTyped(QKeyEvent* event);
    AACTextField* boxBeingWritten() const; // only while the AAC keyboard is open
    // They typed by hand and have not moved since, so Space and Enter belong to what they wrote.
    // Otherwise those press the key they are on.
    bool m_typedByHand = false;
    void showWritingOnSymbols();
    bool typeInField(const std::function<void(AACTextField*)>& change);
    QPointer<AACTextField> m_typingIn;
    QPointer<QWidget> m_typingFrom; // the screen it is on
    QString m_typingTitle;

    // Asks "Keep this setting?" after the sip and puff strengths change
    AACStrengthGuard* m_strengthGuard = nullptr;

    // Core services
    AACFramework*            m_framework = nullptr;
    AACAccessibilityManager* m_aac = nullptr;
    SipPuffManager*          m_inputManager = nullptr; // sip and puff, into the shared input controller
    BackendAdapter*          m_backend = nullptr;
    StateMachine*            m_stateMachine = nullptr; // the one in aac/backend
    AACServerDiscovery*      m_discovery = nullptr;
    ServerService*           m_serverService = nullptr;
AACEarconRouter* m_earcons = nullptr;

    // Window structure
    QWidget*      m_central = nullptr;
    QVBoxLayout*  m_layout = nullptr;
    QHBoxLayout*  m_screenRow = nullptr; // the screens, and in one-hand mode the space beside them
    void arrangeForOneHand();
    AACTitleBar*  m_titleBar = nullptr;

    // Screen stack
    QStackedWidget* m_stack = nullptr;

    // Screens
AACCommunicationMethodScreen* m_aacCommMethodScreen = nullptr;
AACTypingMethodScreen*        m_aacTypingMethodScreen = nullptr;
AACVocabularyScreen*          m_aacVocabularyScreen = nullptr;
AACSetupSummaryScreen*        m_aacSummaryScreen = nullptr;
AACSwitchActivationMethodScreen* m_aacSwitchMethodScreen = nullptr;
AACSetupHelp* m_setupHelp = nullptr;
ConnectionHubScreen* m_connectionHubScreen = nullptr;
    AACServerDiscoveryScreen* m_AACServerDiscoveryScreen = nullptr;
    QRScannerScreen* m_qrScannerScreen = nullptr;
    ConnectScreen*    m_ConnectScreen = nullptr;
    ErrorEvent m_lastProblem; // why connecting failed, if that was the last thing to go wrong
    // Or the hub, if they came from there. After a link it can be the channel they are in.
    ScreenId m_backFromConnect = Screen_AACServerDiscovery;
    void connectTo(const ConnectDetails& info);
    void tellConnectScreenChannel();
    void forgetLink(); // it has been used
    ScreenId screenBeforeLink() const;
    bool mustWaitWithLink() const;
    void shareServer(const ServerInfo& server, const QString& channelName, bool channelNeedsPassword);
    void openWaitingLink();
    // Another login on the server they are on. If it is refused, they go back to the one they had.
    void showAccounts();
    void switchAccount(const ServerInfo& login);
    void goBackToAccount();
    void forgetSwitch();
    ServerInfo m_accountBefore;  // valid until the new login has been accepted
    bool m_switchingAccount = false;
    QString m_accountWords;      // which login it is now, said with what comes next
    QString m_waitingLink; // for when setup, or a screen on top, is finished
ChannelListScreen* m_channelListScreen = nullptr;
ChannelPasswordScreen* m_channelPasswordScreen = nullptr;
    InChannelScreen*         m_inChannelScreen = nullptr;
    AACMainScreen*           m_aacMainScreen = nullptr;
    AACKeyboardScreen*       m_aacKeyboardScreen = nullptr;
    AACSymbolGridScreen*     m_aacSymbolGridScreen = nullptr;
    AACSettingsScreen*       m_settingsScreen = nullptr;
    AACSpeechSettingsScreen* m_speechSettingsScreen = nullptr;
    AppSettingsScreen*       m_appSettingsScreen = nullptr;

    // Internal helpers
    void createScreens();
    void wireNavigation();
    void showSetupSummary();
    void askAfterCommMethod(); // what comes next in setup
    void showCommMethodAgain();
    void learnSwitches(AACLearnSwitchesScreen::Kind kind, bool inSetup);
    void calibrate();
    void measureBreaths(const std::optional<AACBreathSettings>& breaths);
    void teachBreaths(bool inSetup);
    void showSetupAgain(); // with what they chose before
    // Settings can be opened from anywhere, and Back goes to the screen before, such as the channel
    void rememberBeforeSettings(ScreenId opening);
    void backFromSettings();
    // The Menu key of the screen that is open
    void openMenu();
    // Closes the menu, and any help on top of it
    void leaveMenuFor(ScreenId id);
    void backFromMessage();
    QList<ScreenId> m_beforeSettings;
    void cycleConnectMode(int delta);
    void applyInitialFocus(ScreenId id);
    AACScreenAdapter* currentAACScreen() const;
bool isCommunicationContext() const;
AACInput m_lastUsedAACInput = AACInput::Keyboard;
    // The setup choices so far. They are used once setup is finished.
    AACSetupConfig m_pendingSetup;

void initHelpRegistry();
// arrived: AAC focus has just moved to a control, whose name is said first. Otherwise the person asked.
void speakContextualHelp(const QString& name = QString(), bool arrived = false);
    // What a screen is for: all of its help if they asked, or something short in fatigue mode
    // and when they have just arrived
    QString helpForScreen(QWidget* screen, bool arrived) const;
    // The help in the menu, with its other pages
    AACHelpPage helpPageFor(QWidget* screen) const;
    void openHelp(const AACHelpPage& page);
    void giveControlsToFocus(QWidget* screen);
bool m_skipNextContextualHelp = false;

struct HelpEntry {
    QString screenHelp;
    QHash<QString, QString> elementHelp; // key = element ID
};

QHash<ScreenId, HelpEntry> m_helpRegistry;
};
