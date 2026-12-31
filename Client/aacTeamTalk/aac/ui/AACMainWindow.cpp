#include "AACMainWindow.h"
#include "AACCommunicationMethodScreen.h"
#include "AACTypingMethodScreen.h"
#include "AACVocabularyScreen.h"
#include "AACSetupSummaryScreen.h"
#include "AACSetupHelp.h"
#include "AACElementRegistry.h"
#include "AACLearnSwitchesScreen.h"
#include "AACShareServerScreen.h"
#include "AACSwitchAccountScreen.h"
#include "aac/services/AACLinkReceiver.h"
#include "AACSwitchActivationMethodScreen.h"
#include "ConnectionHubScreen.h"
#include "AACServerDiscoveryScreen.h"
#include "QRScannerScreen.h"
#include "ChannelPasswordScreen.h"
#include "ChannelListScreen.h"
#include "AACSipPuffConfigScreen.h"
#include "AACConversationRecorderViewer.h"
#include "AACSaveScreen.h"
#include "AACKeepSettingScreen.h"
#include "AACCalibrateScreen.h"
#include "AACTeachBreathsScreen.h"
#include "AACChangeValueScreen.h"
#include "AACMenuScreen.h"
#include "AACSpeechSound.h"
#include "AACTextField.h"
#include "SipPuffManager.h"
#include "AACInputController.h"
#include "AACTitleBar.h"
#include "AACScreenBase.h"

#include "ConnectScreen.h"
#include "InChannelScreen.h"

#include "AACMainScreen.h"
#include "AACKeyboardScreen.h"
#include "AACPredictionEngine.h"
#include "AACSymbolGridScreen.h"
#include "AACSettingsScreen.h"
#include "AACSpeechSettingsScreen.h"
#include "AACEarconRouter.h"

#include "AppSettingsScreen.h"

#include "AACFramework.h"
#include "backend/BackendAdapter.h"
#if defined(Q_OS_IOS)
#include "backend/AACBackgroundSound.h"
#include "backend/AACSoundSession.h"
#endif
#include "backend/StateMachine.h"

#include "aac_server_discovery.h"
#include "aac_server_discovery_model.h"
#include "AACFocusManager.h"
#include "serverservice.h"

#include <QAccessible>
#include <QScopedValueRollback>
#include <QApplication>
#include <QCloseEvent>
#include <QFile>
#include <QTimer>

#include <utility>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

// A server that was found, for the lists. The login and how to reach it go with it.
static UnifiedServerEntry entryFor(const ServerInfo& s)
{
    UnifiedServerEntry e;
    e.name     = s.name;
    e.host     = s.host;
    e.port     = QString::number(s.tcpPort);
    e.username = s.username;
    e.password = s.password;
    e.route    = s.route();
    return e;
}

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

    m_stateMachine = new StateMachine(this);
    m_stateMachine->attachBackend(m_backend);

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
            speakContextualHelp(together ? m_aac->speechEngine()->takeFocusName() : QString(), true);
        }
    });

    m_aac->applyTheme();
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
    m_screenRow = new QHBoxLayout();
    m_screenRow->setContentsMargins(0, 0, 0, 0);
    m_screenRow->setSpacing(0);
    m_screenRow->addWidget(m_stack, 1);
    m_screenRow->addStretch(0); // only gets what the screens leave
    m_layout->addLayout(m_screenRow);
    arrangeForOneHand();
    connect(m_aac, &AACAccessibilityManager::modesChanged, this, &AACMainWindow::arrangeForOneHand);

    createScreens();
    initHelpRegistry();
    wireNavigation();

    m_inputManager = new SipPuffManager(m_aac->inputController(), this);
    connect(m_inputManager, &SipPuffManager::noticeChanged, m_titleBar, &AACTitleBar::showNotice);
    m_inputManager->prefer(m_aac->modes().sipPuffTransport);
    connect(m_aac, &AACAccessibilityManager::modesChanged, m_inputManager, [this]() {
        m_inputManager->useBreaths();
        m_inputManager->prefer(m_aac->modes().sipPuffTransport);
    });
    SipPuffTransport t = m_inputManager->autoDetect();
    m_inputManager->activate(t);

    if (!m_aac->isSetUp()) {
        showScreen(Screen_AACCommMethod);
        m_setupHelp->check(); // it was in front already, so no screen has changed
    } else {
        showScreen(Screen_ConnectionHub);
    }

    // After a crash, for example
    if (const int kept = m_aac->recorder()->keepForgottenRecordings())
        QTimer::singleShot(3000, this, [this, kept]() {
            m_aacMainScreen->tell(kept == 1
                ? tr("%n recording you had not saved is now in your Recordings folder.", nullptr, kept)
                : tr("%n recordings you had not saved are now in your Recordings folder.", nullptr, kept), true);
        });
}

AACMainWindow::~AACMainWindow() = default;

// Every high contrast colour is in aac-highcontrast.qss, which covers the whole app
void AACMainWindow::applyHighContrast(bool on)
{
    QString styles;
    if (on) {
        if (qApp->styleSheet().isEmpty())
            AACLayoutEngine::keepOwnSizes();
        QFile file(":/aac/ui/aac-highcontrast.qss");
        if (file.open(QFile::ReadOnly))
            styles = QString::fromUtf8(file.readAll());
    }
    qApp->setStyleSheet(styles);
}

void AACMainWindow::createScreens()
{
m_aacCommMethodScreen = new AACCommunicationMethodScreen(m_aac, this);
m_stack->addWidget(m_aacCommMethodScreen);

m_aacSwitchMethodScreen = new AACSwitchActivationMethodScreen(m_aac, this);
m_stack->addWidget(m_aacSwitchMethodScreen);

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

m_qrScannerScreen = new QRScannerScreen(m_aac, this);
m_stack->addWidget(m_qrScannerScreen);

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

// ⭐ Recorder wiring (BackendAdapter → AACMainWindow → AACAccessibilityManager::recorder)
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

connect(m_backend, &BackendAdapter::connectionStateChanged,
        this, &AACMainWindow::onConnectionStateChanged);

connect(m_backend, &BackendAdapter::aacMessageReceived,
        this, &AACMainWindow::onAACMessageReceived);

connect(m_backend, &BackendAdapter::messageNotSent,
        this, &AACMainWindow::onMessageNotSent);

// --- The sound of the channel → conversation recorder ---
connect(m_backend, &BackendAdapter::channelAudio,
        m_aac->recorder(), &AACConversationRecorder::recordAudio);
connect(m_backend, &BackendAdapter::channelAudioEnded,
        this, &AACMainWindow::onRecordingEnded);
connect(m_aac->recorder(), &AACConversationRecorder::recordingStopped,
        this, &AACMainWindow::onRecordingEnded);
connect(m_backend, &BackendAdapter::speechNotHeard, this, [this]() {
    if (m_earcons) m_earcons->error();
    m_aacMainScreen->tell(tr("Not everybody heard all of your spoken message."), true);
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

//
// THE CONVERSATION RECORDER
//

void AACMainWindow::showConversationRecorder()
{
    auto* viewer = new AACConversationRecorderViewer(m_aac->recorder(), m_aac, this);
    connect(viewer, &AACConversationRecorderViewer::requestStartRecording,
            this, &AACMainWindow::startRecording);
    connect(viewer, &AACConversationRecorderViewer::requestStopRecording,
            this, &AACMainWindow::stopRecording);
    connect(viewer, &AACConversationRecorderViewer::requestOpen,
            this, &AACMainWindow::openOnTop);
    connect(viewer, &AACConversationRecorderViewer::requestTyping,
            this, &AACMainWindow::startTyping);
    openOnTop(viewer);
}

void AACMainWindow::startRecording()
{
    AACConversationRecorder* recorder = m_aac->recorder();
    QString why;
    bool started = m_backend->startChannelAudio(&why);
    if (started) {
        started = recorder->startRecording(m_backend->channelName(m_backend->currentChannelId()),
                                           m_backend->channelAudioRate(), m_backend->channelAudioChannels());
        if (!started) {
            m_backend->stopChannelAudio();
            why = tr("There may not be enough room on this device.");
        }
    }
    if (m_earcons)
        started ? m_earcons->confirm() : m_earcons->error();
    m_aacMainScreen->tell(started ? tr("Recording started. Everybody in this channel is recorded, including you.")
                                  //: %1 is a sentence that says why
                                  : tr("Not recording. %1").arg(why), true);
}

void AACMainWindow::stopRecording()
{
    m_backend->stopChannelAudio(); // gives the recorder the last of it
    m_aac->recorder()->stopRecording();
    if (m_earcons) m_earcons->confirm();
    if (!m_aac->recorder()->hasRecording()) {
        m_aacMainScreen->tell(tr("Recording stopped. There was no sound to save."), true);
        return;
    }
    m_aacMainScreen->tell(tr("Recording stopped"), true);
    // The name and place are filled in there, so it is one more press
    AACSaveScreen* screen = AACConversationRecorderViewer::saveScreen(m_aac->recorder(), m_aac);
    connect(screen, &AACSaveScreen::requestTyping, this, &AACMainWindow::startTyping);
    openOnTop(screen);
}

// It ended by itself. What was recorded is safe, and is in the recorder to play or save.
void AACMainWindow::onRecordingEnded(const QString& reason)
{
    m_backend->stopChannelAudio();
    m_aac->recorder()->stopRecording();
    if (m_earcons) m_earcons->error();
    m_aacMainScreen->tell(reason, true);
}

//
// SCREENS ON TOP OF OTHERS
//

void AACMainWindow::openOnTop(AACScreenBase* screen)
{
    leaveTyping();
    m_onTop << OnTop{screen, m_stack->currentWidget()};
    if (auto* under = qobject_cast<AACScreenBase*>(m_stack->currentWidget()))
        under->keepMoreOpen();
    connect(screen, &AACScreenBase::closed, this, [this, screen]() { giveBack(screen); });
    m_stack->addWidget(screen);
    if (m_earcons) m_earcons->navForward();
    showNow(screen);
}

void AACMainWindow::giveBack(AACScreenBase* screen)
{
    for (int i = 0; i < m_onTop.size(); ++i) {
        if (m_onTop.at(i).screen != screen)
            continue;
        QWidget* under = m_onTop.takeAt(i).under;
        const bool front = i == m_onTop.size();
        if (!front) // the one above it goes back to the one below
            m_onTop[i].under = under;
        m_stack->removeWidget(screen);
        screen->hide();
        screen->deleteLater();
        if (front)
            showNow(under);
        if (!m_waitingLink.isEmpty())
            QTimer::singleShot(0, this, &AACMainWindow::openWaitingLink);
        return;
    }
}

void AACMainWindow::showNow(QWidget* screen)
{
    m_stack->setCurrentWidget(screen);
    screen->show(); // a screen that was closed stays hidden otherwise
    giveControlsToFocus(screen);
    if (auto* base = qobject_cast<AACScreenBase*>(screen)) {
        connect(base, &AACScreenBase::requestTitleChange,
                m_titleBar, &AACTitleBar::setTitle,
                Qt::UniqueConnection);
        base->emitInitialTitle();
    }
}

//
// WRITING SOMETHING OTHER THAN A MESSAGE
//

// A password is never said, only how long it is
static QString describeWriting(const QString& title, const AACTextField* field)
{
    if (field->text().isEmpty())
        //: %1 is the name of a text box with nothing in it
        return AACMainWindow::tr("%1, empty").arg(title);
    if (field->hidesText())
        //: %1 is the name of a password box, %2 is how many characters are in it
        return AACMainWindow::tr("%1, length %2").arg(title).arg(field->text().size());
    //: What a text box is for and what is in it, or a password and how long it is
    return AACMainWindow::tr("%1, %2").arg(title, field->text());
}

// They chose a text box with a switch, dwell, or sip and puff, so they need the AAC keyboard
void AACMainWindow::writeIn(QWidget* textBox)
{
    auto* field = qobject_cast<AACTextField*>(textBox);
    if (!field || m_typingIn || !m_stack->currentWidget()->isAncestorOf(field))
        return;
    if (m_aacMainScreen->isAncestorOf(field)) { // the message
        showScreen(Screen_AACKeyboard);
        return;
    }
    const QString name = m_aac->registry()->nameOf(field);
    if (field->isReadOnly()) {
        if (m_earcons) m_earcons->error();
        //: %1 is the name of a text box
        m_aacMainScreen->tell(tr("%1 cannot be changed here").arg(name), true);
        return;
    }
    startTyping(field, name);
}

AACTextField* AACMainWindow::boxBeingWritten() const
{
    if (m_stack->currentWidget() != m_aacKeyboardScreen)
        return nullptr;
    return m_typingIn ? m_typingIn.data() : m_aacMainScreen->messageBox();
}

bool AACMainWindow::takeTyped(QKeyEvent* event)
{
    AACTextField* box = boxBeingWritten();
    if (!box)
        return false;

    // By word through what they wrote, and with Shift too, selecting it. They stay on the same key,
    // and what Space and Enter do does not change.
    if ((event->key() == Qt::Key_Left || event->key() == Qt::Key_Right)
        && (event->modifiers() & Qt::ControlModifier)
        && !(event->modifiers() & (Qt::AltModifier | Qt::MetaModifier)))
        return box->takeKey(event);

    switch (event->key()) {
    case Qt::Key_Tab:
    case Qt::Key_Backtab:
    case Qt::Key_Left:
    case Qt::Key_Right:
    case Qt::Key_Up:
    case Qt::Key_Down:
    case Qt::Key_Home:
    case Qt::Key_End:
        m_typedByHand = false; // they are going to a key
        return false;
    case Qt::Key_Escape:
        return false;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
            return false;
        if ((event->modifiers() & Qt::ShiftModifier) && !m_typingIn)
            break; // a new line
        if (!m_typedByHand)
            return false;
        if (event->isAutoRepeat())
            return true;
        if (m_typingIn)
            finishTyping();
        else
            m_aacMainScreen->onEnterPressed();
        return true;
    case Qt::Key_Space:
        if (!m_typedByHand)
            return false;
        break;
    default:
        break;
    }
    if (!box->takeKey(event))
        return false;
    m_typedByHand = true;
    return true;
}

void AACMainWindow::startTyping(AACTextField* field, const QString& title)
{
    if (!field)
        return;
    stopTyping();
    if (field != m_aac->passwordSaid())
        endPasswordSaid();
    m_typingIn = field;
    m_typingFrom = m_stack->currentWidget();
    m_typingTitle = title;
    connect(field, &AACTextField::typed, m_aac->speechEngine(), &AACSpeechEngine::speakLetter,
            Qt::UniqueConnection);
    connect(field, &AACTextField::textChanged, m_titleBar, [this, field]() {
        if (m_typingIn == field)
            //: %1 is the name of a text box, %2 is what is in it
            m_titleBar->setTitle(tr("%1: %2").arg(m_typingTitle, field->shownText()));
        showWritingOnSymbols();
    });
    connect(field, &AACTextField::cursorMoved, m_titleBar, [this, field](int position) {
        if (m_typingIn == field)
            m_aacKeyboardScreen->updateCursorContext(position, field->shownText());
    });
    showWritingOnSymbols();
    field->setCursorPosition(int(field->text().size()));
    m_aacKeyboardScreen->startExact(field->inputMethodHints() & Qt::ImhDigitsOnly, field->hidesText(),
                                    field->inputMethodHints() & Qt::ImhUrlCharactersOnly);
    m_aacKeyboardScreen->updateCursorContext(field->cursorPosition(), field->shownText());

    const bool symbols = m_aac->setup().typingMethod == TypingMethod::SymbolGrid && !field->hidesText();
    QWidget* screen = m_stack->widget(symbols ? Screen_AACSymbolGrid : Screen_AACKeyboard);
    m_aac->focusManager()->forgetScreen(screen);
    if (m_earcons) m_earcons->navForward();
    showNow(screen);
    m_titleBar->setTitle(tr("%1: %2").arg(title, field->shownText()));
    //: %1 is the name of a text box and what is in it. Done is a key.
    m_aacMainScreen->tell(tr("%1. Press Done when you have finished.").arg(describeWriting(title, field)));
}

void AACMainWindow::finishTyping()
{
    QWidget* from = m_onTop.isEmpty() ? m_typingFrom.data() : m_onTop.last().screen;
    AACTextField* field = stopTyping();
    if (m_earcons) m_earcons->navBack();
    if (from)
        showNow(from);
    if (field)
        m_aacMainScreen->tell(describeWriting(m_typingTitle, field));
}

AACTextField* AACMainWindow::stopTyping()
{
    AACTextField* field = m_typingIn;
    m_typingIn = nullptr;
    m_typingFrom = nullptr;
    if (!field)
        return nullptr;
    if (field == m_aac->passwordSaid())
        endPasswordSaid();
    disconnect(field, nullptr, m_titleBar, nullptr);
    disconnect(field, &AACTextField::typed, m_aac->speechEngine(), &AACSpeechEngine::speakLetter);
    m_aacKeyboardScreen->endExact();
    m_aacMainScreen->tellCursorContext();
    showWritingOnSymbols();
    return field;
}

// Another screen opens over the keyboard, such as settings, or the channel once it is joined.
// Going back from there leads to the box and not to the keyboard.
void AACMainWindow::leaveTyping()
{
    if (!m_typingIn || !m_onTop.isEmpty())
        return;
    QWidget* from = m_typingFrom;
    stopTyping();
    if (from)
        m_stack->setCurrentWidget(from);
}

void AACMainWindow::sayTyping()
{
    if (m_typingIn->hidesText()) {
        const QString password = m_typingIn->passwordToSay();
        //: Said when a password box has nothing in it
        m_aac->speechEngine()->speakPassword(m_typingIn->text().isEmpty() ? tr("Empty")
            : tr("%1, %2").arg(password.isEmpty() ? /*: Said instead of a password that must not be heard */ tr("Hidden") : password, m_typingIn->lengthInWords()));
    }
    else
        m_aac->speechEngine()->speak(m_typingIn->text());
}

//
// HEARING A PASSWORD
//

void AACMainWindow::onPasswordSaid()
{
    auto* box = qobject_cast<AACTextField*>(m_aac->passwordSaid());
    delete m_passwordWatch;
    m_passwordTyped = false;
    // Their speakers must not reach the channel through the microphone
    const bool microphone = m_backend->pauseMicrophone(box);
    QStringList words;
    if (!QAccessible::isActive()) // a screen reader says it itself
        words << (box ? tr("Say password keys on.") : tr("Say password keys off."));
    if (box) {
        m_passwordWatch = new QObject(this);
        connect(box, &AACTextField::textEdited, m_passwordWatch, [this]() {
            if (!m_typingIn)
                m_passwordTyped = true;
        });
        connect(box, &AACTextField::enterPressed, m_passwordWatch, [this]() {
            QMetaObject::invokeMethod(this, &AACMainWindow::endPasswordSaid, Qt::QueuedConnection);
        });
        const QString warning = tr("People near you may hear. Headphones are safer.");
        words << warning;
        m_titleBar->showNotice(QStringLiteral("!"), warning, tr("People may hear"), true);
        if (microphone)
            words << tr("Your microphone is paused.");
    } else if (microphone) {
        words << tr("Your microphone is on again.");
    }
    if (m_passwordEnding) { // something else is happening, so only what they have to know
        if (microphone)
            m_aac->speechEngine()->speakNews(words.last());
        return;
    }
    if (m_earcons)
        m_earcons->adjust();
    if (!words.isEmpty())
        m_aac->speechEngine()->speakNotification(words.join(QLatin1Char(' ')));
}

void AACMainWindow::endPasswordSaid()
{
    QScopedValueRollback<bool> ending(m_passwordEnding, true);
    m_aac->setPasswordSaid(nullptr);
}

// The symbols screen shows what the symbols go into
void AACMainWindow::showWritingOnSymbols()
{
    if (m_typingIn)
        m_aacSymbolGridScreen->setWriting(m_typingIn->shownText(), m_typingTitle);
    else
        m_aacSymbolGridScreen->setWriting(m_aacMainScreen->wholeMessage());
}

// True if it was for that field, and not for the message
bool AACMainWindow::typeInField(const std::function<void(AACTextField*)>& change)
{
    if (!m_typingIn)
        return false;
    change(m_typingIn);
    return true;
}

void AACMainWindow::initHelpRegistry()
{
    // AAC Communication Method
    m_helpRegistry[Screen_AACCommMethod].screenHelp =
        tr("Choose how you want to control the AAC system. Touch, dwell, or switch scanning. "
           "For dwell, rest on Gaze and Dwell for 3 seconds. "
           "With one switch, wait. After a while the app moves through the choices by itself.");

    // Switches
    m_helpRegistry[Screen_AACSwitchMethod].screenHelp =
        tr("Choose how you use your switch. One switch, two switches, or sip and puff.");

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
        tr("Connect to a server. Choose LAN, public, join code, or scan a QR code.");

    // Server Discovery
    m_helpRegistry[Screen_AACServerDiscovery].screenHelp =
        tr("Find servers on your network or online.");

    // QR Scanner
    m_helpRegistry[Screen_QRScanner].screenHelp =
        tr("Hold a TeamTalk QR code in front of the camera. It is read by itself.");

    // Connect Screen
    m_helpRegistry[Screen_Connect].screenHelp =
        tr("Connect to a server you chose, or enter its details, a join code or a link.");

    // Channel List
    m_helpRegistry[Screen_ChannelList].screenHelp =
        tr("Choose a channel to join.");

    // Channel Password
    m_helpRegistry[Screen_ChannelPassword].screenHelp =
        tr("Enter the channel password.");

    // In Channel
    m_helpRegistry[Screen_InChannel].screenHelp =
        tr("You are in a channel. Press F8 to talk, or use AAC to communicate.");

m_helpRegistry[Screen_Connect].elementHelp["encryptedToggle"] =
    tr("Turn this on if whoever runs the server says that it is encrypted.");

m_helpRegistry[Screen_InChannel].elementHelp["messageLog"] =
    tr("Shows recent messages. Up and Down go from message to message.");

m_helpRegistry[Screen_InChannel].elementHelp["historyButton"] =
    tr("Open the conversation history screen.");

m_helpRegistry[Screen_InChannel].elementHelp["recordingSwitch"] =
    tr("Records everybody in the channel, including you. When you turn it off, you can save the recording.");

m_helpRegistry[Screen_InChannel].elementHelp["sendToButton"] =
    tr("Choose whether to send your message to the channel or a specific user.");

m_helpRegistry[Screen_InChannel].elementHelp["microphoneSwitch"] =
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
        symbolGridShown() ? tr("Compose your message. Press F4 for keyboard or F5 for symbol grid.")
                          : tr("Compose your message. Press F4 for keyboard.");

    // Keyboard
    m_helpRegistry[Screen_AACKeyboard].screenHelp =
        tr("Choose letters, or type on a real keyboard. Press F6 to speak. Press F7 to clear.");

// --- AACKeyboardScreen element help ---
m_helpRegistry[Screen_AACKeyboard].elementHelp["backspaceButton"] =
    tr("Delete the previous character.");

m_helpRegistry[Screen_AACKeyboard].elementHelp["accentsButton"] =
    tr("Choose this, then a letter, for its other versions, such as é. Choose it again to turn it off.");

m_helpRegistry[Screen_AACKeyboard].elementHelp["spaceButton"] =
    tr("Insert a space.");

m_helpRegistry[Screen_AACKeyboard].elementHelp["enterButton"] =
    tr("Send or speak your message.");

m_helpRegistry[Screen_AACKeyboard].elementHelp["doneButton"] =
    tr("Return to the main AAC screen.");

m_helpRegistry[Screen_AACKeyboard].elementHelp["lettersModeButton"] =
    tr("Show the letter keyboard.");

m_helpRegistry[Screen_AACKeyboard].elementHelp["numbersModeButton"] =
    tr("Show the number keyboard.");

m_helpRegistry[Screen_AACKeyboard].elementHelp["symbolsModeButton"] =
    tr("Show the symbol keyboard.");

m_helpRegistry[Screen_AACKeyboard].elementHelp["gridModeButton"] =
    tr("Show the symbol grid.");

m_helpRegistry[Screen_AACKeyboard].elementHelp["predictiveStrip"] =
    tr("Word predictions. Use arrow keys to choose a suggestion.");

m_helpRegistry[Screen_AACKeyboard].elementHelp["key_a"] =
    tr("Letter A.");

    // Symbol Grid
    m_helpRegistry[Screen_AACSymbolGrid].screenHelp =
        tr("Choose a symbol to insert a word.");

    // Settings
    m_helpRegistry[Screen_Settings].screenHelp =
        tr("AAC settings. Choose what to change.");

    // Speech Settings
    m_helpRegistry[Screen_SpeechSettings].screenHelp =
        tr("Speech settings. Choose what to change.");

    // App Settings
    m_helpRegistry[Screen_AppSettings].screenHelp =
        tr("Application settings.");
}
void AACMainWindow::cycleConnectMode(int delta)
{
    m_ConnectScreen->cycleMode(delta);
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
    // Scanning has to be on for the next screen, whichever switches they have
    m_pendingSetup.switchMethod = SwitchActivationMethod::AutoScan;
    m_aac->tryCommMethod(m_pendingSetup);
    if (method == CommMethod::SwitchScanning) {
        showScreen(Screen_AACSwitchMethod);
        return;
    }
    if (method == CommMethod::GazeDwell)
        m_setupHelp->waitAgain();
    askAfterCommMethod();
});

connect(m_aacSwitchMethodScreen, &AACSwitchActivationMethodScreen::activationMethodChosen,
        this, [this](SwitchActivationMethod method) {
    // The app goes on moving by itself until their switches have worked, see learnSwitches
    const bool holds = method == SwitchActivationMethod::StepScan;
    m_pendingSetup.switchMethod = holds || method == SwitchActivationMethod::DualSwitch ? SwitchActivationMethod::AutoScan : method;
    m_aac->tryCommMethod(m_pendingSetup);
    m_setupHelp->setTwoSwitchesWork(false);
    m_setupHelp->waitAgain();
    if (method == SwitchActivationMethod::SipAndPuff)
        m_inputManager->hasButtons() ? teachBreaths(true) : askAfterCommMethod();
    else
        learnSwitches(holds ? AACLearnSwitchesScreen::Kind::HoldToChoose
                      : method == SwitchActivationMethod::AutoScan ? AACLearnSwitchesScreen::Kind::MovesByItself
                                                                   : AACLearnSwitchesScreen::Kind::TwoSwitches, true);
});
connect(m_aacSwitchMethodScreen, &AACSwitchActivationMethodScreen::backRequested,
        this, [this]() { showScreen(Screen_AACCommMethod); });

m_setupHelp = new AACSetupHelp(m_aac, this);
m_setupHelp->inSetup = [this]() {
    const int now = m_stack->currentIndex();
    return !m_aac->isSetUp() && m_onTop.isEmpty() && now >= Screen_AACCommMethod && now <= Screen_AACSummary;
};
connect(m_stack, &QStackedWidget::currentChanged, m_setupHelp, &AACSetupHelp::check);
connect(m_setupHelp, &AACSetupHelp::started, this, [this]() {
    m_titleBar->showNotice(QStringLiteral("▶"), tr("Moving by itself. Press your switch on the one you want."),
                           tr("Moving by itself"), true);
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

// Back in setup. The first screen has nothing to go back to.
connect(m_aacTypingMethodScreen, &AACTypingMethodScreen::backRequested,
        this, &AACMainWindow::showCommMethodAgain);
connect(m_aacVocabularyScreen, &AACVocabularyScreen::backRequested,
        this, [this]() {
    showScreen(Screen_AACTypingMethod);
});
connect(m_aacSummaryScreen, &AACSetupSummaryScreen::backRequested,
        this, [this]() {
    m_pendingSetup.helpMode = m_aacSummaryScreen->helpMode(); // keep what they chose here
    if (!symbolGridShown()) {
        showCommMethodAgain();
        return;
    }
    // Vocabulary is only asked about with a symbol grid
    showScreen(m_pendingSetup.typingMethod == TypingMethod::KeyboardOnly
                   ? Screen_AACTypingMethod : Screen_AACVocabulary);
});

// 4. Summary → Finish onboarding → Connect
connect(m_aacSummaryScreen, &AACSetupSummaryScreen::setupComplete,
        this, [this](const AACSetupConfig& cfg) {

    // Somebody who needed the app to move by itself up to here still needs it to. It has to know
    // their switch as well, and then the Summary shows what has changed.
    if (m_setupHelp->isMoving()) {
        m_pendingSetup = cfg;
        m_pendingSetup.commMethod = CommMethod::SwitchScanning;
        m_pendingSetup.switchMethod = SwitchActivationMethod::AutoScan;
        m_aac->tryCommMethod(m_pendingSetup);
        m_aacSummaryScreen->setConfig(m_pendingSetup); // Back leads there
        learnSwitches(AACLearnSwitchesScreen::Kind::MovesByItself, true);
        return;
    }
    m_aac->finishSetup(cfg);
    m_aacMainScreen->applyTypingMethod();

m_skipNextContextualHelp = true;
    // Onboarding complete → go to ConnectionHub
    showScreen(Screen_ConnectionHub);

    // One message, because each new one would cut off the one before
    const AACModeFlags modes = m_aac->modes();
    if (m_aac->speechEngine()) {
        QStringList changes{tr("Setup complete. You can start communicating now.")};
        if (m_aac->saysNotices())
            changes << (modes.scanning || modes.stepScanning ? tr("Scanning enabled.") : tr("Scanning disabled."))
                << (modes.dwell ? tr("Dwell enabled.") : tr("Dwell disabled."))
                << (m_aac->predictionEnabled() ? tr("Prediction enabled.") : tr("Prediction disabled."));
        // First‑time orientation (only if Help Mode enabled)
        if (modes.helpMode && m_aac->saysNotices())
            changes << tr("You are now on the Connect screen. Press Shift+F12 at any time for help.");
        m_aac->speechEngine()->speakNotification(changes.join(QLatin1Char(' ')), SpeechPriority::System);
    }
});
connect(m_connectionHubScreen, &ConnectionHubScreen::reconnectRequested,
        this, &AACMainWindow::reconnect);

connect(m_connectionHubScreen, &ConnectionHubScreen::connectManualRequested,
        this, [this]() {
    m_ConnectScreen->setErrorMessage(QString());
    showScreen(Screen_Connect);
    m_ConnectScreen->configureForManual();
});

connect(m_connectionHubScreen, &ConnectionHubScreen::findServersRequested,
        this, [this]() {
    showScreen(Screen_AACServerDiscovery);
    m_AACServerDiscoveryScreen->openList(ServerListKind::Lan);
});

connect(m_connectionHubScreen, &ConnectionHubScreen::publicServersRequested,
        this, [this]() {
    showScreen(Screen_AACServerDiscovery);
    m_AACServerDiscoveryScreen->openList(ServerListKind::Public);
});

connect(m_connectionHubScreen, &ConnectionHubScreen::joinCodeRequested,
        this, [this]() {
    showScreen(Screen_Connect);
    m_ConnectScreen->requestJoinCode();
});

// QR scanning still bypasses discovery
connect(m_connectionHubScreen, &ConnectionHubScreen::qrScanRequested,
        this, [this]() {
    showScreen(Screen_QRScanner);
});
connect(m_connectionHubScreen, &ConnectionHubScreen::backRequested,
        this, &AACMainWindow::showSetupAgain);

connect(m_AACServerDiscoveryScreen, &AACServerDiscoveryScreen::reconnectRequested,
        this, &AACMainWindow::reconnect);

connect(m_AACServerDiscoveryScreen, &AACServerDiscoveryScreen::qrScanRequested,
        this, [this]() {
    showScreen(Screen_QRScanner);
});
//
// AACServerDiscoveryScreen → ConnectScreen
//
connect(m_AACServerDiscoveryScreen, &AACServerDiscoveryScreen::serverChosen,
        this, [this](const UnifiedServerEntry& server) {
    m_ConnectScreen->setErrorMessage(QString());
    showScreen(Screen_Connect);
    m_ConnectScreen->configureForMetadata(server.name, server.host, server.port, server.accountBased,
                                          server.username, server.password, server.route, server.channel,
                                          server.withoutLogin);
});

connect(m_AACServerDiscoveryScreen, &AACServerDiscoveryScreen::shareRequested,
        this, [this](const UnifiedServerEntry& entry) {
    ServerInfo server;
    server.name     = entry.name;
    server.host     = entry.host;
    server.tcpPort  = entry.port.toInt();
    server.setRoute(entry.route);
    server.username = entry.username;
    server.password = entry.password;
    server.channel  = entry.channel.path;
    shareServer(server, server.channel, !entry.channel.password.isEmpty());
});

connect(m_AACServerDiscoveryScreen, &AACServerDiscoveryScreen::manualConnectRequested,
        this, [this]() {
    m_ConnectScreen->setErrorMessage(QString());
    showScreen(Screen_Connect);
    m_ConnectScreen->configureForManual();
});

connect(m_AACServerDiscoveryScreen, &AACServerDiscoveryScreen::joinCodeRequested,
        this, [this]() {
    showScreen(Screen_Connect);
    m_ConnectScreen->requestJoinCode();
});

connect(m_AACServerDiscoveryScreen, &AACServerDiscoveryScreen::deepLinkRequested,
        this, [this]() {
    showScreen(Screen_Connect);
    m_ConnectScreen->configureForDeepLinkEntry();
});

connect(m_AACServerDiscoveryScreen, &AACServerDiscoveryScreen::backRequested,
        this, [this]() {
    if (m_backend->currentChannelId() > 0)
        showScreen(Screen_InChannel); // F12 opened it, and a channel is only left on purpose
    else if (m_aac->hasConnected())
        showSetupAgain(); // as from the hub, which it is now instead of
    else
        showScreen(Screen_ConnectionHub);
});
    //
    // CONNECT (ConnectScreen → BackendAdapter)
    //
// StateMachine → ConnectScreen reconnect UI
connect(m_stateMachine, &StateMachine::reconnecting,
        m_ConnectScreen, &ConnectScreen::showReconnectSpinner);

// It is where they can see it and stop it. Their message is kept.
connect(m_stateMachine, &StateMachine::reconnecting,
        this, [this](int attempt) {
    if (attempt == 1 && m_stack->currentWidget() != m_ConnectScreen)
        showScreen(Screen_Connect);
});

connect(m_stateMachine, &StateMachine::reconnectFailed,
        this, [this]() {
    if (m_earcons)
        m_earcons->reconnectFailed();
});

connect(m_stateMachine, &StateMachine::reconnectStopped,
        m_ConnectScreen, &ConnectScreen::hideReconnectSpinner);

// The backend has said why
connect(m_stateMachine, &StateMachine::rejoinFailed,
        this, [this]() {
    m_accountWords.clear(); // the title still shows it, and what went wrong is being said
    showScreen(m_backend->currentChannelId() > 0 ? Screen_InChannel : Screen_ChannelList);
});

m_ConnectScreen->setLoginFinder([this](const QString& host, int port) {
    ConnectScreen::SavedLogins saved;
    if (m_serverService)
        saved.logins = m_serverService->loginsFor(host, port);
    const ServerInfo now = m_backend->currentServer();
    if (now.isValid() && m_backend->isLoggedInTo(host, port, now.username)) {
        saved.logins.removeIf([&now](const ServerInfo& login) { return login.username == now.username; });
        saved.logins.prepend(now);
        saved.usingFirst = true;
    }
    return saved;
});

connect(m_ConnectScreen, &ConnectScreen::connectRequested,
        this, &AACMainWindow::connectTo);

connect(m_ConnectScreen, &ConnectScreen::reconnectRequested,
        this, &AACMainWindow::reconnect);

connect(m_ConnectScreen, &ConnectScreen::reconnectCancelled,
        this, &AACMainWindow::stopReconnecting);
    connect(m_ConnectScreen, &ConnectScreen::manualConnectRequested,
            this, [this] {
        m_ConnectScreen->setErrorMessage(QString());
        m_ConnectScreen->configureForManual();
    });

    connect(m_ConnectScreen, &ConnectScreen::backRequested,
            this, [this] {
        m_ConnectScreen->setErrorMessage(QString());
        m_ConnectScreen->configureForMetadata(QString(), QString(), QString(), false);
        // Back to where they came from, and on the server they chose if it was a list.
        // They may have left the channel or the server since a link took them here.
        const bool gone = m_backFromConnect == Screen_ChannelList
            ? !m_backend->isLoggedIn()
            : m_backFromConnect > Screen_Connect && m_backend->currentChannelId() <= 0;
        const ScreenId back = std::exchange(m_backFromConnect, Screen_AACServerDiscovery);
        showScreen(gone ? Screen_ConnectionHub : back);
        if (back == Screen_AACServerDiscovery)
            m_AACServerDiscoveryScreen->returnToServer();
    });

    //
    // PUBLIC SERVERS
    //
    if (m_serverService) {
        connect(m_AACServerDiscoveryScreen, &AACServerDiscoveryScreen::publicServersRequested,
                this, [this] {
            m_serverService->fetchPublicServers(true);
        });

        connect(m_serverService, &ServerService::publicServersUpdated,
                this, [this](const QList<ServerInfo>& servers) {
            // The screen says how many were found
            const QList<ServerInfo> recents = m_serverService->loadLatestHosts();
            QVector<UnifiedServerEntry> entries;
            entries.reserve(servers.size());

            for (const auto& s : servers) {
                UnifiedServerEntry e = entryFor(s);
                // Somebody with an account of their own there keeps it. The published login
                // is for everybody, and may not be allowed to do as much.
                for (const ServerInfo& r : recents) {
                    if (r.host.compare(s.host, Qt::CaseInsensitive) == 0 && r.tcpPort == s.tcpPort
                        && !r.username.isEmpty() && r.username != s.username) {
                        e.username = r.username;
                        e.password = r.password;
                        // A password that was saved with encryption is not sent without it
                        if (r.encrypted && !s.encrypted)
                            e.route = r.route();
                        break; // the newest is first
                    }
                }
                entries.push_back(e);
            }

            m_AACServerDiscoveryScreen->setServerList(entries, ServerListKind::Public);
        });
    }

    //
    // RECENT SERVERS
    //
    if (m_serverService) {
        connect(m_AACServerDiscoveryScreen, &AACServerDiscoveryScreen::recentServersRequested,
                this, [this] {
            const QList<ServerInfo> recents = m_serverService->loadLatestHosts();

            QVector<UnifiedServerEntry> entries;
            entries.reserve(recents.size());

            for (const auto& s : recents) {
                UnifiedServerEntry e = entryFor(s);
                e.withoutLogin = s.username.isEmpty();
                entries.push_back(e);
            }

            m_AACServerDiscoveryScreen->setServerList(entries, ServerListKind::Recent);
        });

        connect(m_AACServerDiscoveryScreen, &AACServerDiscoveryScreen::serverRemoved,
                this, [this](const UnifiedServerEntry& server) {
            m_serverService->forgetServer(server.host, server.port.toInt(), server.username);
            m_aac->forgetLastServer(server.host, server.port.toUShort(), server.username);
            // Its login could still be in the boxes from before
            m_ConnectScreen->configureForMetadata(QString(), QString(), QString(), false);
        });
        connect(m_AACServerDiscoveryScreen, &AACServerDiscoveryScreen::serverPutBack,
                this, [this] {
            m_serverService->restoreServer();
            m_aac->restoreLastServer();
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
if (m_aac->speechEngine() && m_aac->saysNotices())
    m_aac->speechEngine()->speakNotification(
        tr("Join code resolved"),
        SpeechPriority::System
    );

            m_ConnectScreen->setErrorMessage(QString());
            m_ConnectScreen->configureForMetadata(
                s.name,
                s.host,
                QString::number(s.tcpPort),
                false,
                s.username,
                s.password,
                s.route(),
                s.channelToJoin()
            );
        });

        connect(m_serverService, &ServerService::joinCodeFailed,
                this, [this](const QString& reason) {
if (m_aac->speechEngine() && m_aac->saysNotices())
    m_aac->speechEngine()->speakNotification(
        tr("Join code failed"),
        SpeechPriority::System
    );
            m_ConnectScreen->setErrorMessage(reason);
        });
    }

    //
    // DEEP LINK
    //
    if (m_serverService) {
        connect(m_ConnectScreen, &ConnectScreen::deepLinkEntered,
                this, [this](const QString& link) {
            const ServerInfo s = m_serverService->parseDeepLink(link);
            if (!s.isValid()) {
                m_ConnectScreen->setErrorMessage(tr("That is not a complete TeamTalk link. "
                                                    "It should start with tt://"));
                return;
            }
            // As for a link from another program, they see the server and the login first,
            // and can put in a username. Nothing connects until they choose Connect.
            m_ConnectScreen->setErrorMessage(QString());
            m_ConnectScreen->configureForMetadata(s.name, s.host, QString::number(s.tcpPort), false,
                                                  s.username, s.password, s.route(), s.channelToJoin());
        });
    }

    //
    // LAN DISCOVERY
    //
    if (m_discovery) {
        connect(m_AACServerDiscoveryScreen, &AACServerDiscoveryScreen::lanRequested,
                this, [this] {
            m_discovery->startDiscovery();
        });

        connect(m_discovery, &AACServerDiscovery::isScanningChanged,
                m_AACServerDiscoveryScreen, &AACServerDiscoveryScreen::onScanningChanged);

        connect(m_discovery, &AACServerDiscovery::lastUpdatedChanged,
                m_AACServerDiscoveryScreen, &AACServerDiscoveryScreen::onLastUpdatedChanged);

        connect(m_discovery, &AACServerDiscovery::serversUpdated,
                this, [this](const QVector<DiscoveredServer>& servers) {
            // The screen says how many were found
            QVector<UnifiedServerEntry> entries;
            entries.reserve(servers.size());

            for (const auto& s : servers) {
                UnifiedServerEntry e;
                e.name         = s.name;
                e.host         = s.host;
                e.port         = QString::number(s.port);
                e.accountBased = false;
                e.route.encrypted = s.encrypted;
                entries.push_back(e);
            }

            m_AACServerDiscoveryScreen->setServerList(entries, ServerListKind::Lan);
        });
    }

//
// QR Scanner routing
//

connect(m_qrScannerScreen, &QRScannerScreen::backRequested,
        this, [this]() {
    showScreen(m_backFromConnect); // finding servers, or the hub, whichever opened it
});

connect(m_qrScannerScreen, &QRScannerScreen::qrPayloadDetected,
        this, [this](const QString& payload) {

    const ServerInfo info = m_serverService->resolveQRPayload(payload);
    if (!info.isValid() && !ServerService::looksLikeJoinCode(payload)) {
        m_qrScannerScreen->notForTeamTalk();
        return;
    }

    if (m_earcons)
        m_earcons->confirm(); // ConnectScreen says what was found
    m_ConnectScreen->setErrorMessage(QString());
    showScreen(Screen_Connect);
    // Nobody is connected until they choose Connect, because a code can lead anywhere
    if (info.isValid())
        m_ConnectScreen->configureForMetadata(info.name, info.host, QString::number(info.tcpPort), false,
                                              info.username, info.password, info.route(), info.channelToJoin());
    else
        m_ConnectScreen->findJoinCode(payload);
});

    //
    // CONNECTION STATE → CHANNEL LIST / CONNECT
    //
// The backend sends this just before ConnectionState::Error
connect(m_backend, &BackendAdapter::backendError,
        this, [this](const ErrorEvent& problem) { m_lastProblem = problem; });

connect(m_backend, &BackendAdapter::connectionStateChanged,
        this, [this](BackendAdapter::ConnectionState st) {

    switch (st) {

    case BackendAdapter::ConnectionState::Connected:
    {

        // The backend has just kept the details of the login that was accepted
        if (m_serverService) {
            ServerInfo server;
            server.name     = m_backend->serverName();
            server.host     = m_aac->lastHost();
            server.tcpPort  = m_aac->lastPort();
            server.setRoute(m_aac->lastRoute());
            server.username = m_aac->lastUsername();
            server.password = m_aac->lastPassword();
            m_serverService->rememberServer(server);
        }

        // If the connection had been lost, the backend asks for the earcon
    if (m_switchingAccount) {
        const QString name = m_backend->currentServer().username;
        const QString now = name.isEmpty() ? tr("You are now using no username.")
                                           //: %1 is a username
                                           : tr("You are now using %1.").arg(name);
        const bool refused = !m_accountBefore.isValid(); // they are back with the one they had
        //: Two sentences, one after the other
        m_accountWords = refused ? tr("%1 %2").arg(m_accountWords, now) : now;
        m_accountBefore = ServerInfo();
        m_switchingAccount = false;
        m_titleBar->showNotice(refused ? QStringLiteral("!") : QStringLiteral("✓"), m_accountWords,
                               refused ? tr("Account not switched") : tr("Account switched"), true);
        // Otherwise it is said with the channel, because a second message would cut off the first
        if (!m_stateMachine->isGoingBack())
            m_aacMainScreen->tell(std::exchange(m_accountWords, QString()), true);
    } else if (m_aac->speechEngine() && m_aac->saysNotices())
        m_aac->speechEngine()->speakNotification(tr("Connected"), SpeechPriority::System);

m_ConnectScreen->setErrorMessage(QString());
        forgetLink(); // m_stateMachine has the channel now
        m_backend->refreshChannels();
        m_stateMachine->rejoinChannel();
        break;
    }


    case BackendAdapter::ConnectionState::Error:
    {
        if (m_stateMachine->isReconnecting())
            break; // it tries again by itself
        if (m_switchingAccount && m_accountBefore.isValid()) {
            m_accountWords = m_lastProblem.message;
            // Not straight away, because some servers want a moment between two logins
            QTimer::singleShot(1000, this, &AACMainWindow::goBackToAccount);
            break;
        }
        if (m_switchingAccount) { // nor the one they had
            forgetSwitch();
            m_ConnectScreen->showLastServer();
        }
        // While it reconnected by itself, the reason was not said each time
        m_ConnectScreen->setErrorMessage(m_lastProblem.message, m_lastProblem.said);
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
            // After reconnecting, their own channel comes next instead
            const bool show = !m_stateMachine->isGoingBack();
            m_channelListScreen->setChannels(channels, show);
            if (show)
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

        connect(m_channelListScreen, &ChannelListScreen::switchAccountRequested,
                this, &AACMainWindow::showAccounts);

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
            // A link can ask for the password of another channel while they are in one
            showScreen(m_backend->currentChannelId() > 0 ? Screen_InChannel : Screen_ChannelList);
        });
    }

    connect(m_backend, &BackendAdapter::channelPasswordRequired,
            this, [this](const QString& id) {
        if (!m_channelPasswordScreen)
            return;
        m_channelPasswordScreen->setChannel(id);
        m_aac->focusManager()->forgetScreen(m_channelPasswordScreen);
m_aac->speechEngine()->speakNotification(
    (std::exchange(m_accountWords, QString()) + QLatin1Char(' ')
        //: %1 is the name of a channel
        + tr("%1 needs a password").arg(m_backend->channelName(id.toInt()))).trimmed(),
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
    forgetLink();
    m_inChannelScreen->setChannelName(name);
    m_inChannelScreen->sendToChannel();
    useSavedTransmitMode();

    const AACModeFlags modes = m_aac->modes();

    if (m_earcons && !modes.fatigueMode)
        m_earcons->channelJoin();

    const QString account = std::exchange(m_accountWords, QString());
    if (m_aac->speechEngine() && (m_aac->saysNotices() || !account.isEmpty())) {
        //: %1 is the name of a channel. %2 is a sentence about who is there.
        QString joined = tr("Joined %1. %2").arg(name, m_inChannelScreen->whoIsHere());
        if (!account.isEmpty())
            joined = tr("%1 %2").arg(account, joined);
        // TeamTalk leaves the microphone on between channels, so people can hear you already
        if (m_backend->transmitEnabled())
            //: %1 is one or more sentences. Transmit on means that other people hear their microphone.
            joined = tr("%1 Transmit on").arg(joined);
        m_aac->speechEngine()->speakNotification(joined, SpeechPriority::System);
    } else if (m_aac->speechEngine() && m_backend->transmitEnabled()) {
        // Shorter, but nobody may be heard without knowing it
        //: Other people hear their microphone
        m_aac->speechEngine()->speakNotification(tr("Transmit on"), SpeechPriority::System);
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

    // With a real keyboard they type straight in the message box, and F4 opens the AAC keyboard.
    // While somebody scans, Enter can be a switch that the app has not learned.
    const AACModeFlags modes = m_aac->modes();
    if (m_aac->focusManager()->isChosenByKeyboard() && !modes.alwaysAACKeyboard
        && !modes.scanning && !modes.stepScanning
        && (input == AACInput::Keyboard || !symbolGridShown())) {
        m_aac->focusManager()->forgetScreen(m_aacMainScreen);
        showScreen(Screen_AACMain);
        m_aacMainScreen->writeTo(userId, username);
        if (m_aac->focusManager()->current() != m_aacMainScreen->messageBox())
            m_aac->focusManager()->focusOn(m_aacMainScreen->messageBox());
        return;
    }
    startWriting(userId, username, input);
});

connect(m_backend, &BackendAdapter::connectionStateChanged,
        this, [this](BackendAdapter::ConnectionState state) {
    tellConnectScreenChannel();
    if (state == BackendAdapter::ConnectionState::Disconnected)
        m_aacMainScreen->forgetUserIds();
});

connect(m_backend, &BackendAdapter::channelUsersChanged,
        m_inChannelScreen, &InChannelScreen::setUsers);

    connect(m_inChannelScreen, &InChannelScreen::recordingToggled,
            this, [this](bool on) { on ? startRecording() : stopRecording(); });
    connect(m_aac->recorder(), &AACConversationRecorder::recordingChanged,
            this, [this]() { m_inChannelScreen->setRecording(m_aac->recorder()->isRecording()); });

    connect(m_inChannelScreen, &InChannelScreen::switchAccountRequested, this, &AACMainWindow::showAccounts);
    connect(m_inChannelScreen, &InChannelScreen::shareRequested, this, [this] {
        const ServerInfo server = m_backend->currentServer();
        const int channelId = m_backend->currentChannelId();
        if (server.isValid())
            shareServer(server, m_backend->channelName(channelId), m_backend->channelNeedsPassword(channelId));
        else
            m_aacMainScreen->tell(tr("You are not connected to a server."), true);
    });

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

    // Nobody may be taken out of a channel without being told, so fatigue mode says it too
    if (m_aac->speechEngine())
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

connect(m_aacMainScreen, &AACMainScreen::backRequested, this, &AACMainWindow::backFromMessage);

for (AACScreenBase* screen : std::initializer_list<AACScreenBase*>{
         m_connectionHubScreen, m_AACServerDiscoveryScreen, m_channelListScreen, m_inChannelScreen, m_aacMainScreen})
    connect(screen, &AACScreenBase::menuRequested, this, &AACMainWindow::openMenu);

connect(m_aacMainScreen, &AACMainScreen::keyboardRequested,
        this, [this]() {
    showScreen(Screen_AACKeyboard);
});

connect(m_aacMainScreen, &AACMainScreen::symbolGridRequested,
        this, [this]() {
    showScreen(Screen_AACSymbolGrid);
});

connect(m_aacMainScreen, &AACMainScreen::wholeMessageChanged,
        this, &AACMainWindow::showWritingOnSymbols);
connect(m_aacSymbolGridScreen, &AACSymbolGridScreen::deleteRequested,
        this, [this]() {
    if (!typeInField([](AACTextField* field) { field->deleteWordLeft(); }))
        m_aacMainScreen->deleteLastSymbol();
});
connect(m_aacSymbolGridScreen, &AACSymbolGridScreen::speakRequested,
        this, [this]() {
    if (m_typingIn)
        sayTyping();
    else
        m_aacMainScreen->speakMessage();
});

connect(m_aacSymbolGridScreen, &AACSymbolGridScreen::keyboardRequested,
        this, [this]() {
    showScreen(Screen_AACKeyboard);
});

connect(m_aacKeyboardScreen, &AACKeyboardScreen::doneRequested,
        this, [this]() {
    if (m_typingIn) {
        finishTyping();
        return;
    }
    showScreen(Screen_AACMain);
});

// In AACMainWindow::wireNavigation()
connect(m_aacKeyboardScreen, &AACKeyboardScreen::characterTyped,
        this, [this](const QString& text) {
    if (m_earcons) m_earcons->activate();
    if (typeInField([&text](AACTextField* field) { field->insertText(text); }))
        return;
    m_aacMainScreen->onCharacterTyped(text);
});

connect(m_aacMainScreen, &AACMainScreen::cursorContextChanged,
        m_aacKeyboardScreen, [this](int position, const QString& text) {
    if (!m_typingIn)
        m_aacKeyboardScreen->updateCursorContext(position, text);
});

// A prediction chosen on the keyboard. The key has made its own earcon.
connect(m_aacKeyboardScreen, &AACKeyboardScreen::replaceText,
        this, [this](const QString& text, int cursor) {
    if (typeInField([&text, cursor](AACTextField* field) { field->changeText(text, cursor); }))
        return;
    m_aacMainScreen->replaceMessage(text, cursor);
});

connect(m_aacKeyboardScreen, &AACKeyboardScreen::predictionInserted,
        this, [this](const QString& word) {
    if (m_typingIn) {
        m_aac->focusManager()->announceTyped(word);
        m_aac->speechEngine()->speakLetter(word);
        return;
    }
    m_aacMainScreen->sayPrediction(word);
});

connect(m_aacKeyboardScreen, &AACKeyboardScreen::backspacePressed,
        this, [this]() {
    if (m_earcons) m_earcons->activate();
    if (typeInField([](AACTextField* field) { field->deleteLeft(); }))
        return;
    m_aacMainScreen->onBackspace();
});

connect(m_aacKeyboardScreen, &AACKeyboardScreen::spacePressed,
        this, [this]() {
    if (m_earcons) m_earcons->activate();
    if (typeInField([](AACTextField* field) { field->insertText(QStringLiteral(" ")); }))
        return;
    m_aacMainScreen->onSpace();
});

connect(m_aacKeyboardScreen, &AACKeyboardScreen::doubleSpacePressed,
        this, [this]() {
    if (m_earcons) m_earcons->activate();
    if (m_typingIn) // two spaces only make a full stop in a message
        return;
    m_aacMainScreen->onDoubleSpace();
});

connect(m_aacKeyboardScreen, &AACKeyboardScreen::enterPressed,
        this, [this]() {
    if (m_earcons) m_earcons->activate();
    if (m_typingIn) {
        finishTyping();
        return;
    }
    m_aacMainScreen->onEnterPressed();
});

connect(m_aacKeyboardScreen, &AACKeyboardScreen::clearRequested,
        this, [this]() {
    if (m_earcons) m_earcons->activate();
    if (typeInField([](AACTextField* field) { field->selectAll(); field->deleteLeft(); }))
        return;
    m_aacMainScreen->onClear();
});

connect(m_aacKeyboardScreen, &AACKeyboardScreen::deleteWordRequested,
        this, [this]() {
    if (m_earcons) m_earcons->activate();
    if (typeInField([](AACTextField* field) { field->deleteWordLeft(); }))
        return;
    m_aacMainScreen->onDeleteWord();
});

connect(m_aacKeyboardScreen, &AACKeyboardScreen::clearSentenceRequested,
        this, [this]() {
    if (m_earcons) m_earcons->activate();
    if (typeInField([](AACTextField* field) { field->selectAll(); field->deleteLeft(); }))
        return;
    m_aacMainScreen->onClearSentence();
});

connect(m_aacKeyboardScreen, &AACKeyboardScreen::undoRequested,
        this, [this]() {
    if (m_earcons) m_earcons->activate();
    if (typeInField([this](AACTextField* field) {
            const QString words = field->undoInWords();
            if (!m_aac->modes().fatigueMode || QAccessible::isActive())
                m_aac->speechEngine()->speakNotification(words);
        }))
        return;
    m_aacMainScreen->onUndo();
});

connect(m_aacKeyboardScreen, &AACKeyboardScreen::moveCursorLeft,
        this, [this]() {
    if (m_earcons) m_earcons->activate();
    if (typeInField([](AACTextField* field) { field->moveCursorLeft(); }))
        return;
    m_aacMainScreen->onMoveCursorLeft();
});

connect(m_aacKeyboardScreen, &AACKeyboardScreen::moveCursorRight,
        this, [this]() {
    if (m_earcons) m_earcons->activate();
    if (typeInField([](AACTextField* field) { field->moveCursorRight(); }))
        return;
    m_aacMainScreen->onMoveCursorRight();
});

connect(m_aacKeyboardScreen, &AACKeyboardScreen::moveCursorWordLeftRequested,
        this, [this]() {
    if (!typeInField([](AACTextField* field) { field->moveCursorWordLeft(); }))
        m_aacMainScreen->onMoveCursorWordLeft();
});

connect(m_aacKeyboardScreen, &AACKeyboardScreen::moveCursorWordRightRequested,
        this, [this]() {
    if (!typeInField([](AACTextField* field) { field->moveCursorWordRight(); }))
        m_aacMainScreen->onMoveCursorWordRight();
});

connect(m_aacKeyboardScreen, &AACKeyboardScreen::selectLeftRequested,
        this, [this]() {
    if (!typeInField([](AACTextField* field) { field->extendSelectionLeft(); }))
        m_aacMainScreen->onSelectLeft();
});

connect(m_aacKeyboardScreen, &AACKeyboardScreen::selectRightRequested,
        this, [this]() {
    if (!typeInField([](AACTextField* field) { field->extendSelectionRight(); }))
        m_aacMainScreen->onSelectRight();
});

connect(m_aacKeyboardScreen, &AACKeyboardScreen::selectWordLeftRequested,
        this, [this]() {
    if (!typeInField([](AACTextField* field) { field->extendSelectionWordLeft(); }))
        m_aacMainScreen->onSelectWordLeft();
});

connect(m_aacKeyboardScreen, &AACKeyboardScreen::selectWordRightRequested,
        this, [this]() {
    if (!typeInField([](AACTextField* field) { field->extendSelectionWordRight(); }))
        m_aacMainScreen->onSelectWordRight();
});

    //
    // SYMBOL GRID → AAC MAIN
    //
connect(m_aacSymbolGridScreen, &AACSymbolGridScreen::symbolActivated,
        this, [this](const QString& word) {
    if (m_earcons) m_earcons->activate();
    if (typeInField([&word](AACTextField* field) {
            const QString text = field->text();
            const bool space = !text.isEmpty() && !text.back().isSpace();
            field->replaceText(int(text.size()), int(text.size()), space ? QLatin1Char(' ') + word : word);
        }))
        return;
    m_aacMainScreen->addSymbol(word);
});

    //
    // SETTINGS
    //
    connect(m_settingsScreen, &AACSettingsScreen::transmitModeChanged,
            this, [this](int modeIndex) {
    if (m_earcons) m_earcons->confirm();
        auto mode = static_cast<BackendAdapter::AACTransmitMode>(modeIndex);

        m_transmitModeUsed = true;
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

            openOnTop(screen);
        });

connect(m_settingsScreen, &AACSettingsScreen::learnSwitchesRequested, this, [this]() {
    const AACModeFlags modes = m_aac->modes();
    learnSwitches(modes.stepScanning && modes.holdToChoose ? AACLearnSwitchesScreen::Kind::HoldToChoose
                  : modes.scanning && !modes.stepScanning ? AACLearnSwitchesScreen::Kind::MovesByItself
                                                          : AACLearnSwitchesScreen::Kind::TwoSwitches, false);
});
connect(m_settingsScreen, &AACSettingsScreen::stepScanningRequested, this, [this]() {
    AACModeFlags modes = m_aac->modes();
    if (modes.keylessSwitchMoves && m_inputManager->isConnected()) { // they have shown both before
        modes.stepScanning = true;
        m_aac->setModes(modes);
        if (m_earcons)
            m_earcons->adjust();
        if (m_aac->speechEngine() && !QAccessible::isActive()) // a screen reader says it itself
            m_aac->speechEngine()->speakNotification(tr("Step scanning on"));
        return;
    }
    learnSwitches(AACLearnSwitchesScreen::Kind::OneOrTwo, false);
});
connect(m_settingsScreen, &AACSettingsScreen::holdToChooseRequested, this, [this]() {
    learnSwitches(AACLearnSwitchesScreen::Kind::HoldToChoose, false);
});

connect(m_settingsScreen, &AACSettingsScreen::calibrateRequested,
        this, &AACMainWindow::calibrate);

connect(m_aac->focusManager(), &AACFocusManager::writingRequested, this, &AACMainWindow::writeIn);
connect(m_aacKeyboardScreen, &AACKeyboardScreen::readBackRequested, this, [this]() {
    if (m_typingIn)
        sayTyping();
});
#if defined(Q_OS_IOS)
auto* background = new AACBackgroundSound(makeAppleSoundSession(nullptr), m_backend, m_stateMachine, m_aac, this);
connect(background, &AACBackgroundSound::microphoneTurnedOff, this, [this](const QString& words, const QString& fewWords) {
    m_titleBar->showNotice(QStringLiteral("!"), words, fewWords, true);
});
#endif
connect(m_aac, &AACAccessibilityManager::passwordSaidChanged, this, &AACMainWindow::onPasswordSaid);
connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
    if (state != Qt::ApplicationActive)
        endPasswordSaid();
});
connect(m_aac->focusManager(), &AACFocusManager::focusChanged, this, [this](QWidget* control) {
    QWidget* box = m_aac->passwordSaid();
    if (!box || !control || control == box || m_typingIn || control->objectName() == QLatin1String("passwordToggle"))
        return;
    // Scanning can pass the box before they choose it, so on its own screen it only ends once
    // they have typed
    if (m_passwordTyped || !m_stack->currentWidget()->isAncestorOf(box) || !box->window()->isAncestorOf(control))
        endPasswordSaid();
});
m_aac->focusManager()->textHandler = [this](QKeyEvent* event) { return takeTyped(event); };
#if !defined(Q_OS_ANDROID) && !defined(Q_OS_IOS)
// A phone would open its own keyboard on top of ours
m_aac->focusManager()->textTarget = [this]() { return boxBeingWritten(); };
#endif
connect(m_aac->focusManager(), &AACFocusManager::textWritten, this, [this]() { m_typedByHand = true; });
connect(m_stack, &QStackedWidget::currentChanged, this, [this]() { m_typedByHand = false; });
// A key on the display that was clicked, touched or chosen with a switch
const auto choseKey = [this]() { m_typedByHand = false; };
connect(m_aacKeyboardScreen, &AACKeyboardScreen::characterTyped, this, choseKey);
connect(m_aacKeyboardScreen, &AACKeyboardScreen::spacePressed, this, choseKey);
connect(m_aacKeyboardScreen, &AACKeyboardScreen::backspacePressed, this, choseKey);
connect(m_aacKeyboardScreen, &AACKeyboardScreen::replaceText, this, choseKey);

connect(m_aac, &AACAccessibilityManager::changeValueRequested, this, [this](QWidget* control) {
    // Only from the screen in front
    if (control && m_stack->currentWidget()->isAncestorOf(control))
        openOnTop(new AACChangeValueScreen(control, m_aac, this));
});

// The sip and puff sliders save as they move, so someone could shut themselves out
m_strengthGuard = new AACStrengthGuard(m_aac, this);
m_strengthGuard->inSettings = [this]() {
    QWidget* now = m_stack->currentWidget();
    if (qobject_cast<AACChangeValueScreen*>(now) && !m_onTop.isEmpty())
        now = m_onTop.last().under; // a strength is being changed for that screen
    return now == m_settingsScreen || qobject_cast<AACSipPuffConfigScreen*>(now);
};
m_strengthGuard->canAsk = [this]() {
    return !m_typingIn && !qobject_cast<AACKeepSettingScreen*>(m_stack->currentWidget())
        && !qobject_cast<AACCalibrateScreen*>(m_stack->currentWidget())
        && !qobject_cast<AACTeachBreathsScreen*>(m_stack->currentWidget())
        && !qobject_cast<AACLearnSwitchesScreen*>(m_stack->currentWidget());
};
connect(m_strengthGuard, &AACStrengthGuard::ask, this, &AACMainWindow::openOnTop);
connect(m_aac->inputController(), &AACInputController::touchTooShort, this, [this]() {
    const QString words = tr("Hold the key a little longer");
    m_titleBar->showNotice(QStringLiteral("!"), words, /*: Short for "Hold the key a little longer" */ tr("Hold longer"), true);
    if (m_aac->speechEngine())
        m_aac->speechEngine()->speakNotification(words);
});

// Nor may anybody be left without a way to press keys. Queued, so that a toggle has said that it
// is off before the question is asked.
connect(m_settingsScreen, &AACSettingsScreen::accessLossRequested, this,
        [this](const AACModeFlags& modes, const QString& preset) {
    const AACModeFlags before = m_aac->modes();
    m_aac->tryModes(modes);
    auto* question = new AACKeepSettingScreen(before, preset, m_aac, this);
    connect(question, &AACKeepSettingScreen::kept, m_settingsScreen, &AACSettingsScreen::resetWasKept);
    openOnTop(question);
}, Qt::QueuedConnection);
connect(m_settingsScreen, &AACSettingsScreen::presetUsed, this, [this](const QString& words) {
    const QString first = words.section(QLatin1Char('.'), 0, 0);
    m_titleBar->showNotice(QStringLiteral("✓"), first, first, true);
});
connect(m_settingsScreen, &AACSettingsScreen::voiceDoesNotFit, this, [this](const QString& words) {
    m_titleBar->showNotice(QStringLiteral("!"), words, tr("Check your voice"), true);
});

connect(m_settingsScreen, &AACSettingsScreen::backRequested,
        this, &AACMainWindow::backFromSettings);
connect(m_settingsScreen, &AACSettingsScreen::speechSettingsRequested,
        this, [this]() {
    m_speechSettingsScreen->showList();
    showScreen(Screen_SpeechSettings);
});

connect(m_speechSettingsScreen, &AACSpeechSettingsScreen::backRequested,
        this, &AACMainWindow::backFromSettings);
connect(m_appSettingsScreen, &AppSettingsScreen::backRequested,
        this, &AACMainWindow::backFromSettings);
connect(m_appSettingsScreen, &AppSettingsScreen::languageSaved, this, [this](const QString& words, bool problem) {
    m_titleBar->showNotice(problem ? QStringLiteral("!") : QStringLiteral("✓"), words,
                           problem ? tr("Check your voice") : tr("New language next time"), true);
});
connect(m_aacMainScreen, &AACMainScreen::recorderRequested,
        this, [this]() {
            showConversationRecorder();
        });
}
void AACMainWindow::resizeEvent(QResizeEvent* e)
{
    QMainWindow::resizeEvent(e);
    arrangeForOneHand();
}

// Every screen moves together, so each control is in the same place whichever screen it is on
void AACMainWindow::arrangeForOneHand()
{
    const AACModeFlags modes = m_aac->modes();
    const int wide = m_aac->layoutEngine()->screenWidth(width());
    m_stack->setMaximumWidth(wide < width() ? wide : QWIDGETSIZE_MAX);

    // A row turns round by itself in languages read from right to left, but hands do not
    const bool right = modes.oneHandLayout && modes.oneHandSide == AACModeFlags::OneHandRight;
    m_screenRow->setDirection(right != isRightToLeft() ? QBoxLayout::RightToLeft : QBoxLayout::LeftToRight);
}

void AACMainWindow::showSetupAgain()
{
    m_pendingSetup = m_aac->setup();
    m_pendingSetup.helpMode = m_aac->modes().helpMode; // it can also be changed in App Settings
    showSetupSummary();
}

void AACMainWindow::askAfterCommMethod()
{
    if (symbolGridShown())
        showScreen(Screen_AACTypingMethod);
    else
        showSetupSummary(); // there is only the keyboard to choose
}

// A joystick or controller has buttons to learn. Any other device has strengths to measure.
void AACMainWindow::calibrate()
{
    if (m_inputManager->hasButtons()) {
        teachBreaths(false);
        return;
    }
    measureBreaths(std::nullopt);
}

void AACMainWindow::measureBreaths(const std::optional<AACBreathSettings>& breaths)
{
    auto* screen = new AACCalibrateScreen(m_inputManager, breaths, m_aac, this);
    connect(screen, &AACCalibrateScreen::buttonsFirst, this, [this]() { teachBreaths(false); });
    connect(screen, &AACCalibrateScreen::measured, this, [this](const AACStrengths& strengths) {
        if (m_strengthGuard->tryOut(strengths))
            return;
        m_titleBar->showNotice(QStringLiteral("✓"), tr("Sip and puff were already right"),
                               //: Short for "Sip and puff were already right"
                               tr("Already right"), true);
        m_aacMainScreen->tell(tr("Your sip and puff strengths were already right."), true);
    });
    openOnTop(screen);
}

void AACMainWindow::teachBreaths(bool inSetup)
{
    auto* screen = new AACTeachBreathsScreen(m_inputManager, inSetup, m_aac, this);
    connect(screen, &AACTeachBreathsScreen::taught, this,
            [this, inSetup](const AACBreathSettings& breaths, AACStrengths::Only only) {
        if (inSetup) {
            // They have just shown that these work, so setup does not ask again
            AACModeFlags modes = m_aac->modes();
            modes.useBreaths(breaths, m_aac->inputController()->breathDevice());
            m_aac->tryModes(modes);
            m_titleBar->showNotice(QStringLiteral("✓"), tr("Sip and puff are ready"), /*: Short for "Sip and puff are ready" */ tr("Ready"), true);
            m_aacMainScreen->tell(tr("Sip and puff are ready"), true);
            askAfterCommMethod();
            return;
        }
        if (breaths.of(m_aac->inputController()->breathDevice()).strength) {
            measureBreaths(breaths); // and then one question about it all
            return;
        }
        AACStrengths strengths = AACStrengths::of(m_aac->modes());
        strengths.breaths = breaths;
        strengths.only = only;
        if (m_strengthGuard->tryOut(strengths))
            return;
        m_titleBar->showNotice(QStringLiteral("✓"), tr("Sip and puff were already right"),
                               tr("Already right"), true);
        m_aacMainScreen->tell(tr("Your sip and puff were already right."), true);
    });
    connect(screen, &AACTeachBreathsScreen::nothingTaught, this, [this](const QString& reason) {
        //: %1 is a sentence that says why it was not set up
        const QString words = tr("%1 You can set it up later in AAC Settings.").arg(reason);
        m_titleBar->showNotice(QStringLiteral("!"), words, tr("Nothing changed"), true);
        m_aacMainScreen->tell(words, true);
        askAfterCommMethod();
    });
    openOnTop(screen);
}

// In setup it goes on to the next screen, and what it learned is saved at the end
void AACMainWindow::learnSwitches(AACLearnSwitchesScreen::Kind kind, bool inSetup)
{
    using Kind = AACLearnSwitchesScreen::Kind;
    auto* screen = new AACLearnSwitchesScreen(kind, m_aac, this);
    // Only turned on once their switches have worked, so nobody is left without one that moves or
    // one that chooses
    const auto turnOn = [this, kind, inSetup](bool held) {
        if (kind == Kind::MovesByItself || (kind == Kind::TwoSwitches && !inSetup))
            return;
        if (inSetup) {
            m_pendingSetup.switchMethod = held ? SwitchActivationMethod::StepScan : SwitchActivationMethod::DualSwitch;
            m_aac->tryCommMethod(m_pendingSetup);
            return;
        }
        AACModeFlags modes = m_aac->modes();
        modes.stepScanning = true;
        modes.holdToChoose = held;
        m_aac->setModes(modes);
    };
    connect(screen, &AACLearnSwitchesScreen::learned, this, [this, kind, inSetup, turnOn](int moveKey, int chooseKey) {
        const bool oneSwitch = kind == Kind::OneOrTwo ? !moveKey : kind != Kind::TwoSwitches;
        turnOn(oneSwitch);
        AACModeFlags modes = m_aac->modes();
        if (oneSwitch) {
            modes.chooseSwitchKey = chooseKey;
            if (modes.moveSwitchKey == chooseKey)
                modes.moveSwitchKey = 0;
            if (kind != Kind::MovesByItself)
                modes.keylessSwitchMoves = false;
        } else {
            modes.keylessSwitchMoves = moveKey < 0;
            // The first and second switch have no key. "Dual switch assignment" says which of
            // them moves, so it follows what the person just showed.
            if (moveKey < 0)
                modes.dualSwitchAssignment = moveKey == AACInputController::SecondHeld ? 1 : 0;
            else if (chooseKey < 0)
                modes.dualSwitchAssignment = chooseKey == AACInputController::FirstHeld ? 1 : 0;
            if (moveKey > 0 || chooseKey > 0) {
                modes.moveSwitchKey = qMax(0, moveKey);
                modes.chooseSwitchKey = qMax(0, chooseKey);
            }
        }
        inSetup ? m_aac->tryModes(modes) : m_aac->setModes(modes);
        if (inSetup)
            m_setupHelp->setTwoSwitchesWork(!oneSwitch);

        const QString ready = oneSwitch ? tr("Your switch is ready") : tr("Your switches are ready");
        m_titleBar->showNotice(QStringLiteral("✓"), ready, ready, true);
        m_aacMainScreen->tell(modes.scanning || modes.stepScanning
                                  ? ready : /*: %1 says that their switches are ready. Not switches on a wall. */ tr("%1. They work while scanning is on.").arg(ready), true);
        if (inSetup)
            askAfterCommMethod();
    });
    connect(screen, &AACLearnSwitchesScreen::alreadyWorks, this, [this, kind, inSetup, turnOn](bool held) {
        turnOn(held);
        if (held) {
            AACModeFlags modes = m_aac->modes();
            modes.keylessSwitchMoves = false;
            inSetup ? m_aac->tryModes(modes) : m_aac->setModes(modes);
        }
        const bool ready = held || kind == Kind::OneOrTwo;
        const QString works = held ? tr("Your switch is ready")
                            : ready ? tr("Your switches are ready") : tr("That switch already works");
        m_titleBar->showNotice(QStringLiteral("✓"), works, works, true);
        m_aacMainScreen->tell(ready ? works : tr("That switch already works. It has no key to learn."), true);
        if (inSetup)
            askAfterCommMethod();
    });
    connect(screen, &AACLearnSwitchesScreen::nothingLearned, this, [this, kind, inSetup](const QString& reason, const QString& more) {
        // The app already moves for them, so one switch that cannot be learned never stops setup
        const bool goOn = kind == Kind::MovesByItself && inSetup;
        const QString words = goOn ? tr("%1 You can set it up later in AAC Settings.").arg(reason) : reason;
        m_titleBar->showNotice(QStringLiteral("!"), words, tr("Nothing changed"), true);
        m_aacMainScreen->tell(more.isEmpty() ? words : words + QLatin1Char(' ') + more, true);
        if (goOn)
            askAfterCommMethod();
    });
    openOnTop(screen);
}

void AACMainWindow::showCommMethodAgain()
{
    showScreen(m_pendingSetup.commMethod == CommMethod::SwitchScanning ? Screen_AACSwitchMethod
                                                                       : Screen_AACCommMethod);
}

void AACMainWindow::showSetupSummary()
{
    m_aacSummaryScreen->setConfig(m_pendingSetup);
    showScreen(Screen_AACSummary);
}

void AACMainWindow::stopReconnecting()
{
    if (!m_stateMachine->isReconnecting())
        return;
    m_stateMachine->stopAutoReconnect();
    if (m_aac->speechEngine())
        m_aac->speechEngine()->speakNotification(tr("Stopped reconnecting"), SpeechPriority::System);
}

void AACMainWindow::reconnect()
{
    if (m_stateMachine->reconnectNow())
        return;
    forgetSwitch();
    if (m_stack->currentWidget() != m_ConnectScreen)
        showScreen(Screen_Connect);
    if (m_ConnectScreen->configureForReconnect())
        m_backend->reconnectLastServer();
}

//
// CONNECTING, AND LINKS FROM OTHER PROGRAMS
//

void AACMainWindow::connectTo(const ConnectDetails& info)
{
    if (info.port == 0) {
        m_ConnectScreen->setErrorMessage(tr("Invalid port"));
        return;
    }
    m_ConnectScreen->setErrorMessage(QString());
    forgetSwitch();

    // On that server already, so only the channel changes
    const bool here = m_backend->isLoggedInTo(info.host, info.port, info.username);
    if (here && info.stay && info.channel.isEmpty()) {
        const bool inChannel = m_backend->currentChannelId() > 0;
        forgetLink();
        showScreen(inChannel ? Screen_InChannel : Screen_ChannelList);
        m_aacMainScreen->tell(inChannel ? tr("You are still in your channel.")
                                        : tr("You are still on this server."), true);
        return;
    }
    if (here && !info.channel.isEmpty()) {
        const int now = m_backend->currentChannelId();
        if (now > 0 && now == m_backend->channelIdFromPath(info.channel.path)) {
            forgetLink();
            showScreen(Screen_InChannel);
            m_aacMainScreen->tell(tr("You are already in this channel."), true);
        } else {
            m_stateMachine->goToChannel(info.channel);
        }
        return;
    }

    m_stateMachine->setNextChannel(info.channel);
    m_backend->connectToServer(info.host, info.port, info.username, info.password, info.route);
}

// Nobody leaves a channel without being told first
void AACMainWindow::tellConnectScreenChannel()
{
    const int id = m_backend->currentChannelId();
    m_ConnectScreen->setCurrentChannel(id > 0 ? m_backend->channelName(id) : QString());
}

void AACMainWindow::forgetLink()
{
    m_ConnectScreen->forgetChannel();
    if (m_backFromConnect > Screen_Connect) // where they were before the link
        m_backFromConnect = Screen_AACServerDiscovery;
}

void AACMainWindow::openLink(const QString& link)
{
    setWindowState(windowState() & ~Qt::WindowMinimized);
    raise();
    activateWindow();

    m_waitingLink = link;
    if (!mustWaitWithLink()) {
        openWaitingLink();
        return;
    }
    // Somebody who is still choosing how to use the app could not use the connect screen yet,
    // and nobody is taken away from what they are saving
    const bool file = AACLinkReceiver::isFile(link);
    const QString words = m_onTop.isEmpty()
        ? (file ? tr("The file opens when setup is finished.") : tr("The link opens when setup is finished."))
        : (file ? tr("The file opens when you have finished here.") : tr("The link opens when you have finished here."));
    m_titleBar->showNotice(QStringLiteral("✓"), words, file ? tr("File opens later") : tr("Link opens later"), true);
    m_aacMainScreen->tell(words, true);
}

//
// SWITCHING TO ANOTHER ACCOUNT ON THE SAME SERVER
//

void AACMainWindow::showAccounts()
{
    if (m_switchingAccount)
        return; // it is on its way
    const ServerInfo now = m_backend->currentServer();
    if (!now.isValid()) {
        m_aacMainScreen->tell(tr("You are not connected to a server."), true);
        return;
    }
    // Leaving the server would end it
    if (m_aac->recorder()->isRecording()) {
        m_aacMainScreen->tell(tr("Turn Recording off first, so that you can save it."), true);
        return;
    }

    QList<ServerInfo> others = m_serverService ? m_serverService->loginsFor(now.host, now.tcpPort)
                                               : QList<ServerInfo>();
    others.removeIf([&now](const ServerInfo& login) { return login.username == now.username; });
    auto* screen = new AACSwitchAccountScreen(now, others, m_aac, this);
    connect(screen, &AACSwitchAccountScreen::loginChosen, this, [this, screen](const ServerInfo& login) {
        const ServerInfo chosen = login; // the screen has the other one
        screen->close();
        switchAccount(chosen);
    });
    connect(screen, &AACSwitchAccountScreen::anotherLoginRequested, this, [this, screen]() {
        screen->close();
        const ServerInfo server = m_backend->currentServer();
        if (!server.isValid())
            return;
        m_backFromConnect = screenBeforeLink();
        m_ConnectScreen->setErrorMessage(QString());
        showScreen(Screen_Connect);
        // With empty boxes for the login, and back to this channel afterwards
        m_ConnectScreen->configureForMetadata(server.name, server.host, QString::number(server.tcpPort), true,
                                              QString(), QString(), server.route(), server.channelToJoin(), true);
    });
    openOnTop(screen);
}

void AACMainWindow::switchAccount(const ServerInfo& login)
{
    const ServerInfo now = m_backend->currentServer();
    if (!now.isValid() || m_aac->recorder()->isRecording()) {
        showAccounts(); // says why
        return;
    }
    m_accountBefore = now;
    m_switchingAccount = true;
    m_accountWords.clear();
    // Nobody hears them before they are ready
    if (m_backend->transmitEnabled())
        m_backend->setTransmitEnabled(false);
    m_aacMainScreen->tell(login.username.isEmpty() ? tr("Switching to no username")
                                                   //: %1 is a username
                                                   : tr("Switching to %1").arg(login.username), true);

    m_stateMachine->setNextChannel(now.channelToJoin());
    m_backend->connectToServer(now.host, now.tcpPort, login.username, login.password, login.safeRoute(now.route()));
}

void AACMainWindow::goBackToAccount()
{
    if (!m_switchingAccount || !m_accountBefore.isValid())
        return; // they have chosen something else
    const ServerInfo before = std::exchange(m_accountBefore, ServerInfo());
    m_stateMachine->setNextChannel(before.channelToJoin());
    m_backend->connectToServer(before.host, before.tcpPort, before.username, before.password, before.route());
}

void AACMainWindow::forgetSwitch()
{
    m_switchingAccount = false;
    m_accountBefore = ServerInfo();
    m_accountWords.clear();
}

void AACMainWindow::shareServer(const ServerInfo& server, const QString& channelName, bool channelNeedsPassword)
{
    openOnTop(new AACShareServerScreen(server, channelName, channelNeedsPassword, m_aac, this));
}

bool AACMainWindow::mustWaitWithLink() const
{
    return !m_onTop.isEmpty() || m_stack->currentIndex() <= Screen_AACSummary;
}

void AACMainWindow::openWaitingLink()
{
    if (m_waitingLink.isEmpty() || mustWaitWithLink())
        return;
    QList<ServerInfo> inFile;
    if (AACLinkReceiver::isFile(m_waitingLink)) {
        QString problem;
        inFile = m_serverService->importTTFile(m_waitingLink, problem);
        if (inFile.isEmpty()) { // they stay where they are
            m_waitingLink.clear();
            m_titleBar->showNotice(QStringLiteral("!"), problem, tr("File not opened"), true);
            m_aacMainScreen->tell(problem, true);
            return;
        }
    }
    if (m_stateMachine->isReconnecting()) {
        // They chose another server. The connect screen clears itself first.
        stopReconnecting();
        QTimer::singleShot(0, this, &AACMainWindow::openWaitingLink);
        return;
    }

    const QString link = std::exchange(m_waitingLink, QString());
    leaveTyping(); // so that Back goes to the screen, and not to the keyboard for one of its boxes
    if (inFile.size() > 1) {
        QVector<UnifiedServerEntry> entries;
        for (const ServerInfo& s : std::as_const(inFile)) {
            UnifiedServerEntry e = entryFor(s);
            e.channel = s.channelToJoin();
            entries.push_back(e);
        }
        m_backFromConnect = Screen_AACServerDiscovery;
        showScreen(Screen_AACServerDiscovery);
        m_AACServerDiscoveryScreen->showFile(entries);
        return;
    }

    const ServerInfo info = inFile.isEmpty() ? m_serverService->parseDeepLink(link) : inFile.first();
    m_backFromConnect = screenBeforeLink();
    m_ConnectScreen->setErrorMessage(QString());
    showScreen(Screen_Connect);
    if (info.isValid()) {
        m_ConnectScreen->configureForMetadata(info.name, info.host, QString::number(info.tcpPort), false,
                                              info.username, info.password, info.route(), info.channelToJoin());
    } else {
        m_ConnectScreen->configureForDeepLinkEntry();
        m_ConnectScreen->setErrorMessage(tr("That is not a complete TeamTalk link. "
                                            "It should start with tt://"));
    }
}

AACMainWindow::ScreenId AACMainWindow::screenBeforeLink() const
{
    int now = m_stack->currentIndex();
    const bool settings = now == Screen_Settings || now == Screen_SpeechSettings || now == Screen_AppSettings;
    if (settings && !m_beforeSettings.isEmpty())
        now = m_beforeSettings.first();

    switch (now) {
    case Screen_ConnectionHub:
    case Screen_AACServerDiscovery:
        return static_cast<ScreenId>(now);
    case Screen_Connect:
    case Screen_QRScanner:
        return m_backFromConnect;
    default:
        break;
    }
    if (m_backend->currentChannelId() > 0) {
        const bool writing = now == Screen_AACMain || now == Screen_AACKeyboard || now == Screen_AACSymbolGrid;
        return writing ? static_cast<ScreenId>(now) : Screen_InChannel;
    }
    if (now == Screen_ChannelList || now == Screen_ChannelPassword)
        return Screen_ChannelList;
    return m_aac->hasConnected() ? Screen_AACServerDiscovery : Screen_ConnectionHub;
}

void AACMainWindow::rememberBeforeSettings(ScreenId opening)
{
    const auto isSettings = [](ScreenId id) {
        return id == Screen_Settings || id == Screen_SpeechSettings || id == Screen_AppSettings;
    };
    QWidget* now = m_onTop.isEmpty() ? m_stack->currentWidget() : m_onTop.first().under;
    const auto from = static_cast<ScreenId>(m_stack->indexOf(now));
    if (!isSettings(opening) || from == opening)
        return;

    if (!isSettings(from))
        m_beforeSettings = {from};
    else if (const int seen = int(m_beforeSettings.indexOf(opening)); seen >= 0)
        m_beforeSettings.resize(seen); // back on one they came through, so never round in circles
    else
        m_beforeSettings << from;
}

void AACMainWindow::openMenu()
{
    QWidget* from = m_stack->currentWidget();
    if (!m_onTop.isEmpty() || !from)
        return;
    const bool finding = from == m_AACServerDiscoveryScreen || from == m_connectionHubScreen;
    auto* menu = new AACMenuScreen(!finding, m_aac, this);
    connect(menu, &AACMenuScreen::helpRequested, this, [this, from]() {
        if (m_earcons) m_earcons->help();
        openHelp(helpPageFor(from));
    });
    connect(menu, &AACMenuScreen::placeChosen, this, [this](AACMenuScreen::Place place) {
        switch (place) {
        case AACMenuScreen::Place::AACSettings:    leaveMenuFor(Screen_Settings); break;
        case AACMenuScreen::Place::SpeechSettings: leaveMenuFor(Screen_SpeechSettings); break;
        case AACMenuScreen::Place::AppSettings:    leaveMenuFor(Screen_AppSettings); break;
        case AACMenuScreen::Place::FindServers:    leaveMenuFor(Screen_AACServerDiscovery); break;
        }
    });
    openOnTop(menu);
}

AACHelpPage AACMainWindow::helpPageFor(QWidget* screen) const
{
    const auto keysPage = [](const QString& help) {
        //: A key that opens help about the function keys and other keys of a real keyboard
        const QString name = tr("Keyboard keys");
        return AACHelpPage{name, help, name};
    };
    AACHelpPage page{screen->accessibleName(), helpForScreen(screen, false)};
    if (const auto* base = qobject_cast<AACScreenBase*>(screen); base && !base->keyboardHelp().isEmpty())
        page.more << keysPage(base->keyboardHelp());
    // The AAC keyboard has no Menu key, so its help is with the screens that open it
    if (screen == m_inChannelScreen || screen == m_aacMainScreen)
        page.more << AACHelpPage{tr("AAC keyboard"), AACKeyboardScreen::messageHelp(), tr("Help with the AAC keyboard"),
                                 {keysPage(AACKeyboardScreen::keyboardHelp())}};
    return page;
}

void AACMainWindow::openHelp(const AACHelpPage& page)
{
    auto* help = new AACHelpScreen(page, m_aac, this);
    connect(help, &AACHelpScreen::pageChosen, this, &AACMainWindow::openHelp);
    openOnTop(help);
}

void AACMainWindow::leaveMenuFor(ScreenId id)
{
    if (id == Screen_Settings)
        m_settingsScreen->showList();
    if (id == Screen_SpeechSettings)
        m_speechSettingsScreen->showList();
    if (id == Screen_AACServerDiscovery) {
        m_AACServerDiscoveryScreen->showMethods();
        m_backFromConnect = id;
        stopReconnecting(); // as in showScreen()
    }
    showScreen(id); // under the menu, so Back in the settings goes to where the menu was opened
    if (m_earcons) m_earcons->navForward();
    while (!m_onTop.isEmpty())
        giveBack(m_onTop.first().screen);
}

// The message is kept
void AACMainWindow::backFromMessage()
{
    if (m_backend->currentChannelId() > 0)
        showScreen(Screen_InChannel);
    else // they have been disconnected since
        showScreen(Screen_AACServerDiscovery);
}

void AACMainWindow::backFromSettings()
{
    if (m_earcons) m_earcons->navBack();
    showScreen(m_beforeSettings.isEmpty() ? Screen_Connect : m_beforeSettings.last());
}

void AACMainWindow::showScreen(ScreenId id)
{
    // The hub is only for the first run. After that, finding servers is where they start.
    if (id == Screen_ConnectionHub && m_aac->hasConnected())
        id = Screen_AACServerDiscovery;

    if (id != Screen_AACKeyboard && id != Screen_AACSymbolGrid)
        leaveTyping();
    rememberBeforeSettings(id);
    QWidget* screen = m_stack->widget(static_cast<int>(id));

    // Somebody who is saving a recording is not taken away from it, such as when they are
    // moved out of the channel. They get this screen when they go back.
    if (!m_onTop.isEmpty() && !(m_typingIn && (id == Screen_AACKeyboard || id == Screen_AACSymbolGrid))) {
        m_onTop.first().under = screen;
        return;
    }

    if (id == Screen_ConnectionHub || id == Screen_AACServerDiscovery) {
        m_backFromConnect = id;
        stopReconnecting(); // they are choosing another server
    }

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

    // The keyboard goes on after the symbols, in the same message
    if (id == Screen_AACKeyboard && !m_typingIn && m_aacMainScreen)
        m_aacMainScreen->useWaitingSymbols(true);

    if (id == Screen_Connect)
        tellConnectScreenChannel();
    m_stack->setCurrentWidget(screen);
    giveControlsToFocus(screen);

    if (auto* base = qobject_cast<AACScreenBase*>(screen)) {
        connect(base, &AACScreenBase::requestTitleChange,
                m_titleBar, &AACTitleBar::setTitle,
                Qt::UniqueConnection);
        base->emitInitialTitle();
    }

    applyInitialFocus(id);
    if (!m_waitingLink.isEmpty())
        QTimer::singleShot(0, this, &AACMainWindow::openWaitingLink); // setup may be finished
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
    if (screen == m_aacKeyboardScreen)
        m_aac->focusManager()->startAt(screen, m_aacKeyboardScreen->startingKey());
    m_aac->focusManager()->enterScreen(screen);
}

void AACMainWindow::applyInitialFocus(ScreenId id)
{
    Q_UNUSED(id);

    // The screen made itself the active one when it opened, see AACScreenBase
    if (currentAACScreen()) {
if (m_skipNextContextualHelp) {
    m_skipNextContextualHelp = false;
    return;
}
        if (m_earcons)
            m_earcons->focusInit();

AACModeFlags modes = m_aac->modes();
// If a control got AAC focus, its help has already been spoken
if (modes.helpMode && !m_aac->focusManager()->current()) {
    speakContextualHelp(QString(), true);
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
    // A recording that was not saved is kept
    m_backend->stopChannelAudio();
    m_aac->recorder()->finish();
    m_backend->shutdown();
    QMainWindow::closeEvent(event);
}
// When F10 is let go, Windows opens the menu of the window. Nobody is told, and the next keys
// go to that menu, so Shift+F10 would seem to stop the app.
bool AACMainWindow::nativeEvent(const QByteArray& type, void* message, qintptr* result)
{
#ifdef Q_OS_WIN
    const MSG* msg = static_cast<MSG*>(message);
    // Windows takes Shift+F10 as asking for a context menu, so Qt never tells anybody about the
    // key. In a channel it says the transmit status instead.
    if (msg->message == WM_SYSKEYDOWN && msg->wParam == VK_F10
        && m_stack->currentWidget() == m_inChannelScreen
        && GetKeyState(VK_SHIFT) < 0 && GetKeyState(VK_CONTROL) >= 0 && GetKeyState(VK_MENU) >= 0) {
        const bool held = msg->lParam & (1 << 30);
        QKeyEvent press(QEvent::KeyPress, Qt::Key_F10, Qt::ShiftModifier, QString(), held);
        QCoreApplication::sendEvent(this, &press);
        *result = 0;
        return true;
    }
    if (msg->message == WM_SYSKEYUP && msg->wParam == VK_F10) {
        *result = 0;
        return true;
    }
#endif
    return QMainWindow::nativeEvent(type, message, result);
}

// The one from last time starts in the first channel. Any sooner, and it would say "Transmit on"
// before there is anybody to hear them, or that the microphone does not work before it is open.
void AACMainWindow::useSavedTransmitMode()
{
    if (std::exchange(m_transmitModeUsed, true))
        return;
    const auto mode = static_cast<BackendAdapter::AACTransmitMode>(m_aac->modes().transmitMode);
    if (mode != m_backend->transmitMode())
        m_backend->setTransmitMode(mode);
}

void AACMainWindow::keyPressEvent(QKeyEvent* e)
{
    const AACModeFlags modes = m_aac->modes();

    //
    // Helper: Navigation speech (in fatigue mode only with a screen reader)
    //
    auto speakNav = [&](const QString& text) {
        if (m_aac && m_aac->speechEngine() && m_aac->saysNotices()) {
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
            m_aac->feedbackEngine()->hapticMove();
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
        else if (m_aac->speechEngine()) // or F8 would seem to do nothing
            m_aac->speechEngine()->speakNotification(tr("You are not in a channel."));
        return;
    }

    // Shift, Control and Alt on their own close nothing. Shift comes before Shift+F12, and
    // Control is how many people quieten a screen reader.
    if (e->key() == Qt::Key_Shift || e->key() == Qt::Key_Control || e->key() == Qt::Key_Alt
        || e->key() == Qt::Key_AltGr || e->key() == Qt::Key_Meta)
        return;

    // Help comes before the panels, so that they have help too
    //
    // ────────────────────────────────────────────────
    //  CONTEXTUAL HELP (Shift + F12)
    // ────────────────────────────────────────────────
    //
    if (e->key() == Qt::Key_F12 && (e->modifiers() & Qt::ShiftModifier)) {
        if (m_earcons) m_earcons->navForward();
        hapticNav();
        speakContextualHelp();
        return;
    }

    // Before the panels too, so an open one is still there if they come back without switching
    if (e->key() == Qt::Key_F9 && e->modifiers() == Qt::ShiftModifier
        && (m_stack->currentWidget() == m_inChannelScreen || m_stack->currentWidget() == m_channelListScreen)) {
        if (!e->isAutoRepeat()) {
            hapticNav();
            showAccounts();
        }
        return;
    }

    // Who is here, who is speaking and so on. These leave an open panel alone too.
    if (e->modifiers() == Qt::ShiftModifier && m_stack->currentWidget() == m_inChannelScreen) {
        if (e->isAutoRepeat() && e->key() >= Qt::Key_F1 && e->key() <= Qt::Key_F12)
            return;
        if (m_inChannelScreen->speakStatus(e->key())) {
            hapticNav();
            return;
        }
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
        if (e->isAutoRepeat()) // holding it goes back once, not through every screen
            return;
        QWidget* now = m_stack->currentWidget();
        if (m_typingIn) {
            finishTyping();
            hapticNav();
            return;
        }
        if (!m_onTop.isEmpty()) {
            if (m_earcons) m_earcons->navBack();
            hapticNav();
            m_onTop.last().screen->close();
            return;
        }
        if (now == m_aacSymbolGridScreen && m_aacSymbolGridScreen->goBack())
            ; // from a topic to the topics
        else if (now == m_aacSymbolGridScreen)
            showScreen(Screen_AACMain);
        else if (now == m_aacMainScreen && m_aacMainScreen->goBack())
            ; // from the history to the message
        else if (now == m_aacKeyboardScreen || now == m_aacMainScreen)
            backFromMessage();
        else if (auto* screen = qobject_cast<AACScreenBase*>(now); !screen || !screen->goBack())
            return; // nothing to go back to, or a channel, which is only left on purpose
        if (m_earcons) m_earcons->navBack();
        hapticNav();
        speakNav(tr("Back"));
        return;
    }

    //
    // ────────────────────────────────────────────────
    //  AAC SETTINGS CLUSTER (F1–F3)
    // ────────────────────────────────────────────────
    //
    // From the menu, these go where they say at once
    if (!m_onTop.isEmpty() && qobject_cast<AACMenuScreen*>(m_onTop.first().screen)) {
        const auto go = [&](ScreenId id, const QString& name) {
            hapticNav();
            leaveMenuFor(id);
            speakNav(name);
        };
        switch (e->key()) {
        case Qt::Key_F1:  go(Screen_Settings, tr("AAC settings")); return;
        case Qt::Key_F2:  go(Screen_SpeechSettings, tr("Speech settings")); return;
        case Qt::Key_F3:  go(Screen_AppSettings, tr("App settings")); return;
        case Qt::Key_F12: go(Screen_AACServerDiscovery, tr("Server discovery")); return;
        default: break;
        }
    }

    if (e->key() == Qt::Key_F1) {
        if (m_earcons) m_earcons->navForward();
        hapticNav();
        m_settingsScreen->showList();
        showScreen(Screen_Settings);
        speakNav(tr("AAC settings"));
        return;
    }

    if (e->key() == Qt::Key_F2) {
        if (m_earcons) m_earcons->navForward();
        hapticNav();
        m_speechSettingsScreen->showList();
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

    // Control+Tab and Control+Shift+Tab: another way of connecting
    if ((e->key() == Qt::Key_Tab || e->key() == Qt::Key_Backtab)
        && (e->modifiers() & Qt::ControlModifier)
        && m_stack->currentWidget() == m_ConnectScreen) {
        if (e->isAutoRepeat())
            return;
        if (e->key() == Qt::Key_Backtab || (e->modifiers() & Qt::ShiftModifier))
            emit m_ConnectScreen->cyclePrevMode();
        else
            emit m_ConnectScreen->cycleNextMode();
        return;
    }

    if (e->key() == Qt::Key_F5) {
        // "Press F5 to try connecting again"
        if (m_stack->currentWidget() == m_ConnectScreen) {
            if (!e->isAutoRepeat()) {
                hapticActivate();
                reconnect();
            }
            return;
        }
        if (m_stack->currentWidget() == m_channelListScreen) {
            if (!e->isAutoRepeat()) {
                hapticActivate();
                m_channelListScreen->refresh();
            }
            return;
        }
        if (m_stack->currentWidget() == m_qrScannerScreen) {
            if (!e->isAutoRepeat()) {
                hapticActivate();
                m_qrScannerScreen->scanAgain();
            }
            return;
        }
        if (symbolGridShown() && isCommunicationContext()) {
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

    // F6 and F7 are for the message, and not for a name being written
    if (m_typingIn && e->key() == Qt::Key_F6) {
        sayTyping();
        return;
    }
    if (m_typingIn && e->key() == Qt::Key_F7) {
        m_typingIn->selectAll();
        m_typingIn->deleteLeft();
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
        m_AACServerDiscoveryScreen->showMethods();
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
QString AACMainWindow::helpForScreen(QWidget* screen, bool arrived) const
{
    const bool brief = !arrived && m_aac->modes().fatigueMode;
    const auto* base = qobject_cast<AACScreenBase*>(screen);
    const auto* adapter = dynamic_cast<AACScreenAdapter*>(screen);
    QString about;
    if (!arrived && base)
        about = brief ? base->shortHelp() : base->contextualHelp();
    if (about.isEmpty() && adapter)
        about = adapter->screenLevelHelp();
    if (about.isEmpty())
        about = m_helpRegistry.value(static_cast<ScreenId>(m_stack->indexOf(screen))).screenHelp;
    if (brief && about.isEmpty() && base)
        about = base->contextualHelp(); // it has nothing shorter
    // The help is about everything the screen can do. In Ultra-Minimal Mode, not all of it is there.
    for (const AACKeyButton* more : screen->findChildren<AACKeyButton*>("moreKey"))
        if (!arrived && !about.isEmpty() && more->isVisibleTo(screen)
            && !more->property("aacMoreOpen").toBool()) {
            about += QLatin1Char(' ') + tr("If something is not on the screen, choose More.");
            break;
        }
    return about;
}

void AACMainWindow::speakContextualHelp(const QString& name, bool arrived)
{
    if (!m_aac || !m_aac->speechEngine())
        return;

    // In fatigue mode help is only said when they ask for it
    const bool quiet = arrived && m_aac->modes().fatigueMode;
    // Then it is short: what the control does, or else what the screen is for
    const bool brief = !arrived && m_aac->modes().fatigueMode;

    // The keyboard is not an AACScreenAdapter, so its help is found here
    const bool onKeyboard = m_aacKeyboardScreen && m_stack->currentWidget() == m_aacKeyboardScreen;
    QString keyboardHelp;
    if (onKeyboard) {
        const QWidget* key = m_aac->focusManager()->current();
        const QString keyId = key ? key->objectName() : QString();
        keyboardHelp = m_helpRegistry[Screen_AACKeyboard].elementHelp.value(keyId);
        if (brief) {
            if (keyboardHelp.isEmpty() || keyId.startsWith(QLatin1String("key_")))
                keyboardHelp = m_helpRegistry[Screen_AACKeyboard].screenHelp;
        } else if (!arrived) {
            // They asked, so say what this key does and then how the keyboard works
            if (!keyboardHelp.isEmpty())
                keyboardHelp += QLatin1Char(' ');
            keyboardHelp += m_aacKeyboardScreen->contextualHelp();
        } else if (keyboardHelp.isEmpty() || keyId.startsWith(QLatin1String("key_"))) {
            // The keys for writing stay quiet when they are reached, or nobody could write
            if (!name.isEmpty())
                m_aac->speechEngine()->speakHelp(name, false);
            return;
        }
    }

    // Optional: help earcon
    if (m_earcons)
        m_earcons->help();

    // Optional: help haptic
    if (m_aac->feedbackEngine())
        m_aac->feedbackEngine()->hapticSoft();

    if (onKeyboard) {
        if (!name.isEmpty())
            keyboardHelp = name + QStringLiteral(". ") + keyboardHelp;
        if (!quiet && arrived)
            m_aac->speechEngine()->speakHelp(keyboardHelp, false);
        else if (!quiet)
            m_aac->speechEngine()->speakAtOnce(keyboardHelp);
        return;
    }

    auto* screen = currentAACScreen();
    if (!screen) {
        const QString words = name.isEmpty() ? tr("Help not available for this screen.") : name;
        if (arrived)
            m_aac->speechEngine()->speakHelp(words, false);
        else
            m_aac->speechEngine()->speakAtOnce(words);
        return;
    }

    ScreenId id = static_cast<ScreenId>(m_stack->currentIndex());

    QString focusId;
    if (QWidget* f = m_aac->focusManager()->current())
        focusId = f->objectName();

    // The control: the screen's own words, or else the registry's
    QString text = screen->contextualHelpForElement(focusId);
    if (text.isEmpty())
        text = m_helpRegistry[id].elementHelp.value(focusId);

    // The screen: all of its help if they asked, or something short when they have just arrived,
    // because in Help Mode it is heard at every control
    QString about = helpForScreen(m_stack->currentWidget(), arrived);
    if (const auto* base = qobject_cast<AACScreenBase*>(m_stack->currentWidget());
        base && !arrived && !brief && !base->keyboardHelp().isEmpty())
        about += QLatin1Char(' ') + base->keyboardHelp();
    if (brief && !text.isEmpty())
        about.clear();

    if (arrived) {
        if (text.isEmpty())
            text = about;
        if (!name.isEmpty())
            text = text.isEmpty() ? name : name + QStringLiteral(". ") + text;
        if (text.isEmpty())
            return;
    } else {
        if (about.isEmpty() && text.isEmpty())
            about = tr("Help not available for this screen.");
        if (!text.isEmpty() && !about.isEmpty())
            text += QLatin1Char(' ');
        text += about;
    }

    // Suppress prediction speech
    m_aac->predictionEngine()->suspendForNavigation();

    if (!quiet && arrived)
        m_aac->speechEngine()->speakHelp(text, false);
    else if (!quiet)
        m_aac->speechEngine()->speakAtOnce(text);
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
            //: %1 is a person
            ? tr("%1 has left. Your message was not sent, and is still in the message box.").arg(msg.toUsername)
            : tr("Not sent. Your message is still in the message box."), true);
        return false;
    }
    // Back to where the person chose to write
    if (m_backend->currentChannelId() > 0)
        showScreen(Screen_InChannel);
    // After the screen, so the two sounds are heard one after the other
    if (m_earcons) m_earcons->messageSent();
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

    // The log, history and recorder get it when the server sends it back to everybody in the channel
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
// Always on the person's own device. Into the channel too, if they have chosen that.
void AACMainWindow::onSpeakMessage(const AACMessage& msg)
{
    if (!m_aac || !m_aac->speechEngine())
        return;

    // A private message must not be heard by everybody
    QString why;
    const bool wanted = m_aac->modes().speakIntoChannel && !msg.isPrivate && m_backend->currentChannelId() > 0;
    const bool intoChannel = wanted && m_backend->canSpeakIntoChannel(&why);

    // Said together, because another message would cut this one off
    m_aac->speechEngine()->speakNotification(
        //: %1 is the message. %2 is a sentence that says why nobody else heard it.
        wanted && !intoChannel ? tr("%1. Nobody else heard this. %2").arg(msg.text, why) : msg.text,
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

    if (!intoChannel) {
        recordSpokenMessage(msg, false);
        return;
    }
    const int channel = m_backend->currentChannelId();
    m_aac->speechEngine()->makeSoundOf(msg.text, [this, msg, channel](const QByteArray& pcm, int rate, int channels) {
        // Not if the person has gone to another channel in the meantime
        QString problem = tr("You are not in that channel any more.");
        const bool heard = m_backend->currentChannelId() == channel
            && m_backend->speakIntoChannel(pcm, rate, channels, &problem);
        recordSpokenMessage(msg, heard);
        if (!heard) {
            if (m_earcons) m_earcons->error();
            //: %1 is a sentence that says why
            m_aacMainScreen->tell(tr("Nobody else heard your message. %1").arg(problem), true);
        }
    });
}

void AACMainWindow::recordSpokenMessage(const AACMessage& msg, bool heardInChannel)
{
    if (m_aac->recorder())
        m_aac->recorder()->recordAACMessageSpoken(msg, QString::number(m_backend->currentChannelId()),
                                                  m_backend->selfNickname(), QString(), false, heardInChannel);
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

    const QString me; // nobody else has an empty name
    if (ev.state != SelfVoiceState::Transmitting) {
        m_talking.remove(me);
    } else if (!m_talking.contains(me) && !m_backend->isSpeakingIntoChannel()) { // that is listed as a message
        m_talking.insert(me);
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

    if (ev.state != OtherUserVoiceState::Speaking) {
        m_talking.remove(ev.username);
    } else if (!m_talking.contains(ev.username)) {
        m_talking.insert(ev.username);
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
        m_aac->recorder()->recordChannelJoin(ch, m_backend->channelName(ev.channelId));
    else if (ev.type == ChannelEventType::Left)
        m_aac->recorder()->recordChannelLeave(ch, m_backend->channelName(ev.channelId));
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
        m_aac->recorder()->recordSystemNotification(tr("Connecting..."));
        break;

    case BackendAdapter::ConnectionState::Connected:
        m_aac->recorder()->recordSystemNotification(tr("Connection restored"));
        break;

    case BackendAdapter::ConnectionState::Disconnected:
        m_aac->recorder()->recordSystemNotification(tr("Connection lost"));
        break;

    case BackendAdapter::ConnectionState::Error:
        m_aac->recorder()->recordSystemNotification(tr("Connection failed"));
        break;

    default:
        break;
    }
}
void AACMainWindow::onTransmitStateChanged(bool enabled)
{
    if (enabled && m_aac && m_aac->speechEngine())
        m_aac->speechEngine()->hidePrivateMessages();

    if (!m_aac || !m_aac->recorder())
        return;

    QString ch = QString::number(m_backend->currentChannelId());

    if (enabled)
        m_aac->recorder()->recordTransmitOn(ch);
    else
        m_aac->recorder()->recordTransmitOff(ch);
}
