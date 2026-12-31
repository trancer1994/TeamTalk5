#include "AACFramework.h"
#include "AACFocusManager.h"
#include "AACInputController.h"
#include "AACKeyButton.h"
#include "AACComboBox.h"
#include "AACSlider.h"
#include "AACElementRegistry.h"
#include "AACEarconRouter.h"
#include "AACScreenBase.h"
#include "AACAudioEngine.h"
#include "AACMessageHistoryEvent.h"
#include "AACPredictionEngine.h"
#include "AACConversationRecorder.h"
#include "AACKeyboardLanguages.h"

#include <QRegularExpression>
#include <QSettings>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTimer>
#include <QAccessible>
#include <QtGlobal>
#include <QPainter>
#include <QPen>
#include <QEnterEvent>
#include <QMouseEvent>
#include <QWidget>
#include <QLayout>
#include <QStyle>
#include <QLabel>
#include <QFont>
#include <QApplication>
#include <QStyleHints>
#include <QScreen>
#include <QSet>
#include <QMap>
#include <QtMath>
#include <algorithm>
#include <atomic>
#include <mutex>
#include <thread>
#include <vector>

#include "AACVocabularyManager.h"
#if defined(Q_OS_IOS)
#import <UIKit/UIKit.h> // also for VoiceOver and Switch Control
namespace HapticBackend_iOS { bool perform(int strength); } // haptics_ios.mm
#elif defined(Q_OS_MACOS)
namespace HapticBackend_macOS { bool perform(int strength); } // haptics_macos.mm
#elif defined(Q_OS_ANDROID)
#include "haptics_android.cpp"
#elif defined(Q_OS_WIN)
#include "haptics_windows.cpp"
#include "SipPuffQtDevice.h"
#elif defined(Q_OS_LINUX)
namespace HapticBackend_Linux { bool perform(int strength); } // haptics_linux.cpp
#endif

#if defined(Q_OS_WIN)
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <propsys.h>
#include <functiondiscoverykeys_devpkey.h>
#include <wrl/client.h>
#else
#include <QAudioFormat>
#include <QAudioSink>
#include <QBuffer>
#include <QTextToSpeech>
#include <QVoice>
#endif

AACAccessibilityManager* AACAccessibilityManager::s_instance = nullptr;

AACAccessibilityManager::AACAccessibilityManager(QObject* parent)
    : QObject(parent)
{
    s_instance = this;

    m_registry = new AACElementRegistry(this);
    m_focusManager = new AACFocusManager(this);

    m_storage = std::make_unique<AACStorage>();

    m_layoutEngine      = new AACLayoutEngine(this, this);
    m_feedbackEngine    = new AACFeedbackEngine(this, this);
    m_earcons           = new AACEarconRouter(this, this);
    m_speechEngine      = new AACSpeechEngine(this, this);
    m_history           = new AACMessageHistory(this, this);
    m_vocabularyManager = new AACVocabularyManager(this);
    m_vocabularyManager->initialize();

    m_predictionEngine  = new AACPredictionEngine(this, this);
    loadLearnedWords();
m_audioEngine = new AACAudioEngine(this);
    m_recorder = new AACConversationRecorder(this, this);

    // Uses the focus manager and speech, so it comes after them
    m_inputController = new AACInputController(this, this);

    connect(m_speechEngine, &AACSpeechEngine::speechStarted,
            this, &AACAccessibilityManager::speechStarted);
    connect(m_speechEngine, &AACSpeechEngine::speechFinished,
            this, &AACAccessibilityManager::speechFinished);

    connect(m_focusManager, &AACFocusManager::controlReached, this, [this](QWidget* control) {
        const AACElementMetadata md = m_registry->metadata(control);
        const bool quiet = m_modes.fatigueMode && md.suppressInFatigue;
        QString name = m_registry->nameOf(control);
        // A slider or list says what it is set to
        const QString value = control->property("aacValue").toString();
        if (!name.isEmpty() && !value.isEmpty())
            //: The name of a control and what it is set to, such as "Sound volume, Loud"
            name = tr("%1, %2").arg(name, value);
        // A switch keeps its name, so it also has to say whether it is on
        if (!name.isEmpty() && control->property("aacToggle").toBool())
            //: The name of a setting that is turned on, such as "Dwell, on"
            name = control->property("aacOn").toBool() ? tr("%1, on").arg(name) : /*: The name of a setting that is turned off, such as "Dwell, off" */ tr("%1, off").arg(name);
        // The keys that write are silent, except for somebody who has asked to hear a password
        const bool password = m_passwordSaid && control->property("aacWrites").toBool();
        if (password) {
            if (const QAccessibleInterface* key = QAccessible::queryAccessibleInterface(control))
                name = AACFocusManager::spokenCharacter(key->text(QAccessible::Name));
        }
        m_speechEngine->speakFocusName(quiet ? QString() : name, password);
    });

    connect(m_history, &AACMessageHistory::historyChanged,
            this, [this](const QList<AACMessageEvent>& events) {
                QStringList texts;
                for (const AACMessageEvent& ev : events)
                    texts << ev.text;
                emit historyChanged(texts);
            });

    connect(this, &AACAccessibilityManager::speechConfigChanged,
            m_speechEngine, &AACSpeechEngine::applyConfig);

    connect(m_vocabularyManager, &AACVocabularyManager::vocabularyChanged,
            this, &AACAccessibilityManager::boostPredictionVocabulary);

    //
    // Only this — load profile + modes
    //
    loadProfile();
}

int AACAccessibilityManager::userVolume(const QString& userId) const
{
    auto it = m_userVolumes.constFind(userId);
    if (it == m_userVolumes.constEnd())
        return -1; // means "no stored volume"
    return it.value();
}
AACAccessibilityManager::~AACAccessibilityManager()
{
    if (m_keepLearned && m_keepLearned->isActive())
        saveLearnedWords();

#if defined(Q_OS_IOS)
    if (m_voiceOverObserver)
        [[NSNotificationCenter defaultCenter] removeObserver:m_voiceOverObserver];

    if (m_switchControlObserver)
        [[NSNotificationCenter defaultCenter] removeObserver:m_switchControlObserver];
#endif
}

void AACAccessibilityManager::loadProfile()
{
    QSettings s;

    // Setup
    m_setUp              = s.value("aac/configured", false).toBool();
    m_setup.commMethod   = static_cast<CommMethod>(s.value("aac/commMethod", 0).toInt());
    const int switches = s.value("aac/switchMethod", 0).toInt();
    m_setup.switchMethod = switches < 0 || switches > int(SwitchActivationMethod::PuffOnly)
        ? SwitchActivationMethod::AutoScan : static_cast<SwitchActivationMethod>(switches);
    if (symbolGridShown())
        m_setup.typingMethod = static_cast<TypingMethod>(s.value("aac/typingMethod", 0).toInt());
    m_setup.vocabId      = s.value("aac/vocabId", "core").toString();

    // Modes
    m_modes.largeTargets      = s.value("aac/modes/largeTargets", false).toBool();
    m_modes.dwell             = s.value("aac/modes/dwell", false).toBool();
    m_modes.scanning          = s.value("aac/modes/scanning", false).toBool();
    m_modes.auditoryFeedback  = s.value("aac/modes/auditoryFeedback", true).toBool();
    m_modes.hapticFeedback    = s.value("aac/modes/hapticFeedback", false).toBool();
    m_modes.vibrateOnScanStep = s.value("aac/modes/vibrateOnScanStep", true).toBool();
    m_modes.deepWells         = s.value("aac/modes/deepWells", false).toBool();
    m_modes.oneHandLayout     = s.value("aac/modes/oneHandLayout", false).toBool();
    m_modes.oneHandSide       = qBound(0, s.value("aac/modes/oneHandSide", AACModeFlags::OneHandLeft).toInt(),
                                       AACModeFlags::OneHandRight);
    m_modes.ultraMinimal      = s.value("aac/modes/ultraMinimal", false).toBool();
    m_modes.predictiveStrip   = s.value("aac/modes/predictiveStrip", false).toBool();
    m_modes.highContrast      = s.value("aac/modes/highContrast", false).toBool();
    m_modes.fatigueMode       = s.value("aac/modes/fatigueMode", false).toBool();
    m_modes.coreSymbolsFirst  = s.value("aac/modes/coreSymbolsFirst", false).toBool();
    m_modes.curatedStripDwell = s.value("aac/modes/curatedStripDwell", false).toBool();
    m_modes.visualPulses      = s.value("aac/modes/visualPulses", true).toBool();
    m_modes.talkBackMode      = s.value("aac/modes/talkBackMode", false).toBool();
    m_modes.globalFeedback    = s.value("aac/modes/globalFeedback", false).toBool();
    m_modes.helpMode          = s.value("aac/modes/helpMode", false).toBool();
    m_setup.helpMode          = m_modes.helpMode;

    // The rest of the settings screen
    m_modes.stepScanning = s.value("aac/modes/stepScanning", m_modes.stepScanning).toBool();
    m_modes.reduceScanningSoundIntensity = s.value("aac/modes/reduceScanningSoundIntensity", m_modes.reduceScanningSoundIntensity).toBool();
    m_modes.autoReconnect = s.value("aac/modes/autoReconnect", m_modes.autoReconnect).toBool();
    m_modes.speakIncomingMessages = s.value("aac/modes/speakIncomingMessages", m_modes.speakIncomingMessages).toBool();
    m_modes.speakIntoChannel = s.value("aac/modes/speakIntoChannel", m_modes.speakIntoChannel).toBool();
    m_modes.alwaysAACKeyboard = s.value("aac/modes/alwaysAACKeyboard", m_modes.alwaysAACKeyboard).toBool();
    m_modes.useEarpiece = s.value("aac/modes/useEarpiece", m_modes.useEarpiece).toBool();
    m_modes.keyboardLanguage = s.value("aac/modes/keyboardLanguage").toString();
    AACKeyboardLanguages::choose(m_modes.keyboardLanguage);
    if (m_speechEngine)
        m_speechEngine->keyboardLanguageChanged();
    m_modes.transmitMode = s.value("aac/modes/transmitMode", 0).toInt();
    if (m_modes.transmitMode < 0 || m_modes.transmitMode >= AACModeFlags::TransmitModes)
        m_modes.transmitMode = 0; // the one that does not turn the microphone on
    m_modes.autoScanSpeed = s.value("aac/modes/autoScanSpeed", m_modes.autoScanSpeed).toInt();
    m_modes.stepScanSpeed = s.value("aac/modes/stepScanSpeed", m_modes.stepScanSpeed).toInt();
    m_modes.repeatWhileHeld = s.value("aac/modes/repeatWhileHeld", m_modes.repeatWhileHeld).toBool();
    m_modes.holdToChoose = s.value("aac/modes/holdToChoose", m_modes.holdToChoose).toBool();
    m_modes.holdToChooseMs = qBound(500, s.value("aac/modes/holdToChooseMs", m_modes.holdToChooseMs).toInt(), 3000);
    m_modes.sipThreshold = s.value("aac/modes/sipThreshold", m_modes.sipThreshold).toInt();
    m_modes.puffThreshold = s.value("aac/modes/puffThreshold", m_modes.puffThreshold).toInt();
    m_modes.sipPuffSensitivity = s.value("aac/modes/sipPuffSensitivity", m_modes.sipPuffSensitivity).toInt();
    m_modes.sipPuffHoldBehaviour = s.value("aac/modes/sipPuffHoldBehaviour", m_modes.sipPuffHoldBehaviour).toInt();
    m_modes.dualSwitchAssignment = s.value("aac/modes/dualSwitchAssignment", m_modes.dualSwitchAssignment).toInt();
    m_modes.moveSwitchKey = s.value("aac/modes/moveSwitchKey", 0).toInt();
    m_modes.chooseSwitchKey = s.value("aac/modes/chooseSwitchKey", 0).toInt();
    m_modes.keylessSwitchMoves = s.value("aac/modes/keylessSwitchMoves", false).toBool();
    m_modes.breaths.swapped = s.value("aac/modes/swapSipAndPuff", false).toBool();
    m_modes.breaths.takeStrings(s.value("aac/modes/breathButtons").toStringList());
    m_modes.sipPuffMapping = static_cast<SipPuffMapping>(
        s.value("aac/modes/sipPuffMapping", static_cast<int>(m_modes.sipPuffMapping)).toInt());

    if (m_setUp)
        applySetup();

    // Timing
    m_modes.dwellTimeMs       = s.value("aac/modes/dwellTimeMs", 800).toInt();
    m_modes.scanningSpeedMs   = AACModeFlags::scanStepMs(m_modes.autoScanSpeed);
    m_modes.touchHoldDelayMs  = qBound(0, s.value("aac/modes/touchHoldDelayMs", 0).toInt(), 2000);

    // How loud and how high the earcons are
    m_modes.earconVolume = qBound(0, s.value("aac/modes/earconVolume", AACModeFlags::EarconNormal).toInt(),
                                  AACModeFlags::EarconSteps - 1);
    m_modes.earconPitch  = qBound(0, s.value("aac/modes/earconPitch", AACModeFlags::EarconNormal).toInt(),
                                  AACModeFlags::EarconSteps - 1);
    m_modes.sipPuffTransport =
        static_cast<SipPuffTransport>(
            s.value("aac/modes/sipPuffTransport",
                    static_cast<int>(SipPuffTransport::None)).toInt());

    // Speak as you type
    const auto typingMode = [&s](const char* key, AACSpeechConfig::SpeakAsYouTypeMode standard) {
        const int mode = s.value(key, int(standard)).toInt();
        return mode < AACSpeechConfig::SpeakNone || mode > AACSpeechConfig::SpeakPhrases
            ? standard : static_cast<AACSpeechConfig::SpeakAsYouTypeMode>(mode);
    };
    m_speechConfig.speakAsYouTypeMode = typingMode("aac/speech/speakAsYouType", AACSpeechConfig::SpeakNone);
    m_lastSpeakAsYouType = typingMode("aac/speech/lastSpeakAsYouType", AACSpeechConfig::SpeakLetters);

m_userProfile.nickname = s.value("aac/profile/nickname", "").toString();
m_userProfile.theme    = s.value("aac/profile/theme", 0).toInt();
m_userProfile.language = s.value("aac/profile/languageCode").toString();
    m_lastHost     = s.value("aac/connection/host", "").toString();
    m_hasConnected = s.value("aac/connection/hasConnected", !m_lastHost.isEmpty()).toBool();
    m_lastPort     = s.value("aac/connection/port", 0).toUInt();
    m_lastUsername = s.value("aac/connection/username", "").toString();
    m_lastPassword = s.value("aac/connection/password", "").toString();
    m_lastRoute.udpPort   = s.value("aac/connection/udpPort", 0).toInt();
    m_lastRoute.encrypted = s.value("aac/connection/encrypted", false).toBool();
    m_lastRoute.certificates = {s.value("aac/connection/authority").toString(),
                                s.value("aac/connection/clientCertificate").toString(),
                                s.value("aac/connection/clientKey").toString(),
                                s.value("aac/connection/checkServer", false).toBool()};

    setGlobalListeningVolume(s.value("aac/volume/listening", int(NormalVolume)).toInt());
    const QVariantMap people = s.value("aac/volume/people").toMap();
    for (auto it = people.begin(); it != people.end(); ++it)
        setUserVolume(it.key(), it.value().toInt());
}

void AACAccessibilityManager::forgetLastServer(const QString& host, quint16 port, const QString& username)
{
    m_forgottenServer = LastServer(); // only the last one removed can be put back
    if (m_lastHost.isEmpty() || m_lastPort != port || m_lastHost.compare(host, Qt::CaseInsensitive) != 0
        || m_lastUsername != username)
        return;
    m_forgottenServer = {m_lastHost, m_lastPort, m_lastUsername, m_lastPassword, m_lastRoute};
    m_lastHost.clear();
    m_lastPort = 0;
    m_lastUsername.clear();
    m_lastPassword.clear();
    m_lastRoute = ServerRoute();
    saveProfile();
}

void AACAccessibilityManager::restoreLastServer()
{
    const LastServer server = m_forgottenServer;
    m_forgottenServer = LastServer();
    if (server.host.isEmpty() || !m_lastHost.isEmpty()) // or they have logged in to one since
        return;
    m_lastHost = server.host;
    m_lastPort = server.port;
    m_lastUsername = server.username;
    m_lastPassword = server.password;
    m_lastRoute = server.route;
    saveProfile();
}

// High contrast has its own colours, in aac-highcontrast.qss, so it wins while it is on
void AACAccessibilityManager::applyTheme()
{
    const Qt::ColorScheme scheme = m_userProfile.theme == 1 ? Qt::ColorScheme::Light
                                 : m_userProfile.theme == 2 ? Qt::ColorScheme::Dark
                                                            : Qt::ColorScheme::Unknown; // the computer's
    // The look Windows 10 gets has no dark colours. Asked before high contrast is on, because
    // the stylesheet hides the name.
    static const bool lightOnly =
        QApplication::style()->name().compare(QLatin1String("windowsvista"), Qt::CaseInsensitive) == 0;
    static bool changed = false;
    if (lightOnly && !changed && scheme == Qt::ColorScheme::Dark) {
        QApplication::setStyle(QStringLiteral("Fusion"));
        changed = true;
    }
    QGuiApplication::styleHints()->setColorScheme(scheme);
}

void AACAccessibilityManager::saveProfile()
{
    QSettings s;
    const AACModeFlags& access = m_beforeTrying ? *m_beforeTrying : m_modes; // see tryModes

    // Setup
    s.setValue("aac/configured",   m_setUp);
    s.setValue("aac/switchMethod", static_cast<int>(m_setup.switchMethod));
    s.setValue("aac/commMethod",   static_cast<int>(m_setup.commMethod));
    if (symbolGridShown()) // or else what they chose before it was hidden is kept
        s.setValue("aac/typingMethod", static_cast<int>(m_setup.typingMethod));
    s.setValue("aac/vocabId",      m_setup.vocabId);

    // Modes
    s.setValue("aac/modes/largeTargets",      access.largeTargets);
    s.setValue("aac/modes/dwell",             access.dwell);
    s.setValue("aac/modes/scanning",          access.scanning);
    s.setValue("aac/modes/auditoryFeedback",  access.auditoryFeedback);
    s.setValue("aac/modes/hapticFeedback",    access.hapticFeedback);
    s.setValue("aac/modes/vibrateOnScanStep", access.vibrateOnScanStep);
    s.setValue("aac/modes/deepWells",         access.deepWells);
    s.setValue("aac/modes/oneHandLayout",     access.oneHandLayout);
    s.setValue("aac/modes/oneHandSide",       access.oneHandSide);
    s.setValue("aac/modes/ultraMinimal",      access.ultraMinimal);
    s.setValue("aac/modes/predictiveStrip",   access.predictiveStrip);
    s.setValue("aac/modes/highContrast",      access.highContrast);
    s.setValue("aac/modes/fatigueMode",       access.fatigueMode);
    s.setValue("aac/modes/coreSymbolsFirst",  access.coreSymbolsFirst);
    s.setValue("aac/modes/curatedStripDwell", access.curatedStripDwell);

    // Newly added AAC-native feedback modes
    s.setValue("aac/modes/visualPulses",      access.visualPulses);
    s.setValue("aac/modes/talkBackMode",      access.talkBackMode);
    s.setValue("aac/modes/globalFeedback",    access.globalFeedback);
    s.setValue("aac/modes/helpMode",          access.helpMode);

    // The rest of the settings screen
    s.setValue("aac/modes/stepScanning", access.stepScanning);
    s.setValue("aac/modes/reduceScanningSoundIntensity", access.reduceScanningSoundIntensity);
    s.setValue("aac/modes/autoReconnect", access.autoReconnect);
    s.setValue("aac/modes/speakIncomingMessages", access.speakIncomingMessages);
    s.setValue("aac/modes/speakIntoChannel", access.speakIntoChannel);
    s.setValue("aac/modes/alwaysAACKeyboard", access.alwaysAACKeyboard);
    s.setValue("aac/modes/useEarpiece", access.useEarpiece);
    s.setValue("aac/modes/keyboardLanguage", access.keyboardLanguage);
    s.setValue("aac/modes/transmitMode", access.transmitMode);
    s.setValue("aac/modes/autoScanSpeed", access.autoScanSpeed);
    s.setValue("aac/modes/stepScanSpeed", access.stepScanSpeed);
    s.setValue("aac/modes/repeatWhileHeld", access.repeatWhileHeld);
    s.setValue("aac/modes/holdToChoose", access.holdToChoose);
    s.setValue("aac/modes/holdToChooseMs", access.holdToChooseMs);
    s.setValue("aac/modes/sipThreshold", access.sipThreshold);
    s.setValue("aac/modes/puffThreshold", access.puffThreshold);
    s.setValue("aac/modes/sipPuffSensitivity", access.sipPuffSensitivity);
    s.setValue("aac/modes/sipPuffHoldBehaviour", access.sipPuffHoldBehaviour);
    s.setValue("aac/modes/dualSwitchAssignment", access.dualSwitchAssignment);
    s.setValue("aac/modes/moveSwitchKey", access.moveSwitchKey);
    s.setValue("aac/modes/chooseSwitchKey", access.chooseSwitchKey);
    s.setValue("aac/modes/keylessSwitchMoves", access.keylessSwitchMoves);
    s.setValue("aac/modes/swapSipAndPuff", access.breaths.swapped);
    s.setValue("aac/modes/breathButtons", access.breaths.toStrings());
    s.setValue("aac/modes/sipPuffMapping", static_cast<int>(access.sipPuffMapping));

    // Timing
    s.setValue("aac/modes/dwellTimeMs",       access.dwellTimeMs);
    s.setValue("aac/modes/touchHoldDelayMs",  access.touchHoldDelayMs);
    s.setValue("aac/modes/earconVolume", access.earconVolume);
    s.setValue("aac/modes/earconPitch", access.earconPitch);

    // sip‑and‑puff transport
    s.setValue("aac/modes/sipPuffTransport",
               static_cast<int>(access.sipPuffTransport));

    s.setValue("aac/speech/speakAsYouType", int(m_speechConfig.speakAsYouTypeMode));
    s.setValue("aac/speech/lastSpeakAsYouType", int(m_lastSpeakAsYouType));

s.setValue("aac/profile/nickname", m_userProfile.nickname);
s.setValue("aac/profile/theme",    m_userProfile.theme);
s.setValue("aac/profile/languageCode", m_userProfile.language);
    s.setValue("aac/connection/hasConnected", m_hasConnected);
    s.setValue("aac/connection/host",     m_lastHost);
    s.setValue("aac/connection/port",     m_lastPort);
    s.setValue("aac/connection/username", m_lastUsername);
    s.setValue("aac/connection/password", m_lastPassword);
    s.setValue("aac/connection/udpPort",   m_lastRoute.udpPort);
    s.setValue("aac/connection/encrypted", m_lastRoute.encrypted);
    s.setValue("aac/connection/authority", m_lastRoute.certificates.authority);
    s.setValue("aac/connection/clientCertificate", m_lastRoute.certificates.client);
    s.setValue("aac/connection/clientKey", m_lastRoute.certificates.clientKey);
    s.setValue("aac/connection/checkServer", m_lastRoute.certificates.checkServer);

    s.setValue("aac/volume/listening", m_globalListeningVolume);
    QVariantMap people;
    for (auto it = m_userVolumes.begin(); it != m_userVolumes.end(); ++it)
        people.insert(it.key(), it.value());
    s.setValue("aac/volume/people", people);
}
void AACAccessibilityManager::setUserVolume(const QString& userId, int volume)
{
    // In percent, as on the channel screen. BackendAdapter turns it into TeamTalk's own scale.
    m_userVolumes[userId] = qBound(0, volume, 100);
}
void AACAccessibilityManager::hydrate()
{
    if (m_storage)
        m_storage->hydrate(*this);
}

void AACAccessibilityManager::persist()
{
    if (m_storage)
        m_storage->persist(*this);
}

void AACAccessibilityManager::attachToAppLifecycle(QObject* app)
{
    if (!app)
        return;

    hydrate();

    connect(app, SIGNAL(aboutToQuit()),
            this, SLOT(persist()));

    // --- Android TalkBack detection ---
#if defined(Q_OS_ANDROID)
    connect(app, &QGuiApplication::applicationStateChanged,
            this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive) {
            auto ctx = QNativeInterface::QAndroidApplication::context();

            jboolean tb = QJniObject::callStaticMethod<jboolean>(
                "org/aacframework/HapticHelper",
                "isTalkBackEnabled",
                "(Landroid/content/Context;)Z",
                ctx.object()
            );

            m_talkBackDetected = tb;
            updateModesFromPlatform();
        }
    });
#endif

    // --- iOS VoiceOver + Switch Control detection ---
#if defined(Q_OS_IOS)
    // Initial detection
    m_voiceOverDetected     = UIAccessibilityIsVoiceOverRunning();
    m_switchControlDetected = UIAccessibilityIsSwitchControlRunning();
    updateModesFromPlatform();

    // Live updates
    m_voiceOverObserver =
    [[NSNotificationCenter defaultCenter] addObserverForName:UIAccessibilityVoiceOverStatusDidChangeNotification
                                                      object:nil
                                                       queue:[NSOperationQueue mainQueue]
                                                  usingBlock:^(NSNotification*) {
        m_voiceOverDetected = UIAccessibilityIsVoiceOverRunning();
        updateModesFromPlatform();
    }];

    m_switchControlObserver =
    [[NSNotificationCenter defaultCenter] addObserverForName:UIAccessibilitySwitchControlStatusDidChangeNotification
                                                      object:nil
                                                       queue:[NSOperationQueue mainQueue]
                                                  usingBlock:^(NSNotification*) {
        m_switchControlDetected = UIAccessibilityIsSwitchControlRunning();
        updateModesFromPlatform();
    }];
#endif
}
void AACAccessibilityManager::updateModesFromPlatform()
{
    AACModeFlags modes = m_modes;

    modes.talkBackMode          = m_talkBackDetected;
    modes.voiceOverMode         = m_voiceOverDetected;
    modes.switchControlScanning = m_switchControlDetected;

    // Any screenreader forces visual pulses on
    if (m_talkBackDetected || m_voiceOverDetected || m_switchControlDetected)
        modes.visualPulses = true;

    setModes(modes);
}
void AACAccessibilityManager::setKeyboardScanningLayout(
        const QVector<QVector<QWidget*>>& layout)
{
    m_keyboardScanningLayout = layout;
    emit keyboardScanningLayoutChanged(m_keyboardScanningLayout);
}

QStringList AACAccessibilityManager::categories() const
{
    return m_vocabularyManager ? m_vocabularyManager->categories()
                               : QStringList();
}

QVector<AACVocabItem> AACAccessibilityManager::words(const QString& category) const
{
    return m_vocabularyManager ? m_vocabularyManager->wordsInCategory(category)
                               : QVector<AACVocabItem>();
}

bool AACAccessibilityManager::largeTargetsEnabled() const
{
    return m_modes.largeTargets;
}

bool AACAccessibilityManager::highContrastEnabled() const
{
    return m_modes.highContrast;
}

bool AACAccessibilityManager::dwellEnabled() const
{
    return m_modes.dwell;
}

bool AACAccessibilityManager::saysNotices() const
{
    return !m_modes.fatigueMode || QAccessible::isActive();
}

AACFeedbackEngine* AACAccessibilityManager::feedbackEngine() const
{
    return m_feedbackEngine;
}

AACSpeechEngine* AACAccessibilityManager::speechEngine() const
{
    return m_speechEngine;
}

AACMessageHistory* AACAccessibilityManager::history() const
{
    return m_history;
}

AACPredictionEngine* AACAccessibilityManager::predictionEngine() const
{
    return m_predictionEngine;
}

AACVocabularyManager* AACAccessibilityManager::vocabularyManager() const
{
    return m_vocabularyManager;
}

void AACAccessibilityManager::setProfile(AACProfile profile)
{
    if (m_profile == profile)
        return;

    m_profile = profile;
    const AACProfileConfig cfg = profileConfig(profile);

    if (m_vocabularyManager)
        m_vocabularyManager->setSymbolPack(cfg.symbolPack);

    // Planned: switched off until AACPredictionEngine::applyProfile is written
#if 0
    if (m_predictionEngine)
        m_predictionEngine->applyProfile(cfg);
#endif

    if (m_layoutEngine)
        m_layoutEngine->applyProfile(cfg);

AACModeFlags newModes = m_modes;

// ------------------------------------------------------------
// 1. Apply profile-specific overrides
// ------------------------------------------------------------
if (cfg.gridId == "scanning_1xn") {
    newModes.scanning       = true;
    newModes.dwell          = false;
    newModes.largeTargets   = true;
    newModes.oneHandLayout  = false;
    newModes.ultraMinimal   = true;
    newModes.predictiveStrip = false;
    newModes.dwellTimeMs    = 1100;
}
else if (cfg.gridId == "keyboard") {
    newModes.scanning       = false;
    newModes.dwell          = false;
    newModes.largeTargets   = false;
    newModes.oneHandLayout  = false;
    newModes.ultraMinimal   = false;
    newModes.predictiveStrip = true;
    newModes.dwellTimeMs    = 800;
}
else if (cfg.gridId == "sensory_2x2") {
    newModes.largeTargets   = true;
    newModes.ultraMinimal   = true;
    newModes.scanning       = false;
    newModes.dwell          = false;
    newModes.predictiveStrip = false;
    newModes.dwellTimeMs    = 900;
}
else {
    newModes.largeTargets   = true;
    newModes.ultraMinimal   = false;
    newModes.predictiveStrip = false;
    newModes.dwellTimeMs    = 1000;
}

// ------------------------------------------------------------
// 2. AAC-native automatic overrides
// ------------------------------------------------------------

// If dwell is enabled, enforce dwell timing
if (newModes.dwell) {
    newModes.dwellTimeMs = 900;   // AAC-standard default
}

// TalkBack mode (Android backend sets this)
if (m_talkBackDetected) {
    newModes.talkBackMode = true;
    newModes.visualPulses = true;      // always on for TalkBack
}

// Fatigue mode (user setting)
if (m_fatigueDetected) {
    newModes.fatigueMode = true;
}

// Global feedback mode (user setting)
if (m_globalFeedbackEnabled) {
    newModes.globalFeedback = true;
}

// ------------------------------------------------------------
// 3. Commit final modes
// ------------------------------------------------------------
setModes(newModes);

// ------------------------------------------------------------
// 4. Notify profile change
// ------------------------------------------------------------
emit profileChanged(profile);
}
void AACAccessibilityManager::setPredictionEnabled(bool enabled)
{
    if (m_predictionEnabled == enabled)
        return;

    m_predictionEnabled = enabled;
    emit predictionEnabledChanged(enabled);
}

void AACAccessibilityManager::setActiveCategory(const QString& category)
{
    if (m_activeCategory == category)
        return;

    m_activeCategory = category;
    emit activeCategoryChanged(category);

    if (m_predictionEngine)
        m_predictionEngine->setCurrentCategory(category);
}

void AACAccessibilityManager::boostPredictionVocabulary()
{
    if (!m_vocabularyManager || !m_predictionEngine)
        return;

    const QStringList words = m_vocabularyManager->allWords();
    for (const QString& w : words)
        m_predictionEngine->boostToken(w);
}

static QString learnedWordsFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/learned_words.txt";
}

void AACAccessibilityManager::loadLearnedWords()
{
    const QString path = learnedWordsFile();
    if (QFile::exists(path) && !m_predictionEngine->loadFromFile(path)) {
        qWarning("Could not read the learned words");
        return; // and never write over them
    }

    // Soon, because a device can be switched off or run out of battery at any time
    m_keepLearned = new QTimer(this);
    m_keepLearned->setSingleShot(true);
    m_keepLearned->setInterval(5000);
    connect(m_keepLearned, &QTimer::timeout, this, &AACAccessibilityManager::saveLearnedWords);
    connect(m_predictionEngine, &AACPredictionEngine::learned, this, [this]() {
        if (!m_keepLearned->isActive())
            m_keepLearned->start();
    });
}

void AACAccessibilityManager::saveLearnedWords()
{
    const QString path = learnedWordsFile();
    QDir().mkpath(QFileInfo(path).path());
    if (!m_predictionEngine->saveToFile(path))
        qWarning("Could not save the learned words");
}

void AACAccessibilityManager::setModes(const AACModeFlags& modes)
{
    AACModeFlags old = m_modes;
    if (!m_trying)
        m_beforeTrying.reset(); // this is a choice of its own, and everything is saved

    //
    // ────────────────────────────────────────────────
    //  EXCLUSIVITY RULES (apply BEFORE comparing to old)
    // ────────────────────────────────────────────────
    //
    AACModeFlags corrected = modes;
    corrected.earconVolume = qBound(0, corrected.earconVolume, AACModeFlags::EarconSteps - 1);
    corrected.earconPitch  = qBound(0, corrected.earconPitch, AACModeFlags::EarconSteps - 1);

    corrected.scanningSpeedMs = AACModeFlags::scanStepMs(corrected.autoScanSpeed);

    // sipPuffTransport is only which device comes first. A sip or a puff can be a switch for
    // scanning, so it turns nothing off, and nothing turns it off.

    // Scanning active → disable dwell
    if (corrected.scanning || corrected.stepScanning)
        corrected.dwell = false;

    //
    // ────────────────────────────────────────────────
    //  EARLY RETURN CHECK (compare corrected vs old)
    // ────────────────────────────────────────────────
    //
    if (old.largeTargets      == corrected.largeTargets      &&
        old.dwell             == corrected.dwell             &&
        old.scanning          == corrected.scanning          &&
        old.auditoryFeedback  == corrected.auditoryFeedback  &&
        old.hapticFeedback    == corrected.hapticFeedback    &&
        old.vibrateOnScanStep == corrected.vibrateOnScanStep &&
        old.deepWells         == corrected.deepWells         &&
        old.oneHandLayout     == corrected.oneHandLayout     &&
        old.oneHandSide       == corrected.oneHandSide       &&
        old.ultraMinimal      == corrected.ultraMinimal      &&
        old.predictiveStrip   == corrected.predictiveStrip   &&
        old.highContrast      == corrected.highContrast      &&
        old.visualPulses      == corrected.visualPulses      &&
        old.talkBackMode      == corrected.talkBackMode      &&
        old.fatigueMode       == corrected.fatigueMode       &&
        old.globalFeedback    == corrected.globalFeedback    &&
        old.helpMode          == corrected.helpMode          &&
        old.coreSymbolsFirst  == corrected.coreSymbolsFirst  &&
        old.curatedStripDwell == corrected.curatedStripDwell &&
        old.dwellTimeMs       == corrected.dwellTimeMs       &&
        old.scanningSpeedMs   == corrected.scanningSpeedMs   &&
        old.touchHoldDelayMs  == corrected.touchHoldDelayMs  &&
        old.earconVolume == corrected.earconVolume &&
        old.earconPitch == corrected.earconPitch &&
        old.reduceScanningSoundIntensity == corrected.reduceScanningSoundIntensity &&
        old.autoReconnect == corrected.autoReconnect &&
        old.speakIncomingMessages == corrected.speakIncomingMessages &&
        old.speakIntoChannel == corrected.speakIntoChannel &&
        old.alwaysAACKeyboard == corrected.alwaysAACKeyboard &&
        old.useEarpiece == corrected.useEarpiece &&
        old.keyboardLanguage == corrected.keyboardLanguage &&
        old.transmitMode == corrected.transmitMode &&
        old.voiceOverMode == corrected.voiceOverMode &&
        old.switchControlScanning == corrected.switchControlScanning &&
        old.suppressPreviewInFatigue == corrected.suppressPreviewInFatigue &&
        old.suppressPreviewInMotorPlan == corrected.suppressPreviewInMotorPlan &&
        old.confirmEmergency == corrected.confirmEmergency &&
        old.confirmDestructive == corrected.confirmDestructive &&
        old.confirmEmotion == corrected.confirmEmotion &&
        old.emergencyConfirmed == corrected.emergencyConfirmed &&
        old.destructiveConfirmed == corrected.destructiveConfirmed &&
        old.emotionConfirmed == corrected.emotionConfirmed &&
        old.autoScanSpeed == corrected.autoScanSpeed &&
        old.stepScanSpeed == corrected.stepScanSpeed &&
        old.repeatWhileHeld == corrected.repeatWhileHeld &&
        old.holdToChoose == corrected.holdToChoose &&
        old.holdToChooseMs == corrected.holdToChooseMs &&
        old.sipThreshold == corrected.sipThreshold &&
        old.puffThreshold == corrected.puffThreshold &&
        old.sipPuffSensitivity == corrected.sipPuffSensitivity &&
        old.sipPuffHoldBehaviour == corrected.sipPuffHoldBehaviour &&
        old.dualSwitchAssignment == corrected.dualSwitchAssignment &&
        old.moveSwitchKey == corrected.moveSwitchKey &&
        old.chooseSwitchKey == corrected.chooseSwitchKey &&
        old.keylessSwitchMoves == corrected.keylessSwitchMoves &&
        old.breaths == corrected.breaths &&
        old.sipPuffMapping == corrected.sipPuffMapping &&
        old.sipPuffTransport  == corrected.sipPuffTransport  &&   // ⭐ add this
        old.stepScanning      == corrected.stepScanning)          // ⭐ add this
    {
        return;
    }

    //
    // ────────────────────────────────────────────────
    //  COMMIT + SIGNALS
    // ────────────────────────────────────────────────
    //
    m_modes = corrected;

    if (old.keyboardLanguage != m_modes.keyboardLanguage) {
        AACKeyboardLanguages::choose(m_modes.keyboardLanguage);
        if (m_speechEngine)
            m_speechEngine->keyboardLanguageChanged();
    }

    emit modesChanged(m_modes);

    if (old.largeTargets != m_modes.largeTargets)
        emit largeTargetsChanged(m_modes.largeTargets);

    if (old.highContrast != m_modes.highContrast)
        emit highContrastChanged(m_modes.highContrast);

    if (old.dwell != m_modes.dwell)
        emit dwellChanged(m_modes.dwell);

    // Re-apply layout to the active screen
    if (m_layoutEngine) {
        if (auto* screen = m_layoutEngine->currentScreen()) {
            m_layoutEngine->applyLayout(screen);
        }
    }

    saveProfile();
}

AACBreathButtons AACBreathSettings::usual(const QString& device)
{
    // A and B of a controller, as Windows numbers them, or buttons 1 and 2 of a joystick
    return device == controller() ? AACBreathButtons{0x1000, 0x2000} : AACBreathButtons{1, 2};
}

AACBreathButtons AACBreathSettings::of(const QString& device) const
{
    const AACBreathButtons b = taught.value(device, usual(device));
    return swapped ? AACBreathButtons{b.puff, b.sip, b.longPuff, b.longSip, -b.strength} : b;
}

QStringList AACBreathSettings::toStrings() const
{
    QStringList saved;
    for (auto it = taught.cbegin(); it != taught.cend(); ++it)
        saved << QStringLiteral("%1=%2,%3,%4,%5,%6").arg(it.key()).arg(it->sip).arg(it->puff)
                     .arg(it->longSip).arg(it->longPuff).arg(it->strength);
    saved.sort();
    return saved;
}

void AACBreathSettings::takeStrings(const QStringList& saved)
{
    taught.clear();
    for (const QString& line : saved) {
        const QStringList buttons = line.section(QLatin1Char('='), 1).split(QLatin1Char(','));
        if (buttons.size() != 5)
            continue;
        const AACBreathButtons b{buttons.at(0).toUInt(), buttons.at(1).toUInt(), buttons.at(2).toUInt(), buttons.at(3).toUInt(),
                                 qBound(-1, buttons.at(4).toInt(), 1)};
        if (b.sip || b.puff || b.longSip || b.longPuff || b.strength) // or nothing would work
            taught.insert(line.section(QLatin1Char('='), 0, 0), b);
    }
}

void AACModeFlags::useBreaths(const AACBreathSettings& next, const QString& device)
{
    const AACBreathButtons before = breaths.of(device);
    const AACBreathButtons now = next.of(device);
    const bool turned = (before.sip & now.puff) || (before.puff & now.sip);
    const bool shown = keylessSwitchMoves || (moveSwitchKey && !chooseSwitchKey);
    breaths = next;
    if (turned && shown)
        dualSwitchAssignment = dualSwitchAssignment == 1 ? 0 : 1;
}

void AACAccessibilityManager::finishSetup(const AACSetupConfig& setup)
{
    m_setup = setup;
    if (!symbolGridShown())
        m_setup.typingMethod = TypingMethod::KeyboardOnly;
    m_setUp = true;

    // Dwell and scanning have been on since they were chosen, see tryCommMethod
    AACModeFlags modes = m_modes;
    modes.helpMode = setup.helpMode;
    setModes(modes);

    applySetup();
    saveProfile();
}

void AACAccessibilityManager::tryModes(const AACModeFlags& modes)
{
    if (!m_beforeTrying)
        m_beforeTrying = m_modes;
    m_trying = true;
    setModes(modes);
    m_trying = false;
}

void AACAccessibilityManager::keepTriedModes()
{
    m_beforeTrying.reset();
    saveProfile();
}

void AACAccessibilityManager::tryCommMethod(const AACSetupConfig& setup)
{
    const bool switches = setup.commMethod == CommMethod::SwitchScanning;
    AACModeFlags modes = m_modes;
    modes.dwell = setup.commMethod == CommMethod::GazeDwell;
    modes.scanning = switches && setup.switchMethod == SwitchActivationMethod::AutoScan;
    modes.stepScanning = switches && (setup.switchMethod == SwitchActivationMethod::DualSwitch
                                      || setup.switchMethod == SwitchActivationMethod::StepScan);
    if (switches)
        modes.holdToChoose = setup.switchMethod == SwitchActivationMethod::StepScan;
    if (switches && setup.switchMethod == SwitchActivationMethod::SipAndPuff)
        modes.sipPuffMapping = SipPuffMapping::SipNext_PuffActivate;

    // Slow for the first time. There are keys for the speed at the end of setup.
    const AACModeFlags standard;
    if (!m_setUp && modes.scanning && !m_modes.scanning && modes.autoScanSpeed == standard.autoScanSpeed)
        modes.autoScanSpeed = 2;
    if (!m_setUp && modes.dwell && !m_modes.dwell && modes.dwellTimeMs == standard.dwellTimeMs)
        modes.dwellTimeMs = 1500;
    tryModes(modes);
}

// The parts of setup that are not saved as modes
void AACAccessibilityManager::applySetup()
{
    setPredictionEnabled(m_setup.typingMethod != TypingMethod::SymbolGrid);
    setActiveCategory(m_setup.vocabId);
}

void AACAccessibilityManager::setFatigueMode(bool on)
{
    m_modes.fatigueMode = on;
    if (m_beforeTrying)
        m_beforeTrying->fatigueMode = on;
    emit modesChanged(m_modes);
    saveProfile();
}
void AACAccessibilityManager::setSpeechConfig(const AACSpeechConfig& cfg)
{
    const auto before = m_speechConfig.speakAsYouTypeMode;
    m_speechConfig = cfg;
    m_speechConfig.speakAsYouTypeMode = before;
    emit speechConfigChanged(m_speechConfig);
    setSpeakAsYouType(cfg.speakAsYouTypeMode);
}

void AACAccessibilityManager::setSpeakAsYouType(AACSpeechConfig::SpeakAsYouTypeMode mode)
{
    if (mode < AACSpeechConfig::SpeakNone || mode > AACSpeechConfig::SpeakPhrases)
        mode = AACSpeechConfig::SpeakNone; // from a damaged or older file
    if (mode == m_speechConfig.speakAsYouTypeMode)
        return;
    m_speechConfig.speakAsYouTypeMode = mode;
    if (mode != AACSpeechConfig::SpeakNone)
        m_lastSpeakAsYouType = mode;
    emit speakAsYouTypeChanged(mode);
    saveProfile();
}

void AACAccessibilityManager::setPasswordSaid(QWidget* box)
{
    if (box == m_passwordSaid)
        return;
    m_passwordSaid = box;
    emit passwordSaidChanged();
}

void AACAccessibilityManager::turnSpeakAsYouType(bool on)
{
    if (on != (speakAsYouType() != AACSpeechConfig::SpeakNone))
        setSpeakAsYouType(on ? m_lastSpeakAsYouType : AACSpeechConfig::SpeakNone);
}
void AACAccessibilityManager::onVisualPulseRequested(int strength)
{
    if (!m_layoutEngine)
        return;

    auto* screen = dynamic_cast<AACScreenBase*>(m_layoutEngine->currentScreen());
    if (!screen)
        return;

    const AACModeFlags& modes = m_modes;

    // Visual pulses disabled
    if (!modes.visualPulses)
        return;

    // Global feedback → whole-screen pulse
    if (modes.globalFeedback) {
        screen->applyVisualPulse(strength);
        return;
    }

    // Only the control that has AAC focus, so that the whole screen does not flash
    if (QWidget* focus = m_focusManager->current()) {
        screen->applyVisualPulseTo(focus, strength);
        return;
    }

    // Fallback: whole-screen pulse
    screen->applyVisualPulse(strength);
}
void AACAccessibilityManager::updateTalkBackFromPlatform(bool on)
{
    if (m_talkBackDetected == on)
        return;

    m_talkBackDetected = on;

    AACModeFlags modes = m_modes;
    modes.talkBackMode = on;

    if (on)
        modes.visualPulses = true;

    setModes(modes);
}
#if defined(Q_OS_ANDROID)
extern "C" JNIEXPORT void JNICALL
Java_org_aacframework_HapticHelper_nativeOnTalkBackChanged(
        JNIEnv* /*env*/, jclass /*clazz*/, jboolean enabled)
{
    if (auto* mgr = AACAccessibilityManager::instance()) {
        mgr->updateTalkBackFromPlatform(enabled);
    }
}
#endif
AACLayoutEngine::AACLayoutEngine(AACAccessibilityManager* mgr, QObject* parent)
    : QObject(parent)
    , m_mgr(mgr)
{
}

void AACLayoutEngine::applyLayout(AACScreenAdapter* screen)
{
    if (!screen)
        return;

    m_currentScreen = screen;   // <-- store active screen

    const AACModeFlags modes = m_mgr->modes();

    applyLargeTargets(screen);

    applyUltraMinimal(screen); // also brings controls back when it is off

    if (modes.predictiveStrip)
        applyPredictiveStrip(screen);

// --- AAC semantic highlighting (refined, role‑aware) ---
const bool suppressSemantic = m_mgr->modes().fatigueMode;
for (QWidget* w : screen->interactiveWidgets()) {
    AACElementMetadata md = m_mgr->registry()->metadata(w);
    auto* key = qobject_cast<AACKeyButton*>(w);
    if (!key)
        continue;

    // Suppress semantic highlight entirely in fatigue mode
    if (suppressSemantic) {
        key->setSemanticHighlighted(false, QColor());
        key->setSemanticPulse(false);
        continue;
    }
// Priority rules
int priority = 0;

if (md.role == "need")       priority = 3;   // highest
else if (md.role == "emotion") priority = 2;
else if (md.role == "social")  priority = 1;
else if (md.role == "prediction") priority = 0;
else if (md.role == "control")    priority = -1; // lowest

// If priority is negative, suppress highlight
if (priority < 0) {
    key->setSemanticHighlighted(false, QColor());
    key->setSemanticPulse(false);
    continue;
}
// Pulse rule: urgent needs get a pulse
bool pulse = false;

if (md.role == "need" && md.urgency >= 2) {
    pulse = true;
}

key->setSemanticPulse(pulse);

    if (!md.semanticTag.isEmpty()) {
        QColor color("#ff8800"); // default

        if (md.role == "emotion")    color = QColor("#ff4080");   // pink
        if (md.role == "need")       color = QColor("#ffb000");   // amber
        if (md.role == "social")     color = QColor("#0088ff");   // blue
        if (md.role == "control")    color = QColor("#888888");   // grey
        if (md.role == "prediction") color = QColor("#00aa55");   // green

        key->setSemanticHighlighted(true, color);
    } else {
        key->setSemanticHighlighted(false, QColor());
    }
}
}

void AACLayoutEngine::forgetScreen(AACScreenAdapter* screen)
{
    if (m_currentScreen == screen)
        m_currentScreen = nullptr;
}

// In high contrast aac-highcontrast.qss decides the size of words, so a control's own font
// is only read and changed without it.
static void scaleFont(QWidget* w, bool enabled, bool highContrast)
{
    static const char* const ownFont = "aacOwnFontSize";
    if (!highContrast) {
        QFont f = w->font();
        if (!w->property(ownFont).isValid())
            w->setProperty(ownFont, f.pointSizeF());
        const qreal own = w->property(ownFont).toReal();
        const qreal size = enabled ? own * AAC_FONT_SCALE : own;
        if (own > 0 && !qFuzzyCompare(f.pointSizeF(), size)) {
            f.setPointSizeF(size);
            w->setFont(f);
        }
    }
    if (w->property("aacLargeTarget").toBool() != enabled) {
        w->setProperty("aacLargeTarget", enabled); // for aac-highcontrast.qss
        w->style()->unpolish(w);
        w->style()->polish(w);
    }
}

// The screen's own labels. Controls with words inside them look after themselves.
static void scaleLabels(QLayout* lay, bool enabled, bool highContrast)
{
    for (int i = 0; i < lay->count(); ++i) {
        QLayoutItem* item = lay->itemAt(i);
        if (item->layout())
            scaleLabels(item->layout(), enabled, highContrast);
        QWidget* widget = item->widget();
        if (auto* label = qobject_cast<QLabel*>(widget))
            scaleFont(label, enabled, highContrast);
        else if (widget && widget->layout()) // a section of the screen
            scaleLabels(widget->layout(), enabled, highContrast);
    }
}

void AACLayoutEngine::applyLargeTargets(AACScreenAdapter* screen)
{
    const bool enabled = m_mgr->modes().largeTargets;

    // Many screens don't list their controls
    QList<QWidget*> controls = screen->interactiveWidgets();
    if (auto* widget = controls.isEmpty() ? dynamic_cast<QWidget*>(screen) : nullptr)
        controls = AACFocusManager::controlsIn(widget);
    for (QWidget* w : std::as_const(controls))
        scaleInteractiveWidget(w, enabled);

    if (QLayout* lay = screen->rootLayout()) {
        scaleLayout(lay, enabled);
        scaleLabels(lay, enabled, m_mgr->highContrastEnabled());
    }
}

int AACLayoutEngine::screenWidth(int windowWidth) const
{
    constexpr int phone = 600;
    constexpr int reach = 900;
    if (!m_mgr->modes().oneHandLayout || windowWidth <= phone)
        return windowWidth;
    return qBound(phone, windowWidth * 2 / 3, reach);
}

void AACLayoutEngine::applyUltraMinimal(AACScreenAdapter* screen)
{
    screen->setUltraMinimal(m_mgr->modes().ultraMinimal);
}

void AACLayoutEngine::applyPredictiveStrip(AACScreenAdapter* screen)
{
    Q_UNUSED(screen);
    // Placeholder for predictive strip widget placement.
}

// The modes that go with a profile are set in AACAccessibilityManager::setProfile
void AACLayoutEngine::applyProfile(const AACProfileConfig& cfg)
{
    m_gridId = cfg.gridId;
}

static const char* const ownMinimum = "aacOwnMinimumSize";

void AACLayoutEngine::keepOwnSize(QWidget* control)
{
    if (!control->property(ownMinimum).isValid())
        control->setProperty(ownMinimum, control->minimumSize());
}

void AACLayoutEngine::keepOwnSizes()
{
    const QWidgetList widgets = QApplication::allWidgets();
    for (QWidget* widget : widgets) {
        if (qobject_cast<AACKeyButton*>(widget) || qobject_cast<AACComboBox*>(widget))
            keepOwnSize(widget);
    }
}

void AACLayoutEngine::scaleInteractiveWidget(QWidget* w, bool enabled)
{
    if (!w)
        return;

    auto* slider = qobject_cast<AACSlider*>(w);
    auto* list = qobject_cast<AACComboBox*>(w);

    if (!qobject_cast<AACKeyButton*>(w) && !slider && !list)
        return;

    if (slider)
        slider->setLargeTarget(enabled);
    if (list)
        list->setLargeTarget(enabled);

    // Layout runs every time a screen opens, so always work from the control's own size.
    // In high contrast the stylesheet sizes everything except sliders.
    const bool highContrast = m_mgr->highContrastEnabled();
    if (!highContrast || slider) {
        if (!w->property(ownMinimum).isValid())
            w->setProperty(ownMinimum, w->minimumSize());
        const QSize own = w->property(ownMinimum).toSize();
        w->setMinimumSize(enabled ? own.expandedTo(QSize(AAC_MIN_TARGET, AAC_MIN_TARGET)) : own);
    } else {
        keepOwnSize(w); // scaleFont can be the first to use the stylesheet
    }
    scaleFont(w, enabled, highContrast);
}

void AACLayoutEngine::scaleLayout(QLayout* lay, bool enabled)
{
    if (!lay)
        return;

    // Start from the screen's own spacing each time, so nothing adds up
    static const char* const ownSpacing = "aacOwnSpacing";
    static const char* const ownMargins = "aacOwnMargins";
    if (!lay->property(ownSpacing).isValid()) {
        lay->setProperty(ownSpacing, lay->spacing());
        lay->setProperty(ownMargins, QVariant::fromValue(lay->contentsMargins()));
    }

    if (enabled) {
        lay->setSpacing(AAC_MIN_SPACING);
        lay->setContentsMargins(
            AAC_MIN_SPACING,
            AAC_MIN_SPACING,
            AAC_MIN_SPACING,
            AAC_MIN_SPACING
        );
    } else {
        lay->setSpacing(lay->property(ownSpacing).toInt());
        lay->setContentsMargins(lay->property(ownMargins).value<QMargins>());
    }
}

AACFeedbackEngine::AACFeedbackEngine(AACAccessibilityManager* mgr, QObject* parent)
    : QObject(parent)
    , m_mgr(mgr)
{
    m_secondTap.setSingleShot(true);
    m_secondTap.setTimerType(Qt::PreciseTimer);
    connect(&m_secondTap, &QTimer::timeout, this, [this]() { deliver(1); });

    initSounds();

    connect(this, &AACFeedbackEngine::visualPulseRequested,
            m_mgr, &AACAccessibilityManager::onVisualPulseRequested);
}

// -----------------------------
// Tone generation helpers
// -----------------------------

static const int AAC_TONE_RATE = 44100;

// One note of an earcon. No pitch means a short silence.
struct AACNote {
    double hz;
    int ms;
};

static void addNote(QByteArray& data, double hz, int durationMs)
{
    const int count = AAC_TONE_RATE * durationMs / 1000;
    const int start = data.size() / 2;
    data.resize((start + count) * 2); // 16-bit mono
    qint16* samples = reinterpret_cast<qint16*>(data.data()) + start;

    // A tablet's small speakers can hardly play low notes, so those also get
    // the higher notes that are part of the same sound
    const double rich = qBound(0.0, (600.0 - hz) / 300.0, 1.0);
    const double fade = qMin(AAC_TONE_RATE * 0.005, count / 4.0); // no clicks at the ends

    for (int i = 0; i < count; ++i) {
        const double x = 2.0 * M_PI * hz * i / AAC_TONE_RATE;
        double sample = qSin(x) + rich * (0.5 * qSin(2 * x) + 0.25 * qSin(3 * x));
        sample /= 1.0 + 0.4 * rich;
        sample *= qMin(1.0, qMin(i, count - i) / fade);
        samples[i] = hz > 0.0 ? qint16(sample * 32767.0) : 0;
    }
}

static QByteArray cachedTone(std::initializer_list<AACNote> notes, double pitch)
{
    static QMap<QString, QByteArray> cache;

    QString key = QString::number(pitch);
    for (const AACNote& note : notes)
        key += QString("_%1_%2").arg(note.hz).arg(note.ms);

    QByteArray& samples = cache[key];
    if (samples.isEmpty()) {
        for (const AACNote& note : notes)
            addNote(samples, note.hz * pitch, note.ms);
    }
    return samples;
}

// -----------------------------
// AACSoundOutput
// -----------------------------

#if defined(Q_OS_WIN)

// Sends sound straight to the Windows sound system. Everything here runs on
// its own thread, so a busy screen can't hold up a sound, and a slow sound
// device can't hold up the screen. The earcons have one, and speech has another.
struct AACSoundOutput
{
    struct Sound {
        QByteArray samples; // 16-bit, one channel
        float volume = 1.0f;
        qsizetype position = 0;
        float loudness = -1.0f; // now, on its way to the volume. Not started yet below 0.
        int number = 0;         // only speech has one
        bool goesOn = false;    // the rest of it is still being made
    };

    // How far speech has come: the sample that is heard now, or -1 at its end
    using Progress = std::function<void(int number, qsizetype sample)>;

    // The speakers stay ready for this long after a sound, so the next one
    // starts at once. After that they may rest, to save a tablet's battery.
    static constexpr int ReadySeconds = 10;

    explicit AACSoundOutput(int sampleRate, Progress progress = {})
        : rate(sampleRate)
        , wantedRate(sampleRate)
        , progress(std::move(progress))
    {
        wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        needsSound = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        thread = std::thread([this]() { run(); });
    }

    ~AACSoundOutput()
    {
        quit = true;
        SetEvent(wake);
        thread.join();
        CloseHandle(wake);
        CloseHandle(needsSound);
    }

    void add(const QByteArray& samples, float volume)
    {
        {
            std::lock_guard<std::mutex> lock(mutex);
            requests.push_back({ samples, volume });
        }
        SetEvent(wake);
    }

    // Stops everything that is playing. Only speech with this number is played after that.
    void expectSpeech(int number)
    {
        {
            std::lock_guard<std::mutex> lock(mutex);
            clear = true;
            requests.clear();
            wantedNumber = number;
        }
        SetEvent(wake);
    }

    // The next piece of it
    void addSpeech(int number, const QByteArray& samples, int sampleRate, bool last)
    {
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (number != wantedNumber)
                return; // something newer has been said, or it was stopped
            if (sampleRate)
                wantedRate = sampleRate;
            Sound piece;
            piece.samples = samples;
            piece.number = number;
            piece.goesOn = !last;
            requests.push_back(piece);
        }
        SetEvent(wake);
    }

    void setSpeechVolume(float volume)
    {
        speechVolume = volume;
        SetEvent(wake);
    }

    // Empty means wherever the computer plays sound. Speech that is being said moves too.
    void setDevice(const QString& id)
    {
        {
            std::lock_guard<std::mutex> lock(mutex);
            chosenDevice = id;
            deviceChanged = true;
        }
        SetEvent(wake);
    }

private:
    void run()
    {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);

        takeRequests();
        open(); // ready before the first sound
        while (!quit) {
            HANDLE events[] = { wake, needsSound };
            WaitForMultipleObjects(2, events, FALSE, running ? 200 : INFINITE);
            if (quit)
                break;

            takeRequests();
            if (!running && sounds.empty())
                continue;
            followDevice();
            if (play())
                continue;

            // The device has gone, for example unplugged headphones.
            // Try once more with the one to use now.
            close();
            if (!open() || !play()) {
                close();
                sounds.clear(); // a late sound would only confuse
                tellProgress(0);
            }
        }

        close();
        devices.Reset();
        if (SUCCEEDED(com))
            CoUninitialize();
    }

    void takeRequests()
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (clear) {
            for (Sound& sound : sounds) {
                sound.volume = 0.0f; // fades out quickly, because a sudden end clicks
                sound.number = 0;
                sound.goesOn = false;
            }
            number = wantedNumber;
            begun = false;
            written = 0;
            clear = false;
        }
        if (rate != wantedRate) {
            rate = wantedRate;
            sounds.clear();
            close();
        }
        if (deviceChanged) {
            device = chosenDevice;
            deviceChanged = false;
            refused.clear();
            lastCheck = 0;
        }
        for (Sound& request : requests) {
            if (request.number) {
                addPiece(request);
                continue;
            }
            // The same sound again starts from its beginning
            auto same = std::find_if(sounds.begin(), sounds.end(), [&](const Sound& sound) {
                return sound.samples.constData() == request.samples.constData();
            });
            if (same != sounds.end())
                *same = request;
            else
                sounds.push_back(request);
        }
        requests.clear();
        for (Sound& sound : sounds)
            if (sound.number)
                sound.volume = speechVolume;
    }

    void addPiece(const Sound& piece)
    {
        if (piece.number != number)
            return;
        for (Sound& sound : sounds) {
            if (sound.number == number) {
                sound.samples += piece.samples;
                sound.goesOn = piece.goesOn;
                return;
            }
        }
        if (!piece.samples.isEmpty()) {
            begun = true;
            sounds.push_back(piece);
        } else if (!piece.goesOn) {
            begun = true; // there was nothing to hear
            tellProgress(0);
        }
    }

    static QString idOf(IMMDevice* found)
    {
        LPWSTR id = nullptr;
        if (!found || FAILED(found->GetId(&id)))
            return QString();
        const QString name = QString::fromWCharArray(id);
        CoTaskMemFree(id);
        return name;
    }

    // The chosen one. While it isn't there, or doesn't work, the one the computer uses:
    // in another place is better than not at all.
    QString deviceToUse(Microsoft::WRL::ComPtr<IMMDevice>& found)
    {
        if (!devices
            && FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                       IID_PPV_ARGS(&devices))))
            return QString();
        if (!device.isEmpty() && (refused != device || GetTickCount64() - refusedAt > 10000)) {
            DWORD state = 0;
            if (SUCCEEDED(devices->GetDevice(reinterpret_cast<LPCWSTR>(device.utf16()), &found))
                && SUCCEEDED(found->GetState(&state)) && state == DEVICE_STATE_ACTIVE)
                return idOf(found.Get());
        }
        if (FAILED(devices->GetDefaultAudioEndpoint(eRender, eConsole, &found)))
            return QString();
        return idOf(found.Get());
    }

    // Somebody may have plugged in headphones or chosen other speakers
    void followDevice()
    {
        const ULONGLONG now = GetTickCount64();
        if (!client || now - lastCheck < 1000)
            return;
        lastCheck = now;
        Microsoft::WRL::ComPtr<IMMDevice> found;
        if (deviceToUse(found) != deviceId)
            close();
    }

    bool open()
    {
        if (openDevice())
            return true;
        if (device.isEmpty() || deviceId != device)
            return false;
        refused = device; // for example because another program keeps it for itself
        refusedAt = GetTickCount64();
        return openDevice();
    }

    bool openDevice()
    {
        Microsoft::WRL::ComPtr<IMMDevice> found;
        deviceId = deviceToUse(found);
        lastCheck = GetTickCount64();
        if (deviceId.isEmpty())
            return false;

        WAVEFORMATEX format = {};
        format.wFormatTag = WAVE_FORMAT_PCM;
        format.nChannels = 2;
        format.nSamplesPerSec = rate;
        format.wBitsPerSample = 16;
        format.nBlockAlign = 4;
        format.nAvgBytesPerSec = rate * 4;

        UINT32 bufferFrames = 0;
        REFERENCE_TIME period = 0; // how often Windows asks for more, in 100 ns

        // Windows changes the sound to whatever the speakers need
        const DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK
            | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
        if (FAILED(found->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, &client))
            || FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 0, 0, &format, nullptr))
            || FAILED(client->SetEventHandle(needsSound))
            || FAILED(client->GetBufferSize(&bufferFrames))
            || FAILED(client->GetDevicePeriod(&period, nullptr))
            || FAILED(client->GetService(IID_PPV_ARGS(&render)))) {
            close();
            return false;
        }

        // Two periods are enough for a sound to never break up
        queuedFrames = qMin(bufferFrames, UINT32(2 * period * rate / 10000000));
        return true;
    }

    void close()
    {
        if (client && running)
            client->Stop();
        running = false;
        render.Reset();
        client.Reset();
    }

    // False if the device doesn't work any more
    bool play()
    {
        if (!client)
            return false;

        // Nothing is sent between sounds, so a new one never waits behind silence
        if (sounds.empty()) {
            if (number && begun) { // the end of speech is still on its way to the speakers
                UINT32 left = 0;
                if (FAILED(client->GetCurrentPadding(&left)))
                    return false;
                tellProgress(left);
            }
            if (GetTickCount64() - lastSound < ReadySeconds * 1000)
                return true;
            running = false;
            return SUCCEEDED(client->Stop()) && SUCCEEDED(client->Reset());
        }
        lastSound = GetTickCount64();

        UINT32 waiting = 0;
        BYTE* buffer = nullptr;
        if (FAILED(client->GetCurrentPadding(&waiting)))
            return false;
        const UINT32 frames = queuedFrames > waiting ? queuedFrames - waiting : 0;
        if (frames > 0) {
            if (FAILED(render->GetBuffer(frames, &buffer)))
                return false;
            mix(reinterpret_cast<qint16*>(buffer), int(frames));
            if (FAILED(render->ReleaseBuffer(frames, 0)))
                return false;
        }
        tellProgress(waiting + frames);

        if (!running) {
            if (FAILED(client->Start()))
                return false;
            running = true;
        }
        return true;
    }

    void tellProgress(UINT32 notHeardYet)
    {
        if (!number || !begun)
            return;
        const int now = number;
        const bool atEnd = sounds.empty() && notHeardYet == 0;
        if (atEnd)
            number = 0;
        if (progress)
            progress(now, atEnd ? -1 : qMax(qsizetype(0), written - qsizetype(notHeardYet)));
    }

    void mix(qint16* out, int frames)
    {
        const float step = 1.0f / (rate * 0.005f); // from silence to full in 5 ms
        for (int i = 0; i < frames; ++i) {
            float sum = 0.0f;
            for (Sound& sound : sounds) {
                if (sound.position < sound.samples.size() / 2) {
                    written += sound.number ? 1 : 0;
                    if (sound.loudness < 0.0f)
                        sound.loudness = sound.volume;
                    else
                        sound.loudness += qBound(-step, sound.volume - sound.loudness, step);
                    const auto* samples = reinterpret_cast<const qint16*>(sound.samples.constData());
                    sum += samples[sound.position++] * sound.loudness;
                }
            }
            const qint16 sample = qint16(qBound(-32767.0f, sum, 32767.0f));
            *out++ = sample; // left
            *out++ = sample; // right
        }
        sounds.erase(std::remove_if(sounds.begin(), sounds.end(), [](const Sound& sound) {
            return (sound.position >= sound.samples.size() / 2 && !sound.goesOn)
                || (sound.volume <= 0.0f && sound.loudness <= 0.0f && !sound.number);
        }), sounds.end());
    }

    HANDLE wake = nullptr;
    HANDLE needsSound = nullptr;
    std::atomic<bool> quit { false };
    std::mutex mutex;

    // Both threads use these, under the mutex
    std::vector<Sound> requests;
    bool clear = false;
    bool deviceChanged = false;
    QString chosenDevice;
    int wantedNumber = 0;

    std::vector<Sound> sounds;
    int rate;
    int wantedRate; // under the mutex too
    int number = 0; // of the speech that is playing or about to
    bool begun = false; // its first piece is here
    qsizetype written = 0; // how much of it has gone to the speakers
    Progress progress;
    std::atomic<float> speechVolume { 1.0f };
    Microsoft::WRL::ComPtr<IMMDeviceEnumerator> devices;
    Microsoft::WRL::ComPtr<IAudioClient> client;
    Microsoft::WRL::ComPtr<IAudioRenderClient> render;
    QString device;  // the one to use, if it is there
    QString refused; // the same, after it didn't work
    ULONGLONG refusedAt = 0;
    QString deviceId; // the one in use
    ULONGLONG lastCheck = 0;
    ULONGLONG lastSound = 0;
    UINT32 queuedFrames = 0;
    bool running = false;
    std::thread thread;
};

#endif

// -----------------------------
// AACTonePlayer
// -----------------------------

#if defined(Q_OS_WIN)

struct AACTonePlayer::Output : AACSoundOutput
{
    Output() : AACSoundOutput(AAC_TONE_RATE) {}
};

#else

// Planned: each system's own sound, as on Windows. Until then Qt carries the
// tones to the speakers, straight from memory.
struct AACTonePlayer::Output
{
    void add(const QByteArray& samples, float volume)
    {
        QAudioFormat format;
        format.setSampleRate(AAC_TONE_RATE);
        format.setChannelCount(1);
        format.setSampleFormat(QAudioFormat::Int16);

        auto* sink = new QAudioSink(format, &owner);
        auto* buffer = new QBuffer(sink);
        buffer->setData(samples);
        buffer->open(QIODevice::ReadOnly);
        sink->setVolume(volume);
        QObject::connect(sink, &QAudioSink::stateChanged, sink, [sink](QAudio::State state) {
            // Idle comes while the end of the tone is still on its way out
            if (state == QAudio::IdleState || state == QAudio::StoppedState)
                QTimer::singleShot(500, sink, &QObject::deleteLater);
        });
        sink->start(buffer);
    }

    void setDevice(const QString&) {} // speech can't be played anywhere else there yet either

private:
    QObject owner;
};

#endif

AACTonePlayer::AACTonePlayer()
    : m_output(std::make_unique<Output>())
{
}

AACTonePlayer::~AACTonePlayer() = default;

void AACTonePlayer::play(const AACTone& tone, float volume)
{
    if (!tone.samples.isEmpty() && volume > 0.0f)
        m_output->add(tone.samples, volume);
}

void AACTonePlayer::setDevice(const QString& id)
{
    if (id == m_device)
        return;
    m_device = id;
    m_output->setDevice(id);
}

// -----------------------------
// AACFeedbackEngine methods
// -----------------------------

// Every earcon differs from the others in more than its pitch, so nobody needs
// a good ear for notes to tell them apart. None is longer than 200 ms.
void AACFeedbackEngine::initSounds()
{
    static constexpr double pitches[AACModeFlags::EarconSteps] = { 0.6, 0.77, 1.0, 1.3, 1.7 };
    m_pitch = m_mgr ? qBound(0, m_mgr->modes().earconPitch, AACModeFlags::EarconSteps - 1)
                    : AACModeFlags::EarconNormal;

    auto load = [this](AACTone& tone, std::initializer_list<AACNote> notes) {
        tone.samples = cachedTone(notes, pitches[m_pitch]);
    };

    // Pressing and moving: one short note, because they are heard the most
    load(m_clickSound,  { { 660, 30 } });
    load(m_focusSound,  { { 880, 40 } });
    load(m_adjustSound, { { 1175, 45 } });
    load(m_actionSound, { { 1570, 25 } }); // Clear, Delete word, moving the cursor

    // Backspace goes down, Enter goes up
    load(m_backspaceSound, { { 660, 20 }, { 440, 20 } });
    load(m_enterSound,     { { 784, 20 }, { 1175, 20 } });

    // Short, then long: done
    load(m_dwellSound, { { 784, 25 }, { 0, 25 }, { 784, 90 } });

    // Messages: one long note, or two for a private message. Yours is higher.
    load(m_incomingMessageSound, { { 523, 100 } });
    load(m_privateMessageSound,  { { 523, 50 }, { 0, 40 }, { 523, 50 } });
    load(m_messageSentSound,     { { 1397, 90 } });

    // Coming goes up and going goes down
    load(m_userJoinSound,  { { 784, 45 }, { 0, 25 }, { 1175, 55 } });
    load(m_userLeaveSound, { { 1175, 45 }, { 0, 25 }, { 784, 55 } });

    // Talking: a big step up for on, and down for off
    load(m_transmitOnSound,  { { 350, 35 }, { 700, 45 } });
    load(m_transmitOffSound, { { 700, 35 }, { 350, 45 } });

    // The connection: three notes, down when it is lost and up when it is back
    load(m_connectionLostSound,     { { 659, 55 }, { 494, 55 }, { 370, 70 } });
    load(m_connectionRestoredSound, { { 523, 50 }, { 784, 50 }, { 1047, 60 } });

    // Something went wrong: low and repeated
    load(m_errorSound,       { { 330, 75 }, { 0, 30 }, { 330, 75 } });
    load(m_serverErrorSound, { { 392, 45 }, { 0, 20 }, { 392, 45 }, { 0, 20 }, { 330, 55 } });

    // Changes
    load(m_modeChangeSound,   { { 1047, 35 }, { 0, 25 }, { 1047, 35 } });
    load(m_safetyChangeSound, { { 880, 45 }, { 587, 45 }, { 880, 45 } });
    load(m_helpSound,         { { 587, 45 }, { 880, 45 }, { 587, 45 } });

    // Not used yet
    load(m_screenChangeSound,     { { 698, 110 } });
    load(m_panelToggleSound,      { { 740, 25 }, { 0, 20 }, { 740, 25 } });
    load(m_predictiveUpdateSound, { { 1319, 15 }, { 0, 15 }, { 1319, 15 } });
}

void AACFeedbackEngine::playEffectWithFatigue(const AACTone& tone,
                                              float normalVol,
                                              float fatigueVol)
{
    if (!m_mgr || !m_mgr->modes().auditoryFeedback)
        return;
    m_sinceSound.start();

    if (m_pitch != m_mgr->modes().earconPitch)
        initSounds();

    float volume = m_mgr->modes().fatigueMode ? fatigueVol : normalVol;

    // Base attenuation for scanning sounds
    if (m_mgr->modes().reduceScanningSoundIntensity &&
        isScanningSound(tone))
    {
        volume *= 0.4f;

        // Adaptive: faster scanning → quieter ticks
        const int speed = m_mgr->modes().scanningSpeedMs;
if (speed < 900)
    volume *= 0.8f;
if (speed < 700)
    volume *= 0.65f;
        if (speed < 500)
            volume *= 0.5f;
    }

    volume = qBound(0.0f, volume, 1.0f);

    // The person's own choice. The tones are full strength, so even the
    // loudest is never distorted.
    static constexpr float steps[AACModeFlags::EarconSteps] = { 0.35f, 0.6f, 1.0f, 2.0f, 4.0f };
    const int chosen = qBound(0, m_mgr->modes().earconVolume, AACModeFlags::EarconSteps - 1);
    m_tonePlayer.setDevice(m_mgr->speechConfig().outputDevice); // where they hear their speech
    m_tonePlayer.play(tone, volume * 0.25f * steps[chosen]);
}
bool AACFeedbackEngine::isScanningSound(const AACTone& tone) const
{
    return (&tone == &m_focusSound ||
            &tone == &m_dwellSound ||
            &tone == &m_clickSound);
}
// -----------------------------
// Haptics
// -----------------------------

bool AACFeedbackEngine::screenReaderVibrates() const
{
    const AACModeFlags& m = m_mgr->modes();
    return m.talkBackMode || m.voiceOverMode || m.switchControlScanning;
}

bool AACFeedbackEngine::doHaptic(int strength, HapticSemantic semantic)
{
    const auto& m = m_mgr->modes();

    // A screen reader has its own vibration for moving, so nothing vibrates twice
    if (semantic == HapticSemantic::Background && screenReaderVibrates())
        return false;

    // --- AAC fatigue mode: only what matters most ---
    if (m.fatigueMode && (semantic == HapticSemantic::Background || semantic == HapticSemantic::Typing))
        return false;

    // --- Global feedback mode: suppress all haptics ---
    if (m.globalFeedback)
        return false;

    // Fatigue mode changes the strength there, and only once
    return doHaptic(strength);
}

bool AACFeedbackEngine::doHaptic(int strength)
{
    if (!m_mgr)
        return false;

    // Subtoggle: user disabled haptics
    if (!m_mgr->modes().hapticFeedback)
        return false;

    // --- Fatigue shaping ---
    // If fatigue mode is on (and not TalkBack), soften strong haptics
    if (!m_mgr->modes().talkBackMode && m_mgr->modes().fatigueMode) {
        if (strength > 1)
            strength -= 1;
    }

    // With TalkBack, HapticHelper makes all three stronger. They are not moved up one here, or
    // choosing something would feel like an error.
    strength = qBound(1, strength, 3);
    if (deliver(strength))
        return true;

    // --- Fallback: visual pulse + click ---
    // Most things that vibrate have an earcon too, which may be asked for just after.
    // The click is only for those that would otherwise be silent.
    QTimer::singleShot(0, this, [this]() {
        if (!m_sinceSound.isValid() || m_sinceSound.elapsed() > 200)
            playEffectWithFatigue(m_clickSound);
    });
    emit visualPulseRequested(strength);
    return false;
}

// Vibrates, if there is anything to vibrate with
bool AACFeedbackEngine::deliver(int strength)
{
    m_secondTap.stop(); // something newer is felt instead
    bool delivered = false;

#if defined(Q_OS_WIN)
    // The controller somebody is using comes first, as WinRT could choose another one
    const int inUse = SipPuffQtDevice::slotInUse();
    if (inUse >= 0)
        delivered = HapticBackend_Windows::perform(strength, inUse);
    // Then WinRT (Surface trackpads, modern actuators)
    if (!delivered)
        delivered = HapticBackend_Windows::performWinRT(strength);
    // If WinRT didn't deliver, try XInput (controllers, rumble motors)
    if (!delivered && inUse < 0)
        delivered = HapticBackend_Windows::perform(strength, 0);

#elif defined(Q_OS_IOS)
    delivered = HapticBackend_iOS::perform(strength);

#elif defined(Q_OS_MACOS)
    delivered = HapticBackend_macOS::perform(strength);

#elif defined(Q_OS_ANDROID)
    delivered = HapticBackend_Android::perform(strength);

#elif defined(Q_OS_LINUX)
    delivered = HapticBackend_Linux::perform(strength);

#else
    Q_UNUSED(strength);
#endif

    if (delivered)
        m_sinceVibration.start();
    return delivered;
}

// One soft tap each time scanning moves. Without anything to vibrate with there is no click or
// dimming instead, because on every step that would never stop.
void AACFeedbackEngine::scanStep()
{
    const AACModeFlags& m = m_mgr->modes();
    if (!m.hapticFeedback || !m.vibrateOnScanStep || m.fatigueMode || m.globalFeedback)
        return;
    // In step scanning they have just pressed their switch, and the screen reader says where they are
    if (m.stepScanning && screenReaderVibrates())
        return;
    // What they have just chosen matters more, and going back to the start is felt already
    if (m_secondTap.isActive() || (m_sinceVibration.isValid() && m_sinceVibration.elapsed() < 150))
        return;
#if !defined(Q_OS_MACOS) // nobody can tell whether a finger is there to feel it
    deliver(1);
#endif
}

void AACFeedbackEngine::hapticMove()
{
    doHaptic(1, HapticSemantic::Background);
}

void AACFeedbackEngine::hapticSoft()
{
    doHaptic(1, HapticSemantic::Typing);
}

void AACFeedbackEngine::hapticMedium()
{
    doHaptic(2, HapticSemantic::Confirm);
}

void AACFeedbackEngine::hapticStrong()
{
    doHaptic(3, HapticSemantic::Error);
}

void AACFeedbackEngine::hapticError()
{
    doHaptic(3, HapticSemantic::Error);
}

// A short pulse, a pause, and then a stronger one
void AACFeedbackEngine::playDeepWellHaptic(bool fatigue)
{
    Q_UNUSED(fatigue); // doHaptic makes the second pulse softer in fatigue mode
    if (!m_mgr || m_mgr->modes().globalFeedback)
        return;
    doHaptic(1);
    QTimer::singleShot(75, this, [this]() { doHaptic(3); });
}
// -----------------------------
// Core UI sounds
// -----------------------------

void AACFeedbackEngine::playClick()
{
    if (m_mgr->modes().auditoryFeedback)
        playEffectWithFatigue(m_clickSound);

    if (m_mgr->modes().hapticFeedback)
        hapticSoft();
}

// The same sound as a key, for choosing something without pressing one
void AACFeedbackEngine::playActivate()
{
    if (m_mgr->modes().auditoryFeedback)
        playEffectWithFatigue(m_clickSound);

    if (m_mgr->modes().hapticFeedback)
        hapticMedium();
}

void AACFeedbackEngine::playFocus()
{
    if (m_mgr->modes().auditoryFeedback)
        playEffectWithFatigue(m_focusSound);

    if (m_mgr->modes().hapticFeedback)
        hapticMove();
}

void AACFeedbackEngine::playError()
{
    if (m_mgr->modes().auditoryFeedback)
        playEffectWithFatigue(m_errorSound);

    if (m_mgr->modes().hapticFeedback)
        hapticError();
}

void AACFeedbackEngine::playDwellComplete()
{
    if (m_mgr->modes().auditoryFeedback)
        playEffectWithFatigue(m_dwellSound);

    if (m_mgr->modes().hapticFeedback)
        hapticMedium();
}
void AACFeedbackEngine::playStepAdvance()
{
    if (m_mgr->modes().auditoryFeedback)
        playEffectWithFatigue(m_focusSound);

    if (m_mgr->modes().hapticFeedback)
        hapticMove();
}

// -----------------------------
// Messaging
// -----------------------------

void AACFeedbackEngine::playIncomingMessage()
{
    if (m_mgr->modes().auditoryFeedback)
        playEffectWithFatigue(m_incomingMessageSound);

    if (m_mgr->modes().hapticFeedback)
        hapticSoft();
}

void AACFeedbackEngine::playPrivateMessage()
{
    if (m_mgr->modes().auditoryFeedback)
        playEffectWithFatigue(m_privateMessageSound);

    if (m_mgr->modes().hapticFeedback)
        hapticSoft();
}


// -----------------------------
// User join/leave + transmit
// -----------------------------

void AACFeedbackEngine::playUserJoin()
{
    if (m_mgr->modes().auditoryFeedback)
        playEffectWithFatigue(m_userJoinSound);

    if (m_mgr->modes().hapticFeedback)
        hapticSoft();
}

void AACFeedbackEngine::playUserLeave()
{
    if (m_mgr->modes().auditoryFeedback)
        playEffectWithFatigue(m_userLeaveSound);

    if (m_mgr->modes().hapticFeedback)
        hapticSoft();
}

void AACFeedbackEngine::playTransmitOn()
{
    if (m_mgr->modes().auditoryFeedback)
        playEffectWithFatigue(m_transmitOnSound);

    if (m_mgr->modes().hapticFeedback)
        hapticMedium();
}

void AACFeedbackEngine::playTransmitOff()
{
    if (m_mgr->modes().auditoryFeedback)
        playEffectWithFatigue(m_transmitOffSound);

    if (m_mgr->modes().hapticFeedback)
        hapticSoft();
}


// -----------------------------
// Polish earcons
// -----------------------------

void AACFeedbackEngine::playScreenChange()
{
    if (m_mgr->modes().auditoryFeedback)
        playEffectWithFatigue(m_screenChangeSound);

    if (m_mgr->modes().hapticFeedback)
        hapticMove();
}

void AACFeedbackEngine::playMessageSent()
{
    if (m_mgr->modes().auditoryFeedback)
        playEffectWithFatigue(m_messageSentSound);

    if (m_mgr->modes().hapticFeedback)
        hapticMedium();
}

void AACFeedbackEngine::playAdjust()
{
    if (m_mgr->modes().auditoryFeedback)
        playEffectWithFatigue(m_adjustSound);

    if (m_mgr->modes().hapticFeedback)
        hapticSoft();
}

void AACFeedbackEngine::playPredictiveUpdate()
{
    if (m_mgr->modes().auditoryFeedback)
        playEffectWithFatigue(m_predictiveUpdateSound);

    if (m_mgr->modes().hapticFeedback)
        hapticSoft();
}

void AACFeedbackEngine::playModeChange()
{
    if (m_mgr->modes().auditoryFeedback)
        playEffectWithFatigue(m_modeChangeSound);

    if (m_mgr->modes().hapticFeedback)
        hapticMedium();
}

void AACFeedbackEngine::playSafetyChange()
{
    if (m_mgr->modes().auditoryFeedback)
        playEffectWithFatigue(m_safetyChangeSound);

    if (m_mgr->modes().hapticFeedback)
        hapticError();
}

void AACFeedbackEngine::playHelp()
{
    if (m_mgr->modes().auditoryFeedback)
        playEffectWithFatigue(m_helpSound);

    if (m_mgr->modes().hapticFeedback)
        hapticMedium();
}

void AACFeedbackEngine::playPanelToggle()
{
    if (m_mgr->modes().auditoryFeedback)
        playEffectWithFatigue(m_panelToggleSound);

    if (m_mgr->modes().hapticFeedback)
        hapticSoft();
}

void AACFeedbackEngine::playBackspace()
{
    if (m_mgr->modes().auditoryFeedback)
        playEffectWithFatigue(m_backspaceSound);

    // Two soft taps, so that deleting does not feel like typing
    if (doHaptic(1, HapticSemantic::Typing))
        m_secondTap.start(120);
}

void AACFeedbackEngine::playEnter()
{
    if (m_mgr->modes().auditoryFeedback)
        playEffectWithFatigue(m_enterSound);

    if (m_mgr->modes().hapticFeedback)
        hapticMedium();
}

void AACFeedbackEngine::playAction()
{
    if (m_mgr->modes().auditoryFeedback)
        playEffectWithFatigue(m_actionSound);

    if (m_mgr->modes().hapticFeedback)
        hapticMedium();
}

// The same sound, but moving is soft
void AACFeedbackEngine::playMoveCursor()
{
    if (m_mgr->modes().auditoryFeedback)
        playEffectWithFatigue(m_actionSound);

    if (m_mgr->modes().hapticFeedback)
        hapticSoft();
}

void AACFeedbackEngine::playConnectionLost()
{
    if (m_mgr->modes().auditoryFeedback)
        playEffectWithFatigue(m_connectionLostSound);

    if (m_mgr->modes().hapticFeedback)
        hapticError();
}

void AACFeedbackEngine::playConnectionRestored()
{
    if (m_mgr->modes().auditoryFeedback)
        playEffectWithFatigue(m_connectionRestoredSound);

    if (m_mgr->modes().hapticFeedback)
        hapticMedium();
}

void AACFeedbackEngine::playServerError()
{
    if (m_mgr->modes().auditoryFeedback)
        playEffectWithFatigue(m_serverErrorSound);

    if (m_mgr->modes().hapticFeedback)
        hapticError();
}

// -----------------------------
// AACSpeechOutput
// -----------------------------

#if defined(Q_OS_WIN)

struct AACSpeechOutput::Player
{
    explicit Player(AACSpeechOutput* o)
        : owner(o)
        , sound(22050, [this](int number, qsizetype sample) { heard(number, sample); })
        , maker([this](int number, const AACSpeechPiece& piece) { play(number, piece); })
    {
    }

    // On the thread that makes the speech
    void play(int number, const AACSpeechPiece& piece)
    {
        bool first = false;
        {
            std::lock_guard<std::mutex> lock(mutex);
            first = wordsOf != number;
            if (first) {
                words.clear();
                wordsOf = number;
                nextWord = 0;
            }
            words += piece.words;
        }
        if (first || piece.failed) {
            const State state = piece.failed ? Error : Speaking;
            QMetaObject::invokeMethod(owner, [this, number, state]() {
                if (number == owner->m_number)
                    owner->setState(state);
            }, Qt::QueuedConnection);
        }
        if (!piece.failed)
            sound.addSpeech(number, piece.pcm, piece.sampleRate, piece.last);
    }

    // On the thread of the speakers. Only news goes to the screen's thread.
    void heard(int number, qsizetype sample)
    {
        QList<AACSpeechPiece::Word> begun;
        {
            std::lock_guard<std::mutex> lock(mutex);
            while (wordsOf == number && nextWord < words.size()
                   && (sample < 0 || words.at(nextWord).frame <= sample))
                begun.append(words.at(nextWord++));
        }
        if (begun.isEmpty() && sample >= 0)
            return;
        QMetaObject::invokeMethod(owner, [this, number, sample, begun]() {
            for (const auto& word : begun)
                if (number == owner->m_number)
                    emit owner->sayingWord(owner->m_text.mid(word.start, word.length), word.start, word.length);
            if (sample < 0 && number == owner->m_number)
                owner->setState(Ready);
        }, Qt::QueuedConnection);
    }

    AACSpeechOutput* owner;
    std::mutex mutex;
    QList<AACSpeechPiece::Word> words;
    int wordsOf = 0;
    int nextWord = 0;
    AACSoundOutput sound;
    AACSpeechMaker maker; // goes first, as it uses the rest
};

AACSpeechOutput::AACSpeechOutput(QObject* parent)
    : QObject(parent)
    , m_player(std::make_unique<Player>(this))
{
    voices();
    if (!m_voices.isEmpty())
        m_voice = m_voices.first();
}

QList<AACVoice> AACSpeechOutput::voices()
{
    return m_voices = aacWindowsVoices();
}

void AACSpeechOutput::say(const QString& text)
{
    if (text.trimmed().isEmpty()) {
        stop();
        return;
    }
    m_text = text;
    emit aboutToSpeak();
    m_player->sound.expectSpeech(++m_number);
    m_player->maker.make(m_number, text, m_voice, m_rate, m_pitch);
    setState(Synthesizing);
}

void AACSpeechOutput::stop()
{
    ++m_number;
    m_player->maker.cancel();
    m_player->sound.expectSpeech(0);
    setState(Ready);
}

void AACSpeechOutput::setVoice(const AACVoice& voice) { m_voice = voice; }
void AACSpeechOutput::setRate(double rate) { m_rate = rate; }
void AACSpeechOutput::setPitch(double pitch) { m_pitch = pitch; }

void AACSpeechOutput::setVolume(double volume)
{
    m_volume = volume;
    m_player->sound.setSpeechVolume(float(volume));
}

void AACSpeechOutput::setDevice(const QString& id)
{
    if (id == m_device)
        return;
    m_device = id;
    m_player->sound.setDevice(id);
}

QList<AACOutputDevice> AACSpeechOutput::devices()
{
    using Microsoft::WRL::ComPtr;
    QList<AACOutputDevice> found;
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    {
        ComPtr<IMMDeviceEnumerator> all;
        ComPtr<IMMDeviceCollection> ready;
        UINT count = 0;
        if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&all)))
            && SUCCEEDED(all->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &ready)))
            ready->GetCount(&count);
        for (UINT i = 0; i < count; ++i) {
            ComPtr<IMMDevice> device;
            ComPtr<IPropertyStore> properties;
            LPWSTR id = nullptr;
            if (FAILED(ready->Item(i, &device)) || FAILED(device->GetId(&id)))
                continue;
            AACOutputDevice one { QString::fromWCharArray(id), QString() };
            CoTaskMemFree(id);
            PROPVARIANT name;
            PropVariantInit(&name);
            if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &properties))
                && SUCCEEDED(properties->GetValue(PKEY_Device_FriendlyName, &name)) && name.vt == VT_LPWSTR)
                one.name = QString::fromWCharArray(name.pwszVal);
            PropVariantClear(&name);
            if (!one.name.isEmpty())
                found.append(one);
        }
    }
    if (SUCCEEDED(com))
        CoUninitialize();
    return found;
}

#else

// Planned: each system's own speech and sound, as on Windows. Until then Qt speaks, and always
// where the computer plays sound.
struct AACSpeechOutput::Player
{
    QTextToSpeech tts;
};

static AACVoice voiceFromQt(const QVoice& voice)
{
    AACVoice one { voice.name() + voice.locale().name(), voice.name(), voice.locale(), QString(), QStringLiteral("Qt") };
    if (voice.gender() != QVoice::Unknown)
        one.details = QVoice::genderName(voice.gender());
    return one;
}

AACSpeechOutput::AACSpeechOutput(QObject* parent)
    : QObject(parent)
    , m_player(std::make_unique<Player>())
{
    QTextToSpeech* tts = &m_player->tts;
    connect(tts, &QTextToSpeech::stateChanged, this, [this](QTextToSpeech::State state) {
        setState(state == QTextToSpeech::Error ? Error
                 : state == QTextToSpeech::Synthesizing ? Synthesizing
                 : state == QTextToSpeech::Speaking ? Speaking : Ready);
    });
    connect(tts, &QTextToSpeech::sayingWord, this,
            [this](const QString& word, qsizetype, qsizetype start, qsizetype length) {
        emit sayingWord(word, start, length);
    });
    m_voice = voiceFromQt(tts->voice());
    voices();
}

QList<AACVoice> AACSpeechOutput::voices()
{
    m_voices = { m_voice };
    QList<QVoice> all = m_player->tts.availableVoices(); // the computer's own language first
    all += m_player->tts.findVoices();
    for (const QVoice& voice : std::as_const(all)) {
        const AACVoice one = voiceFromQt(voice);
        if (std::none_of(m_voices.cbegin(), m_voices.cend(), [&](const AACVoice& v) { return v.id == one.id; }))
            m_voices.append(one);
    }
    return m_voices;
}

void AACSpeechOutput::say(const QString& text)
{
    m_text = text;
    emit aboutToSpeak();
    m_player->tts.say(text);
}

void AACSpeechOutput::stop() { m_player->tts.stop(); }

void AACSpeechOutput::setVoice(const AACVoice& voice)
{
    m_voice = voice;
    const QList<QVoice> all = m_player->tts.findVoices();
    for (const QVoice& one : all)
        if (voiceFromQt(one).id == voice.id && one != m_player->tts.voice())
            m_player->tts.setVoice(one);
}

void AACSpeechOutput::setRate(double rate)
{
    m_rate = rate;
    m_player->tts.setRate(aacQtSpeechRate(rate));
}

void AACSpeechOutput::setPitch(double pitch)
{
    m_pitch = pitch;
    m_player->tts.setPitch(pitch);
}

void AACSpeechOutput::setVolume(double volume)
{
    m_volume = volume;
    m_player->tts.setVolume(volume);
}

void AACSpeechOutput::setDevice(const QString& id) { m_device = id; }
QList<AACOutputDevice> AACSpeechOutput::devices() { return {}; }

#endif

AACSpeechOutput::~AACSpeechOutput() = default;

void AACSpeechOutput::setState(State state)
{
    if (state == m_state)
        return;
    m_state = state;
    emit stateChanged(state);
}

AACSpeechEngine::AACSpeechEngine(AACAccessibilityManager* mgr, QObject* parent)
    : QObject(parent)
    , m_mgr(mgr)
{
    m_tts = new AACSpeechOutput(this);
    m_defaultVoice = m_tts->voice();
    keyboardLanguageChanged();
    connect(m_tts, &AACSpeechOutput::stateChanged, this, &AACSpeechEngine::stateChanged);
    connect(m_tts, &AACSpeechOutput::stateChanged,
            this, [this](AACSpeechOutput::State st) {
                if (st == AACSpeechOutput::Speaking)
                    emit speechStarted(QString());
                else if (st == AACSpeechOutput::Ready) {
                    emit speechFinished(QString());
                    if (m_speaking) {
                        m_speaking = false;
                        emit speechFinished(m_spokenNotice);
                    }
                    if (!m_answer.isEmpty() || !m_queue.isEmpty())
                        m_noticeTimer.start(1);
                }
            });
    connect(m_tts, &AACSpeechOutput::aboutToSpeak, this, [this]() {
        m_otherSpeech = !m_sayingWaiting;
        m_ownWords = m_sayingOwn;
        m_theirWords = m_sayingTheirs;
        m_saidPassword = m_sayingWaiting && m_waitingKind == Waiting::Password;
        m_sinceSpeech.restart();
    });
    // Once the last word begins, the name before it has been heard
    connect(m_tts, &AACSpeechOutput::sayingWord, this,
            [this](const QString&, qsizetype start, qsizetype length) {
        if (!m_otherSpeech && start + length >= m_nameLength)
            m_nameSaidLast = false;
    });
    m_waitingTimer.setSingleShot(true);
    connect(&m_waitingTimer, &QTimer::timeout, this, &AACSpeechEngine::speakWaiting);
    m_readerTimer.setSingleShot(true);
    connect(&m_readerTimer, &QTimer::timeout, this, &AACSpeechEngine::tellReaderHelp);
    m_noticeTimer.setSingleShot(true);
    connect(&m_noticeTimer, &QTimer::timeout, this, &AACSpeechEngine::speakWaitingNotices);
    m_newsTimer.setSingleShot(true);
    connect(&m_newsTimer, &QTimer::timeout, this, &AACSpeechEngine::speakWaitingNews);
}

bool AACSpeechEngine::shouldSpeakScanning() const
{
    const AACModeFlags m = m_mgr->modes();

    // --- Platform screenreader suppression ---
    if (m.talkBackMode)
        return false;

    if (m.voiceOverMode)
        return false;

    if (m.switchControlScanning)
        return false;

    // --- AAC fatigue mode: scanning speech becomes softer or suppressed ---
    if (m.fatigueMode)
        return false;

    // --- Global feedback mode: visual pulses only ---
    if (m.globalFeedback)
        return false;

    // --- User preference: auditory feedback must be enabled ---
    return m.auditoryFeedback;
}
void AACSpeechEngine::speak(const QString& text)
{
    m_sayingOwn = !m_sayingWaiting; // a preview or a name is not a message
    sayMessage(text);
    m_sayingOwn = false;
}

void AACSpeechEngine::sayMessage(const QString& text)
{
    if (!m_tts)
        return;

    AACSpeechConfig cfg = m_cfg;
    cfg.rate += m_faster;
    bool fatigue = m_mgr->modes().fatigueMode;

    // ============================================================
    // 1. Fatigue‑aware shaping preset
    // ============================================================
    if (fatigue) {
        cfg.rate   -= 0.15;
        cfg.pitch  -= 0.10;
        cfg.volume *= 0.80;
        cfg.intonationRange *= 0.85;
        cfg.sibilanceSmoothing += 0.10f;
    }

    // ============================================================
    // 2. Fatigue‑aware reading mode (long utterances)
    // ============================================================
    bool longText = text.length() > 40;
    if (fatigue && longText) {
        cfg.rate   -= 0.20;
        cfg.pitch  -= 0.10;
        cfg.volume *= 0.85;
        cfg.intonationRange *= 0.80;
    }

    // Apply shaping
    setRate(cfg.rate);
    m_tts->setPitch(qBound(-1.0, cfg.pitch, 1.0));

    // ============================================================
    // Fade‑in (two‑step, AAC‑safe)
    // ============================================================
    if (fatigue) {
        m_tts->setVolume(cfg.volume * 0.3);
        m_tts->say(spokenText(text));

        QTimer::singleShot(90, [this, cfg]() {
            if (m_tts)
                m_tts->setVolume(cfg.volume * 0.7);
        });

        QTimer::singleShot(180, [this, cfg]() {
            if (m_tts)
                m_tts->setVolume(cfg.volume);
        });

    } else {
        m_tts->setVolume(cfg.volume);
        m_tts->say(spokenText(text));
    }
}

void AACSpeechEngine::speak(const QString& text, SpeechPriority priority)
{
    if (priority != SpeechPriority::Preview) {
        if (priority == SpeechPriority::User)
            speak(text);
        else
            speakNotification(text, priority);
        return;
    }
    if (isSpeaking() || sayingMessage())
        return;
    // It is not a message, so the next name or scanning label does not wait for it
    m_nameSaidLast = false;
    m_sayingWaiting = true;
    speak(text);
    m_sayingWaiting = false;
}

bool AACSpeechEngine::isSpeaking() const
{
    return m_tts && (m_tts->state() == AACSpeechOutput::Speaking
                     || m_tts->state() == AACSpeechOutput::Synthesizing);
}

// In another program the screen reader hears nothing from here, so then the app says it
bool AACSpeechEngine::readerListens() const
{
    return m_notices == Notices::All && QAccessible::isActive() && m_mgr->focusManager()
        && m_mgr->focusManager()->canAnnounce();
}

void AACSpeechEngine::sayNotice(const QString& text)
{
    // Only the person's own words are in the app's voice when a screen reader is running
    if (!m_sayingOwn && readerListens()) {
        m_mgr->focusManager()->announce(text);
        return;
    }

    if (!m_tts)
        return;

    AACSpeechConfig cfg = m_cfg;
    bool fatigue = m_mgr->modes().fatigueMode;

    // 1. Fatigue‑aware shaping preset
    if (fatigue) {
        cfg.rate   -= 0.15;
        cfg.pitch  -= 0.10;
        cfg.volume *= 0.80;
        cfg.intonationRange *= 0.85;
        cfg.sibilanceSmoothing += 0.10f;
    }

    // 2. Notification‑specific softening
    if (fatigue) {
        cfg.rate   -= 0.10;
        cfg.pitch  -= 0.15;
        cfg.volume *= 0.75;
    }

    setRate(cfg.rate);
    m_tts->setPitch(qBound(-1.0, cfg.pitch, 1.0));

    // 3. Fade‑in
    if (fatigue) {
        m_tts->setVolume(cfg.volume * 0.3);
        m_tts->say(spokenText(text));

        QTimer::singleShot(90, [this, cfg]() {
            if (m_tts)
                m_tts->setVolume(cfg.volume * 0.7);
        });

        QTimer::singleShot(180, [this, cfg]() {
            if (m_tts)
                m_tts->setVolume(cfg.volume);
        });

    } else {
        m_tts->setVolume(cfg.volume);
        m_tts->say(spokenText(text));
    }
}
void AACSpeechEngine::setNotices(Notices notices)
{
    m_notices = notices;
    if (notices != Notices::All) {
        m_answer.clear();
        m_news.clear();
        m_queue.removeIf([](const SpeechItem& item) {
            return item.priority != SpeechPriority::User && item.priority != SpeechPriority::Critical
                && item.priority != SpeechPriority::Message;
        });
    }
    if (notices != Notices::Wait && !m_queue.isEmpty())
        m_noticeTimer.start(100);
}

bool AACSpeechEngine::hasMoreToSay() const
{
    return isSpeaking() || !m_queue.isEmpty();
}

void AACSpeechEngine::speakMessage(const QString& text, const QString& withoutWords)
{
    keepForLater({text, SpeechPriority::Message, withoutWords});
}

void AACSpeechEngine::hidePrivateMessages()
{
    for (SpeechItem& item : m_queue)
        if (!item.withoutWords.isEmpty())
            item.text = std::exchange(item.withoutWords, QString());
    if (m_theirsPrivate && readingMessage())
        stop();
}

void AACSpeechEngine::stopMessages()
{
    m_queue.removeIf([](const SpeechItem& item) { return item.priority == SpeechPriority::Message; });
    stop();
}

void AACSpeechEngine::speakAsked(const QString& text)
{
    m_theirWords = false;
    speakNotification(text);
}

void AACSpeechEngine::speakNotification(const QString& text)
{
    if (m_notices != Notices::All)
        return;
    if (sayingOwnWords() || readingMessage()) {
        m_answer = text;
        m_noticeTimer.start(100);
        return;
    }
    m_answer.clear();
    sayNotice(text);
}

void AACSpeechEngine::speakNotification(const QString& text, SpeechPriority p)
{
    if (m_notices != Notices::All && p != SpeechPriority::User) {
        if (p == SpeechPriority::Critical)
            keepForLater({text, p}); // one after the other
        return;
    }

    // Only the person's own words may take the place of their own words, or of a message
    if (p != SpeechPriority::User && (sayingOwnWords() || readingMessage())) {
        if (p > SpeechPriority::Confirm)
            speakNotification(text);
        else
            keepForLater({text, p});
        return;
    }

    // Something more important is being said. What the person says themself goes first after it.
    if (m_speaking && p > m_currentPriority) {
        if (p == SpeechPriority::User)
            m_queue.prepend({text, p});
        else
            queueOnce({text, p});
        return;
    }

    // After the person's own words, what happened meanwhile is said one after the other
    if (m_catchingUp && p <= SpeechPriority::Confirm) {
        keepForLater({text, p});
        return;
    }

    sayItem({text, p});
}

void AACSpeechEngine::speakEvent(const QString& text, bool important)
{
    if (m_notices != Notices::All) {
        if (important)
            keepForLater({text, SpeechPriority::Critical});
        return;
    }
    if (sayingOwnWords() || readingMessage() || m_catchingUp)
        keepForLater({text, SpeechPriority::System});
    else
        speakNotification(text);
}

void AACSpeechEngine::speakAtOnce(const QString& text)
{
    takeFocusName();
    m_answer.clear();
    m_readerHelp.clear();
    if (readerListens()) {
        if (isSpeaking())
            stop(); // two voices at once can't be followed
        m_mgr->focusManager()->announce(text);
        return;
    }
    sayNotice(text);
}

// Everything that happened is kept, in order. If the same thing happened again, only the last
// time counts, so that "Transmit on" is never said after the microphone was turned off. Somebody
// can write the same message twice, though, and problems do not wait for long messages.
void AACSpeechEngine::queueOnce(const SpeechItem& item)
{
    if (item.priority == SpeechPriority::Message) {
        m_queue.enqueue(item);
        return;
    }
    m_queue.removeIf([&item](const SpeechItem& waiting) {
        return waiting.text == item.text && waiting.priority != SpeechPriority::User
            && waiting.priority != SpeechPriority::Message;
    });
    qsizetype place = m_queue.size();
    if (item.priority == SpeechPriority::Critical)
        for (place = 0; place < m_queue.size() && m_queue.at(place).priority != SpeechPriority::Message; ++place) {}
    m_queue.insert(place, item);
}

void AACSpeechEngine::keepForLater(const SpeechItem& item)
{
    queueOnce(item);
    m_catchingUp = true;
    if (!m_noticeTimer.isActive())
        m_noticeTimer.start(100);
}

void AACSpeechEngine::sayItem(const SpeechItem& item)
{
    // A screen reader does not tell when it has finished, but it says everything in order
    if (item.priority != SpeechPriority::User && readerListens()) {
        sayNotice(item.text);
        return;
    }

    m_currentPriority = item.priority;
    m_speaking = true;
    m_spokenNotice = item.text;
    emit speechStarted(item.text);

    m_sayingOwn = item.priority == SpeechPriority::User;
    m_sayingTheirs = item.priority == SpeechPriority::Message;
    m_theirsPrivate = !item.withoutWords.isEmpty();
    sayNotice(item.text);
    m_sayingOwn = m_sayingTheirs = false;
}

// First the answer to what the person did last, and then what happened, one after the other
void AACSpeechEngine::speakWaitingNotices()
{
    if (m_notices == Notices::Wait || (m_answer.isEmpty() && m_queue.isEmpty()))
        return;

    // As below, a voice may not say straight away that it is speaking
    if (isSpeaking() || (m_sinceSpeech.isValid() && m_sinceSpeech.elapsed() < 400)) {
        m_noticeTimer.start(100);
        return;
    }

    if (!m_answer.isEmpty()) {
        const QString answer = m_answer;
        m_answer.clear();
        sayNotice(answer);
    } else {
        sayItem(m_queue.dequeue());
    }
    m_catchingUp = m_catchingUp && !m_queue.isEmpty();
    if (!m_queue.isEmpty())
        m_noticeTimer.start(100);
}

void AACSpeechEngine::speakScanningRow(const QString& label)
{
    speakScanning(label, 0.1, 0.8);
}

void AACSpeechEngine::speakScanningItem(const QString& label)
{
    speakScanning(label, 0.05, 0.9);
}

void AACSpeechEngine::speakScanningHelp(const QString& help)
{
    if (QAccessible::isActive()) {
        speakScanningItem(help); // the screen reader has already said the name
        return;
    }
    const QString name = takeFocusName();
    speakScanningItem(name.isEmpty() || help.contains(name, Qt::CaseInsensitive)
                          ? help : name + QStringLiteral(". ") + help);
}

void AACSpeechEngine::speakScanning(const QString& label, double faster, double volume)
{
    if (!m_mgr || !m_tts || label.isEmpty() || !shouldSpeakScanning())
        return;
    if (QAccessible::isActive()) {
        speakHelp(label, false); // the screen reader says it
        return;
    }
    m_waitingFaster = faster;
    m_waitingVolume = volume;
    sayWhenFree(label, Waiting::Scanning);
}

void AACSpeechEngine::sayScanning(const QString& label)
{
    AACSpeechConfig cfg = m_cfg;
    cfg.rate += m_waitingFaster;
    cfg.volume *= m_waitingVolume;
    lowIntensityShaping(cfg);

    setRate(cfg.rate);
    m_tts->setPitch(qBound(-1.0, cfg.pitch, 1.0));
    m_tts->setVolume(cfg.volume);

    m_tts->say(label.size() == 1 ? label : spokenText(label)); // a key can be one letter
}

bool AACSpeechEngine::shouldSpeakFocus() const
{
    // A screen reader already says what has focus
    if (QAccessible::isActive())
        return false;

    const AACModeFlags m = m_mgr->modes();
    if (m.talkBackMode || m.voiceOverMode || m.switchControlScanning || m.globalFeedback)
        return false;

    // While scanning, the scanning speech settings decide
    return !m.scanning || shouldSpeakScanning();
}

void AACSpeechEngine::speakPassword(const QString& text)
{
    if (readerListens()) {
        m_mgr->focusManager()->announce(text);
        return;
    }
    if (!m_tts || text.isEmpty())
        return;
    takeFocusName();
    sayWhenFree(text, Waiting::Password);
}

void AACSpeechEngine::speakFocusName(const QString& name, bool askedFor)
{
    const bool says = shouldSpeakFocus() || (askedFor && !QAccessible::isActive());
    m_focusName = m_mgr && m_tts && says ? name : QString();
    // Moving to a key without a name must not lose the word just typed
    if (m_focusName.isEmpty() && m_waitingKind != Waiting::Name && m_waitingKind != Waiting::Scanning)
        return;
    m_nameSaidLast = true;
    sayWhenFree(m_focusName, Waiting::Name);
}

void AACSpeechEngine::speakValue(const QString& value, const QString& name)
{
    if (!m_tts || value.isEmpty() || !shouldSpeakFocus())
        return;
    // A quick change would cut the name off, and a number alone does not say what it is for
    m_nameSaidLast = m_nameSaidLast && !name.isEmpty()
        && (!m_waiting.isEmpty() || isSpeaking() || m_sinceSpeech.elapsed() < 400);
    //: The name of a control and what it is set to, such as "Sound volume, Loud"
    sayWhenFree(m_nameSaidLast ? tr("%1, %2").arg(name, value) : value, Waiting::Name);
}

void AACSpeechEngine::speakPreview(const QString& text, double faster)
{
    if (!m_tts)
        return;
    m_waitingFaster = faster;
    sayWhenFree(text, Waiting::Preview);
}

void AACSpeechEngine::sayWhenFree(const QString& text, Waiting kind)
{
    m_waiting = text;
    m_waitingKind = kind;
    speakWaiting();
}

QString AACSpeechEngine::takeFocusName()
{
    const QString name = m_focusName;
    m_focusName.clear();
    if (m_waitingKind == Waiting::Name || m_waitingKind == Waiting::Scanning)
        m_waiting.clear();
    return name;
}

bool AACSpeechEngine::screenReaderSaysTyping() const
{
    return QAccessible::isActive() || m_mgr->modes().talkBackMode || m_mgr->modes().voiceOverMode;
}

void AACSpeechEngine::speakTyped(const QString& text, bool isLetter)
{
    if (!m_tts || text.trimmed().isEmpty() || screenReaderSaysTyping())
        return;
    sayWhenFree(text, isLetter ? Waiting::Letter : Waiting::Word);
}

void AACSpeechEngine::speakHelp(const QString& help, bool withName)
{
    if (QAccessible::isActive()) {
        // While scanning moves by itself, there is only time for the name, which the screen
        // reader says anyway. It would fall further and further behind with the help too.
        QAccessibleInterface* control =
            QAccessible::queryAccessibleInterface(m_mgr->focusManager()->current());
        if (m_mgr->inputController() && m_mgr->inputController()->isScanningByItself()
            && control && !control->text(QAccessible::Name).isEmpty()) {
            m_readerHelp.clear();
            return;
        }
        // A moment later, because hearing that the focus has moved would cut it off
        m_readerHelp = help;
        m_readerTimer.start(100);
        return;
    }
    const QString name = withName ? takeFocusName() : QString();
    sayWhenFree(name.isEmpty() ? help : name + QStringLiteral(". ") + help, Waiting::Name);
}

// The screen reader says the help instead of the app. It has already said the control's name.
void AACSpeechEngine::tellReaderHelp()
{
    if (m_readerHelp.isEmpty())
        return;
    if (sayingOwnWords()) {
        m_readerTimer.start(100);
        return;
    }
    const QString help = m_readerHelp;
    m_readerHelp.clear();

    // It reads a control's name and description too, so the same words are not said twice
    AACFocusManager* focus = m_mgr->focusManager();
    if (QAccessibleInterface* control = QAccessible::queryAccessibleInterface(focus->current())) {
        const QString read = control->text(QAccessible::Name) + QLatin1Char('\n')
            + control->text(QAccessible::Description);
        if (read.contains(help.trimmed(), Qt::CaseInsensitive))
            return;
    }
    focus->announce(help);
}

// Windows voices take up to a fifth of a second to say that they are speaking
bool AACSpeechEngine::sayingMessage() const
{
    return m_otherSpeech && (isSpeaking() || m_sinceSpeech.elapsed() < 400);
}

bool AACSpeechEngine::sayingOwnWords() const
{
    return m_ownWords && sayingMessage();
}

bool AACSpeechEngine::readingMessage() const
{
    return m_theirWords && sayingMessage();
}

// Names, help on arriving, values, scanning, typing and previews never cut off a message. They wait, and only the
// newest is said.
void AACSpeechEngine::speakWaiting()
{
    if (m_waiting.isEmpty())
        return;

    if (sayingMessage() || !m_answer.isEmpty() || !m_queue.isEmpty()) {
        m_waitingTimer.start(100);
        return;
    }

    // When the app moves by itself, the next key must not cut off which letter went in or out.
    // Somebody who moves by themself has heard enough.
    if (m_saidPassword && m_waitingKind == Waiting::Name && m_mgr->inputController()
        && m_mgr->inputController()->isScanningByItself()
        && (isSpeaking() || m_sinceSpeech.elapsed() < 400)) {
        m_waitingTimer.start(100);
        return;
    }

    const QString words = m_waiting;
    m_waiting.clear();
    m_sayingWaiting = true;
    m_sayingLetter = m_waitingKind == Waiting::Letter || m_waitingKind == Waiting::Password;
    m_nameLength = spokenText(words).size();
    if (m_waitingKind == Waiting::Preview) {
        m_faster = m_waitingFaster;
        speak(words); // the same as a message, so that it is what other people will hear
        m_faster = 0.0;
    } else if (m_waitingKind == Waiting::Scanning) {
        if (shouldSpeakScanning()) // it may have been turned off while this waited
            sayScanning(words);
    } else {
        sayNotice(words);
    }
    m_sayingWaiting = m_sayingLetter = false;
}

void AACSpeechEngine::speakNews(const QString& text)
{
    if (m_notices != Notices::All)
        return;
    m_news = text;
    speakWaitingNews();
}

void AACSpeechEngine::speakWaitingNews()
{
    if (m_news.isEmpty() || !m_tts)
        return;

    // As above, a voice may not say straight away that it is speaking
    if (isSpeaking() || (m_sinceSpeech.isValid() && m_sinceSpeech.elapsed() < 400)) {
        m_newsTimer.start(100);
        return;
    }

    const QString news = m_news;
    m_news.clear();
    sayNotice(news);
}

void AACSpeechEngine::stop()
{
    if (!m_tts)
        return;
    // What happened meanwhile is still worth knowing, but names and answers are not
    m_waiting.clear();
    m_answer.clear();
    m_readerHelp.clear();
    m_ownWords = m_theirWords = m_otherSpeech = false;
    m_tts->stop();
}

QString AACSpeechEngine::spokenText(const QString& text) const
{
    if (m_sayingLetter || text.isEmpty() || m_cfg.pronunciations.isEmpty())
        return text;

    // Capitals and extra spaces make no difference. The newest line for a word counts, and a
    // word without a sound yet is said as usual.
    QMap<QString, QString> sounds;
    for (const auto& entry : m_cfg.pronunciations) {
        const QString word = entry.first.normalized(QString::NormalizationForm_C).simplified().toCaseFolded();
        if (!word.isEmpty() && !entry.second.trimmed().isEmpty())
            sounds.insert(word, entry.second.trimmed());
    }
    if (sounds.isEmpty())
        return text;

    // Longest first, so that "New York City" is found before "New York"
    QStringList words = sounds.keys();
    std::stable_sort(words.begin(), words.end(),
                     [](const QString& a, const QString& b) { return a.size() > b.size(); });
    for (QString& word : words) {
        QStringList parts = word.split(QLatin1Char(' '));
        for (QString& part : parts)
            part = QRegularExpression::escape(part);
        word = parts.join(QStringLiteral("\\s+"));
    }

    // Whole words only, in every alphabet: "Al" must not change "Also"
    const QRegularExpression whole(
        QStringLiteral("(?<![\\p{L}\\p{M}\\p{N}_])(?:%1)(?![\\p{L}\\p{M}\\p{N}_])").arg(words.join(QLatin1Char('|'))),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);

    // One pass, so that a sound is never changed again by another word
    const QString written = text.normalized(QString::NormalizationForm_C);
    QString spoken;
    qsizetype done = 0;
    for (auto it = whole.globalMatch(written); it.hasNext();) {
        const QRegularExpressionMatch match = it.next();
        const QString word = match.captured();
        spoken += QStringView(written).mid(done, match.capturedStart() - done);
        spoken += sounds.value(word.simplified().toCaseFolded(), word);
        done = match.capturedEnd();
    }
    return spoken + written.mid(done);
}

void AACSpeechEngine::setVoice(const QString& voiceName, const QString& language)
{
    if (!m_tts || voiceName.isEmpty())
        return;

    const QList<AACVoice> voices = m_tts->knownVoices();
    const AACVoice* found = nullptr;
    for (const AACVoice& v : voices) {
        if (v.name != voiceName)
            continue;
        if (v.locale.name() == language) {
            found = &v;
            break;
        }
        if (!found)
            found = &v;
    }
    if (found && found->id != m_tts->voice().id)
        m_tts->setVoice(*found);
    keyboardLanguageChanged();
}

// Some voices do not say which language they are for. Those are taken to be right.
static bool speaks(const AACVoice& voice, const QString& languageCode)
{
    const auto family = [](QLocale::Language language) {
        return language == QLocale::NorwegianNynorsk ? QLocale::NorwegianBokmal
             : language == QLocale::Bosnian          ? QLocale::Croatian
                                                     : language;
    };
    const QLocale::Language spoken = voice.locale.language();
    return spoken == QLocale::C || spoken == QLocale::AnyLanguage
        || family(spoken) == family(QLocale(languageCode).language());
}

bool AACSpeechEngine::voiceSpeaksKeyboardLanguage() const
{
    return !m_tts || speaks(m_tts->voice(), AACKeyboardLanguages::chosen().code);
}

QString AACSpeechEngine::voiceProblem(const QString& languageCode, const QString& name) const
{
    if (!m_tts || speaks(m_tts->voice(), languageCode))
        return QString();
    //: %1 is a language, such as French
    return tr("Your voice does not speak %1").arg(name);
}

QString AACSpeechEngine::voiceAdvice(const QString& languageCode) const
{
    const QList<AACVoice> voices = m_tts ? m_tts->knownVoices() : QList<AACVoice>();
    const bool any = std::any_of(voices.begin(), voices.end(), [&languageCode](const AACVoice& voice) {
        return speaks(voice, languageCode);
    });
    return any ? tr("You can choose one that does in Speech Settings.")
               : tr("No voice on this device does. You can add one in the device's own settings, "
                    "and then choose it in Speech Settings.");
}

// Letters are said by their names if the voice does not know them
void AACSpeechEngine::keyboardLanguageChanged()
{
    AACKeyboardLanguages::setVoiceSpeaksIt(voiceSpeaksKeyboardLanguage());
}

// At its normal loudness and speed, also in fatigue mode: that is softer for the person here,
// and would only make them harder to understand for everybody else.
void AACSpeechEngine::makeSoundOf(const QString& text, const AACSpeechSoundReady& ready)
{
    makeAACSpeechSound(spokenText(text), m_tts ? m_tts->voice() : AACVoice(), m_cfg.rate, m_cfg.pitch, this, ready);
}

void AACSpeechEngine::setRate(double rate)
{
    if (!m_tts)
        return;
    m_tts->setRate(qBound(-1.0, rate, 1.0));
}

void AACSpeechEngine::setPitch(double pitch)
{
    if (!m_tts)
        return;
    m_tts->setPitch(pitch);
}

void AACSpeechEngine::speakLetter(const QString& letter)
{
    if (m_mgr->speakAsYouType() == AACSpeechConfig::SpeakLetters)
        speakTyped(AACFocusManager::spokenText(letter), true);
}

void AACSpeechEngine::intelligibilityShaping(AACSpeechConfig& cfg)
{
    if (!cfg.highIntelligible)
        return;

    if (cfg.rate > 0.0)
        cfg.rate *= 0.5;
    if (cfg.pitch < 0.0)
        cfg.pitch *= 0.7;
    if (cfg.volume < 0.7)
        cfg.volume = 0.7;
}

void AACSpeechEngine::lowIntensityShaping(AACSpeechConfig& cfg)
{
    if (!cfg.lowIntensity)
        return;
    if (cfg.volume > 0.6)
        cfg.volume = 0.6;
    if (cfg.volume < 0.3)
        cfg.volume = 0.3;
    cfg.pitch -= 0.1;
    cfg.rate -= 0.1;
}

void AACSpeechEngine::applyPresetShaping(AACSpeechConfig& cfg)
{
    Q_UNUSED(cfg);
    // Placeholder for preset-based shaping.
}

void AACSpeechEngine::applyConfig(const AACSpeechConfig& cfg)
{
    if (!m_tts)
        return;

    AACSpeechConfig effective = cfg;
    applyPresetShaping(effective);
    intelligibilityShaping(effective);
    lowIntensityShaping(effective);

    effective.rate   = qBound(-1.0, effective.rate, 1.0);
    effective.pitch  = qBound(-1.0, effective.pitch, 1.0);
    effective.volume = qBound(0.0, effective.volume, 1.0);

    m_cfg = effective;

    m_tts->setDevice(m_cfg.outputDevice);
    setVoice(m_cfg.voiceName, m_cfg.language);
    setRate(m_cfg.rate);
    m_tts->setPitch(m_cfg.pitch);
    m_tts->setVolume(m_cfg.volume);
}

void AACSpeechEngine::speakWord(const QString& word)
{
    if (m_mgr->speakAsYouType() == AACSpeechConfig::SpeakWords)
        speakTyped(word);
}

void AACSpeechEngine::speakPhrase(const QString& phrase)
{
    if (m_mgr->speakAsYouType() == AACSpeechConfig::SpeakPhrases)
        speakTyped(phrase);
}

void AACSpeechEngine::echoOnSend(const QString& unsaid, const QString& notice)
{
    if (!m_tts)
        return;

    QString words = unsaid.trimmed();
    if (m_waitingKind == Waiting::Word || m_waitingKind == Waiting::Letter) {
        // A word still waiting to be said would otherwise come after the notice
        if (words.isEmpty())
            words = m_waiting.trimmed();
        m_waiting.clear();
    }
    if (!m_cfg.echoOnSend || screenReaderSaysTyping())
        words.clear();

    if (!words.isEmpty() && !notice.isEmpty())
        words += words.back().isPunct() ? QStringLiteral(" ") : QStringLiteral(". ");
    words += notice;
    if (!words.isEmpty())
        speakEvent(words);
}

QByteArray AACSpeechEngine::synthesizeToPcm(const QString& text,
                                            int& sampleRate,
                                            int& channels)
{
    // For now, placeholder — you will wire this to your actual TTS backend.
    sampleRate = 48000;
    channels   = 1;

    QByteArray pcm; // fill with your TTS PCM output
    return pcm;
}
AACMessageHistory::AACMessageHistory(AACAccessibilityManager* mgr, QObject* parent)
    : QObject(parent)
    , m_mgr(mgr)
{
}

void AACMessageHistory::addMessage(const AACMessageEvent& ev)
{
    if (ev.text.trimmed().isEmpty())
        return;

    m_history << ev;
    emit historyChanged(m_history);
}

QList<AACMessageEvent> AACMessageHistory::history() const
{
    return m_history;
}

void AACMessageHistory::replayMessage(int index)
{
    if (index >= 0 && index < m_history.size())
        replay(m_history.at(index).fromUser, m_history.at(index).text);
}

void AACMessageHistory::replayLast()
{
    replayMessage(int(m_history.size()) - 1);
}
void AACMessageHistory::deleteEvent(const AACMessageHistoryEvent& ev)
{
    for (int i = 0; i < m_history.size(); ++i) {
        const AACMessageEvent& cur = m_history.at(i);

        // Compare by timestamp + text (safe enough for AAC history)
        if (cur.timestamp == ev.msg.timestamp && cur.text == ev.msg.text) {
            m_history.removeAt(i);
            emit historyChanged(m_history);
            return;
        }
    }
}
int AACMessageHistory::putBack(const AACMessageEvent& ev, int at)
{
    at = qBound(0, at, int(m_history.size()));
    m_history.insert(at, ev);
    emit historyChanged(m_history);
    return at;
}

void AACMessageHistory::replayEvent(const AACMessageHistoryEvent& ev)
{
    replay(ev.msg.fromUsername, ev.msg.text);
}

void AACMessageHistory::replay(const QString& who, const QString& text)
{
    // Joined with +, because a name or a message can have a %1 of its own
    if (AACSpeechEngine* speech = m_mgr ? m_mgr->speechEngine() : nullptr)
        speech->speak(who.isEmpty() ? text : who + QStringLiteral(": ") + text);
}
#include "AACFramework.h"
#include "AACKeyboardScreen.h"
#include "AACPredictionEngine.h"

AACFramework::AACFramework(QObject* parent)
    : QObject(parent)
{
    m_accessibility = new AACAccessibilityManager(this);

    // The app has one keyboard screen. The main window shows this one.
    m_keyboardScreen = new AACKeyboardScreen(m_accessibility);

// Planned: these four connections are switched off until the functions they use are written:
// onSymbolChosen, predictionsUpdated, onPredictionChosen and onCharacterTyped in the
// prediction engine. Until then the main window connects symbolSemantic to setSemanticContext,
// and PredictiveStrip asks the engine for words and tells it which one was chosen.
#if 0
    // Symbol tapped → semantic feedback
    connect(m_keyboardScreen,
            &AACKeyboardScreen::symbolSemantic,
            m_accessibility->predictionEngine(),
            &AACPredictionEngine::onSymbolChosen);

    // Word predictions → predictive strip
    connect(m_accessibility->predictionEngine(),
            &AACPredictionEngine::predictionsUpdated,
            m_keyboardScreen,
            &AACKeyboardScreen::setPredictions);

    // Prediction chosen → engine learns
    connect(m_keyboardScreen,
            &AACKeyboardScreen::predictionChosen,
            m_accessibility->predictionEngine(),
            &AACPredictionEngine::onPredictionChosen);

    // Typed characters → prediction context
    connect(m_keyboardScreen,
            &AACKeyboardScreen::characterTyped,
            m_accessibility->predictionEngine(),
            &AACPredictionEngine::onCharacterTyped);
#endif

// --------------------------------------------------------
// Modes → keyboard (core symbols / curated strip dwell)
// --------------------------------------------------------
{
    const AACModeFlags modes = m_accessibility->modes();
    m_keyboardScreen->setCoreSymbolsFirst(modes.coreSymbolsFirst);
    m_keyboardScreen->setCuratedStripDwellEnabled(modes.curatedStripDwell);
}

connect(m_accessibility, &AACAccessibilityManager::modesChanged,
        m_keyboardScreen,
        [this](const AACModeFlags& modes) {
            m_keyboardScreen->setCoreSymbolsFirst(modes.coreSymbolsFirst);
            m_keyboardScreen->setCuratedStripDwellEnabled(modes.curatedStripDwell);
        });
}
