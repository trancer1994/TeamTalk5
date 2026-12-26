#include "AACMainWindow.h"
#include "AACCommunicationMethodScreen.h"
#include "AACTypingMethodScreen.h"
#include "AACVocabularyScreen.h"
#include "AACSetupSummaryScreen.h"
#include "ConnectionHubScreen.h"
#include "AACServerDiscoveryScreen.h"
#include "QRScannerScreen.h"
#include "ChannelPasswordScreen.h"
#include "ChannelListScreen.h"
#include "AACSipPuffConfigScreen.h"
#include "AACConversationRecorderViewer.h"
#include "StateMachine.h"
#include "SipPuffManager.h"
#include "AACInputController.h"
#include "AACTitleBar.h"
#include "AACScreenBase.h"

#include "ConnectScreen.h"
#include "InChannelScreen.h"

#include "AACMainScreen.h"
#include "AACKeyboardScreen.h"
#include "AACSymbolGridScreen.h"
#include "AACSettingsScreen.h"
#include "AACSpeechSettingsScreen.h"
#include "AACEarconRouter.h"

#include "AppSettingsScreen.h"

#include "AACFramework.h"
#include "backend/BackendAdapter.h"

#include "aac_server_discovery.h"
#include "aac_server_discovery_model.h"
#include "AACFocusManager.h"
#include "serverservice.h"

#include <QApplication>
#include <QCloseEvent>
#include <QFile>

AACMainWindow::AACMainWindow(AACFramework* framework,
                       BackendAdapter* backend,
                       AACServerDiscovery* discovery,
                       ServerService* serverService,
                       QWidget* parent)
    : QMainWindow(parent),
      m_framework(framework),
      m_aac(framework->accessibilityManager()),
      m_backend(backend),
      m_discovery(discovery),
      m_serverService(serverService),
      m_stack(new QStackedWidget(this))
{
    m_earcons = m_aac->earcons();

    AACFocusManager* focus = m_aac->focusManager();
    focus->setWindow(this);
    connect(focus, &AACFocusManager::wrapped, this, [this]() {
        if (m_earcons)
            m_earcons->focusWrapped();
    });
    connect(focus, &AACFocusManager::focusChanged, this, [this]() {
        if (m_aac->modes().helpMode && !m_skipNextContextualHelp) {
            // Help is not spoken in fatigue mode, so the name is said on its own
            const bool together = m_aac->speechEngine() && !m_aac->modes().fatigueMode;
            speakContextualHelp(together ? m_aac->speechEngine()->takeFocusName() : QString());
        }
    });

    applyHighContrast(m_aac->highContrastEnabled());
    connect(m_aac, &AACAccessibilityManager::highContrastChanged,
            this, &AACMainWindow::applyHighContrast);

    m_central = new QWidget(this);
    setCentralWidget(m_central);

    m_layout = new QVBoxLayout(m_central);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(0);

    m_titleBar = new AACTitleBar(this);

    m_layout->addWidget(m_titleBar);
    m_layout->addWidget(m_stack);

    createScreens();
    initHelpRegistry();
    wireNavigation();

    m_inputManager = new SipPuffManager(m_aac->inputController(), this);
    SipPuffTransport t = m_inputManager->autoDetect();
    m_inputManager->activate(t);

    if (!m_aac->isSetUp()) {
        showScreen(Screen_AACCommMethod);
    } else {
        showScreen(Screen_ConnectionHub);
    }
}

AACMainWindow::~AACMainWindow() = default;

// Every high contrast colour is in aac-highcontrast.qss, which covers the whole app
void AACMainWindow::applyHighContrast(bool on)
{
    QString styles;
    if (on) {
        QFile file(":/aac/ui/aac-highcontrast.qss");
        if (file.open(QFile::ReadOnly))
            styles = QString::fromUtf8(file.readAll());
    }
    qApp->setStyleSheet(styles);
}

void AACMainWindow::createScreens()
{
m_recorder = new AACConversationRecorder(m_aac, this);

m_aacCommMethodScreen = new AACCommunicationMethodScreen(m_aac, this);
m_stack->addWidget(m_aacCommMethodScreen);

m_aacTypingMethodScreen = new AACTypingMethodScreen(m_aac, this);
m_stack->addWidget(m_aacTypingMethodScreen);

m_aacVocabularyScreen = new AACVocabularyScreen(m_aac, this);
m_stack->addWidget(m_aacVocabularyScreen);

m_aacSummaryScreen = new AACSetupSummaryScreen(m_aac, this);
m_stack->addWidget(m_aacSummaryScreen);

m_connectionHubScreen = new ConnectionHubScreen(m_aac, this);
m_stack->addWidget(m_connectionHubScreen);

m_AACServerDiscoveryScreen = new AACServerDiscoveryScreen(m_aac, this);
m_stack->addWidget(m_AACServerDiscoveryScreen);

    m_ConnectScreen = new ConnectScreen(m_aac, this);
    m_stack->addWidget(m_ConnectScreen);

connect(m_ConnectScreen, &ConnectScreen::cycleNextMode,
        this, [this]() { cycleConnectMode(+1); });

connect(m_ConnectScreen, &ConnectScreen::cyclePrevMode,
        this, [this]() { cycleConnectMode(-1); });

m_channelListScreen = new ChannelListScreen(m_aac, this);
m_stack->addWidget(m_channelListScreen);

m_channelPasswordScreen = new ChannelPasswordScreen(m_aac, this);
m_stack->addWidget(m_channelPasswordScreen);

    m_inChannelScreen = new InChannelScreen(m_aac, m_backend, this);
    m_stack->addWidget(m_inChannelScreen);

    m_aacMainScreen = new AACMainScreen(m_aac, this);
    m_stack->addWidget(m_aacMainScreen);

// ⭐ Unified AAC send pipeline
connect(m_aacMainScreen, &AACMainScreen::sendToChannelMessage,
        this, &AACMainWindow::onSendToChannel);

connect(m_aacMainScreen, &AACMainScreen::sendToUserMessage,
        this, &AACMainWindow::onSendToUser);

connect(m_aacMainScreen, &AACMainScreen::speakAACMessage,
        this, &AACMainWindow::onSpeakMessage);

// ⭐ Recorder wiring (BackendAdapter → AACMainWindow → AACFramework::recorder)
connect(m_backend, &BackendAdapter::selfVoiceEvent,
        this, &AACMainWindow::onSelfVoiceEvent);

connect(m_backend, &BackendAdapter::otherUserVoiceEvent,
        this, &AACMainWindow::onOtherVoiceEvent);

connect(m_backend, &BackendAdapter::transmitStateChanged,
        this, &AACMainWindow::onTransmitStateChanged);

connect(m_backend, &BackendAdapter::channelEvent,
        this, &AACMainWindow::onChannelEvent);

connect(m_backend, &BackendAdapter::channelForcedLeave,
        this, &AACMainWindow::onChannelForcedLeave);

connect(m_backend, &BackendAdapter::aacMessageReceived,
        this, &AACMainWindow::onAACMessageReceived);

connect(m_backend, &BackendAdapter::messageNotSent,
        this, &AACMainWindow::onMessageNotSent);

// --- PCM audio → conversation recorder ---
connect(m_backend, &BackendAdapter::userAudioFrame,
        this, [this](int userId,
                     const QByteArray& pcm,
                     int sampleRate,
                     int channels)
{
    if (!m_recorder)
        return;

    // Resolve username for event markers
    QString username = m_backend->usernameForId(userId);

    // Resolve channel ID (TeamTalk API)
    int chId = TT_GetMyChannelID(m_backend->ttInstance());
    QString channelId = QString::number(chId);

    // Append PCM to continuous stream + add event marker
    m_recorder->recordAudioFrame(username,
                                 channelId,
                                 pcm,
                                 sampleRate,
                                 channels);
});

    // The same keyboard screen that AACFramework connects to prediction
    m_aacKeyboardScreen = m_framework->keyboardScreen();
    m_stack->addWidget(m_aacKeyboardScreen);

connect(m_aacKeyboardScreen, &AACKeyboardScreen::symbolSemantic,
        m_aac->predictionEngine(), &AACPredictionEngine::setSemanticContext);
connect(m_aac->predictionEngine(),
        &AACPredictionEngine::semanticContextChanged,
        m_aacMainScreen,
        &AACMainScreen::onSemanticContextChanged);

    m_aacSymbolGridScreen = new AACSymbolGridScreen(m_aac, this);
    m_stack->addWidget(m_aacSymbolGridScreen);

connect(m_aac->predictionEngine(),
        &AACPredictionEngine::semanticContextChanged,
        m_aacSymbolGridScreen,
        &AACSymbolGridScreen::setSemanticHighlight);

    m_settingsScreen = new AACSettingsScreen(m_aac, this);
    m_stack->addWidget(m_settingsScreen);

    m_speechSettingsScreen = new AACSpeechSettingsScreen(m_aac, this);
    m_stack->addWidget(m_speechSettingsScreen);

    m_appSettingsScreen = new AppSettingsScreen(m_aac, this);
    m_stack->addWidget(m_appSettingsScreen);
}

void AACMainWindow::showConversationRecorder()
{
    auto* viewer = new AACConversationRecorderViewer(m_recorder, m_aac, this);

    // Play entire conversation
    connect(viewer, &AACConversationRecorderViewer::requestPlayConversation,
            this, [this]() {
                m_recorder->playConversationAudio();
            });

    // Export entire conversation
    connect(viewer, &AACConversationRecorderViewer::requestExportConversation,
            this, [this]() {
                QByteArray wav = m_recorder->exportConversationAudioWav();
                if (wav.isEmpty())
                    return;

                QString path = QFileDialog::getSaveFileName(
                    this,
                    tr("Export Conversation Audio"),
                    "conversation.wav",
                    tr("WAV files (*.wav)")
                );

                if (!path.isEmpty()) {
                    QFile f(path);
                    if (f.open(QIODevice::WriteOnly))
                        f.write(wav);
                }
            });

    // Show event metadata
    connect(viewer, &AACConversationRecorderViewer::requestShowDetails,
            this, &AACMainWindow::showRecorderEventDetails);

    m_stack->addWidget(viewer);
    m_stack->setCurrentWidget(viewer);
    giveControlsToFocus(viewer);
}
void AACMainWindow::showRecorderEventDetails(const AACConversationRecorderQtAdapter::Event& ev)
{
    // You can show this inline in a side panel, or in your AACScreenBase footer.
    // Example:
    m_statusBar->showMessage(
        tr("Event at %1 — %2")
        .arg(ev.timestamp.toString("yyyy-MM-dd hh:mm:ss"))
        .arg(ev.text)
    );
}
void AACMainWindow::initHelpRegistry()
{
    // AAC Communication Method
    m_helpRegistry[Screen_AACCommMethod].screenHelp =
        tr("Choose how you want to control the AAC system. Touch, dwell, or switch scanning.");

    // Typing Method
    m_helpRegistry[Screen_AACTypingMethod].screenHelp =
        tr("Choose how you want to type. Keyboard, symbol grid, or both.");

    // Vocabulary
    m_helpRegistry[Screen_AACVocabulary].screenHelp =
        tr("Choose your vocabulary set.");

    // Summary
    m_helpRegistry[Screen_AACSummary].screenHelp =
        tr("Review your choices. Press Enter to finish setup.");

    // Connection Hub
    m_helpRegistry[Screen_ConnectionHub].screenHelp =
        tr("Connect to a server. Choose LAN, public, recent, join code, or scan a QR code.");

    // Server Discovery
    m_helpRegistry[Screen_AACServerDiscovery].screenHelp =
        tr("Find servers on your network or online.");

    // Connect Screen
    m_helpRegistry[Screen_Connect].screenHelp =
        tr("Enter server details or choose from the list.");

    // Channel List
    m_helpRegistry[Screen_ChannelList].screenHelp =
        tr("Choose a channel to join.");

    // Channel Password
    m_helpRegistry[Screen_ChannelPassword].screenHelp =
        tr("Enter the channel password.");

    // In Channel
    m_helpRegistry[Screen_InChannel].screenHelp =
        tr("You are in a channel. Press F8 to talk, or use AAC to communicate.");

m_helpRegistry[Screen_InChannel].elementHelp["messageLog"] =
    tr("Shows recent messages. Press F6 to focus the log.");

m_helpRegistry[Screen_InChannel].elementHelp["historyButton"] =
    tr("Open the conversation history screen.");

m_helpRegistry[Screen_InChannel].elementHelp["sendToButton"] =
    tr("Choose whether to send your message to the channel or a specific user.");

m_helpRegistry[Screen_InChannel].elementHelp["talkButton"] =
    tr("Turns your microphone on or off, the same as F8.");

m_helpRegistry[Screen_InChannel].elementHelp["transmitModeLabel"] =
    tr("Shows the current transmit mode.");

m_helpRegistry[Screen_InChannel].elementHelp["transmitStatusLabel"] =
    tr("Shows whether you are transmitting.");

m_helpRegistry[Screen_InChannel].elementHelp["newMessageIndicator"] =
    tr("Shows who sent the most recent message.");

m_helpRegistry[Screen_InChannel].elementHelp["userList"] =
    tr("People currently in the channel, with speaking indicators and volume controls.");

    // AAC Main
    m_helpRegistry[Screen_AACMain].screenHelp =
        tr("Compose your message. Press F4 for keyboard or F5 for symbol grid.");

    // Keyboard
    m_helpRegistry[Screen_AACKeyboard].screenHelp =
        tr("Type letters. Press F6 to speak. Press F7 to clear.");

// --- AACKeyboardScreen element help ---
m_helpRegistry[Screen_AACKeyboard].elementHelp["backspaceButton"] =
    tr("Delete the previous character.");
...
m_helpRegistry[Screen_AACKeyboard].elementHelp["key_a"] =
    tr("Letter A.");

    // Symbol Grid
    m_helpRegistry[Screen_AACSymbolGrid].screenHelp =
        tr("Choose a symbol to insert a word.");

    // Settings
    m_helpRegistry[Screen_Settings].screenHelp =
        tr("AAC settings. Change transmit mode and other options.");

    // Speech Settings
    m_helpRegistry[Screen_SpeechSettings].screenHelp =
        tr("Speech settings. Adjust voice, rate, and volume.");

    // App Settings
    m_helpRegistry[Screen_AppSettings].screenHelp =
        tr("Application settings.");
}
void AACMainWindow::cycleConnectMode(int delta)
{
    static QVector<ConnectMode> modes = {
        ConnectMode::Manual,
        ConnectMode::MetadataDriven
    };

    int idx = modes.indexOf(m_currentMode);
    if (idx < 0) idx = 0;

    idx = (idx + delta + modes.size()) % modes.size();
    m_currentMode = modes[idx];

    m_ConnectScreen->setMode(m_currentMode);
}
void AACMainWindow::wireNavigation()
{
//
// ONBOARDING FLOW
//

// 1. Communication method → Typing method
connect(m_aacCommMethodScreen, &AACCommunicationMethodScreen::communicationMethodChosen,
        this, [this](CommMethod method) {

    m_pendingSetup.commMethod = method;
    showScreen(Screen_AACTypingMethod);
});

// 2. Typing method → Vocabulary OR Summary
connect(m_aacTypingMethodScreen, &AACTypingMethodScreen::typingMethodChosen,
        this, [this](TypingMethod method) {

    m_pendingSetup.typingMethod = method;

    if (method == TypingMethod::SymbolGrid || method == TypingMethod::Both)
        showScreen(Screen_AACVocabulary);
    else
        showSetupSummary();
});

// 3. Vocabulary → Summary
connect(m_aacVocabularyScreen, &AACVocabularyScreen::vocabularyChosen,
        this, [this](const QString& vocabId) {

    m_pendingSetup.vocabId = vocabId;
    showSetupSummary();
});

// 4. Summary → Finish onboarding → Connect
connect(m_aacSummaryScreen, &AACSetupSummaryScreen::setupComplete,
        this, [this](const AACSetupConfig& cfg) {

    m_aac->finishSetup(cfg);
    m_aacMainScreen->applyTypingMethod();

m_skipNextContextualHelp = true;
    // Onboarding complete → go to ConnectionHub
    showScreen(Screen_ConnectionHub);

    // One message, because each new one would cut off the one before
    const AACModeFlags modes = m_aac->modes();
    if (m_aac->speechEngine() && !modes.fatigueMode) {
        QStringList changes;
        changes << (modes.scanning ? tr("Scanning enabled.") : tr("Scanning disabled."))
                << (modes.dwell ? tr("Dwell enabled.") : tr("Dwell disabled."))
                << (m_aac->predictionEnabled() ? tr("Prediction enabled.") : tr("Prediction disabled."));
        // First‑time orientation (only if Help Mode enabled)
        if (modes.helpMode)
            changes << tr("You are now on the Connect screen. Press F12 at any time for help.");
        m_aac->speechEngine()->speakNotification(changes.join(QLatin1Char(' ')), SpeechPriority::System);
    }
});
connect(m_connectionHubScreen, &ConnectionHubScreen::findServersRequested,
        this, [this]() {
    showScreen(Screen_AACServerDiscovery);
});

connect(m_connectionHubScreen, &ConnectionHubScreen::publicServersRequested,
        this, [this]() {
    showScreen(Screen_AACServerDiscovery);
});

connect(m_connectionHubScreen, &ConnectionHubScreen::recentServersRequested,
        this, [this]() {
    showScreen(Screen_AACServerDiscovery);
});

connect(m_connectionHubScreen, &ConnectionHubScreen::joinCodeRequested,
        this, [this]() {
    showScreen(Screen_AACServerDiscovery);
});

connect(m_connectionHubScreen, &ConnectionHubScreen::deepLinkRequested,
        this, [this]() {
    showScreen(Screen_AACServerDiscovery);
});

// QR scanning still bypasses discovery
connect(m_connectionHubScreen, &ConnectionHubScreen::qrScanRequested,
        this, [this]() {
    showScreen(Screen_QRScanner);
});
connect(m_connectionHubScreen, &ConnectionHubScreen::backRequested,
        this, [this]() {
    m_pendingSetup = m_aac->setup();
    m_pendingSetup.helpMode = m_aac->modes().helpMode; // it can also be changed in App Settings
    showSetupSummary();
});

connect(m_AACServerDiscoveryScreen, &AACServerDiscoveryScreen::qrScanRequested,
        this, [this]() {
    showScreen(Screen_QRScanner);
});
//
// AACServerDiscoveryScreen → ConnectScreen
//
connect(m_AACServerDiscoveryScreen, &AACServerDiscoveryScreen::lanRequested,
        this, [this]() {
    showScreen(Screen_Connect);
    m_ConnectScreen->requestLanServers();
});

connect(m_AACServerDiscoveryScreen, &AACServerDiscoveryScreen::publicServersRequested,
        this, [this]() {
    showScreen(Screen_Connect);
    m_ConnectScreen->requestPublicServers();
});

connect(m_AACServerDiscoveryScreen, &AACServerDiscoveryScreen::recentServersRequested,
        this, [this]() {
    showScreen(Screen_Connect);
    m_ConnectScreen->requestRecentServers();
});

connect(m_AACServerDiscoveryScreen, &AACServerDiscoveryScreen::joinCodeRequested,
        this, [this]() {
    showScreen(Screen_Connect);
    m_ConnectScreen->requestJoinCode();
});

connect(m_AACServerDiscoveryScreen, &AACServerDiscoveryScreen::qrScanRequested,
        this, [this]() {
    showScreen(Screen_QRScanner);
});

connect(m_AACServerDiscoveryScreen, &AACServerDiscoveryScreen::deepLinkRequested,
        this, [this]() {
    showScreen(Screen_Connect);
    m_ConnectScreen->configureForDeepLinkEntry();
});

connect(m_AACServerDiscoveryScreen, &AACServerDiscoveryScreen::backRequested,
        this, [this]() {
    showScreen(Screen_ConnectionHub);
});
    //
    // CONNECT (ConnectScreen → BackendAdapter)
    //
// StateMachine → ConnectScreen reconnect UI
connect(m_stateMachine, &StateMachine::reconnecting,
        m_ConnectScreen, &ConnectScreen::showReconnectSpinner);

connect(m_stateMachine, &StateMachine::reconnectStopped,
        m_ConnectScreen, &ConnectScreen::hideReconnectSpinner);

connect(m_ConnectScreen, &ConnectScreen::connectRequested,
        this, [this](const ConnectDetails& info) {

        if (info.port == 0) {
            m_ConnectScreen->setErrorMessage(tr("Invalid port"));
            return;
        }

        m_ConnectScreen->setErrorMessage(QString());
    m_backend->connectToServer(info.host, info.port, info.username, info.password);
    });

connect(m_ConnectScreen, &ConnectScreen::reconnectCancelled,
        this, [this]() {
});
    connect(m_ConnectScreen, &ConnectScreen::manualConnectRequested,
            this, [this] {
        m_ConnectScreen->setErrorMessage(QString());
        m_ConnectScreen->configureForManual();
    });

    connect(m_ConnectScreen, &ConnectScreen::backRequested,
            this, [this] {
        m_ConnectScreen->setErrorMessage(QString());
        m_ConnectScreen->configureForMetadata(QString(), QString(), QString(), false);
const AACModeFlags modes = m_aac->modes();
if (m_aac->speechEngine() && !modes.fatigueMode)
    m_aac->speechEngine()->speakNotification(
        tr("Server metadata loaded"),
        SpeechPriority::System
    );
    });

    //
    // PUBLIC SERVERS
    //
    if (m_serverService) {
        connect(m_ConnectScreen, &ConnectScreen::publicServersRequested,
                this, [this] {
            m_ConnectScreen->setErrorMessage(QString());
            m_serverService->fetchPublicServers(true);
        });

        connect(m_serverService, &ServerService::publicServersUpdated,
                this, [this](const QList<ServerInfo>& servers) {
const AACModeFlags modes = m_aac->modes();
if (m_aac->speechEngine() && !modes.fatigueMode)
    m_aac->speechEngine()->speakNotification(
        tr("Public servers updated"),
        SpeechPriority::System
    );

            QVector<UnifiedServerEntry> entries;
            entries.reserve(servers.size());

            for (const auto& s : servers) {
                UnifiedServerEntry e;
                e.name         = s.name;
                e.host         = s.host;
                e.port         = QString::number(s.tcpPort);
                e.accountBased = false;
                entries.push_back(e);
            }

            m_ConnectScreen->setErrorMessage(QString());
            m_ConnectScreen->setServerList(entries);
        });
    }

    //
    // RECENT SERVERS
    //
    if (m_serverService) {
        connect(m_ConnectScreen, &ConnectScreen::recentServersRequested,
                this, [this] {

            m_ConnectScreen->setErrorMessage(QString());

            const QList<ServerInfo> recents = m_serverService->loadLatestHosts();

            QVector<UnifiedServerEntry> entries;
            entries.reserve(recents.size());

            for (const auto& s : recents) {
                UnifiedServerEntry e;
                e.name         = s.name;
                e.host         = s.host;
                e.port         = QString::number(s.tcpPort);
                e.accountBased = false;
                entries.push_back(e);
            }

            m_ConnectScreen->setServerList(entries);
        });
    }

    //
    // JOIN CODE
    //
    if (m_serverService) {
        connect(m_ConnectScreen, &ConnectScreen::joinCodeEntered,
                this, [this](const QString& code) {
            m_ConnectScreen->setErrorMessage(QString());
            if (!code.trimmed().isEmpty())
                m_serverService->resolveJoinCode(code);
        });

        connect(m_serverService, &ServerService::joinCodeResolved,
                this, [this](const ServerInfo& s) {
const AACModeFlags modes = m_aac->modes();
if (m_aac->speechEngine() && !modes.fatigueMode)
    m_aac->speechEngine()->speakNotification(
        tr("Join code resolved"),
        SpeechPriority::System
    );

            m_ConnectScreen->setErrorMessage(QString());
            m_ConnectScreen->configureForMetadata(
                s.name,
                s.host,
                QString::number(s.tcpPort),
                false
            );
        });

        connect(m_serverService, &ServerService::joinCodeFailed,
                this, [this](const QString& reason) {
const AACModeFlags modes = m_aac->modes();
if (m_aac->speechEngine() && !modes.fatigueMode)
    m_aac->speechEngine()->speakNotification(
        tr("Join code failed"),
        SpeechPriority::System
    );
            m_ConnectScreen->setErrorMessage(reason);
        });
    }

    //
    // LAN DISCOVERY
    //
    if (m_discovery) {
        connect(m_ConnectScreen, &ConnectScreen::lanServersRequested,
                this, [this] {
            m_ConnectScreen->setErrorMessage(QString());
            m_discovery->startDiscovery();
        });

        connect(m_discovery, &AACServerDiscovery::isScanningChanged,
                m_ConnectScreen, &ConnectScreen::onScanningChanged);

        connect(m_discovery, &AACServerDiscovery::lastUpdatedChanged,
                m_ConnectScreen, &ConnectScreen::onLastUpdatedChanged);

        connect(m_discovery, &AACServerDiscovery::serversUpdated,
                this, [this](const QVector<ServerInfo>& servers) {
const AACModeFlags modes = m_aac->modes();
if (m_aac->speechEngine() && !modes.fatigueMode)
    m_aac->speechEngine()->speakNotification(
        tr("LAN servers updated"),
        SpeechPriority::System
    );

            QVector<UnifiedServerEntry> entries;
            entries.reserve(servers.size());

            for (const auto& s : servers) {
                UnifiedServerEntry e;
                e.name         = s.name;
                e.host         = s.host;
                e.port         = QString::number(s.tcpPort);
                e.accountBased = false;
                entries.push_back(e);
            }

            m_ConnectScreen->setErrorMessage(QString());
            m_ConnectScreen->setServerList(entries);
        });
    }

//
// QR Scanner routing
//

connect(m_qrScannerScreen, &QRScannerScreen::backRequested,
        this, [this]() {
    showScreen(Screen_ConnectionHub);
});

connect(m_qrScannerScreen, &QRScannerScreen::qrPayloadDetected,
        this, [this](const QString& payload) {

    // Try deep link first
    ServerInfo info = m_serverService->resolveQRPayload(payload);

    if (info.isValid()) {
        // Deep link success → go straight to Connect
        showScreen(Screen_Connect);
        m_ConnectScreen->setMode(ConnectMode::MetadataDriven);
        m_ConnectScreen->setMetadata(info.host, info.tcpPort);
        return;
    }

    // Not a deep link → treat as join code
    showScreen(Screen_Connect);
    m_ConnectScreen->setMode(ConnectMode::MetadataDriven);

    // This will emit joinCodeResolved or joinCodeFailed
    m_serverService->resolveJoinCode(payload);
});

    //
    // CONNECTION STATE → CHANNEL LIST / CONNECT
    //
connect(m_backend, &BackendAdapter::connectionStateChanged,
        this, [this](BackendAdapter::ConnectionState st) {

    switch (st) {

    case BackendAdapter::ConnectionState::Connected:
    {
        const AACModeFlags modes = m_aac->modes();

        // If the connection had been lost, the backend asks for the earcon
    if (m_aac->speechEngine() && !modes.fatigueMode)
        m_aac->speechEngine()->speakNotification(tr("Connected"), SpeechPriority::System);

m_ConnectScreen->setErrorMessage(QString());
        m_backend->refreshChannels();
        break;
    }


    case BackendAdapter::ConnectionState::Error:
    {
        m_ConnectScreen->setErrorMessage(tr("Connection failed"));
        showScreen(Screen_Connect);
        break;
    }

    default:
        break;
    }
});

    //
    // CHANNEL LIST (server → channels → selection)
    //
    connect(m_backend, &BackendAdapter::channelsEnumerated,
            this, [this](const QList<ChannelInfo>& channels) {
        if (m_channelListScreen) {
            m_channelListScreen->setChannels(channels);
            showScreen(Screen_ChannelList);
        }
    });

    if (m_channelListScreen) {
        connect(m_channelListScreen, &ChannelListScreen::channelChosen,
                this, [this](const QString& id) {
            m_backend->joinChannel(id);
        });

        connect(m_channelListScreen, &ChannelListScreen::backRequested,
                this, [this]() {
            showScreen(Screen_Connect);
        });

        connect(m_channelListScreen, &ChannelListScreen::refreshRequested,
                this, [this]() {
            m_backend->refreshChannels();
        });
    }

    //
    // CHANNEL PASSWORD
    //
    if (m_channelPasswordScreen) {
        connect(m_channelPasswordScreen, &ChannelPasswordScreen::passwordEntered,
                this, [this](const QString& id, const QString& password) {
            m_backend->joinChannel(id, password);
        });

        connect(m_channelPasswordScreen, &ChannelPasswordScreen::backRequested,
                this, [this]() {
            showScreen(Screen_ChannelList);
        });
    }

    connect(m_backend, &BackendAdapter::channelPasswordRequired,
            this, [this](const QString& id) {
        if (!m_channelPasswordScreen)
            return;
        m_channelPasswordScreen->setChannel(id);
        m_aac->focusManager()->forgetScreen(m_channelPasswordScreen);
m_aac->speechEngine()->speakNotification(
    tr("%1 needs a password").arg(m_backend->channelName(id.toInt())),
    SpeechPriority::System
);
        showScreen(Screen_ChannelPassword);
    });

    //
    // CHANNEL JOIN / LEAVE → InChannelScreen
    //
connect(m_backend, &BackendAdapter::channelJoined,
        this, [this](const QString& id) {
    const QString name = m_backend->channelName(id.toInt());
    m_inChannelScreen->setChannelName(name);
    m_inChannelScreen->sendToChannel();

    const AACModeFlags modes = m_aac->modes();

    if (m_earcons && !modes.fatigueMode)
        m_earcons->channelJoin();

    if (m_aac->speechEngine() && !modes.fatigueMode) {
        QString joined = tr("Joined %1. %2").arg(name, m_inChannelScreen->whoIsHere());
        // TeamTalk leaves the microphone on between channels, so people can hear you already
        if (m_backend->transmitEnabled())
            joined = tr("%1 Transmit on").arg(joined);
        m_aac->speechEngine()->speakNotification(joined, SpeechPriority::System);
    }

    // Start with who is here. The AAC keyboard opens when somebody chooses to write.
    m_aac->focusManager()->forgetScreen(m_inChannelScreen);
    showScreen(Screen_InChannel);
});

connect(m_inChannelScreen, &InChannelScreen::writeRequested,
        this, [this](int userId, const QString& username) {
    const TypingMethod method = m_aac->setup().typingMethod;
    AACInput input = m_lastUsedAACInput;
    if (method == TypingMethod::KeyboardOnly)
        input = AACInput::Keyboard;
    else if (method == TypingMethod::SymbolGrid)
        input = AACInput::SymbolGrid;
    startWriting(userId, username, input);
});

connect(m_backend, &BackendAdapter::connectionStateChanged,
        this, [this](BackendAdapter::ConnectionState state) {
    if (state == BackendAdapter::ConnectionState::Disconnected)
        m_aacMainScreen->forgetUserIds();
});

connect(m_backend, &BackendAdapter::channelUsersChanged,
        m_inChannelScreen, &InChannelScreen::setUsers);

    connect(m_inChannelScreen, &InChannelScreen::leaveChannelRequested,
            this, [this] {
        m_backend->leaveChannel(); // its earcon plays once we have left
        m_backend->refreshChannels();
        showScreen(Screen_ChannelList);
    });

connect(m_backend, &BackendAdapter::channelForcedLeave,
        this, [this](const QString& reason) {

    const AACModeFlags modes = m_aac->modes();

    if (m_earcons && !modes.fatigueMode)
        m_earcons->channelLeave();

    if (m_aac->speechEngine() && !modes.fatigueMode)
        m_aac->speechEngine()->speakNotification(
            reason,
            SpeechPriority::System
        );

    showScreen(Screen_ChannelList);
});
    connect(m_inChannelScreen, &InChannelScreen::transmitToggled,
            this, [this](bool enabled) {
        m_backend->setTransmitEnabled(enabled);
    });

    connect(m_backend, &BackendAdapter::selfVoiceEvent,
            m_inChannelScreen, &InChannelScreen::updateSelfVoiceState);
connect(m_backend, &BackendAdapter::transmitStateChanged,
        m_inChannelScreen, &InChannelScreen::setTransmitStatus);

    connect(m_backend, &BackendAdapter::otherUserVoiceEvent,
            m_inChannelScreen, &InChannelScreen::updateOtherUserVoiceState);

connect(m_backend, &BackendAdapter::userJoinedAAC,
        this, [this](const QString& username) {
    if (m_earcons) m_earcons->userJoin();
    m_inChannelScreen->onUserJoined(username);
});

connect(m_backend, &BackendAdapter::userLeftAAC,
        this, [this](const QString& username) {
    if (m_earcons) m_earcons->userLeave();
    m_inChannelScreen->onUserLeft(username);
});
    connect(m_aacMainScreen, &AACMainScreen::clearRequested,
            this, [this]() {
        m_backend->endAutoSilenceSession();
    });

    connect(m_aacMainScreen, &AACMainScreen::doneRequested,
            this, [this]() {
        m_backend->endAutoSilenceSession();
    });

connect(m_aacMainScreen, &AACMainScreen::keyboardRequested,
        this, [this]() {
    showScreen(Screen_AACKeyboard);
});

connect(m_aacMainScreen, &AACMainScreen::symbolGridRequested,
        this, [this]() {
    showScreen(Screen_AACSymbolGrid);
});

connect(m_aacSymbolGridScreen, &AACSymbolGridScreen::keyboardRequested,
        this, [this]() {
    showScreen(Screen_AACKeyboard);
});

connect(m_aacKeyboardScreen, &AACKeyboardScreen::doneRequested,
        this, [this]() {
    showScreen(Screen_AACMain);
});

// In AACMainWindow::wireNavigation()
connect(m_aacKeyboardScreen, &AACKeyboardScreen::characterTyped,
        this, [this](const QString& text) {
    if (m_earcons) m_earcons->activate();
    m_aacMainScreen->onCharacterTyped(text);
});

connect(m_aacMainScreen, &AACMainScreen::cursorContextChanged,
        m_aacKeyboardScreen, &AACKeyboardScreen::updateCursorContext);

connect(m_aacKeyboardScreen, &AACKeyboardScreen::backspacePressed,
        this, [this]() {
    if (m_earcons) m_earcons->activate();
    m_aacMainScreen->onBackspace();
});

connect(m_aacKeyboardScreen, &AACKeyboardScreen::spacePressed,
        this, [this]() {
    if (m_earcons) m_earcons->activate();
    m_aacMainScreen->onSpace();
});

connect(m_aacKeyboardScreen, &AACKeyboardScreen::doubleSpacePressed,
        this, [this]() {
    if (m_earcons) m_earcons->activate();
    m_aacMainScreen->onDoubleSpace();
});

connect(m_aacKeyboardScreen, &AACKeyboardScreen::enterPressed,
        this, [this]() {
    if (m_earcons) m_earcons->activate();
    m_aacMainScreen->onEnterPressed();
});

connect(m_aacKeyboardScreen, &AACKeyboardScreen::clearRequested,
        this, [this]() {
    if (m_earcons) m_earcons->activate();
    m_aacMainScreen->onClear();
});

connect(m_aacKeyboardScreen, &AACKeyboardScreen::deleteWordRequested,
        this, [this]() {
    if (m_earcons) m_earcons->activate();
    m_aacMainScreen->onDeleteWord();
});

connect(m_aacKeyboardScreen, &AACKeyboardScreen::clearSentenceRequested,
        this, [this]() {
    if (m_earcons) m_earcons->activate();
    m_aacMainScreen->onClearSentence();
});

connect(m_aacKeyboardScreen, &AACKeyboardScreen::moveCursorLeft,
        this, [this]() {
    if (m_earcons) m_earcons->activate();
    m_aacMainScreen->onMoveCursorLeft();
});

connect(m_aacKeyboardScreen, &AACKeyboardScreen::moveCursorRight,
        this, [this]() {
    if (m_earcons) m_earcons->activate();
    m_aacMainScreen->onMoveCursorRight();
});

connect(m_aacKeyboardScreen, &AACKeyboardScreen::moveCursorWordLeftRequested,
        m_aacMainScreen, &AACMainScreen::onMoveCursorWordLeft);

connect(m_aacKeyboardScreen, &AACKeyboardScreen::moveCursorWordRightRequested,
        m_aacMainScreen, &AACMainScreen::onMoveCursorWordRight);

connect(m_aacKeyboardScreen, &AACKeyboardScreen::selectLeftRequested,
        m_aacMainScreen, &AACMainScreen::onSelectLeft);

connect(m_aacKeyboardScreen, &AACKeyboardScreen::selectRightRequested,
        m_aacMainScreen, &AACMainScreen::onSelectRight);

connect(m_aacKeyboardScreen, &AACKeyboardScreen::selectWordLeftRequested,
        m_aacMainScreen, &AACMainScreen::onSelectWordLeft);

connect(m_aacKeyboardScreen, &AACKeyboardScreen::selectWordRightRequested,
        m_aacMainScreen, &AACMainScreen::onSelectWordRight);

    //
    // SYMBOL GRID → AAC MAIN
    //
connect(m_aacSymbolGridScreen, &AACSymbolGridScreen::symbolActivated,
        this, [this](const QString& word) {
    if (m_earcons) m_earcons->activate();
    m_aacMainScreen->appendWord(word);
});

    //
    // SETTINGS
    //
    connect(m_settingsScreen, &AACSettingsScreen::transmitModeChanged,
            this, [this](int modeIndex) {
    if (m_earcons) m_earcons->confirm();
        auto mode = static_cast<BackendAdapter::AACTransmitMode>(modeIndex);

        m_backend->setTransmitMode(mode);
        m_inChannelScreen->setTransmitModeLabel(mode);
    });

connect(m_settingsScreen, &AACSettingsScreen::sipPuffSettingsRequested,
        this, [this]() {
            auto* screen = new AACSipPuffConfigScreen(m_aac, this);

            connect(screen, &AACSipPuffConfigScreen::sipPuffConfigured,
                    this, [this](int sip, int puff, SipPuffMapping mapping) {
                        AACModeFlags modes = m_aac->modes();
                        modes.sipThreshold = sip;
                        modes.puffThreshold = puff;
                        modes.sipPuffMapping = mapping;
                        m_aac->setModes(modes);
                    });

            m_stack->push(screen);
        });
connect(m_settingsScreen, &AACSettingsScreen::backRequested,
        this, [this] {
    if (m_earcons) m_earcons->navBack();
    showScreen(Screen_Connect);
});

connect(m_speechSettingsScreen, &AACSpeechSettingsScreen::backRequested,
        this, [this] {
    if (m_earcons) m_earcons->navBack();
    showScreen(Screen_Settings);
});
connect(m_appSettingsScreen, &AppSettingsScreen::backRequested,
        this, [this] {
    if (m_earcons) m_earcons->navBack();
    showScreen(Screen_Connect);
});
connect(m_aacMainScreen, &AACMainScreen::recorderRequested,
        this, [this]() {
            showScreen(Screen_AACConversationRecorder);
        });
connect(m_backend, &BackendAdapter::userAudioFrame,
        this, [this](int userId,
                     const QByteArray& pcm,
                     int sampleRate,
                     int channels)
{
    QString username = m_backend->usernameForId(userId);
    QString channelId = QString::number(TT_GetMyChannelID(m_backend->ttInstance()));

    m_aac->recorder()->recordAudioFrame(
        username,
        channelId,
        pcm,
        sampleRate,
        channels
    );
});
}
void AACMainWindow::showSetupSummary()
{
    m_aacSummaryScreen->setConfig(m_pendingSetup);
    showScreen(Screen_AACSummary);
}

void AACMainWindow::showScreen(ScreenId id)
{
    QWidget* screen = m_stack->widget(static_cast<int>(id));

    int oldIndex = m_stack->currentIndex();
    int newIndex = static_cast<int>(id);

    if (oldIndex != -1 &&
        oldIndex != newIndex &&        // screen actually changed
m_earcons) {
        if (newIndex > oldIndex)
            m_earcons->navForward();
        else if (newIndex < oldIndex)
            m_earcons->navBack();
    }

    m_stack->setCurrentWidget(screen);
    giveControlsToFocus(screen);

    if (auto* base = qobject_cast<AACScreenBase*>(screen)) {
        connect(base, &AACScreenBase::requestTitleChange,
                m_titleBar, &AACTitleBar::setTitle,
                Qt::UniqueConnection);
        base->emitInitialTitle();
    }

    applyInitialFocus(id);
}

// Screens that list their controls decide the order. Any they leave out come after,
// so there is never a control that AACFocus can't reach.
void AACMainWindow::giveControlsToFocus(QWidget* screen)
{
    if (!screen)
        return;
    m_aac->focusManager()->setControls(screen, [screen]() {
        QList<QWidget*> controls;
        if (auto* adapter = dynamic_cast<AACScreenAdapter*>(screen))
            controls = adapter->interactiveWidgets();
        for (QWidget* control : AACFocusManager::controlsIn(screen))
            if (!controls.contains(control))
                controls << control;
        return AACFocusManager::rowsFor(controls);
    });
    m_aac->focusManager()->enterScreen(screen);
}

void AACMainWindow::applyInitialFocus(ScreenId id)
{
    Q_UNUSED(id);

    if (auto* aacScreen = currentAACScreen()) {
if (m_skipNextContextualHelp) {
    m_skipNextContextualHelp = false;
    return;
}
        m_aac->setActiveScreen(aacScreen);
        if (m_earcons)
            m_earcons->focusInit();

AACModeFlags modes = m_aac->modes();
// If a control got AAC focus, its help has already been spoken
if (modes.helpMode && !m_aac->focusManager()->current()) {
    speakContextualHelp();
}
    }
}

AACScreenAdapter* AACMainWindow::currentAACScreen() const
{
    return dynamic_cast<AACScreenAdapter*>(m_stack->currentWidget());
}
bool AACMainWindow::isCommunicationContext() const {
    ScreenId id = static_cast<ScreenId>(m_stack->currentIndex());
    return (id == Screen_InChannel ||
            id == Screen_AACMain ||
            id == Screen_AACKeyboard ||
            id == Screen_AACSymbolGrid);
}
void AACMainWindow::closeEvent(QCloseEvent* event)
{
    m_backend->shutdown();
    QMainWindow::closeEvent(event);
}
void AACMainWindow::keyPressEvent(QKeyEvent* e)
{
    const AACModeFlags modes = m_aac->modes();

    //
    // Helper: Navigation speech (suppressed in fatigue mode)
    //
    auto speakNav = [&](const QString& text) {
        if (m_aac && m_aac->speechEngine() && !modes.fatigueMode) {
            // Suppress prediction speech during navigation
            m_aac->predictionEngine()->suspendForNavigation();

            m_aac->speechEngine()->speakNotification(
                text,
                SpeechPriority::Navigation
            );
        }
    };

    //
    // Helper: Navigation haptic
    //
    auto hapticNav = [&]() {
        if (m_aac && m_aac->feedbackEngine())
            m_aac->feedbackEngine()->hapticSoft();
    };

    //
    // Helper: Activation haptic (F6/F7 actions)
    //
    auto hapticActivate = [&]() {
        if (m_aac && m_aac->feedbackEngine())
            m_aac->feedbackEngine()->hapticMedium();
    };

    //
    // Helper: Error haptic (unused here but included for completeness)
    //
    auto hapticError = [&]() {
        if (m_aac && m_aac->feedbackEngine())
            m_aac->feedbackEngine()->hapticStrong();
    };

    // Turns the microphone on or off in every transmit mode, also while writing.
    // It comes first, because any other key closes an open panel instead.
    if (e->key() == Qt::Key_F8) {
        if (e->isAutoRepeat()) // holding the key must not switch it back
            return;
        if (m_backend->currentChannelId() > 0)
            m_inChannelScreen->toggleTransmit();
        else if (m_aac->speechEngine() && !modes.fatigueMode)
            m_aac->speechEngine()->speakNotification(tr("You are not in a channel."));
        return;
    }

// Close InChannelScreen modals first
if (auto* scr = qobject_cast<InChannelScreen*>(m_stack->currentWidget())) {
    if (scr->isHistoryOpen()) {
        scr->closeHistory();
        hapticNav();
        speakNav(tr("Closed history"));
        return;
    }
    if (scr->isSendToPanelOpen()) {
        scr->closeSendToPanel();
        hapticNav();
        speakNav(tr("Closed panel"));
        return;
    }
}
    //
    // ────────────────────────────────────────────────
    //  UNIVERSAL AAC NAVIGATION
    // ────────────────────────────────────────────────
    //
    if (e->key() == Qt::Key_Escape) {
        // Writing goes back to the channel, and keeps the message.
        // From the symbols, the next screen has the buttons to send it.
        QWidget* now = m_stack->currentWidget();
        if (now == m_aacSymbolGridScreen)
            showScreen(Screen_AACMain);
        else if (m_backend->currentChannelId() > 0
                 && (now == m_aacKeyboardScreen || now == m_aacMainScreen))
            showScreen(Screen_InChannel);
        else if (m_titleBar)
            m_titleBar->triggerBack();
        if (m_earcons) m_earcons->navBack();
        hapticNav();
        speakNav(tr("Back"));
        return;
    }

    //
    // ────────────────────────────────────────────────
    //  CONTEXTUAL HELP (Shift + F12)
    // ────────────────────────────────────────────────
    //
    if (e->key() == Qt::Key_F12 && (e->modifiers() & Qt::ShiftModifier)) {
        if (m_earcons) m_earcons->navForward();
        hapticNav();
        speakNav(tr("Help"));
        speakContextualHelp();
        return;
    }

    //
    // ────────────────────────────────────────────────
    //  AAC SETTINGS CLUSTER (F1–F3)
    // ────────────────────────────────────────────────
    //
    if (e->key() == Qt::Key_F1) {
        if (m_earcons) m_earcons->navForward();
        hapticNav();
        showScreen(Screen_Settings);
        speakNav(tr("AAC settings"));
        return;
    }

    if (e->key() == Qt::Key_F2) {
        if (m_earcons) m_earcons->navForward();
        hapticNav();
        showScreen(Screen_SpeechSettings);
        speakNav(tr("Speech settings"));
        return;
    }

    if (e->key() == Qt::Key_F3) {
        if (m_earcons) m_earcons->navForward();
        hapticNav();
        showScreen(Screen_AppSettings);
        speakNav(tr("App settings"));
        return;
    }

    //
    // ────────────────────────────────────────────────
    //  AAC COMMUNICATION CLUSTER (F4–F7)
    // ────────────────────────────────────────────────
    //
    if (e->key() == Qt::Key_F4) {
        if (isCommunicationContext()) {
            if (m_earcons) m_earcons->navForward();
            hapticNav();

            m_lastUsedAACInput = AACInput::Keyboard;
            if (m_stack->currentWidget() == m_inChannelScreen) {
                startWriting(m_inChannelScreen->recipientId(), m_inChannelScreen->recipientName(),
                             AACInput::Keyboard);
                return;
            }
            showScreen(Screen_AACKeyboard);

            // Announce current AAC input mode
            speakNav(tr("Keyboard"));
        }
        return;
    }

    if (e->key() == Qt::Key_F5) {
        if (isCommunicationContext()) {
            if (m_earcons) m_earcons->navForward();
            hapticNav();

            m_lastUsedAACInput = AACInput::SymbolGrid;
            if (m_stack->currentWidget() == m_inChannelScreen) {
                startWriting(m_inChannelScreen->recipientId(), m_inChannelScreen->recipientName(),
                             AACInput::SymbolGrid);
                return;
            }
            showScreen(Screen_AACSymbolGrid);

            // Announce current AAC input mode
            speakNav(tr("Symbol grid"));
        }
        return;
    }

    if (e->key() == Qt::Key_F6) {
        if (isCommunicationContext() && m_aacMainScreen) {
            if (m_earcons) m_earcons->navForward();
            hapticActivate();
            m_aacMainScreen->speakMessage();
            speakNav(tr("Speak message"));
        }
        return;
    }

    if (e->key() == Qt::Key_F7) {
        if (isCommunicationContext() && m_aacMainScreen) {
            if (m_earcons) m_earcons->navForward();
            hapticActivate();
            m_aacMainScreen->onClear();
            speakNav(tr("Clear message"));
        }
        return;
    }

    //
    // ────────────────────────────────────────────────
    //  SERVER DISCOVERY (F12)
    // ────────────────────────────────────────────────
    //
    if (e->key() == Qt::Key_F12) {
        if (m_earcons) m_earcons->navForward();
        hapticNav();
        showScreen(Screen_AACServerDiscovery);
        speakNav(tr("Server discovery"));
        return;
    }

    //
    // ────────────────────────────────────────────────
    //  FALLBACK TO BASE CLASS
    // ────────────────────────────────────────────────
    //
    QMainWindow::keyPressEvent(e);
}
void AACMainWindow::speakContextualHelp(const QString& name)
{
    if (!m_aac || !m_aac->speechEngine())
        return;

    AACModeFlags modes = m_aac->modes();

    // Optional: help earcon
    if (m_earcons)
        m_earcons->help();

    // Optional: help haptic
    if (m_aac->feedbackEngine())
        m_aac->feedbackEngine()->hapticSoft();

    auto* screen = currentAACScreen();
    if (!screen) {
        m_aac->speechEngine()->speakNotification(
            name.isEmpty() ? tr("Help not available for this screen.") : name,
            SpeechPriority::Navigation
        );
        return;
    }

    ScreenId id = static_cast<ScreenId>(m_stack->currentIndex());

    QString focusId;
    if (QWidget* f = m_aac->focusManager()->current())
        focusId = f->objectName();

    QString text;

    // 1. Screen override: element-level
    text = screen->contextualHelpForElement(focusId);

    // 2. Registry: element-level
    if (text.isEmpty())
        text = m_helpRegistry[id].elementHelp.value(focusId);

    // 3. Screen override: screen-level
    if (text.isEmpty())
        text = screen->screenLevelHelp();

    // 4. Registry: screen-level
    if (text.isEmpty())
        text = m_helpRegistry[id].screenHelp;

    // 5. Fallback
    if (text.isEmpty())
        text = tr("Help not available for this screen.");

    if (!name.isEmpty())
        text = name + QStringLiteral(". ") + text;

    // Suppress prediction speech
    m_aac->predictionEngine()->suspendForNavigation();

    // Fatigue-aware speech
    if (!modes.fatigueMode) {
        m_aac->speechEngine()->speakNotification(
            text,
            SpeechPriority::Navigation
        );
    }
}
void AACMainWindow::startWriting(int userId, const QString& username, AACInput input)
{
    const ScreenId id = input == AACInput::Keyboard ? Screen_AACKeyboard : Screen_AACSymbolGrid;
    m_aac->focusManager()->forgetScreen(m_stack->widget(id));
    showScreen(id);
    m_aacMainScreen->writeTo(userId, username);
}

// Clears the message box only when the whole message has gone
bool AACMainWindow::finishSending(bool sent, const AACMessage& msg)
{
    if (!sent) {
        if (m_earcons) m_earcons->error();
        const int to = msg.toUserId ? msg.toUserId : m_backend->userIdForName(msg.toUsername);
        const bool gone = msg.isPrivate && m_backend->usernameForId(to).isEmpty();
        m_aacMainScreen->tell(gone
            ? tr("%1 has left. Your message was not sent, and is still in the message box.").arg(msg.toUsername)
            : tr("Not sent. Your message is still in the message box."), true);
        return false;
    }
    if (m_earcons) m_earcons->messageSent();
    // Back to where the person chose to write
    if (m_backend->currentChannelId() > 0)
        showScreen(Screen_InChannel);
    m_aacMainScreen->messageSent();
    return true;
}

// A message that was on its way, but did not arrive
void AACMainWindow::onMessageNotSent(const AACMessage& msg)
{
    if (m_earcons) m_earcons->error();
    m_aacMainScreen->messageReturned(msg);
}

void AACMainWindow::onSendToChannel(const AACMessage& msg)
{
    if (!m_backend)
        return;

    AACMessage enriched = msg;

    if (!finishSending(m_backend->sendChannelMessage(enriched), enriched))
        return;

// Auto-collapse send-to panel
if (m_inChannelScreen && m_inChannelScreen->isSendToPanelOpen())
    m_inChannelScreen->closeSendToPanel();

    // The log and history get it when the server sends it back to everybody in the channel

    // --- Recorder wiring ---
    if (m_aac && m_aac->recorder()) {
        m_aac->recorder()->recordAACMessageSent(
            enriched,
            QString::number(m_backend->currentChannelId()),
            m_backend->currentUsername()
        );
    }
}
void AACMainWindow::onSendToUser(const AACMessage& msg)
{
    if (!m_backend)
        return;

    AACMessage enriched = msg;

    if (!finishSending(m_backend->sendPrivateMessage(enriched), enriched))
        return;

// Auto-collapse send-to panel
if (m_inChannelScreen && m_inChannelScreen->isSendToPanelOpen())
    m_inChannelScreen->closeSendToPanel();

    // The server does not send private messages back to us
    enriched.fromUserId = m_backend->selfUserId();
    enriched.fromUsername = m_backend->selfNickname();
    m_inChannelScreen->onAACMessageReceived(enriched);

    // --- Recorder wiring ---
    if (m_aac && m_aac->recorder()) {
        m_aac->recorder()->recordAACMessageSent(
            enriched,
            QString::number(m_backend->currentChannelId()),
            m_backend->currentUsername()
        );
    }
}
void AACMainWindow::onSpeakMessage(const AACMessage& msg)
{
    if (!m_aac || !m_aac->speechEngine())
        return;

    m_aac->speechEngine()->speakNotification(
        msg.text,
        SpeechPriority::User
    );

    if (m_aac->history())
    {
        AACMessageEvent ev;
        ev.text = msg.text;
        ev.fromUser = m_backend->selfNickname();
        ev.timestamp = QDateTime::currentDateTime();
        ev.spoken = true;
        m_aac->history()->addMessage(ev);
    }

    // --- Recorder wiring ---
    if (m_aac && m_aac->recorder()) {
        m_aac->recorder()->recordAACMessageSpoken(
            msg,
            QString::number(m_backend->currentChannelId()),
            m_backend->currentUsername()
        );
    }
}
void AACMainWindow::onAACMessageReceived(const AACMessage& aac)
{
    m_inChannelScreen->onAACMessageReceived(aac);

    if (!m_aac || !m_aac->recorder())
        return;

    m_aac->recorder()->recordAACMessageSent(
        aac,
        QString::number(aac.channelId),
        aac.fromUsername
    );
}
void AACMainWindow::onSelfVoiceEvent(const SelfVoiceEvent& ev)
{
    if (!m_aac || !m_aac->recorder())
        return;

    if (ev.state == SelfVoiceState::Transmitting) {
        m_aac->recorder()->recordAudioToUser(
            m_backend->currentUsername(),
            QString::number(m_backend->currentChannelId())
        );
    }
}
void AACMainWindow::onOtherVoiceEvent(const OtherUserVoiceEvent& ev)
{
    if (!m_aac || !m_aac->recorder())
        return;

    if (ev.state == OtherUserVoiceState::Speaking) {
        m_aac->recorder()->recordAudioFromUser(
            ev.username,
            QString::number(m_backend->currentChannelId())
        );
    }
}
void AACMainWindow::onChannelEvent(const ChannelEvent& ev)
{
    if (!m_aac || !m_aac->recorder())
        return;

    QString ch = QString::number(ev.channelId);

    if (ev.type == ChannelEventType::Joined)
        m_aac->recorder()->recordChannelJoin(ch);
    else if (ev.type == ChannelEventType::Left)
        m_aac->recorder()->recordChannelLeave(ch);
}
void AACMainWindow::onChannelForcedLeave(const QString& reason)
{
    if (!m_aac || !m_aac->recorder())
        return;

    m_aac->recorder()->recordSystemNotification(
        reason,
        QString::number(m_backend->currentChannelId())
    );
}
void AACMainWindow::onConnectionStateChanged(BackendAdapter::ConnectionState st)
{
    if (!m_aac || !m_aac->recorder())
        return;

    switch (st) {
    case BackendAdapter::ConnectionState::Connecting:
        m_aac->recorder()->recordSystemNotification("Connecting...");
        break;

    case BackendAdapter::ConnectionState::Connected:
        m_aac->recorder()->recordSystemNotification("Connection restored");
        break;

    case BackendAdapter::ConnectionState::Disconnected:
        m_aac->recorder()->recordSystemNotification("Connection lost");
        break;

    case BackendAdapter::ConnectionState::Error:
        m_aac->recorder()->recordSystemNotification("Connection failed");
        break;

    default:
        break;
    }
}
void AACMainWindow::onTransmitStateChanged(bool enabled)
{
    if (!m_aac || !m_aac->recorder())
        return;

    QString ch = QString::number(m_backend->currentChannelId());

    if (enabled)
        m_aac->recorder()->recordTransmitOn(ch);
    else
        m_aac->recorder()->recordTransmitOff(ch);
}
