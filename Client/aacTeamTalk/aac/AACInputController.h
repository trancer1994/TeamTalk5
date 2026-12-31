#pragma once

#include <QObject>
#include <QVector>
#include <QPoint>
#include <QPointer>
#include <QHash>
#include <QTimer>
#include <QElapsedTimer>
#include <QDateTime>
#include <QVariant>
#include <functional>

class AACAccessibilityManager;
class AACFocusManager;
class AACScreenAdapter;
struct AACModeFlags;
class AACKeyButton;
class AACSLPOverlay;
class QEvent;
class QKeyEvent;
class QMouseEvent;
class QPointingDevice;
class QWidget;
class QGridLayout;
class QHBoxLayout;

// How long the person has dwelt on a control. Wobbling off it loses some of that time,
// so the dwell fades instead of starting again.
class AACDwellClock {
public:
    void restart() { m_lost = 0; m_clock.restart(); }
    qint64 elapsed() const { return m_clock.elapsed() - m_lost; }
    void fade(double keep) { m_lost += qRound64(elapsed() * (1.0 - keep)); }

private:
    QElapsedTimer m_clock;
    qint64 m_lost = 0;
};

// AAC‑idiomatic node abstraction (Qt‑free inside core)
class AACNode {
public:
    QString id;      // optional identifier
    QString label;   // display text / symbol
};

struct AACGrid {
    QVector<QVector<AACNode*>> rows;
};

struct AACStrip {
    QVector<AACNode*> nodes;
};

class AACInputController : public QObject
{
    Q_OBJECT

public:
    struct Core;

    explicit AACInputController(AACAccessibilityManager* accessibility,
                                QObject* parent = nullptr);

    // Accessor for embedded AAC core (for SLP overlay, analytics, etc.)
    Core& core();
    const Core& core() const;
    //
    // Input intent (modality‑agnostic)
    //
    enum class InputIntent {
        MoveNext,
        MovePrev,
        MoveUp,
        MoveDown,
        Activate,
        Cancel,
        JumpToGroup,
        Emergency
    };

    void handleIntent(InputIntent intent);

    //
    // Layout ingestion (Qt → AAC core)
    //
    void setKeyboardLayout(QGridLayout* grid,
                           QHBoxLayout* curatedStrip = nullptr,
                           QHBoxLayout* controlRow   = nullptr);
    // The controls of a grid, line by line
    QVector<QVector<QWidget*>> extractLayoutVector(QGridLayout* grid) const;

    void handleHoverKey(AACKeyButton* btn);
    void handleActivation(AACKeyButton* btn);

    //
    // Scanning configuration (public API)
    //
    enum ScanMode {
        ScanOff,
        ScanLinear,
        ScanRowColumn,
        ScanByGroup,
        ScanLoop,
        ScanBounce
    };

    void setScanMode(ScanMode mode);
    void setDwellEnabled(bool enabled);
    void setDwellTime(int ms);
    void setStepScanEnabled(bool enabled);
    void setSwitchControlEnabled(bool enabled);

    //
    // Dwell with the pointer, eyes or head, on any control in the app
    //
    void startDwellOn(QWidget* w);
    void stopDwellOn(QWidget* w);
    // One control that can be dwelled on while dwell is off, so that somebody can choose dwell.
    // The pointer has to come to it: one that was already there does nothing. Null for none.
    void offerDwellOn(QWidget* w, int ms = 0);

    // The screen people see. A dwell never carries on into the next screen.
    void attachScreen(AACScreenAdapter* screen);
    void detachScreen(AACScreenAdapter* screen);

    //
    // Sip and puff, and switches. These are safe to call from a device's own thread.
    //
    AACModeFlags modes() const;
    void handleNext();
    void handleActivate();
    void handleCancel();        // the same as Escape
    void handleEmergencyStop(); // stops dwell, scanning and speech
    bool isScanningByItself() const { return m_scanStepTimer.isActive(); }
    // Gives every key, and every click that can be a switch, to a screen that learns which ones
    // are switches. Null for none.
    void learnSwitches(QObject* screen, const std::function<bool(QKeyEvent*)>& take,
                       const std::function<void(int clickSwitch)>& takeClick = {},
                       const std::function<void(int heldSwitch)>& takeLetGo = {});
    // The number that stands for a mouse button in moveSwitchKey and chooseSwitchKey
    static int switchFor(Qt::MouseButton button) { return ClickSwitch | int(button); }
    // People move a mouse before they click, and a switch box does not. Never true for touch.
    bool canBeSwitch(const QMouseEvent* click) const;
    // While setup says that it is about to move, a click that can be a switch does nothing
    void ignoreSwitchClicks(bool on) { m_ignoreSwitchClicks = on; }
    // Scanning for somebody who has not chosen how to use the app yet, see AACSetupHelp
    void moveInSetup(bool on);

    // The first and second switch: the A and B buttons of a controller, buttons 1 and 2 of a
    // joystick, or a sip and a puff. While somebody scans, they work as switches.

    // How a screen that learns switches is told about these two, which have no key
    static constexpr int FirstHeld = -1;
    static constexpr int SecondHeld = -2;

    // Does step scanning go on moving while this switch is held? Not if holding it already does
    // something else.
    bool repeatsWhileHeld(bool second) const;
    // One switch in step scanning: a short press moves when it is let go, and holding it chooses.
    // Devices that know when a switch is let go ask this first, and then only say when it is
    // pressed and let go. For the others a sip still moves, and a puff chooses.
    bool holdsToChoose() const;
    // For a device that measures the breath itself, and sends another button for a long one
    void heldLong(bool second);

    // The joystick or controller that sips and puffs come from, as AACBreathSettings names it
    void setBreathDevice(const QString& device) { m_breathDevice = device; }
    QString breathDevice() const { return m_breathDevice; }
    void pressSwitch(bool second);
    // For devices that know when a switch is let go. Hold comes after its press has been handled.
    void holdSwitch(bool second);
    void letGoOfSwitch(bool second);

    // What a sip or puff does is the person's choice
    void handleMappedSip();
    void handleMappedPuff();
    // News about the person's own device, such as that it has been unplugged
    void sayDeviceNews(const QString& news);

    // A screen can use sips and puffs itself while it is open, whatever that choice is.
    // It returns false for one it does not want.
    void letTakeSipAndPuff(QObject* screen, const std::function<bool(bool puff)>& take);

    // Fixed meanings, for a device that doesn't use the person's sip and puff settings
    void handleSip();
    void handlePuff();
    void handleSipHold();
    void handlePuffHold();

    // Is a finger on the display, or was it a moment ago?
    bool touchedJustNow() const;

signals:
    void touchTooShort(); // several times in a row, with Touch hold delay on
    void switchUsed(); // a sip, a puff or a switch, whatever it does
    void highlightChanged(QWidget* current);
    void activationRequested(AACKeyButton* btn);
    void semanticHighlightChanged(const QString& tag);

    void rowEntered(int rowIndex);
    void groupEntered(const QString& groupName);
    void itemEntered(AACKeyButton* btn);
    void itemActivated(AACKeyButton* btn);
void dwellProgressChanged(QWidget* target, float progress);
    void motorPlanVisualize(const QVector<QPair<int,int>>& path);

private:
    AACAccessibilityManager* m_accessibility = nullptr;

    bool screenTakes(bool puff);
    QPointer<QObject> m_sipPuffScreen;
    std::function<bool(bool puff)> m_takeSipPuff;
    bool takeSwitchKey(QKeyEvent* event);
    void useLearnedSwitch(int key);

    static constexpr int RepeatAfterMs = 1000; // a slow press is not a hold
    void startRepeating(int heldSwitch);
    void stopRepeating();
    void letGo(int heldSwitch);
    void repeatMove();
    void press(int heldSwitch);
    void chooseByHolding();
    void forgetPress();
    QTimer m_holdTimer;
    int m_pressed = 0; // the switch that is down and has not chosen yet, while holding chooses
    QPointer<QWidget> m_pressedOn;
    QTimer m_repeatTimer;
    QString m_breathDevice;
    int m_heldSwitch = 0; // a learned switch, FirstHeld or SecondHeld. 0 when none repeats.
    QPointer<QObject> m_learningScreen;
    std::function<bool(QKeyEvent*)> m_learnKey;
    std::function<void(int)> m_learnClick;
    std::function<void(int)> m_learnLetGo; // only for a screen where a switch is held

    static constexpr int ClickSwitch = 0x40000000; // no Qt::Key has this
    static constexpr int PointerStillMs = 3000;
    static constexpr int PointerShakePx = 4; // a mouse that lies still can still report this
    bool takeMouse(QObject* window, QEvent* event);

    // Touch hold delay: a finger that has only just come down is held back here, so nothing in
    // the app sees it until it has rested long enough
    static constexpr int ShortTouches = 3;
    static constexpr int TouchShakePx = 24; // where there is no control to stay on
    bool takeTouch(QObject* window, QEvent* event);
    void followTouch(const QMouseEvent* event);
    void touchHeld();
    void forgetTouch();
    static QWidget* controlAt(const QPoint& place);
    QTimer m_touchTimer;
    QElapsedTimer m_sinceTouch;
    QPointer<QObject> m_touchWindow;
    QPointer<QWidget> m_touchedControl; // null on an open list or an empty place
    QPointer<const QPointingDevice> m_touchDevice;
    QPointF m_touchInWindow;
    QPointF m_touchAt;
    QPoint m_touchRestsAt;
    bool m_touchDown = false;
    bool m_touchWaits = false;  // it has not counted yet
    bool m_touchTwice = false;  // the second of two quick touches
    bool m_sendingTouch = false;
    int m_shortTouches = 0;
    bool takeClick(const QMouseEvent* click);
    bool clicksAreSwitches() const;
    void keepPointerInside();
    void pointerIsAt(const QPoint& place);
    QPoint m_pointerAt;
    bool m_pointerMoved = false;
    QElapsedTimer m_sinceMoved;
    Qt::MouseButtons m_takenButtons; // pressed as switches, and not let go yet
    bool m_tookLastClick = false;
    bool m_ignoreSwitchClicks = false;
    bool m_clicksWereSwitches = false;
    QPointer<QWidget> m_typingByHand; // a text box where somebody types on a real keyboard
    QElapsedTimer m_sinceTyped;
    static constexpr int TypingByHandMs = 30000; // then the switches work there again
    bool dwellIsOffered(const QWidget* w) const;
    QPointer<QWidget> m_offeredDwell;
    int m_offeredDwellMs = 0;
    QPoint m_offeredAt; // where the pointer was then
    bool m_movingInSetup = false;

    // Qt timers wrap core clock
    QTimer m_dwellTimer;
    QTimer m_scanStepTimer;
AACDwellClock m_dwellElapsed;

    //
    // Embedded AAC core (Qt‑free)
    //
public:
    struct Core {
        //
        // AAC types
        //
        enum class ControllerState {
            Idle,
            Navigation,
            Scanning,
            Dwell,
            StepScan,
            SemanticScan,
            MotorPlan,
            Emergency,
            Simulation
        };

        using ScanMode = AACInputController::ScanMode; // one list of scan modes

        enum class SemanticGroup {
            Emotion,
            Need,
            Social,
            Question,
            Control,
            Letter,
            Number,
            Symbol
        };

        struct UsageStats {
            QHash<QString, int> activationsByTag;
            QHash<SemanticGroup, int> activationsByGroup;
            int totalActivations = 0;
        };

        QVector<QPair<int,int>> navigationHistory; // where the person has been, for motor plans

        enum class Profile {
            Default,
            Blind,
            LowVision,
            MotorImpaired,
            CognitiveImpaired,
            SwitchUser,
            EyeTrackingUser
        };

        //
        // 1. Device‑agnostic access
        //
        enum class DeviceType {
            Unknown,
            Switch,
            EyeTracker,
            HeadTracker,
            Touch,
            Gesture,
            Gamepad,
            Joystick,
            SipAndPuff,
            ExternalAT
        };

        struct DeviceConfig {
            DeviceType type = DeviceType::Unknown;
            QString id;              // device identifier
            QHash<QString, QVariant> params; // thresholds, sensitivities, etc.
        };

        QVector<DeviceConfig> devices;

        void registerDevice(const DeviceConfig& cfg);
        void updateDeviceConfig(const QString& id, const QHash<QString, QVariant>& params);
        DeviceConfig deviceById(const QString& id) const;

        //
        // 2. Layout compiler (AACGrid/AACStrip/JSON → layout)
        //
        void compileLayoutFromGrid(const AACGrid& grid);
        void compileLayoutFromStrip(const AACStrip& strip);
        void compileLayoutFromJson(const QString& jsonText);

        //
        // 3. Semantic compiler
        //
        void compileSemanticsFromJson(const QString& jsonText);
        void compileSemanticsFromTags(const QHash<QString, QString>& tagToGroup);

        //
        // 4. Motor‑plan authoring
        //
        void defineMotorPlan(SemanticGroup group,
                             const QVector<QPair<int,int>>& path);
        void clearMotorPlan(SemanticGroup group);

        //
        // 5. Semantic prediction (richer)
        //
        SemanticGroup predictNextGroup() const;
        AACNode*      predictNextNode() const;

        //
        // 6. Adaptive scanning profiles
        //
        struct ScanProfile {
            int baseDwellMs      = 800;
            int minDwellMs       = 400;
            int maxDwellMs       = 1500;
            int scanStepMs       = 800;
            int adaptEveryNActs  = 10;
        };

        ScanProfile scanProfile;

        void applyScanProfile();
        void adaptScanProfile();

        //
        // 7. Evolving accessibility profiles
        //
        struct ProfileHistoryEntry {
            Profile profile;
            int totalActivations = 0;
            QDateTime timestamp;
        };

        QVector<ProfileHistoryEntry> profileHistory;

        void recordProfileUsage();
        void evolveProfile();

        //
        // 8. Safety layers
        //
        struct SafetyConfig {
            bool requireConfirmForEmergency = true;
            bool requireConfirmForDestructive = true;
            bool autoUndoAccidental = true;
            int  accidentalThresholdMs = 500;
        };

        SafetyConfig safety;

        void applySafetyLayers();
        bool shouldConfirmEmergency() const;
        bool shouldConfirmDestructive() const;

        //
        // 9. Session analytics
        //
        struct SessionAnalytics {
            int totalIntents        = 0;
            int totalErrors         = 0;
            int totalCorrections    = 0;
            int totalEmergencyJumps = 0;
            int totalMotorPlanExecs = 0;

            QHash<ControllerState, int> timeInState; // rough counts
        };

        SessionAnalytics analytics;

        void beginSession();
        void endSession();
        void recordStateSample();
        void recordError();
        void recordCorrection();

        //
        // 10. Remote control / SLP mode
        //
        bool slpRemoteActive = false;

        void setSLPRemoteActive(bool active);
        void remoteSetHighlight(int r, int c);
        void remoteActivateCurrent();
        void remoteJumpToGroup(SemanticGroup group);

        //
        // 11. Multi‑user profiles
        //
        struct UserProfileData {
            QString userId;
            Profile profile;
            ScanProfile scanProfile;
            SafetyConfig safety;
            UsageStats usage;
        };

        QHash<QString, UserProfileData> userProfiles;
        QString currentUserId;

        void setCurrentUser(const QString& userId);
        void loadUserProfile(const QString& userId);
        void saveUserProfile(const QString& userId);

        //
        // 12. Export/import of everything
        //
        QString exportStateToJson() const;
        void    importStateFromJson(const QString& jsonText);

        //
        // 13. Plug‑in architecture
        //
        struct Plugin {
            QString id;
            std::function<void(Core&)> onLoad;
            std::function<void(Core&)> onUnload;
        };

        QHash<QString, Plugin> plugins;

        void registerPlugin(const Plugin& plugin);
        void unloadPlugin(const QString& id);

        //
        // 14. Cross‑platform rendering hooks (UI‑agnostic)
        //
        std::function<void(const QVector<QVector<AACNode*>>&)> onLayoutChanged;
        std::function<void(const UsageStats&)>                  onUsageUpdated;
        std::function<void(const SessionAnalytics&)>            onAnalyticsUpdated;

        void notifyLayoutChanged();
        void notifyUsageUpdated();
        void notifyAnalyticsUpdated();

        //
        // 15. Formal testing harness
        //
        struct TestCase {
            QString id;
            QVector<InputIntent> sequence;
        };

        QVector<TestCase> testCases;

        void addTestCase(const TestCase& tc);
        void runTestCase(const QString& id);
        void runAllTestCases();

        struct SemanticDescriptor {
            SemanticGroup group;
            QString tag;
            QString phrase;
            int urgency    = 0;
            int politeness = 0;
            int intensity  = 0;
int pulseStrength = 0;
            bool isDestructive = false; // loses something, such as clearing a message
        };

        //
        // Layout
        //
        QVector<QVector<AACNode*>> layout;
        QVector<AACNode*> curatedStrip;
        QVector<AACNode*> controlRow;

        int row = 0; // where AACFocus is in this layout
        int col = 0;

        AACNode* prevHighlighted = nullptr;

        QHash<AACNode*, SemanticDescriptor> semantics;

        UsageStats usage;

        ScanMode scanMode = ScanMode::ScanOff;
        bool dwellEnabled = false;
        int  dwellTimeMs  = 800;
        bool stepScanEnabled = false;
        bool switchControlEnabled = false;

        ControllerState state = ControllerState::Idle;
        Profile profile = Profile::Default;

        int eyeAccumX = 0;
        int eyeAccumY = 0;
        int headAccumX = 0;
        int headAccumY = 0;

// --- Enhanced scanning state (AAC advanced modes) ---
int bounceDirection = +1;     // Scan Bounce Memory
int loopCount = 0;            // Scan Loop Count
bool dwellDuringScanEnabled = false;  // Dwell‑During‑Scan Mode
    AACNode* dwellOriginNode = nullptr;

struct SemanticSpeedProfile {
    int coreWordBoostMs      = -100;
    int actionVerbSlowMs     = +150;
    int groupSlowMs          = +200;
    int navigationBoostMs    = -150;
    int predictionBoostMs    = -120;
    int minMs                = 100;
    int maxMs                = 4500;
};

SemanticSpeedProfile semanticSpeed;   // Semantic‑Aware Scan Speed

int previewBaseMs = 0;      // default preview delay
int previewEmotionSlowMs = 120;
int previewUrgencyFastMs = 150;
int previewControlFastMs = 200;
int previewPredictionFastMs = 150;
int previewPolitenessSlowMs = 80;

        QHash<SemanticGroup, QVector<QPair<int,int>>> motorPlans;

        bool simulationActive = false;
        struct IntentEvent {
            InputIntent intent;
        };
        QVector<IntentEvent> eventLog;

        // The person's settings and speech. Set by the outer class.
        AACAccessibilityManager* m_accessibility = nullptr;

        //
        // Core callbacks (wired to Qt in outer class)
        //
        std::function<bool()> isScanStepping;         // automatic scanning is running
        std::function<void(InputIntent)> sendIntent;  // goes to the outer class
        std::function<bool()> readFocus;              // sets row and col from AACFocus
        std::function<bool(AACNode*)> focusNode;      // moves AACFocus
        std::function<void(AACNode*)> onHighlightChanged;
        std::function<void(AACNode*)> onChoose;              // presses the button itself
        std::function<void(AACNode*)> onActivationRequested;
        std::function<void(const QString&)> onSemanticHighlightChanged;
        std::function<void(int)> onRowEntered;
        std::function<void(SemanticGroup)> onGroupEntered;
        std::function<void(AACNode*)> onItemEntered;
        std::function<void(AACNode*)> onItemActivated;
std::function<void(const QString&)> onPredictionPreview;
std::function<void(const QString&)> onSemanticPreview;
std::function<void(const QString&)> onMotorPlanConfirm;
std::function<void(const QVector<QPair<int,int>>&)> onMotorPlanVisualize;

        // For a screen to connect to when it wants them
        std::function<void(const QString&)> onTagEntered;
        std::function<void(AACNode*)> onPredictionHighlighted;
        std::function<void(AACNode*)> onMotorPlanHighlight;
        std::function<void(const QString&)> onMotorPlanPreview;
        std::function<void(AACNode*, SemanticGroup)> onSemanticCategoryHighlight;
        std::function<void(AACNode*, const QString&)> onSemanticTagHighlight;
        std::function<void(AACNode*, int)> onUrgencyHighlight;
        std::function<void(AACNode*, int)> onPolitenessHighlight;
        std::function<void(AACNode*)> onConfirmEmergencyRequested;
        std::function<void(AACNode*)> onConfirmDestructiveRequested;
        std::function<void(AACNode*)> onConfirmEmotionRequested;

        //
        // Core methods
        //
        void setState(ControllerState s);
        void clampPosition();
        void updateHighlight();
        AACNode* currentNode() const;        // null if row and column are outside the layout
        bool previewAllowed() const;
        bool askFirst(AACNode* node);        // true if it asked "are you sure?"
        void moveLeft();
        void moveRight();
        void moveUp();
        void moveDown();
        void activateCurrent();
        void handleActivation(AACNode* node);
        void handleHoverNode(AACNode* node);
        void updateSemanticHighlight(AACNode* node);

        void setScanMode(ScanMode mode);
        void setDwellEnabled(bool enabled);
        void setDwellTime(int ms);
        void setStepScanEnabled(bool enabled);
        void setSwitchControlEnabled(bool enabled);

        void advanceScanPosition();

        int groupWeight(SemanticGroup g) const;
        SemanticGroup mostUsedGroup() const;
        AACNode* mostUrgentItem() const;
QString groupNameFor(SemanticGroup g) const {
    switch (g) {
    //: A group of keys for feelings
    case SemanticGroup::Emotion:  return AACInputController::tr("Emotion");
    //: A group of keys for things that somebody needs, such as food or help
    case SemanticGroup::Need:     return AACInputController::tr("Need");
    //: A group of keys for greetings and good manners
    case SemanticGroup::Social:   return AACInputController::tr("Social");
    //: A group of keys for asking questions
    case SemanticGroup::Question: return AACInputController::tr("Question");
    //: A group of keys that do something in the app, not the Control key
    case SemanticGroup::Control:  return AACInputController::tr("Control");
    //: A group of keys with letters of the alphabet, not a letter to post
    case SemanticGroup::Letter:   return AACInputController::tr("Letter");
    //: A group of keys with numbers
    case SemanticGroup::Number:   return AACInputController::tr("Number");
    //: A group of keys with pictures or signs
    case SemanticGroup::Symbol:   return AACInputController::tr("Symbol");
    }
    return AACInputController::tr("Unknown");
}
        void jumpToSemanticGroup(SemanticGroup group);
        void jumpToMostUsedGroup();
        void jumpToEmergencyItem();

        void setProfile(Profile profile);
        void applyProfileSettings();
        void adaptScanningAndDwell();
        void applySafetyModes();

        void handleSwitchInput(bool pressed);
        void handleEyeTrackingMove(int dx, int dy);
        void handleHeadTrackingMove(int dx, int dy);
        void handleGesture(const QString& gestureId);
void handleSip();
void handlePuff();
void handleSipHold();
void handlePuffHold();
        void learnMotorPlanForGroup(SemanticGroup group);
QVector<QPair<int,int>> optimizeMotorPlan(const QVector<QPair<int,int>>& rawPath)
{
    QVector<QPair<int,int>> path;
    if (rawPath.isEmpty())
        return path;

    // 1) Remove consecutive duplicates
    QPair<int,int> last = rawPath.first();
    path.append(last);
    for (int i = 1; i < rawPath.size(); ++i) {
        const auto& p = rawPath[i];
        if (p != last) {
            path.append(p);
            last = p;
        }
    }

    // 2) Remove simple backtracking (A -> B -> A)
    QVector<QPair<int,int>> cleaned;
    for (int i = 0; i < path.size(); ++i) {
        if (cleaned.size() >= 2) {
            const auto& a = cleaned[cleaned.size() - 2];
            const auto& b = cleaned[cleaned.size() - 1];
            const auto& c = path[i];
            if (a == c) {
                // drop b (backtrack)
                cleaned.removeLast();
                continue;
            }
        }
        cleaned.append(path[i]);
    }

    return cleaned;
}
QVector<QPair<int,int>> smoothMotorPlan(const QVector<QPair<int,int>>& path)
{
    if (path.size() <= 2)
        return path;

    QVector<QPair<int,int>> smoothed;

    // Always keep the first point
    smoothed.append(path.first());

    for (int i = 1; i < path.size() - 1; ++i) {
        const auto& prev = path[i - 1];
        const auto& curr = path[i];
        const auto& next = path[i + 1];

        int dr1 = curr.first  - prev.first;
        int dc1 = curr.second - prev.second;
        int dr2 = next.first  - curr.first;
        int dc2 = next.second - curr.second;

        bool sameDirection = (dr1 == dr2 && dc1 == dc2);

        // If direction is stable, skip the middle point
        if (sameDirection)
            continue;

        // Otherwise keep the point (turning point)
        smoothed.append(curr);
    }

    // Always keep the last point
    smoothed.append(path.last());

    // Final cleanup: remove duplicates
    QVector<QPair<int,int>> cleaned;
    QPair<int,int> last = smoothed.first();
    cleaned.append(last);
    for (int i = 1; i < smoothed.size(); ++i) {
        if (smoothed[i] != last) {
            cleaned.append(smoothed[i]);
            last = smoothed[i];
        }
    }

    return cleaned;
}
        void executeMotorPlan(SemanticGroup group);

        void startSimulation();
        void stopSimulation();
        void replayLastSession();
        void logIntent(InputIntent intent);
        void replayEvents(const QVector<IntentEvent>& events);

        InputIntent predictNextIntent() const;
        InputIntent correctIntentIfNeeded(InputIntent intent) const;
    };

private:
    Core m_core;

    //
    // Qt ↔ AAC mapping
    //
    AACNode* widgetToNode(QWidget* w);
    QWidget* nodeToWidget(AACNode* n);

    void speakPreview(const QString& phrase);

    void rebuildCoreLayout(QGridLayout* grid,
                           QHBoxLayout* curatedStrip,
                           QHBoxLayout* controlRow);

    // AACFocus says where the person is. The core's row and column are only read from it.
    AACFocusManager* focus() const;
    bool readFocus(); // false if the control in focus is not in this layout
    bool focusNode(AACNode* node);
    void moveFocus(void (AACFocusManager::*step)());
    bool m_movingFocus = false;

    // The control being dwelt on, and how long the pointer has been off it
    void stopDwell();
    bool dwellLeft();
    void dwellOutsideLayout();
    int dwellFor(QWidget* w, int dwellMs) const;
    QPointer<QWidget> m_dwellTarget;
    QElapsedTimer m_dwellAway;

    AACScreenAdapter* m_screen = nullptr; // only compared, never used

    bool onOwnThread(void (AACInputController::*step)());
    void resumeScanning();
    void followModes(); // starts and stops scanning
    int scanStepFor(int ms) const;
    bool useSwitch(bool second);
    bool m_scanStopped = false; // by an emergency stop

private slots:
    void onDwellTimeout();
    void onScanStepTimeout();
    void feelScanStep(const QWidget* from);
};

inline AACInputController::Core& AACInputController::core() { return m_core; }
inline const AACInputController::Core& AACInputController::core() const { return m_core; }

