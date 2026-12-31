#pragma once

#include <QVector>
#include <QWidget>
#include <QtGlobal>
#include <QObject>
#include <QPointer>
#include <QList>
#include <QMap>
#include <QElapsedTimer>
#include <QHash>
#include <QRect>
#include <QTimer>
#include <QStringList>
#include <QQueue>
#include <QDateTime>
#include <QByteArray>

#include <memory>
#include <optional>

#include "AACSpeechSound.h"
#include "storage/aacstorage.h"
#include "models/serverroute.h"
#include "core/AACProfile.h"
#include "core/AACProfileConfigTable.h"
#include "core/AACSetupConfig.h"
#include "ui/AACVocabularyManager.h"

using AAC::Core::AACProfile;
using AAC::Core::AACProfileConfig;
using AAC::Core::profileConfig;

// Large targets: big enough for a finger, eye gaze or a shaky hand
constexpr int AAC_MIN_TARGET = 60;
constexpr int AAC_MIN_SPACING = 16;
constexpr qreal AAC_FONT_SCALE = 1.5;

class AACEarconRouter;
struct AACEarconRules;

enum class HapticSemantic {
    Background,   // moving around, which a screen reader has its own vibration for
    Typing,       // typing, and small things that are done or happen
    Confirm,      // focus, dwell complete
    Error         // errors, disconnects
};
enum class SpeechPriority {
    Critical,   // errors, disconnects
    System,     // connect, reconnect, join/leave
    Confirm,    // says that something the person chose is happening
    User,       // user text, predictions
    Message,    // somebody else's message, read out whole
    Navigation, // moving around, and help. Never talks over a message or connection news
    Preview,    // what an item would say, before it is chosen
    Ambient     // hints, onboarding
};

struct SpeechItem {
    QString text;
    SpeechPriority priority;
    QString withoutWords = {}; // for a private message: only who wrote it
};
class QWidget;
class QLayout;
class QEnterEvent;
class AACFocusManager;
class QMouseEvent;
class QPaintEvent;

class AACInputController;
class AACLayoutEngine;
class AACFeedbackEngine;
class AACKeyboardScreen;
class AACSpeechEngine;
class AACMessageHistory;
class AACVocabularyManager;
class AACPredictionEngine;
class AACScreenAdapter;
class AACConversationRecorder;
class AACAudioEngine;
class AACElementRegistry;
struct AACMessageHistoryEvent;

class AACScreenAdapter {
public:
    virtual ~AACScreenAdapter() = default;

    virtual QList<QWidget*> interactiveWidgets() const = 0;
    virtual QList<QWidget*> primaryWidgets() const = 0;
    virtual QLayout* rootLayout() const = 0;
    virtual QWidget* predictiveStripContainer() const = 0;
    // Ultra-Minimal Mode. A screen that cannot show its controls again leaves them alone.
    virtual void setUltraMinimal(bool on) { Q_UNUSED(on); }

    // Help for the whole screen, and for one control by its object name
    virtual QString screenLevelHelp() const = 0;
    virtual QString contextualHelpForElement(const QString& id) const = 0;
};
enum class SipPuffTransport {
    None,
    Hid,
    Serial,
    Ble,
    QtDevice,
    Thread
};

// Devices that send nothing but breaths, by USB, serial or Bluetooth, instead of working as a
// keyboard, mouse, joystick or controller. No real one has been found yet, so the app does not
// look for them. Their names and numbers in SipPuffManager are made up.
inline constexpr bool breathOnlyDevicesShown() { return false; }

enum class SipPuffMapping {
    SipNext_PuffActivate,
    SipActivate_PuffCancel,
    SipNext_PuffCancel,
    SipActivate_PuffActivate
};

struct AACSpeechConfig {
    QString voiceId;
    QString voiceName;
    QString language;
    QString accent;
    double rate  = 0.0;    // from -1 to 1, and 0 is the voice's own speed. See aacSpeechSpeed.
    double pitch = 0.0;    // from -1 to 1, and 0 is the voice's own pitch
    double volume = 1.0;   // from 0 to 1
    QString outputDevice;  // where speech and earcons are played. Empty means wherever the computer plays sound.
    QList<QPair<QString, QString>> pronunciations; // a word, and how it should sound
    double intonationRange = 1.0;    // how much the voice rises and falls
    double sibilanceSmoothing = 0.0; // how much "s" sounds are softened
    enum SpeakAsYouTypeMode { SpeakNone, SpeakLetters, SpeakWords, SpeakPhrases };
    SpeakAsYouTypeMode speakAsYouTypeMode = SpeakNone;
    bool echoOnSend       = true;
    bool playPreTone      = false;
    bool highIntelligible = false;
    bool lowIntensity     = false;
};

// Which buttons of a joystick or controller are a sip and a puff, one bit for each button. Some
// devices send another button for a long breath. Most only keep the same one down for longer.
struct AACBreathButtons
{
    quint32 sip = 0;
    quint32 puff = 0;
    quint32 longSip = 0;
    quint32 longPuff = 0;
    // Not 0 when it says how strong each breath is, by how far the joystick is moved. A puff goes
    // up when it is 1, and down when it is -1.
    int strength = 0;
    bool operator==(const AACBreathButtons& other) const = default;
};

struct AACBreathSettings
{
    bool swapped = false; // for a device that is the wrong way round
    // For each kind of device that somebody has taught, see AACTeachBreathsScreen
    QHash<QString, AACBreathButtons> taught;

    static QString controller() { return QStringLiteral("controller"); } // every other name is a joystick
    static AACBreathButtons usual(const QString& device);
    AACBreathButtons of(const QString& device) const; // swapped too

    QStringList toStrings() const;
    void takeStrings(const QStringList& saved);
    bool operator==(const AACBreathSettings& other) const = default;
};

struct AACModeFlags
{
    // Core interaction modes
    bool largeTargets      = false;
    bool dwell             = false;
    bool scanning          = false;
    bool stepScanning = false;
    bool reduceScanningSoundIntensity = false;
    bool auditoryFeedback  = true;   // on from the start, or a blind person may never find it
    bool hapticFeedback    = false;
    bool vibrateOnScanStep = true;   // only with hapticFeedback
    bool deepWells         = false;
    bool oneHandLayout     = false;
    static constexpr int OneHandLeft = 0, OneHandRight = 1;
    int oneHandSide        = OneHandLeft; // the hand that everything moves towards
    bool ultraMinimal      = false;
    bool predictiveStrip   = false;
    bool highContrast      = false;

    // AAC-native feedback modes
    bool visualPulses      = true;   // visual confirmation pulses
    bool talkBackMode      = false;  // Android TalkBack detected
bool voiceOverMode = false;
bool switchControlScanning = false;
    bool fatigueMode       = false;  // softer/shorter feedback
    bool globalFeedback    = false;  // whole-screen pulses instead of key-only
    bool suppressPreviewInFatigue   = false;
    bool suppressPreviewInMotorPlan = false;

    // Ask "are you sure?" before these. Off unless the person turns them on, because
    // asking could slow someone down in an emergency.
    bool confirmEmergency   = false;
    bool confirmDestructive = false;
    bool confirmEmotion     = false;
    bool emergencyConfirmed   = false; // the person has said yes
    bool destructiveConfirmed = false;
    bool emotionConfirmed     = false;

    // Keyboard / symbol helpers
    bool coreSymbolsFirst  = false;
    bool curatedStripDwell = false;
bool autoReconnect = false;
bool speakIncomingMessages = true;
    bool speakIntoChannel  = false; // Speak is also heard by everybody in the channel
    // Choosing who to write to opens the AAC keyboard, even with Enter on a real keyboard. Some
    // switch boxes type Tab and Enter, and the app can't tell them from one.
    bool alwaysAACKeyboard = false;
    bool useEarpiece = false; // only iPhones have one
    QString keyboardLanguage; // see AACKeyboardLanguages. Empty is the same as the computer.
    static constexpr int TransmitModes = 4; // see BackendAdapter::AACTransmitMode
    int transmitMode       = 0;     // Toggle transmit, so the microphone starts off
bool helpMode = false;

    // Timing
    int dwellTimeMs        = 800;
    int scanningSpeedMs    = 1100; // follows autoScanSpeed
    int touchHoldDelayMs   = 0;    // 0–2000

    // How loud and how high the earcons are, for people with hearing loss
    static constexpr int EarconSteps  = 5; // very quiet or low, up to very loud or high
    static constexpr int EarconNormal = 2;
    int earconVolume = EarconNormal;
    int earconPitch  = EarconNormal;

// --- NEW ADVANCED ACCESS FIELDS ---
int autoScanSpeed = 5;          // 1–10
// How long scanning stays on each control. The slow ones leave time to hear long names.
static int scanStepMs(int speed)
{
    static constexpr int ms[] = {3000, 2400, 1900, 1500, 1100, 950, 800, 650, 500, 400};
    return ms[qBound(1, speed, 10) - 1];
}
int stepScanSpeed = 5;          // 1–10, while the switch that moves is held
bool repeatWhileHeld = true;    // step scanning goes on moving then
// Step scanning with one switch: a short press moves, and holding it chooses
bool holdToChoose = false;
int holdToChooseMs = 1000;      // 500–3000

int sipThreshold = 50;          // 1–100
int puffThreshold = 50;         // 1–100
int sipPuffSensitivity = 5;     // 1–10

int sipPuffHoldBehaviour = 0;   // 0=none, 1=sip-hold stop, 2=puff-hold cancel
int dualSwitchAssignment = 0;   // 0=Next=1, Activate=2; 1=Next=2, Activate=1
// What a switch box sends: a Qt::Key, or a click from AACInputController::switchFor.
// 0 until they are learned.
int moveSwitchKey = 0;
int chooseSwitchKey = 0;
// They showed two switches, and the one that moves has no key: a controller button, a sip or a puff
bool keylessSwitchMoves = false;

AACBreathSettings breaths;
// The switches that somebody has shown go on doing the same, also when a sip has become a puff
void useBreaths(const AACBreathSettings& next, const QString& device);

SipPuffMapping sipPuffMapping = SipPuffMapping::SipNext_PuffActivate;
    SipPuffTransport sipPuffTransport = SipPuffTransport::None;
};
struct UserProfile {
    QString nickname;
    int theme = 0; // 0 follows the computer, 1 is light and 2 is dark
    QString language; // a code, such as "fr". Empty is the same as the computer. See AACTranslations.
};
class AACAccessibilityManager : public QObject
{
    Q_OBJECT

public:
    AACAccessibilityManager(QObject* parent = nullptr);
    ~AACAccessibilityManager() override;

    // Singleton-style accessor for JNI bridge
    static AACAccessibilityManager* instance() { return s_instance; }

    void loadProfile();
    void saveProfile();
    void applyTheme(); // light or dark, as chosen in App Settings

    // per‑user volume API (AAC‑side)
    int userVolume(const QString& userId) const;
    void setUserVolume(const QString& userId, int volume);
    QMap<QString,int> allUserVolumes() const { return m_userVolumes; }

    // How loud the person listens to the channel, in percent. They choose it
    // with "Set as normal", and each user's Normal button goes back to it.
    static constexpr int NormalVolume = 50; // TeamTalk's own volume, unchanged
    int globalListeningVolume() const { return m_globalListeningVolume; }
    void setGlobalListeningVolume(int percent) { m_globalListeningVolume = qBound(0, percent, 100); }

    QStringList categories() const;
    QVector<AACVocabItem> words(const QString& category) const;

    void hydrate();
    void persist();
    void attachToAppLifecycle(QObject* app);
    void setKeyboardScanningLayout(const QVector<QVector<QWidget*>>& layout);

QString activeCategory() const          { return m_activeCategory; }
AACProfile profile() const              { return m_profile; }
    // What was chosen in the setup screens, and whether setup has been finished
    const AACSetupConfig& setup() const { return m_setup; }
    bool isSetUp() const { return m_setUp; }
AACModeFlags modes() const              { return m_modes; }
    // Fatigue mode leaves out what is only said to confirm something. A person who uses a
    // screen reader may have no other way to know it, so then it is still said.
    bool saysNotices() const;
AACSpeechConfig speechConfig() const    { return m_speechConfig; }
    // The one speak-as-you-type setting. Speech Settings and the message bar both use it.
    AACSpeechConfig::SpeakAsYouTypeMode speakAsYouType() const { return m_speechConfig.speakAsYouTypeMode; }
    void setSpeakAsYouType(AACSpeechConfig::SpeakAsYouTypeMode mode);
    // Off, or back to what was last chosen. Letters if nothing has been.
    void turnSpeakAsYouType(bool on);
    // The password box somebody has asked to hear, or null. Only ever for one box, never saved,
    // and only on their own device. See AACPasswordToggle.
    QWidget* passwordSaid() const { return m_passwordSaid; }
    void setPasswordSaid(QWidget* box);
bool predictionEnabled() const          { return m_predictionEnabled; }
    // Whether the person has suggestions. Nothing is learned from them without.
    bool suggestionsOn() const              { return m_predictionEnabled && m_modes.predictiveStrip; }
UserProfile& userProfile()              { return m_userProfile; }
const UserProfile& userProfile() const  { return m_userProfile; }
QString lastHost() const                { return m_lastHost; }
quint16 lastPort() const                { return m_lastPort; }
QString lastUsername() const            { return m_lastUsername; }
QString lastPassword() const            { return m_lastPassword; }
const ServerRoute& lastRoute() const    { return m_lastRoute; }

bool voiceOverDetected() const          { return m_voiceOverDetected; }
bool switchControlDetected() const      { return m_switchControlDetected; }

    void setLastHost(const QString& h)      { m_lastHost = h; m_hasConnected = m_hasConnected || !h.isEmpty(); }
    // True once a server has let them in, even if they have removed it since. The connection
    // hub is only for before that.
    bool hasConnected() const               { return m_hasConnected; }
    void setLastPort(quint16 p)            { m_lastPort = p; }
    void setLastUsername(const QString& u) { m_lastUsername = u; }
    void setLastPassword(const QString& p) { m_lastPassword = p; }
    void setLastRoute(const ServerRoute& r) { m_lastRoute = r; }
    // The person has removed this server. If it is the last one they logged in to, there is
    // nothing to reconnect to any more, and its password is not kept.
    void forgetLastServer(const QString& host, quint16 port, const QString& username);
    // They put back the server they have just removed
    void restoreLastServer();
    bool largeTargetsEnabled() const;
    bool highContrastEnabled() const;
    bool dwellEnabled() const;

    // Every earcon goes through this. The feedback engine makes the sounds, and vibrates.
    AACEarconRouter* earcons() const { return m_earcons; }
    AACFeedbackEngine* feedbackEngine() const;
    AACSpeechEngine* speechEngine() const;
    AACMessageHistory* history() const;
    AACPredictionEngine* predictionEngine() const;
    AACVocabularyManager* vocabularyManager() const;
AACAudioEngine* audioEngine() const { return m_audioEngine; }
    // The one conversation recorder. Everything that is recorded goes to it.
    AACConversationRecorder* recorder() const { return m_recorder; }
    AACLayoutEngine* layoutEngine() const { return m_layoutEngine; }

    // Live TalkBack update from Android (Java → C++)
    void updateTalkBackFromPlatform(bool on);

    AACElementRegistry* registry() const { return m_registry; }

    // The one input controller for the whole app. The keyboard, sip and puff, dwell and
    // every screen use this one, so never create another.
    AACInputController* inputController() const { return m_inputController; }

    // The one focus for the whole app. Qt focus is not used.
    AACFocusManager* focusManager() const { return m_focusManager; }

public slots:
    void setActiveCategory(const QString& category);
    void setProfile(AACProfile profile);
    void setModes(const AACModeFlags& modes);
    // Setup is finished: use the choices and keep them for next time
    void finishSetup(const AACSetupConfig& setup);
    // Used at once, but not saved until setup is finished or a setting is changed
    void tryModes(const AACModeFlags& modes);
    void keepTriedModes();
    void tryCommMethod(const AACSetupConfig& setup);
    void setSpeechConfig(const AACSpeechConfig& config);
    void setPredictionEnabled(bool enabled);

    void boostPredictionVocabulary();
    // Learned words are read at the start, and kept a few seconds after learning
    void loadLearnedWords();
    void saveLearnedWords();

    void setFatigueMode(bool on);
    void onVisualPulseRequested(int strength);

signals:
    void activeCategoryChanged(const QString& category);
    void profileChanged(AACProfile profile);
    void modesChanged(const AACModeFlags& modes);
    // Somebody chose a slider or a drop-down list, to change it with keys
    void changeValueRequested(QWidget* control);
    void speechConfigChanged(const AACSpeechConfig& config);
    void speakAsYouTypeChanged(AACSpeechConfig::SpeakAsYouTypeMode mode);
    void passwordSaidChanged();
    void predictionEnabledChanged(bool enabled);
    void speechStarted(const QString& text);
    void speechFinished(const QString& text);
    void historyChanged(const QStringList& history);
    void largeTargetsChanged(bool on);
    void highContrastChanged(bool on);
    void dwellChanged(bool on);
    void keyboardScanningLayoutChanged(const QVector<QVector<QWidget*>>& layout);

private:
    void applySetup();
    void updateModesFromPlatform();

    QMap<QString,int> m_userVolumes;
    int m_globalListeningVolume = NormalVolume;
    QString m_activeCategory;
    AACProfile m_profile = AACProfile::CoreVocabulary;
    AACSetupConfig m_setup;
    bool m_setUp = false;
    AACModeFlags m_modes;
    std::optional<AACModeFlags> m_beforeTrying; // what is saved meanwhile
    bool m_trying = false;
UserProfile m_userProfile;

    bool m_hasConnected = false;
    QString m_lastHost;
    quint16 m_lastPort = 0;
    QString m_lastUsername;
    QString m_lastPassword;
    ServerRoute m_lastRoute;
    struct LastServer {
        QString host;
        quint16 port = 0;
        QString username;
        QString password;
        ServerRoute route;
    };
    LastServer m_forgottenServer; // only until the app closes

    AACLayoutEngine* m_layoutEngine = nullptr;
    AACFeedbackEngine* m_feedbackEngine = nullptr;

    AACSpeechEngine* m_speechEngine = nullptr;
    AACMessageHistory* m_history = nullptr;
    AACVocabularyManager* m_vocabularyManager = nullptr;

    AACPredictionEngine* m_predictionEngine = nullptr;
    QTimer* m_keepLearned = nullptr; // waiting to save them
    bool m_predictionEnabled = true;
AACAudioEngine* m_audioEngine = nullptr;
    AACConversationRecorder* m_recorder = nullptr;

    AACSpeechConfig m_speechConfig;
    AACSpeechConfig::SpeakAsYouTypeMode m_lastSpeakAsYouType = AACSpeechConfig::SpeakLetters;
    QPointer<QWidget> m_passwordSaid;

    QVector<QVector<QWidget*>> m_keyboardScanningLayout;

    std::unique_ptr<AACStorage> m_storage;

    // Live TalkBack + other screenreader state
    bool m_talkBackDetected = false;
bool m_voiceOverDetected = false;
bool m_switchControlDetected = false;
#if defined(Q_OS_IOS)
// What Objective-C calls id. Most files that include this are plain C++.
struct objc_object* m_voiceOverObserver = nullptr;
struct objc_object* m_switchControlObserver = nullptr;
#endif

bool m_fatigueDetected = false;
bool m_globalFeedbackEnabled = false;

    // Singleton pointer for JNI access
    static AACAccessibilityManager* s_instance;
    AACElementRegistry* m_registry = nullptr;
    AACFocusManager* m_focusManager = nullptr;
    AACInputController* m_inputController = nullptr;
    AACEarconRouter* m_earcons = nullptr;
};


class AACLayoutEngine : public QObject
{
    Q_OBJECT

public:
    AACLayoutEngine(AACAccessibilityManager* mgr, QObject* parent = nullptr);

    void applyLayout(AACScreenAdapter* screen);
    void applyLargeTargets(AACScreenAdapter* screen);
    // How wide the screens are in a window this wide. In one-hand mode a wide display keeps
    // them close to the hand; on a phone a thumb reaches all of it, and keys never shrink.
    int screenWidth(int windowWidth) const;
    void applyUltraMinimal(AACScreenAdapter* screen);
    void applyPredictiveStrip(AACScreenAdapter* screen);
    void applyProfile(const AACProfileConfig& cfg);
    QString gridId() const { return m_gridId; }

AACScreenAdapter* currentScreen() const { return m_currentScreen; }
    void forgetScreen(AACScreenAdapter* screen); // when it closes

    // Large targets for one control. The keyboard uses this for its own keys.
    void scaleInteractiveWidget(QWidget* w, bool enabled);
    // Before the high contrast stylesheet changes how small a control may be, so that it gets its
    // own size back when high contrast is turned off
    static void keepOwnSize(QWidget* control);
    static void keepOwnSizes(); // of every control there is

private:
    void scaleLayout(QLayout* lay, bool enabled);

    AACAccessibilityManager* m_mgr = nullptr;
AACScreenAdapter* m_currentScreen = nullptr;
    QString m_gridId; // the grid the profile asks for
};

// A sound the app makes itself. There are no sound files.
struct AACTone
{
    QByteArray samples; // 16-bit, one channel
};

// Plays the tones from memory. Several can sound at the same time.
class AACTonePlayer
{
public:
    AACTonePlayer();
    ~AACTonePlayer();

    void play(const AACTone& tone, float volume);
    // Where they are played, as for speech. Empty means wherever the computer plays sound.
    void setDevice(const QString& id);

private:
    struct Output;
    std::unique_ptr<Output> m_output;
    QString m_device;
};

class AACFeedbackEngine : public QObject
{
    Q_OBJECT

public:
    AACFeedbackEngine(AACAccessibilityManager* mgr, QObject* parent = nullptr);

    // Sounds are private: ask AACEarconRouter for them, through earcons()
    void hapticSoft();   // typing, and small things that are done or happen
    void hapticMove();   // moving around. Just as soft, but not with a screen reader.
    void scanStep();     // scanning has moved
    void hapticMedium(); // choosing something, such as a symbol, or sending a message
    void hapticStrong(); // errors, and anything that cannot be done
    void hapticError();  // the same strength
    void playDeepWellHaptic(bool fatigue); // a key was held, or a dangerous one chosen

signals:
    void visualPulseRequested(int strength);

private:
    friend struct AACEarconRules;

    void playClick();
    void playActivate();
    void playFocus();
    void playError();
    void playDwellComplete();
void playStepAdvance();
    void playIncomingMessage();
    void playPrivateMessage();
void playUserJoin();
void playUserLeave();
void playTransmitOn();
void playTransmitOff();


void playScreenChange();
void playMessageSent();
void playAdjust();
void playPredictiveUpdate();
void playModeChange();
void playSafetyChange();
void playHelp();
void playPanelToggle();
void playConnectionLost();
void playConnectionRestored();
void playServerError();
void playBackspace();
void playEnter();
void playAction();
void playMoveCursor();

    void initSounds();
    void playEffectWithFatigue(const AACTone& tone,
                               float normalVol = 0.9f,
                               float fatigueVol = 0.55f);
    // These say whether anything vibrated
    bool doHaptic(int strength, HapticSemantic semantic);
    bool doHaptic(int strength);
    bool deliver(int strength);
    bool screenReaderVibrates() const;
    bool isScanningSound(const AACTone& tone) const;
    AACAccessibilityManager* m_mgr = nullptr;
    AACTonePlayer m_tonePlayer;
    QElapsedTimer m_sinceSound;
    QElapsedTimer m_sinceVibration;
    QTimer m_secondTap; // Backspace has two
    int m_pitch = -1; // the pitch the tones were made for

    AACTone m_clickSound;
    AACTone m_focusSound;
    AACTone m_errorSound;
    AACTone m_dwellSound;
AACTone m_incomingMessageSound;
AACTone m_privateMessageSound;
AACTone m_transmitOnSound;
AACTone m_transmitOffSound;
AACTone m_userJoinSound;
AACTone m_userLeaveSound;
AACTone m_screenChangeSound;
AACTone m_messageSentSound;
AACTone m_adjustSound;
AACTone m_predictiveUpdateSound;
AACTone m_modeChangeSound;
AACTone m_panelToggleSound;
AACTone m_safetyChangeSound;
AACTone m_helpSound;
AACTone m_connectionLostSound;
AACTone m_connectionRestoredSound;
AACTone m_serverErrorSound;
AACTone m_backspaceSound;
AACTone m_enterSound;
AACTone m_actionSound;
};

// Something that plays sound, such as speakers or headphones
struct AACOutputDevice
{
    QString id;
    QString name;
};

// Speaks aloud, on the device the person chose for it. On Windows nothing of Qt is used for the
// speech or the sound. AACSpeechEngine is the only one that uses this: it decides what is said.
class AACSpeechOutput : public QObject
{
    Q_OBJECT

public:
    enum State { Ready, Synthesizing, Speaking, Error };

    explicit AACSpeechOutput(QObject* parent = nullptr);
    ~AACSpeechOutput() override;

    void say(const QString& text); // cuts off what is being said
    void stop();
    State state() const { return m_state; }

    QList<AACVoice> voices(); // looks for them again. The computer's own voice is first.
    QList<AACVoice> knownVoices() const { return m_voices; }
    AACVoice voice() const { return m_voice; }
    void setVoice(const AACVoice& voice);

    // The same numbers as in AACSpeechConfig. Volume also changes what is being said.
    double rate() const { return m_rate; }
    double pitch() const { return m_pitch; }
    double volume() const { return m_volume; }
    void setRate(double rate);
    void setPitch(double pitch);
    void setVolume(double volume);

    // Speech goes on where the computer plays sound while the chosen device isn't there, and
    // goes back when it is. Devices is empty where this can't be chosen yet.
    static QList<AACOutputDevice> devices();
    QString device() const { return m_device; }
    void setDevice(const QString& id);

signals:
    void aboutToSpeak();
    void sayingWord(const QString& word, qsizetype start, qsizetype length);
    void stateChanged(AACSpeechOutput::State state);

private:
    struct Player;
    void setState(State state);

    QString m_text;
    int m_number = 0; // of the newest thing said
    State m_state = Ready;
    QList<AACVoice> m_voices;
    AACVoice m_voice;
    double m_rate = 0.0;
    double m_pitch = 0.0;
    double m_volume = 1.0;
    QString m_device;
    std::unique_ptr<Player> m_player;
};

class AACSpeechEngine : public QObject
{
    Q_OBJECT

public:
    AACSpeechEngine(AACAccessibilityManager* mgr, QObject* parent = nullptr);

bool shouldSpeakScanning() const;
    void speak(const QString& text);
    void speak(const QString& text, SpeechPriority priority); // a preview never interrupts
    bool isSpeaking() const;
    // The person's own words are never cut off by any of these. They wait until it is finished.
    // When a screen reader is running, it says them, unless the person is in another program.
    // The answer to something the person did. Only the newest is said.
    void speakNotification(const QString& text);
    // Connection news and problems all wait their turn. With User, it is the person's own words.
    void speakNotification(const QString& text, SpeechPriority p);
    // Something that happened, such as somebody joining. None is left out.
    // Those that matter in the background are said there too, see Notices.
    void speakEvent(const QString& text, bool important = false);
    // A message from somebody else. They are read one after the other, and only the person's own
    // words, or something they ask to hear, take the place of one. withoutWords is for a private
    // message, see hidePrivateMessages.
    void speakMessage(const QString& text, const QString& withoutWords = QString());
    // The microphone goes on, or headphones are unplugged, so others would hear them too. Only
    // says who wrote.
    void hidePrivateMessages();
    // Also those that are waiting. stop() goes on with the next one.
    void stopMessages();
    // Something the person asks to hear, such as an earlier message
    void speakAsked(const QString& text);
    // For AACBackgroundSound. Important leaves out everything but messages, problems and important events,
    // and Wait also keeps those until later. The person's own words are always said.
    enum class Notices { All, Important, Wait };
    void setNotices(Notices notices);
    bool hasMoreToSay() const;
    // Help the person asked for. Said now, whatever is being said, by the screen reader if one
    // is running.
    void speakAtOnce(const QString& text);
    // A message, a symbol or anything else the person chose to say is being spoken.
    bool sayingOwnWords() const;
    // What scanning has reached. Like a name, it waits for a message, and only the newest is said.
    void speakScanningRow(const QString& label);
    void speakScanningItem(const QString& label);
    void speakScanningHelp(const QString& help); // after the name of the control it came to
    // The name of the control AACFocus is on. Never talks over a message or a screen reader:
    // it waits for the message, and only the newest name is kept.
    // askedFor is for names somebody turned on themself, whatever the scanning speech settings are
    void speakFocusName(const QString& name, bool askedFor = false);
    // What happened in a password box. It goes to nobody else: it is not a message, and is not
    // sent, recorded or passed on by speechStarted.
    void speakPassword(const QString& text);
    // Something the person has to know, but that must not cut off what is being said. It waits
    // until that is finished. Newer news takes its place.
    void speakNews(const QString& text);
    // What a slider or list has been changed to. The same rules as for names, and its name
    // goes first if that has not been said to the end yet.
    void speakValue(const QString& value, const QString& name);
    // The person's own voice, to hear what it is like. "faster" is added to their rate. Like a
    // name, it waits for a message, and only the newest is said.
    void speakPreview(const QString& text, double faster = 0.0);
    // The name just given, for speech that says it together with something else.
    QString takeFocusName();
    // The help for a control the person has come to. Its name goes first if AACFocus has moved
    // there too. Like a name, it waits for a message, and only the newest is said. When a screen
    // reader is running, it says the help and the app stays quiet.
    void speakHelp(const QString& help, bool withName);
    void stop();

    // Keeps the voice it has if this one is not on the device. Two voices can share a name,
    // so the language ("en_GB") decides between them.
    void setVoice(const QString& voiceName, const QString& language = QString());
    QList<AACVoice> voices() const { return m_tts->voices(); } // the computer's own language first
    AACVoice defaultVoice() const { return m_defaultVoice; }
    // For the language on the AAC keyboard
    bool voiceSpeaksKeyboardLanguage() const;
    // What to tell somebody whose voice does not speak a language. Empty if it does.
    QString voiceProblem(const QString& languageCode, const QString& name) const;
    QString voiceAdvice(const QString& languageCode) const;
    void keyboardLanguageChanged();
    AACSpeechOutput::State state() const { return m_tts->state(); }
    void setRate(double rate);
    void setPitch(double pitch);

    // What is being typed. Each does nothing unless the person chose it.
    void speakLetter(const QString& letter);
    void speakWord(const QString& word);
    void speakPhrase(const QString& phrase);
    // A message has been sent. Says the end of it, if speak as you type has not said it yet,
    // and then the notice, in one go so that neither cuts off the other.
    void echoOnSend(const QString& unsaid, const QString& notice);
    // A message in the person's own voice, as sound for the channel. It plays nothing here.
    void makeSoundOf(const QString& text, const AACSpeechSoundReady& ready);
    // The text with the person's own pronunciations in it. Only for the voice: what is shown,
    // sent or recorded as text keeps the words as they were written.
    QString spokenText(const QString& text) const;

public slots:
    void applyConfig(const AACSpeechConfig& cfg);

signals:
    void speechStarted(const QString& text);
    void speechFinished(const QString& text);
    void stateChanged(AACSpeechOutput::State state);

private:
    void intelligibilityShaping(AACSpeechConfig& cfg);
    void lowIntensityShaping(AACSpeechConfig& cfg);
    void applyPresetShaping(AACSpeechConfig& cfg);
    void sayMessage(const QString& text);
    void sayNotice(const QString& text);
    void sayItem(const SpeechItem& item);
    void queueOnce(const SpeechItem& item);
    void keepForLater(const SpeechItem& item);
    void speakWaitingNotices();
    void tellReaderHelp();
    bool readerListens() const;
    bool shouldSpeakFocus() const;
    void speakWaiting();
    void speakWaitingNews();
    bool sayingMessage() const; // or a notice
    bool readingMessage() const; // from somebody else
    void speakScanning(const QString& label, double faster, double volume);
    void sayScanning(const QString& label);
    void speakTyped(const QString& text, bool isLetter = false);
    bool screenReaderSaysTyping() const;

    AACAccessibilityManager* m_mgr = nullptr;
    AACSpeechOutput* m_tts = nullptr;
    QString m_focusName;
    enum class Waiting { Name, Word, Letter, Preview, Scanning, Password }; // a value counts as a name
    void sayWhenFree(const QString& text, Waiting kind);
    QString m_waiting;
    Waiting m_waitingKind = Waiting::Word;
    double m_waitingFaster = 0.0;
    double m_waitingVolume = 1.0;
    bool m_nameSaidLast = false;
    qsizetype m_nameLength = 0;
    double m_faster = 0.0;
    AACVoice m_defaultVoice;
    bool m_sayingLetter = false; // a letter is not a word, even if a word is written like it
    QTimer m_waitingTimer;
    QString m_news;
    QTimer m_newsTimer;
    QElapsedTimer m_sinceSpeech;
    bool m_sayingWaiting = false;
    bool m_saidPassword = false; // the last thing that was said
    bool m_otherSpeech = false; // the last thing said was a message or a notice
    AACSpeechConfig m_cfg;
QQueue<SpeechItem> m_queue;
bool m_speaking = false;
SpeechPriority m_currentPriority = SpeechPriority::Ambient;
    QString m_spokenNotice;
    QString m_answer;
    QTimer m_noticeTimer;
    QString m_readerHelp; // for the screen reader to say
    QTimer m_readerTimer;
    Notices m_notices = Notices::All;
    bool m_catchingUp = false; // saying what happened during the person's own words
    bool m_sayingOwn = false;
    bool m_ownWords = false; // the last thing said was the person's own
    bool m_sayingTheirs = false;
    bool m_theirWords = false; // the last thing said was somebody else's message
    bool m_theirsPrivate = false;
QByteArray synthesizeToPcm(const QString& text, int& sampleRate, int& channels);
};

struct AACMessageEvent {
    QString text;            // AAC message text
    QString fromUser;        // sender username (local or remote)
    QDateTime timestamp;     // when the AAC message occurred
    bool spoken = false;     // true if spoken locally
    QString semanticGroup;   // prediction semantic context
    QString inputModality;   // keyboard, symbol, prediction, dwell, remote
    bool emergency = false;  // optional emergency flag
};
class AACMessageHistory : public QObject
{
    Q_OBJECT
public:
    explicit AACMessageHistory(AACAccessibilityManager* mgr,
                               QObject* parent = nullptr);

    AACAccessibilityManager* manager() const { return m_mgr; }

    void addMessage(const AACMessageEvent& ev);
    QList<AACMessageEvent> history() const;

    // Says who wrote it, and then the message
    void replayMessage(int index);
    void replayLast();

    void deleteEvent(const AACMessageHistoryEvent& ev);
    // Returns where it is now
    int putBack(const AACMessageEvent& ev, int at);
    void replayEvent(const AACMessageHistoryEvent& ev);

signals:
    void historyChanged(const QList<AACMessageEvent>& history);

private:
    void replay(const QString& who, const QString& text);

    AACAccessibilityManager* m_mgr;
    QList<AACMessageEvent> m_history;
};
class AACFramework : public QObject
{
    Q_OBJECT
public:
    explicit AACFramework(QObject* parent = nullptr);

    //
    // --- Core accessors used throughout your AAC stack ---
    //

    // Global AAC manager (modes, profile, prediction, speech, feedback)
    AACAccessibilityManager* accessibilityManager() const { return m_accessibility; }

    // The one keyboard screen. The main window shows it, and deletes it when it closes.
    AACKeyboardScreen* keyboardScreen() const { return m_keyboardScreen; }

    // Every earcon goes through this
    AACEarconRouter* earcons() const
    {
        return m_accessibility ? m_accessibility->earcons() : nullptr;
    }

    // Speech engine (TTS)
    AACSpeechEngine* speechEngine() const
    {
        return m_accessibility ? m_accessibility->speechEngine() : nullptr;
    }

    // Prediction engine
    AACPredictionEngine* predictionEngine() const
    {
        return m_accessibility ? m_accessibility->predictionEngine() : nullptr;
    }

    // Message history
    AACMessageHistory* history() const
    {
        return m_accessibility ? m_accessibility->history() : nullptr;
    }

    // Convenience: expose AAC modes
    AACModeFlags modes() const
    {
        return m_accessibility ? m_accessibility->modes() : AACModeFlags{};
    }

    // Convenience: expose AAC profile
    AACProfile profile() const
    {
        return m_accessibility ? m_accessibility->profile() : AACProfile::CoreVocabulary;
    }

private:
    AACAccessibilityManager* m_accessibility = nullptr;
    AACKeyboardScreen*       m_keyboardScreen = nullptr;
};
