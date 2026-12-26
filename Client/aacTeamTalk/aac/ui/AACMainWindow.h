#pragma once

#include <QMainWindow>
#include <QStackedWidget>
#include <QHash>
#include "core/AACSetupConfig.h"

class QVBoxLayout;
class AACTitleBar;
class AACEarconRouter;
class AACConversationRecorderViewer;
class AACScreenBase;
class AACScreenAdapter;
class AACFramework;
class AACAccessibilityManager;
class BackendAdapter;
class SipPuffManager;
class AACServerDiscovery;
class ServerService;

class AACCommunicationMethodScreen;
class AACTypingMethodScreen;
class AACVocabularyScreen;
class AACSetupSummaryScreen;
class ConnectionHubScreen; // forward declare
class AACServerDiscoveryScreen;
class ConnectScreen;
class ChannelListScreen;
class ChannelPasswordScreen;
class InChannelScreen;
class AACMainScreen;
class AACKeyboardScreen;
class AACSymbolGridScreen;
class AACSettingsScreen;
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
Screen_AACTypingMethod,
Screen_AACVocabulary,
Screen_AACSummary,
Screen_ConnectionHub,
Screen_AACServerDiscovery,
        Screen_Connect,
        Screen_ChannelList,
        Screen_ChannelPassword,
        Screen_InChannel,
        Screen_AACMain,
        Screen_AACKeyboard,
        Screen_AACSymbolGrid,
        Screen_Settings,
        Screen_SpeechSettings,
        Screen_AppSettings,
    Screen_AACConversationRecorder
    };

    void showScreen(ScreenId id);

protected:
    void closeEvent(QCloseEvent* event) override;
    void keyPressEvent(QKeyEvent* e) override;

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

    // Core services
    AACFramework*            m_framework = nullptr;
    AACAccessibilityManager* m_aac = nullptr;
    SipPuffManager*          m_inputManager = nullptr; // sip and puff, into the shared input controller
    BackendAdapter*          m_backend = nullptr;
    AACServerDiscovery*      m_discovery = nullptr;
    ServerService*           m_serverService = nullptr;
AACEarconRouter* m_earcons = nullptr;

    // Window structure
    QWidget*      m_central = nullptr;
    QVBoxLayout*  m_layout = nullptr;
    AACTitleBar*  m_titleBar = nullptr;

    // Screen stack
    QStackedWidget* m_stack = nullptr;

    // Screens
AACCommunicationMethodScreen* m_aacCommMethodScreen = nullptr;
AACTypingMethodScreen*        m_aacTypingMethodScreen = nullptr;
AACVocabularyScreen*          m_aacVocabularyScreen = nullptr;
AACSetupSummaryScreen*        m_aacSummaryScreen = nullptr;
ConnectionHubScreen* m_connectionHubScreen = nullptr;
    ConnectScreen*    m_ConnectScreen = nullptr;
ChannelListScreen* m_channelListScreen = nullptr;
ChannelPasswordScreen* m_channelPasswordScreen = nullptr;
    InChannelScreen*         m_inChannelScreen = nullptr;
    AACMainScreen*           m_aacMainScreen = nullptr;
    AACKeyboardScreen*       m_aacKeyboardScreen = nullptr;
    AACSymbolGridScreen*     m_aacSymbolGridScreen = nullptr;
    AACSettingsScreen*       m_settingsScreen = nullptr;
    AACSpeechSettingsScreen* m_speechSettingsScreen = nullptr;
    AppSettingsScreen*       m_appSettingsScreen = nullptr;
AACConversationRecorderViewer* m_recorderScreen = nullptr;

    // Internal helpers
    void createScreens();
    void wireNavigation();
    void showSetupSummary();
    void applyInitialFocus(ScreenId id);
    AACScreenAdapter* currentAACScreen() const;
bool isCommunicationContext() const;
AACInput m_lastUsedAACInput = AACInput::Keyboard;
    // The setup choices so far. They are used once setup is finished.
    AACSetupConfig m_pendingSetup;

void initHelpRegistry();
void speakContextualHelp(const QString& name = QString()); // name: the control's, said first
    void giveControlsToFocus(QWidget* screen);
bool m_skipNextContextualHelp = false;

struct HelpEntry {
    QString screenHelp;
    QHash<QString, QString> elementHelp; // key = element ID
};

QHash<ScreenId, HelpEntry> m_helpRegistry;
};
