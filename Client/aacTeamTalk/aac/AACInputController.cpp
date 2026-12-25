#include "AACInputController.h"
#include "AACFocusManager.h"
#include "AACFramework.h"
#include "AACElementRegistry.h"
#include "AACKeyButton.h"
#include "AACSymbolButton.h"

#include <QGridLayout>
#include <QHBoxLayout>
#include <QPointer>
#include <QDebug>

// Simple map between AACNode and AACKeyButton (Qt side)
static QHash<AACNode*, QPointer<AACKeyButton>> g_nodeToButton;

AACInputController::AACInputController(AACAccessibilityManager* accessibility,
                                       QObject* parent)
    : QObject(parent)
    , m_accessibility(accessibility)
{
    connect(&m_dwellTimer, &QTimer::timeout,
            this, &AACInputController::onDwellTimeout);

    connect(&m_scanStepTimer, &QTimer::timeout,
            this, &AACInputController::onScanStepTimeout);

    //
    // Wire core callbacks to Qt signals
    //
    m_core.readFocus = [this]() { return readFocus(); };
    m_core.focusNode = [this](AACNode* node) { return focusNode(node); };

    // If something else moves AACFocus, a dwell that was running must not press the new control
    if (focus()) {
        connect(focus(), &AACFocusManager::focusChanged, this, [this]() {
            if (m_movingFocus)
                return;
            m_dwellTimer.stop();
            m_core.dwellOriginNode = nullptr;
        });
    }

    m_core.onHighlightChanged = [this](AACNode* node) {
        QWidget* w = nodeToWidget(node);

    if (w && m_accessibility && m_accessibility->modes().scanning) {
        if (m_accessibility->registry()) {
            AACElementMetadata md = m_accessibility->registry()->metadata(w);

            // Fatigue suppression
            if (!(m_accessibility->modes().fatigueMode && md.suppressInFatigue)) {
                if (!md.helpText.isEmpty() && m_accessibility->speechEngine()) {
                    m_accessibility->speechEngine()->speakScanningItem(md.helpText);
                }
            }
        }
    }

        emit highlightChanged(w);

        if (auto* btn = qobject_cast<AACKeyButton*>(w)) {
            emit itemEntered(btn);

            if (m_core.semantics.contains(node)) {
                const auto& d = m_core.semantics[node];
                emit groupEntered(d.group == Core::SemanticGroup::Emotion   ? "Emotion"  :
                                  d.group == Core::SemanticGroup::Need      ? "Need"     :
                                  d.group == Core::SemanticGroup::Social    ? "Social"   :
                                  d.group == Core::SemanticGroup::Question  ? "Question" :
                                  d.group == Core::SemanticGroup::Control   ? "Control"  :
                                  d.group == Core::SemanticGroup::Letter    ? "Letter"   :
                                  d.group == Core::SemanticGroup::Number    ? "Number"   :
                                  d.group == Core::SemanticGroup::Symbol    ? "Symbol"   :
                                  "Unknown");
            }

            emit rowEntered(m_core.row);
        }

// Dwell auto‑start
if (m_core.dwellEnabled &&
    m_core.state == Core::ControllerState::Navigation) {

    m_dwellElapsed.restart();      // NEW: track elapsed dwell time
    m_dwellTimer.start(30);        // NEW: tick every 30ms instead of once
}
    };

    m_core.onChoose = [this](AACNode* node) {
        if (auto* btn = qobject_cast<AACKeyButton*>(nodeToWidget(node)))
            btn->choose();
    };

    m_core.onActivationRequested = [this](AACNode* node) {
        if (auto* btn = qobject_cast<AACKeyButton*>(nodeToWidget(node)))
            emit activationRequested(btn);
    };

    m_core.onSemanticHighlightChanged = [this](const QString& tag) {
        emit semanticHighlightChanged(tag);
    };

    m_core.onRowEntered = [this](int r) {
        emit rowEntered(r);
    };

    m_core.onGroupEntered = [this](Core::SemanticGroup g) {
        QString name;
        switch (g) {
        case Core::SemanticGroup::Emotion:  name = "Emotion";  break;
        case Core::SemanticGroup::Need:     name = "Need";     break;
        case Core::SemanticGroup::Social:   name = "Social";   break;
        case Core::SemanticGroup::Question: name = "Question"; break;
        case Core::SemanticGroup::Control:  name = "Control";  break;
        case Core::SemanticGroup::Letter:   name = "Letter";   break;
        case Core::SemanticGroup::Number:   name = "Number";   break;
        case Core::SemanticGroup::Symbol:   name = "Symbol";   break;
        }
        emit groupEntered(name);
    };

    m_core.onItemEntered = [this](AACNode* node) {
        if (auto* btn = qobject_cast<AACKeyButton*>(nodeToWidget(node)))
            emit itemEntered(btn);
    };

    m_core.onItemActivated = [this](AACNode* node) {
        if (auto* btn = qobject_cast<AACKeyButton*>(nodeToWidget(node)))
            emit itemActivated(btn);
    };
m_core.onPredictionPreview = [this](const QString& phrase) {
    if (m_accessibility && m_accessibility->speechEngine())
        m_accessibility->speechEngine()->speak(phrase, SpeechPriority::Preview);
    };
m_core.onSemanticPreview = [this](const QString& phrase) {
    if (m_accessibility && m_accessibility->speechEngine())
        m_accessibility->speechEngine()->speak(phrase, SpeechPriority::Preview);
};
m_core.onMotorPlanVisualize = [this](const QVector<QPair<int,int>>& path) {
    emit motorPlanVisualize(path);
};
m_core.onMotorPlanConfirm = [this](const QString& phrase) {
    if (m_accessibility && m_accessibility->speechEngine())
        m_accessibility->speechEngine()->speak(phrase, SpeechPriority::Confirm);
};
}

//
// AACFocus
//
AACFocusManager* AACInputController::focus() const
{
    return m_accessibility ? m_accessibility->focusManager() : nullptr;
}

bool AACInputController::readFocus()
{
    QWidget* current = focus() ? focus()->current() : nullptr;
    if (!current)
        return false;
    for (int r = 0; r < m_core.layout.size(); ++r) {
        for (int c = 0; c < m_core.layout[r].size(); ++c) {
            if (nodeToWidget(m_core.layout[r][c]) == current) {
                m_core.row = r;
                m_core.col = c;
                return true;
            }
        }
    }
    return false;
}

bool AACInputController::focusNode(AACNode* node)
{
    QWidget* w = nodeToWidget(node);
    if (!w || !focus())
        return false;
    if (focus()->current() != w) {
        m_movingFocus = true;
        focus()->focusOn(w);
        m_movingFocus = false;
    }
    if (focus()->current() == w)
        return true;
    readFocus(); // it could not have focus, so stay where AACFocus is
    return false;
}

void AACInputController::moveFocus(void (AACFocusManager::*step)())
{
    if (!focus())
        return;
    m_movingFocus = true;
    (focus()->*step)();
    m_movingFocus = false;
    if (readFocus())
        m_core.updateHighlight();
}

//
// Qt ↔ AAC mapping
//
AACNode* AACInputController::widgetToNode(QWidget* w)
{
    if (!w)
        return nullptr;

    auto* btn = qobject_cast<AACKeyButton*>(w);
    if (!btn)
        return nullptr;

    auto* node = new AACNode;
    node->id    = btn->objectName();
    node->label = btn->text();
    g_nodeToButton.insert(node, btn);
    return node;
}

QWidget* AACInputController::nodeToWidget(AACNode* n)
{
    if (!n)
        return nullptr;

    if (n->widget)
        return n->widget;

    return g_nodeToButton.value(n).data();
}

void AACInputController::rebuildCoreLayout(QGridLayout* grid,
                                           QHBoxLayout* curatedStrip,
                                           QHBoxLayout* controlRow)
{
    m_core.layout.clear();
    m_core.curatedStrip.clear();
    m_core.controlRow.clear();
    m_core.semantics.clear();

    int currentRowIndex = 0;

    // ============================================================
    //  Curated strip row
    // ============================================================
    if (curatedStrip) {
        QVector<AACNode*> rowNodes;
        int count = curatedStrip->count();
        for (int i = 0; i < count; ++i) {
            if (auto* item = curatedStrip->itemAt(i)) {
                if (auto* w = item->widget()) {
                    if (auto* btn = qobject_cast<AACKeyButton*>(w)) {

                        AACNode* node = widgetToNode(btn);
                        m_core.curatedStrip.append(node);
                        rowNodes.append(node);

                        Core::SemanticDescriptor d;
                        const QString t = btn->text();

                        if (t == "🙂") {
                            d.group  = Core::SemanticGroup::Emotion;
                            d.tag    = "emotion_happy";
                            d.phrase = "I feel happy";
                            d.intensity = 1;
                            d.pulseStrength = 1;
                        } else if (t == "😢") {
                            d.group  = Core::SemanticGroup::Emotion;
                            d.tag    = "emotion_sad";
                            d.phrase = "I feel sad";
                            d.intensity = 1;
                            d.pulseStrength = 1;
                        } else if (t == "😡") {
                            d.group  = Core::SemanticGroup::Emotion;
                            d.tag    = "emotion_angry";
                            d.phrase = "I feel angry";
                            d.intensity = 2;
                            d.pulseStrength = 2;
                        } else if (t == "😱") {
                            d.group  = Core::SemanticGroup::Emotion;
                            d.tag    = "emotion_scared";
                            d.phrase = "I feel scared";
                            d.intensity = 2;
                            d.pulseStrength = 3;
                        } else if (t == "👍") {
                            d.group  = Core::SemanticGroup::Social;
                            d.tag    = "yes";
                            d.phrase = "Yes";
                            d.politeness = 1;
                            d.pulseStrength = 1;
                        } else if (t == "👎") {
                            d.group  = Core::SemanticGroup::Social;
                            d.tag    = "no";
                            d.phrase = "No";
                            d.pulseStrength = 0;
                        } else if (t == "❤️") {
                            d.group  = Core::SemanticGroup::Emotion;
                            d.tag    = "love";
                            d.phrase = "I love this";
                            d.intensity = 2;
                            d.pulseStrength = 2;
                        } else if (t == "❓") {
                            d.group  = Core::SemanticGroup::Question;
                            d.tag    = "question";
                            d.phrase = "I have a question";
                            d.pulseStrength = 1;
                        } else if (t == "💧") {
                            d.group  = Core::SemanticGroup::Need;
                            d.tag    = "need_water";
                            d.phrase = "I need a drink";
                            d.urgency = 1;
                            d.pulseStrength = 1;
                        } else if (t == "🍽️") {
                            d.group  = Core::SemanticGroup::Need;
                            d.tag    = "need_food";
                            d.phrase = "I need food";
                            d.urgency = 1;
                            d.pulseStrength = 1;
                        } else if (t == "🛏️") {
                            d.group  = Core::SemanticGroup::Need;
                            d.tag    = "need_rest";
                            d.phrase = "I need rest";
                            d.pulseStrength = 1;
                        } else if (t == "🆘") {
                            d.group  = Core::SemanticGroup::Need;
                            d.tag    = "need_help";
                            d.phrase = "I need help";
                            d.urgency = 3;
                            d.pulseStrength = 3;
                        } else if (t == "👋") {
                            d.group  = Core::SemanticGroup::Social;
                            d.tag    = "hello";
                            d.phrase = "Hello";
                            d.politeness = 1;
                            d.pulseStrength = 1;
                        } else if (t == "🙏") {
                            d.group  = Core::SemanticGroup::Social;
                            d.tag    = "please";
                            d.phrase = "Please";
                            d.politeness = 2;
                            d.pulseStrength = 1;
                        } else if (t == "🙇") {
                            d.group  = Core::SemanticGroup::Social;
                            d.tag    = "sorry";
                            d.phrase = "I'm sorry";
                            d.politeness = 2;
                            d.pulseStrength = 1;
                        } else if (t == "🤝") {
                            d.group  = Core::SemanticGroup::Social;
                            d.tag    = "thank_you";
                            d.phrase = "Thank you";
                            d.politeness = 2;
                            d.pulseStrength = 1;
                        }

                        if (!d.tag.isEmpty())
                            m_core.semantics.insert(node, d);
                    }
                }
            }
        }
        if (!rowNodes.isEmpty()) {
            m_core.layout.append(rowNodes);
            ++currentRowIndex;
        }
    }

    // ============================================================
    //  Keyboard grid rows (no semantics → no pulseStrength)
    // ============================================================
    if (grid) {
        int rows = grid->rowCount();
        int cols = grid->columnCount();
        for (int r = 0; r < rows; ++r) {
            QVector<AACNode*> rowNodes;
            for (int c = 0; c < cols; ++c) {
                if (auto* item = grid->itemAtPosition(r, c)) {
                    if (auto* w = item->widget()) {
                        if (auto* btn = qobject_cast<AACKeyButton*>(w)) {
                            AACNode* node = widgetToNode(btn);
                            rowNodes.append(node);
                        }
                    }
                }
            }
            if (!rowNodes.isEmpty()) {
                m_core.layout.append(rowNodes);
                ++currentRowIndex;
            }
        }
    }

    // ============================================================
    //  Symbol Grid (AACSymbolButton)
    // ============================================================
    if (auto* screen = m_accessibility->layoutEngine()->currentScreen()) {
        QVector<AACNode*> rowNodes;

        for (QWidget* w : screen->interactiveWidgets()) {
            if (auto* sb = qobject_cast<AACSymbolButton*>(w)) {

                AACNode* node = new AACNode();
                node->widget = sb;
                node->label  = sb->text();
                node->id     = sb->objectName();

                rowNodes.append(node);

                Core::SemanticDescriptor d;
                d.group = Core::SemanticGroup::Symbol;
                d.tag   = "symbol";
                d.phrase = sb->text();
                d.pulseStrength = 0;

                const QString t = sb->text().trimmed();

                if (t.compare("Help", Qt::CaseInsensitive) == 0) {
                    d.group = Core::SemanticGroup::Need;
                    d.tag = "need_help";
                    d.urgency = 3;
                    d.pulseStrength = 3;
                }
                else if (t.compare("Stop", Qt::CaseInsensitive) == 0) {
                    d.group = Core::SemanticGroup::Control;
                    d.tag = "control_stop";
                    d.pulseStrength = 2;
                }
                else if (t.compare("Please", Qt::CaseInsensitive) == 0) {
                    d.group = Core::SemanticGroup::Social;
                    d.tag = "please";
                    d.politeness = 2;
                    d.pulseStrength = 1;
                }
                else if (t.startsWith("I feel", Qt::CaseInsensitive)) {
                    d.group = Core::SemanticGroup::Emotion;
                    d.tag = "emotion_statement";
                    d.pulseStrength = 1;
                }

                m_core.semantics.insert(node, d);
            }
        }

        if (!rowNodes.isEmpty()) {
            m_core.layout.append(rowNodes);
        }
    }

    // ============================================================
    //  Control row
    // ============================================================
    if (controlRow) {
        QVector<AACNode*> rowNodes;
        int count = controlRow->count();
        for (int i = 0; i < count; ++i) {
            if (auto* item = controlRow->itemAt(i)) {
                if (auto* w = item->widget()) {
                    if (auto* btn = qobject_cast<AACKeyButton*>(w)) {

                        AACNode* node = widgetToNode(btn);
                        rowNodes.append(node);

                        Core::SemanticDescriptor d;
                        d.group = Core::SemanticGroup::Control;
                        const QString t = btn->text();

                        if (t.compare("Space", Qt::CaseInsensitive) == 0) {
                            d.tag = "control_space";
                            d.pulseStrength = 0;
                        }
                        else if (t.compare("Backspace", Qt::CaseInsensitive) == 0) {
                            d.tag = "control_backspace";
                            d.pulseStrength = 2;
                        }
                        else if (t.compare("Enter", Qt::CaseInsensitive) == 0) {
                            d.tag = "control_enter";
                            d.pulseStrength = 2;
                        }
                        else if (t.compare("Done", Qt::CaseInsensitive) == 0) {
                            d.tag = "control_done";
                            d.pulseStrength = 1;
                        }
                        else if (t.compare("Word Left", Qt::CaseInsensitive) == 0) {
                            d.tag = "control_word_left";
                            d.pulseStrength = 1;
                        }
                        else if (t.compare("Word Right", Qt::CaseInsensitive) == 0) {
                            d.tag = "control_word_right";
                            d.pulseStrength = 1;
                        }

                        if (!d.tag.isEmpty())
                            m_core.semantics.insert(node, d);
                    }
                }
            }
        }
        if (!rowNodes.isEmpty()) {
            m_core.controlRow = rowNodes;
            m_core.layout.append(rowNodes);
            ++currentRowIndex;
        }
    }

    // ============================================================
    //  Predictive strip (no pulseStrength)
    // ============================================================
    if (auto* ps = screen->findChild<PredictiveStrip*>("predictiveStrip")) {
        QVector<AACNode*> rowNodes;

        for (QWidget* w : ps->interactiveWidgets()) {
            if (auto* btn = qobject_cast<AACKeyButton*>(w)) {

                AACNode* node = widgetToNode(btn);
                rowNodes.append(node);

                Core::SemanticDescriptor d;
                d.group  = Core::SemanticGroup::Symbol;
                d.tag    = "prediction_word";
                d.phrase = btn->text();
                d.pulseStrength = 0;

                m_core.semantics.insert(node, d);
            }
        }

        if (!rowNodes.isEmpty())
            m_core.layout.append(rowNodes);
    }

    m_core.row = 0;
    m_core.col = 0;
    m_core.applyProfileSettings();
    m_core.applySafetyModes();
    readFocus(); // a new layout does not move the person
}

//
// Public API
//
void AACInputController::setKeyboardLayout(QGridLayout* grid,
                                           QHBoxLayout* curatedStrip,
                                           QHBoxLayout* controlRow)
{
    rebuildCoreLayout(grid, curatedStrip, controlRow);
    m_core.setState(Core::ControllerState::Idle);
}

void AACInputController::handleIntent(InputIntent intent)
{
    // --- Motor-plan cancellation (AAC-standard) ---
    if (m_core.state == AACInputController::Core::ControllerState::MotorPlan) {
        if (intent == InputIntent::Activate ||
            intent == InputIntent::Cancel ||
            intent == InputIntent::Emergency) {

            m_core.setState(AACInputController::Core::ControllerState::Idle);
            return;
        }
    }
    m_core.logIntent(intent);

    InputIntent corrected = m_core.correctIntentIfNeeded(intent);
    InputIntent predicted = m_core.predictNextIntent(); // stub; refine later

    InputIntent finalIntent = corrected;

    switch (finalIntent) {

    case InputIntent::MoveNext:
        m_dwellTimer.stop();   // ⭐ REQUIRED
        m_core.setState(Core::ControllerState::Navigation);
        moveFocus(&AACFocusManager::next);
        break;

    case InputIntent::MovePrev:
        m_dwellTimer.stop();   // ⭐ REQUIRED
        m_core.setState(Core::ControllerState::Navigation);
        moveFocus(&AACFocusManager::previous);
        break;

    case InputIntent::MoveUp:
        m_dwellTimer.stop();   // ⭐ REQUIRED
        m_core.setState(Core::ControllerState::Navigation);
        moveFocus(&AACFocusManager::up);
        break;

    case InputIntent::MoveDown:
        m_dwellTimer.stop();   // ⭐ REQUIRED
        m_core.setState(Core::ControllerState::Navigation);
        moveFocus(&AACFocusManager::down);
        break;

    case InputIntent::Activate:
        m_dwellTimer.stop();   // ⭐ REQUIRED
        m_core.setState(Core::ControllerState::Navigation);
        if (readFocus())
            m_core.activateCurrent();
        else if (focus())
            focus()->choose(); // a control outside this layout
        break;

    case InputIntent::Cancel:
        m_core.setState(Core::ControllerState::Idle);
        m_dwellTimer.stop();
        m_scanStepTimer.stop();
        break;

    case InputIntent::JumpToGroup:
        m_dwellTimer.stop();   // ⭐ REQUIRED
        // wired via jumpToSemanticGroup externally
        break;

    case InputIntent::Emergency:
        m_dwellTimer.stop();   // ⭐ REQUIRED
        m_core.setState(Core::ControllerState::Emergency);
        m_core.jumpToEmergencyItem();
        break;
    }
m_core.dwellOriginNode = nullptr;
}

void AACInputController::handleHoverKey(AACKeyButton* btn)
{
    if (!btn)
        return;

    // Pointing only moves AACFocus for people who use dwell
    if (!m_core.dwellEnabled && !(m_accessibility && m_accessibility->modes().dwell))
        return;

    // Convert button → AACNode
    AACNode* node = nullptr;

    // First try the node-to-button map
    for (auto it = g_nodeToButton.constBegin(); it != g_nodeToButton.constEnd(); ++it) {
        if (it.value() == btn) {
            node = it.key();
            break;
        }
    }

    // Fallback: widget lookup
    if (!node)
        node = widgetToNode(btn);

    if (!node)
        return;

    // IMPORTANT:
    // Do NOT stop dwell here anymore.
    // Hover movement is NOT a dwell event.
    // Stopping dwell here would break wobble‑tolerant dwell decay.

    // Forward hover event to Core
    m_core.handleHoverNode(node);
}

void AACInputController::handleActivation(AACKeyButton* btn)
{
    if (!btn)
        return;

    AACNode* node = nullptr;
    for (auto it = g_nodeToButton.constBegin(); it != g_nodeToButton.constEnd(); ++it) {
        if (it.value() == btn) {
            node = it.key();
            break;
        }
    }
    if (!node)
        node = widgetToNode(btn);

    m_dwellTimer.stop();
    m_core.handleActivation(node);
m_core.dwellOriginNode = nullptr;
}

void AACInputController::setScanMode(ScanMode mode)
{
    Core::ScanMode m = Core::ScanMode::ScanOff;
    switch (mode) {
    case ScanOff:      m = Core::ScanMode::ScanOff;      break;
    case ScanLinear:   m = Core::ScanMode::ScanLinear;   break;
    case ScanRowColumn:m = Core::ScanMode::ScanRowColumn;break;
    case ScanByGroup:  m = Core::ScanMode::ScanByGroup;  break;
    case ScanLoop:     m = Core::ScanMode::ScanLoop;     break;
    case ScanBounce:   m = Core::ScanMode::ScanBounce;   break;
    }
    m_core.setScanMode(m);

    m_dwellTimer.stop();

    if (m == Core::ScanMode::ScanOff) {
        m_scanStepTimer.stop();
        if (m_core.dwellEnabled) {
            m_dwellElapsed.restart();
            m_dwellTimer.start(30);
        }
        } else {
m_scanStepTimer.start(m_core.scanProfile.scanStepMs);
    }
}

void AACInputController::setDwellEnabled(bool enabled)
{
    m_core.setDwellEnabled(enabled);
    if (!enabled)
        m_dwellTimer.stop();
}

void AACInputController::setDwellTime(int ms)
{
    m_core.setDwellTime(ms);

    // Stop any active dwell tick so timing resets cleanly
    m_dwellTimer.stop();
}

void AACInputController::setStepScanEnabled(bool enabled)
{
    m_core.setStepScanEnabled(enabled);
    if (!enabled)
        m_scanStepTimer.stop();
    else if (m_core.scanMode != Core::ScanMode::ScanOff)
        m_scanStepTimer.start(800);
}

void AACInputController::setSwitchControlEnabled(bool enabled)
{
    m_core.setSwitchControlEnabled(enabled);
}

//
// Timer slots
//
void AACInputController::onDwellTimeout()
{
    // Never press something the person was not dwelling on
    if (!readFocus()) {
        m_dwellTimer.stop();
        m_core.dwellOriginNode = nullptr;
        return;
    }

    // --- Semantic‑Aware Dwell Timing ---
    AACNode* node = m_core.layout[m_core.row][m_core.col];
    int dwellMs = m_core.dwellTimeMs;

    if (node && m_core.semantics.contains(node)) {
        const auto& d = m_core.semantics[node];

        switch (d.group) {

        case AACInputController::Core::SemanticGroup::Need:
            // Urgent needs → faster dwell
            if (d.urgency >= 2)
                dwellMs -= 150;
            break;

        case AACInputController::Core::SemanticGroup::Emotion:
            // Emotions → slower dwell (lingering)
            dwellMs += 120;
            break;

        case AACInputController::Core::SemanticGroup::Control:
            // Control keys → fast dwell
            dwellMs -= 200;
            break;

        case AACInputController::Core::SemanticGroup::Symbol:
            // Prediction items → fast dwell
            if (d.tag == "prediction_word")
                dwellMs -= 150;
            break;

        case AACInputController::Core::SemanticGroup::Social:
            // Polite items → slight linger
            if (d.politeness >= 1)
                dwellMs += 80;
            break;

        default:
            break;
        }
    }

// --- Fatigue‑Aware Dwell Timing ---
if (m_accessibility &&
    m_accessibility->modes().fatigueMode) {

    // Increase dwell by ~30–40% in fatigue mode
    dwellMs = int(dwellMs * 1.35);

    // Minimum dwell guardrail for fatigue users
    if (dwellMs < 600)
        dwellMs = 600;
}

// --- Motor‑Plan‑Aware Dwell Timing ---
if (m_core.state == AACInputController::Core::ControllerState::MotorPlan) {

    // Slow dwell by ~25–35% during motor plan execution
    dwellMs = int(dwellMs * 1.30);

    // Minimum dwell guardrail for motor plans
    if (dwellMs < 700)
        dwellMs = 700;
}

    // Clamp to safe AAC range
    dwellMs = qBound(300, dwellMs, 2000);

// --- SET DWELL ORIGIN (required for wobble tolerance) ---
if (!m_core.dwellOriginNode)
    m_core.dwellOriginNode = node;

// --- Wobble‑Tolerant Dwell Decay ---
{
    AACNode* node = m_core.layout[m_core.row][m_core.col];

    // Find the currently highlighted node
    AACNode* current = nullptr;
    int cr = m_core.row;
    int cc = m_core.col;

    // Find the node the dwell originally started on
    AACNode* origin = m_core.dwellOriginNode;

    if (origin && node != origin) {

        // Find origin position
        int originRow = -1, oc = -1;
        for (int r = 0; r < m_core.layout.size(); ++r) {
            for (int c = 0; c < m_core.layout[r].size(); ++c) {
                if (m_core.layout[r][c] == origin) {
                    originRow = r; oc = c;
                    break;
                }
            }
        }

        if (originRow >= 0 && oc >= 0) {
            int dr = abs(cr - originRow);
            int dc = abs(cc - oc);
            int dist = qMax(dr, dc);

            if (dist == 1) {
                // Grace radius → pause dwell
                // Do not reset or decay, just freeze progress
                return;
            }
            else if (dist == 2) {
                // Decay radius → slow decay
                int elapsed = m_dwellElapsed.elapsed();
                elapsed = int(elapsed * 0.85); // decay 15%
                m_dwellElapsed.restart();
                m_dwellElapsed = QTime::fromMSecsSinceStartOfDay(elapsed);
            }
            else if (dist > 2) {
                // Reset radius → full reset
                m_dwellTimer.stop();
                m_dwellElapsed.restart();
                m_core.dwellOriginNode = nullptr;
                return;
            }
        }
    }
}
    // Compute dwell progress
float p = float(m_dwellElapsed.elapsed()) / float(dwellMs);
    p = qBound(0.0f, p, 1.0f);

    // Emit progress to the highlighted widget
    AACNode* node = m_core.layout[m_core.row][m_core.col];
    QWidget* w = nodeToWidget(node);
    emit dwellProgressChanged(w, p);

    // If complete, activate
    if (p >= 1.0f) {
        m_dwellTimer.stop();
        m_core.activateCurrent();
    m_core.dwellOriginNode = nullptr;
    }
}

void AACInputController::onScanStepTimeout()
{
    m_dwellTimer.stop();
    if (!readFocus()) {
        moveFocus(&AACFocusManager::next); // a control outside this layout
        return;
    }

    // Move on from where AACFocus is, passing anything that cannot be used now
    int tries = 0;
    for (const auto& cells : m_core.layout)
        tries += int(cells.size());
    do {
        m_core.advanceScanPosition();
        m_core.clampPosition();
    } while (--tries > 0
             && !(m_core.col < m_core.layout[m_core.row].size()
                  && focus()->canFocus(nodeToWidget(m_core.layout[m_core.row][m_core.col]))));
    m_core.updateHighlight();

    // --- Semantic‑Aware Scan Speed ---
    AACNode* node = m_core.layout[m_core.row][m_core.col];
    int stepMs = m_core.scanProfile.scanStepMs;

    if (node && m_core.semantics.contains(node)) {
        const auto& d = m_core.semantics[node];

        switch (d.group) {
        case AACInputController::Core::SemanticGroup::Emotion:
            stepMs += m_core.semanticSpeed.groupSlowMs;
            break;
        case AACInputController::Core::SemanticGroup::Need:
            stepMs += m_core.semanticSpeed.groupSlowMs;
            break;
        case AACInputController::Core::SemanticGroup::Social:
            stepMs -= m_core.semanticSpeed.coreWordBoostMs;
            break;
        case AACInputController::Core::SemanticGroup::Question:
            stepMs += m_core.semanticSpeed.actionVerbSlowMs;
            break;
        case AACInputController::Core::SemanticGroup::Control:
            stepMs -= m_core.semanticSpeed.navigationBoostMs;
            break;
        case AACInputController::Core::SemanticGroup::Letter:
        case AACInputController::Core::SemanticGroup::Number:
            stepMs -= m_core.semanticSpeed.coreWordBoostMs;
            break;
        case AACInputController::Core::SemanticGroup::Symbol:
            stepMs -= m_core.semanticSpeed.predictionBoostMs;
            break;
        }
    }

    // --- Fatigue‑Aware Scan Timing ---
    if (m_accessibility &&
        m_accessibility->modes().fatigueMode) {

        // Slow scanning by 30–40%
        stepMs = int(stepMs * 1.35);

        // Clamp to safe range
        if (stepMs < 300) stepMs = 300;
        if (stepMs > 2500) stepMs = 2500;
    }

// --- Motor‑Plan‑Aware Scan Speed ---
if (m_core.state == AACInputController::Core::ControllerState::MotorPlan) {

    stepMs = int(stepMs * 1.30);

    if (stepMs < 500)
        stepMs = 500;
}

// Clamp semantic + fatigue + motor‑plan combined
    stepMs = qBound(m_core.semanticSpeed.minMs,
                    stepMs,
                    m_core.semanticSpeed.maxMs);

    m_scanStepTimer.start(stepMs);

    // --- Dwell‑During‑Scan Mode ---
    if (m_core.dwellEnabled && m_core.dwellDuringScanEnabled) {
        m_dwellElapsed.restart();
        m_dwellTimer.start(30);
    }
}

void AACInputController::handleSip()
{
    m_core.handleSip();
}

void AACInputController::handlePuff()
{
    m_core.handlePuff();
}

void AACInputController::handleSipHold()
{
    m_core.handleSipHold();
}

void AACInputController::handlePuffHold()
{
    m_core.handlePuffHold();
}
//
// Core methods implementation
//
void AACInputController::Core::setState(ControllerState s)
{
    state = s;
}

void AACInputController::Core::clampPosition()
{
    if (layout.isEmpty()) {
        row = 0;
        col = 0;
        return;
    }

    if (row < 0) row = 0;
    if (row >= layout.size()) row = layout.size() - 1;

    int cols = layout[row].size();
    if (cols == 0) {
        col = 0;
        return;
    }

    if (col < 0) col = 0;
    if (col >= cols) col = cols - 1;
}

void AACInputController::Core::updateHighlight()
{
    // --- Ensure row/col are valid ---
    clampPosition();

    AACNode* node = nullptr;

    if (row >= 0 && row < layout.size() &&
        col >= 0 && col < layout[row].size()) {
        node = layout[row][col];
    }

    if (!node)
        return;

    // --- AACFocus moves first. If it can't go there, nothing is highlighted ---
    if (focusNode && !focusNode(node))
        return;

    // --- Item highlight callback ---
    if (onHighlightChanged)
        onHighlightChanged(node);

    // --- Item-entered callback ---
    if (onItemEntered)
        onItemEntered(node);

    // --- Semantic group + tag callbacks ---
    if (semantics.contains(node)) {
        const auto& d = semantics[node];

        if (onGroupEntered)
            onGroupEntered(d.group);

        if (onTagEntered)
            onTagEntered(d.tag);
    }

    // --- Row callback ---
    if (onRowEntered)
        onRowEntered(row);

    // ============================================================
    //  #11 — Prediction Preview
    //  #13 — Adaptive Preview Timing
    //  #14 — Preview Suppression Rules
    //  #15 — Preview Cancellation
    // ============================================================
    if (semantics.contains(node)) {
        const auto& d = semantics[node];

        if (d.group == SemanticGroup::Symbol &&
            d.tag == "prediction_word") {

            if (onPredictionHighlighted)
                onPredictionHighlighted(node);

            // --- Adaptive Preview Timing for Prediction Words ---
            int delayMs = previewBaseMs;

            // Prediction → fast preview
            delayMs -= previewPredictionFastMs;

            // Fatigue-aware preview timing
            if (m_accessibility && m_accessibility->modes().fatigueMode)
                delayMs = int(delayMs * 1.35);

            // Motor-plan-aware preview timing
            if (state == ControllerState::MotorPlan)
                delayMs = int(delayMs * 1.30);

            // Clamp
            delayMs = qBound(0, delayMs, 1200);

            // --- Preview Suppression Rules (#14) ---
            if (m_accessibility &&
                (m_accessibility->modes().talkBackMode ||
                 m_accessibility->modes().voiceOverMode)) return;

            if (m_accessibility &&
                m_accessibility->modes().globalFeedbackMode) return;

            if (m_accessibility &&
                m_accessibility->modes().fatigueMode &&
                m_accessibility->modes().suppressPreviewInFatigue) return;

            if (m_accessibility &&
                m_accessibility->speechEngine() &&
                m_accessibility->speechEngine()->isSpeaking()) return;

            if (state == ControllerState::MotorPlan &&
                m_accessibility &&
                m_accessibility->modes().suppressPreviewInMotorPlan) return;

            if (slpRemoteActive) return;
            if (simulationActive) return;

            // --- Preview Cancellation (#15) ---
            // Cancel if highlight changed before timer fires
            AACNode* expectedNode = node;

            QTimer::singleShot(delayMs, [this, expectedNode]() {
                // If highlight moved → cancel preview
                if (layout[row][col] != expectedNode)
                    return;

                // If scanning advanced → cancel preview
                if (scanMode != ScanMode::ScanOff &&
                    m_scanStepTimer.isActive())
                    return;

                if (onPredictionPreview)
                    onPredictionPreview(expectedNode->label);
            });
        }
    }

    // ============================================================
    //  #12 — Semantic Preview
    //  #13 — Adaptive Preview Timing
    //  #14 — Preview Suppression Rules
    //  #15 — Preview Cancellation
    // ============================================================
    if (semantics.contains(node)) {
        const auto& d = semantics[node];

        // Skip prediction items (they already use prediction preview)
        if (!(d.group == SemanticGroup::Symbol && d.tag == "prediction_word")) {

            if (!d.phrase.isEmpty()) {

                // --- Adaptive Preview Timing for Semantic Items ---
                int delayMs = previewBaseMs;

                // Emotion → slower preview
                if (d.group == SemanticGroup::Emotion)
                    delayMs += previewEmotionSlowMs;

                // Need → urgency → faster preview
                if (d.group == SemanticGroup::Need && d.urgency >= 2)
                    delayMs -= previewUrgencyFastMs;

                // Control → instant preview
                if (d.group == SemanticGroup::Control)
                    delayMs -= previewControlFastMs;

                // Social → polite → slight slow
                if (d.group == SemanticGroup::Social && d.politeness >= 1)
                    delayMs += previewPolitenessSlowMs;

                // Fatigue-aware preview timing
                if (m_accessibility && m_accessibility->modes().fatigueMode)
                    delayMs = int(delayMs * 1.35);

                // Motor-plan-aware preview timing
                if (state == ControllerState::MotorPlan)
                    delayMs = int(delayMs * 1.30);

                // Clamp
                delayMs = qBound(0, delayMs, 1200);

                // --- Preview Suppression Rules (#14) ---
                if (m_accessibility &&
                    (m_accessibility->modes().talkBackMode ||
                     m_accessibility->modes().voiceOverMode)) return;

                if (m_accessibility &&
                    m_accessibility->modes().globalFeedbackMode) return;

                if (m_accessibility &&
                    m_accessibility->modes().fatigueMode &&
                    m_accessibility->modes().suppressPreviewInFatigue) return;

                if (m_accessibility &&
                    m_accessibility->speechEngine() &&
                    m_accessibility->speechEngine()->isSpeaking()) return;

                if (state == ControllerState::MotorPlan &&
                    m_accessibility &&
                    m_accessibility->modes().suppressPreviewInMotorPlan) return;

                if (slpRemoteActive) return;
                if (simulationActive) return;

                // --- Preview Cancellation (#15) ---
                AACNode* expectedNode = node;

// --- Semantic Preview Pulse (strength-scaled) ---
if (onSemanticHighlightChanged) {
    onSemanticHighlightChanged(QString("%1:%2").arg(d.tag).arg(d.pulseStrength));
}
                QTimer::singleShot(delayMs, [this, expectedNode, phrase = d.phrase]() {
                    // Cancel if highlight moved
                    if (layout[row][col] != expectedNode)
                        return;

                    // Cancel if scanning advanced
                    if (scanMode != ScanMode::ScanOff &&
                        m_scanStepTimer.isActive())
                        return;

                    if (onSemanticPreview)
                        onSemanticPreview(phrase);
                });
            }
        }
    }

    // ============================================================
    //  Motor-plan highlight behaviour (unchanged)
    // ============================================================
    if (state == ControllerState::MotorPlan) {
        if (onMotorPlanHighlight)
            onMotorPlanHighlight(node);
    }
navigationHistory.append({row, col});
}

void AACInputController::Core::moveLeft()
{
    if (readFocus && !readFocus())
        return;
    --col;
    clampPosition();
    updateHighlight();
}

void AACInputController::Core::moveRight()
{
    if (readFocus && !readFocus())
        return;
    ++col;
    clampPosition();
    updateHighlight();
}

void AACInputController::Core::moveUp()
{
    if (readFocus && !readFocus())
        return;
    --row;
    clampPosition();
    updateHighlight();
}

void AACInputController::Core::moveDown()
{
    if (readFocus && !readFocus())
        return;
    ++row;
    clampPosition();
    updateHighlight();
}

void AACInputController::Core::activateCurrent()
{
    if (readFocus && !readFocus())
        return;
    clampPosition();

    if (row < 0 || row >= layout.size())
        return;
    if (col < 0 || col >= layout[row].size())
        return;

    AACNode* node = layout[row][col];
    if (!node)
        return;

    updateSemanticHighlight(node);

    // --- Semantic‑Aware Activation Confirmation ---
    if (semantics.contains(node)) {
        const auto& d = semantics[node];

        // Emergency items
        if (d.urgency >= 4 || d.group == SemanticGroup::Need) {
            if (m_accessibility &&
                m_accessibility->modes().confirmEmergency &&
                !m_accessibility->modes().emergencyConfirmed) {

                if (onConfirmEmergencyRequested)
                    onConfirmEmergencyRequested(node);
                return;
            }
        }

        // Destructive items
        if (d.isDestructive) {
            if (m_accessibility &&
                m_accessibility->modes().confirmDestructive &&
                !m_accessibility->modes().destructiveConfirmed) {

                if (onConfirmDestructiveRequested)
                    onConfirmDestructiveRequested(node);
                return;
            }
        }

        // Emotional items
        if (d.group == SemanticGroup::Emotion) {
            if (m_accessibility &&
                m_accessibility->modes().confirmEmotion &&
                !m_accessibility->modes().emotionConfirmed) {

                if (onConfirmEmotionRequested)
                    onConfirmEmotionRequested(node);
                return;
            }
        }
    }

if (semantics.contains(node)) {
    const auto& d = semantics[node];

    if (d.tag == "control_word_left") {
        if (onChoose)
            onChoose(node);
        return;
    }

    if (d.tag == "control_word_right") {
        if (onChoose)
            onChoose(node);
        return;
    }
}
if (semantics.contains(node)) {
    const auto& d = semantics[node];

    if (d.tag == "control_undo") {
        m_textField->undo();
        return;
    }

    if (d.tag == "control_redo") {
        m_textField->redo();
        return;
    }
}
    // Press the button, exactly as Enter, a click or a touch would
    const int countedBefore = usage.totalActivations;
    if (onChoose)
        onChoose(node);

    // Some buttons report back here when pressed, and have been counted already
    if (usage.totalActivations == countedBefore && semantics.contains(node)) {
        const auto& d = semantics[node];
        usage.totalActivations++;
        usage.activationsByTag[d.tag]++;
        usage.activationsByGroup[d.group]++;
    }

    if (state == ControllerState::Emergency)
        state = ControllerState::Idle;

    adaptScanningAndDwell();
}
void AACInputController::Core::handleActivation(AACNode* node)
{
    if (!node)
        return;

    updateSemanticHighlight(node);

    // --- Semantic‑Aware Activation Confirmation ---
    if (semantics.contains(node)) {
        const auto& d = semantics[node];

        // Emergency items
        if (d.urgency >= 4 || d.group == SemanticGroup::Need) {
            if (m_accessibility &&
                m_accessibility->modes().confirmEmergency &&
                !m_accessibility->modes().emergencyConfirmed) {

                if (onConfirmEmergencyRequested)
                    onConfirmEmergencyRequested(node);
                return;
            }
        }

        // Destructive items
        if (d.isDestructive) {
            if (m_accessibility &&
                m_accessibility->modes().confirmDestructive &&
                !m_accessibility->modes().destructiveConfirmed) {

                if (onConfirmDestructiveRequested)
                    onConfirmDestructiveRequested(node);
                return;
            }
        }

        // Emotional items
        if (d.group == SemanticGroup::Emotion) {
            if (m_accessibility &&
                m_accessibility->modes().confirmEmotion &&
                !m_accessibility->modes().emotionConfirmed) {

                if (onConfirmEmotionRequested)
                    onConfirmEmotionRequested(node);
                return;
            }
        }
    }

    // Actual activation
    if (onActivationRequested)
        onActivationRequested(node);
    if (onItemActivated)
        onItemActivated(node);

    if (semantics.contains(node)) {
        const auto& d = semantics[node];
        usage.totalActivations++;
        usage.activationsByTag[d.tag]++;
        usage.activationsByGroup[d.group]++;
    }

    if (state == ControllerState::Emergency)
        state = ControllerState::Idle;

if (semantics.contains(node)) {
    const auto& d = semantics[node];
    learnMotorPlanForGroup(d.group);
}
    adaptScanningAndDwell();
}

void AACInputController::Core::handleHoverNode(AACNode* node)
{
    if (!node)
        return;

    // Find the node's position in the layout
    for (int r = 0; r < layout.size(); ++r) {
        for (int c = 0; c < layout[r].size(); ++c) {
            if (layout[r][c] == node) {

                // Update scanning position
                row = r;
                col = c;

                // Update highlight (semantic + group + row callbacks)
                updateHighlight();

                // --- Semantic‑Aware Hover Routing ---
                if (semantics.contains(node)) {
                    const auto& d = semantics[node];

                    // Emotion → linger on hover (no movement)
                    if (d.group == SemanticGroup::Emotion) {
                        // Do nothing: highlight stays here
                    }

                    // Control → accelerate hover movement
                    else if (d.group == SemanticGroup::Control) {
                        if (c + 1 < layout[r].size()) {
                            col = c + 1;
                            updateHighlight();
                        }
                    }

                    // Prediction → slight hover boost
                    else if (d.group == SemanticGroup::Symbol &&
                             d.tag == "prediction_word") {
                        if (c + 1 < layout[r].size()) {
                            col = c + 1;
                            updateHighlight();
                        }
                    }
                }

                // DO NOT reset dwellOriginNode here.
                // Hover movement is NOT a dwell event.
                // Wobble‑tolerant dwell decay depends on origin staying stable.

                return;
            }
        }
    }
}

void AACInputController::Core::updateSemanticHighlight(AACNode* node)
{
    if (!node)
        return;

    if (!semantics.contains(node))
        return;

    const auto& d = semantics[node];

    // --- Semantic category emphasis ---
    if (onSemanticCategoryHighlight)
        onSemanticCategoryHighlight(node, d.group);

    // --- Semantic tag emphasis ---
    if (onSemanticTagHighlight)
        onSemanticTagHighlight(node, d.tag);

    // --- Semantic urgency emphasis ---
    if (d.urgency > 0.0f) {
        if (onUrgencyHighlight)
            onUrgencyHighlight(node, d.urgency);
    }

    // --- Semantic politeness emphasis ---
    if (d.politeness > 0.0f) {
        if (onPolitenessHighlight)
            onPolitenessHighlight(node, d.politeness);
    }

    // --- Prediction emphasis (semantic-aware) ---
    if (d.group == SemanticGroup::Symbol &&
        d.tag == "prediction_word") {

        if (onPredictionHighlighted)
            onPredictionHighlighted(node);
    }
}

void AACInputController::Core::setScanMode(ScanMode mode)
{
    scanMode = mode;

    if (scanMode == ScanOff) {
        state = ControllerState::Idle;
    } else {
        state = ControllerState::Scanning;
    }
}

void AACInputController::Core::setDwellEnabled(bool enabled)
{
    dwellEnabled = enabled;
}

void AACInputController::Core::setDwellTime(int ms)
{
    dwellTimeMs = ms;
}

void AACInputController::Core::setStepScanEnabled(bool enabled)
{
    stepScanEnabled = enabled;
}

void AACInputController::Core::setSwitchControlEnabled(bool enabled)
{
    switchControlEnabled = enabled;
}

void AACInputController::Core::advanceScanPosition()
{
    if (layout.isEmpty())
        return;

    switch (scanMode) {

    case ScanOff:
        return;

    // --- LINEAR / ROW-COLUMN / GROUP / LOOP ---
    case ScanLinear:
    case ScanRowColumn:
    case ScanByGroup:
    case ScanLoop: {

        ++col;

        if (row < 0 || row >= layout.size())
            row = 0;

        if (col >= layout[row].size()) {
            col = 0;
            ++row;

            // --- LOOP COUNT SUPPORT ---
        bool wrapped = false;
            if (row >= layout.size()) {
                row = 0;
                loopCount++;   // NEW: count full passes
            wrapped = true;
        }

            // --- SEMANTIC‑AWARE LOOP BEHAVIOUR ---
        if (wrapped) {
            AACNode* node = nullptr;
            if (layout.size() > 0 && layout[0].size() > 0)
                node = layout[0][0];   // the item we will wrap to

            if (node && semantics.contains(node)) {
                const auto& d = semantics[node];

                // High‑urgency items: reset loop early
                if (d.urgency >= 3) {
                    loopCount += 2;   // accelerate loop progression
                }

                // Emotion group: linger before resetting
                if (d.group == SemanticGroup::Emotion) {
                    // Undo the wrap so we "pause" on the last row
                    row = layout.size() - 1;
                    col = layout[row].size() - 1;
                    break;  // skip loop increment this tick
                }

                // Control group: accelerate loop
                if (d.group == SemanticGroup::Control) {
                    loopCount++;  // faster loop progression
                }

                // Prediction items: speed up loop
                if (d.group == SemanticGroup::Symbol &&
                    d.tag == "prediction_word") {
                    loopCount++;  // faster loop progression
                }
            }
            }
        }
        break;
    }

    // --- BOUNCE MEMORY MODE ---
    case ScanBounce: {

        col += bounceDirection;   // NEW: persistent direction

    // --- Semantic‑Aware Bounce Logic ---
    AACNode* node = nullptr;
    if (row >= 0 && row < layout.size() &&
        col >= 0 && col < layout[row].size()) {
        node = layout[row][col];
    }

    if (node && semantics.contains(node)) {
        const auto& d = semantics[node];

        // High‑urgency groups reverse earlier
        if (d.urgency >= 3) {
            bounceDirection = -bounceDirection;
        }

        // Emotion group: linger by not advancing on this tick
        if (d.group == SemanticGroup::Emotion) {
            // Undo the movement so we "pause" on emotion
            col -= bounceDirection;
        }

        // Control group: accelerate bounce (skip ahead)
        if (d.group == SemanticGroup::Control) {
            col += bounceDirection; // move an extra step
        }
    }
        if (col >= layout[row].size()) {
            col = layout[row].size() - 1;
            bounceDirection = -1; // reverse
        }
        else if (col < 0) {
            col = 0;
            bounceDirection = +1; // reverse
        }

        break;
    }
    }
}

int AACInputController::Core::groupWeight(SemanticGroup g) const
{
    int base = usage.activationsByGroup.value(g, 0);

    if (g == SemanticGroup::Emotion)
        base += 2;
    else if (g == SemanticGroup::Need)
        base += 3;

    return base;
}
AACInputController::Core::SemanticGroup
AACInputController::Core::mostUsedGroup() const
{
    SemanticGroup bestGroup = SemanticGroup::Emotion;
    int bestScore = -1;

    for (auto it = usage.activationsByGroup.constBegin();
         it != usage.activationsByGroup.constEnd(); ++it) {
        int score = groupWeight(it.key());
        if (score > bestScore) {
            bestScore = score;
            bestGroup = it.key();
        }
    }

    return bestGroup;
}

AACNode* AACInputController::Core::mostUrgentItem() const
{
    AACNode* best = nullptr;
    int bestUrgency = -1;

    for (auto it = semantics.constBegin(); it != semantics.constEnd(); ++it) {
        const auto& d = it.value();
        if (d.urgency > bestUrgency) {
            bestUrgency = d.urgency;
            best = it.key();
        }
    }

    return best;
}

void AACInputController::Core::jumpToSemanticGroup(SemanticGroup group)
{
    for (auto it = semantics.constBegin(); it != semantics.constEnd(); ++it) {
        if (it.value().group == group) {
            handleHoverNode(it.key());
            return;
        }
    }
}

void AACInputController::Core::jumpToMostUsedGroup()
{
    if (usage.activationsByGroup.isEmpty())
        return;

    jumpToSemanticGroup(mostUsedGroup());
}

void AACInputController::Core::jumpToEmergencyItem()
{
    AACNode* node = mostUrgentItem();
    if (!node)
        return;

    handleHoverNode(node);
}

void AACInputController::Core::setProfile(Profile p)
{
    profile = p;
    applyProfileSettings();
}

void AACInputController::Core::applyProfileSettings()
{
    switch (profile) {
    case Profile::Default:
        dwellTimeMs = 800;
        break;
    case Profile::Blind:
        dwellTimeMs = 900;
        break;
    case Profile::LowVision:
        dwellTimeMs = 800;
        break;
    case Profile::MotorImpaired:
        dwellTimeMs = 1200;
        break;
    case Profile::CognitiveImpaired:
        dwellTimeMs = 1000;
        break;
    case Profile::SwitchUser:
        dwellTimeMs = 900;
        break;
    case Profile::EyeTrackingUser:
        dwellTimeMs = 700;
        break;
    }
}

void AACInputController::Core::adaptScanningAndDwell()
{
    if (usage.totalActivations > 0) {
        if (usage.totalActivations % 10 == 0) {
            if (dwellTimeMs > 400)
                dwellTimeMs -= 50;
        }
    }
    // --- Metadata‑aware dwell timing ---
    // Shorten dwell slightly when the most urgent semantic item is very urgent
    AACNode* urgent = mostUrgentItem();
    if (urgent && semantics.contains(urgent)) {
        const auto& d = semantics[urgent];
        if (d.urgency >= 3 && dwellTimeMs > 500)
            dwellTimeMs -= 50;
    }

    // --- Profile‑aware guardrails ---
    switch (profile) {
    case Profile::MotorImpaired:
        if (dwellTimeMs < 900) dwellTimeMs = 900;
        break;
    case Profile::Blind:
        if (dwellTimeMs < 700) dwellTimeMs = 700;
        break;
    default:
        if (dwellTimeMs < 500) dwellTimeMs = 500;
        break;
    }
// Adaptive scan speed
if (usage.totalActivations > 0 &&
    usage.totalActivations % 10 == 0) {
    if (scanProfile.scanStepMs > 300)
        scanProfile.scanStepMs -= 50;
    }
}

void AACInputController::Core::applySafetyModes()
{
    // Placeholder for safety‑mode logic
}

void AACInputController::Core::handleSwitchInput(bool pressed)
{
    if (!pressed)
        return;
    // Switch mapped to Activate
}

void AACInputController::Core::handleEyeTrackingMove(int dx, int dy)
{
    eyeAccumX += dx;
    eyeAccumY += dy;

    const int threshold = 3;
    if (eyeAccumX >= threshold) {
        eyeAccumX = 0;
        moveRight();
    } else if (eyeAccumX <= -threshold) {
        eyeAccumX = 0;
        moveLeft();
    }
    if (eyeAccumY >= threshold) {
        eyeAccumY = 0;
        moveDown();
    } else if (eyeAccumY <= -threshold) {
        eyeAccumY = 0;
        moveUp();
    }
}

void AACInputController::Core::handleHeadTrackingMove(int dx, int dy)
{
    headAccumX += dx;
    headAccumY += dy;

    const int threshold = 3;
    if (headAccumX >= threshold) {
        headAccumX = 0;
        moveRight();
    } else if (headAccumX <= -threshold) {
        headAccumX = 0;
        moveLeft();
    }
    if (headAccumY >= threshold) {
        headAccumY = 0;
        moveDown();
    } else if (headAccumY <= -threshold) {
        headAccumY = 0;
        moveUp();
    }
}

void AACInputController::Core::handleGesture(const QString& gestureId)
{
    if (gestureId == "swipe_left")
        moveLeft();
    else if (gestureId == "swipe_right")
        moveRight();
    else if (gestureId == "swipe_up")
        moveUp();
    else if (gestureId == "swipe_down")
        moveDown();
    else if (gestureId == "long_press")
        activateCurrent();
    else if (gestureId == "two_finger_tap")
        jumpToEmergencyItem();
}

void AACInputController::Core::handleSip()
{
    handleIntent(InputIntent::MoveNext);
}

void AACInputController::Core::handlePuff()
{
    handleIntent(InputIntent::Activate);
}

void AACInputController::Core::handleSipHold()
{
    handleIntent(InputIntent::Emergency);
}

void AACInputController::Core::handlePuffHold()
{
    handleIntent(InputIntent::Cancel);
}
void AACInputController::Core::learnMotorPlanForGroup(SemanticGroup group)
{
    QVector<QPair<int,int>> rawPath;

    // --- Adaptive behaviour (#22) ---
    const int N = 6;
    if (navigationHistory.size() >= N) {
        int start = navigationHistory.size() - N;
        for (int i = start; i < navigationHistory.size(); ++i)
            rawPath.append(navigationHistory[i]);
    } else {
        // --- Static fallback behaviour (original) ---
        for (int r = 0; r < layout.size(); ++r) {
            for (int c = 0; c < layout[r].size(); ++c) {
                AACNode* node = layout[r][c];
                if (node && semantics.contains(node) &&
                    semantics[node].group == group) {
                    rawPath.append({ r, c });
                }
            }
        }
    }
QVector<QPair<int,int>> optimized = optimizeMotorPlan(rawPath);
QVector<QPair<int,int>> smoothed  = smoothMotorPlan(optimized);
motorPlans[group] = smoothed;
}

void AACInputController::Core::executeMotorPlan(SemanticGroup group)
{
    if (!motorPlans.contains(group))
        return;

    // --- Motor‑Plan Confirmation (#20‑F) ---
    if (onMotorPlanConfirm) {
        QString phrase = QString("Executing motor plan for %1 group")
                         .arg(groupNameFor(group));
        onMotorPlanConfirm(phrase);
    }

    // --- Motor‑Plan Preview (#17) ---
    if (onMotorPlanPreview) {
        QString phrase = QString("Going to %1").arg(groupNameFor(group));
        onMotorPlanPreview(phrase);
    }
// --- Motor‑Plan Visualization (#21) ---
if (onMotorPlanVisualize)
    onMotorPlanVisualize(motorPlans[group]);

    state = ControllerState::MotorPlan;

    const auto& path = motorPlans[group];
    for (const auto& pos : path) {

        row = pos.first;
        col = pos.second;

        // Optional: step‑by‑step preview
        // if (onMotorPlanPreview) {
        //     QString stepPhrase = QString("Next step: row %1, column %2")
        //                          .arg(row).arg(col);
        //     onMotorPlanPreview(stepPhrase);
        // }

        updateHighlight();
    }

    state = ControllerState::Idle;
}

void AACInputController::Core::startSimulation()
{
    simulationActive = true;
    state = ControllerState::Simulation;
}

void AACInputController::Core::stopSimulation()
{
    simulationActive = false;
    state = ControllerState::Idle;
}

void AACInputController::Core::replayLastSession()
{
    replayEvents(eventLog);
}

void AACInputController::Core::logIntent(InputIntent intent)
{
    if (!simulationActive)
        eventLog.append({ intent });
}

void AACInputController::Core::replayEvents(const QVector<IntentEvent>& events)
{
    for (const auto& e : events) {
        // In a full implementation, you’d route intents back through handleIntent
        Q_UNUSED(e);
    }
}

AACInputController::InputIntent
AACInputController::Core::predictNextIntent() const
{
    // Stub: return MoveNext as a neutral prediction
    return InputIntent::MoveNext;
}

AACInputController::InputIntent
AACInputController::Core::correctIntentIfNeeded(InputIntent intent) const
{
    // Stub: no correction
    return intent;
}
//
// 1. Device‑agnostic access
//
void AACInputController::Core::registerDevice(const DeviceConfig& cfg)
{
    devices.append(cfg);
}

void AACInputController::Core::updateDeviceConfig(const QString& id,
                                                  const QHash<QString, QVariant>& params)
{
    for (auto& d : devices) {
        if (d.id == id) {
            d.params = params;
            return;
        }
    }
}

AACInputController::Core::DeviceConfig
AACInputController::Core::deviceById(const QString& id) const
{
    for (const auto& d : devices) {
        if (d.id == id)
            return d;
    }
    return DeviceConfig{};
}

//
// 2. Layout compiler
//
void AACInputController::Core::compileLayoutFromGrid(const AACGrid& grid)
{
    layout = grid.rows;
    row = 0;
    col = 0;
    notifyLayoutChanged();
    if (readFocus)
        readFocus();
}

void AACInputController::Core::compileLayoutFromStrip(const AACStrip& strip)
{
    layout.clear();
    layout.append(strip.nodes);
    row = 0;
    col = 0;
    notifyLayoutChanged();
    if (readFocus)
        readFocus();
}

void AACInputController::Core::compileLayoutFromJson(const QString& jsonText)
{
    Q_UNUSED(jsonText);
    // Stub: parse JSON into AACGrid/AACStrip and call compileLayoutFromGrid/Strip
}

//
// 3. Semantic compiler
//
void AACInputController::Core::compileSemanticsFromJson(const QString& jsonText)
{
    Q_UNUSED(jsonText);
    // Stub: parse JSON and fill semantics map
}

void AACInputController::Core::compileSemanticsFromTags(const QHash<QString, QString>& tagToGroup)
{
    for (auto it = semantics.begin(); it != semantics.end(); ++it) {
        auto& d = it.value();
        if (tagToGroup.contains(d.tag)) {
            const QString g = tagToGroup.value(d.tag);
            if (g == "Emotion")      d.group = SemanticGroup::Emotion;
            else if (g == "Need")    d.group = SemanticGroup::Need;
            else if (g == "Social")  d.group = SemanticGroup::Social;
            else if (g == "Question")d.group = SemanticGroup::Question;
            else if (g == "Control") d.group = SemanticGroup::Control;
        }
    }
}

//
// 4. Motor‑plan authoring
//
void AACInputController::Core::defineMotorPlan(SemanticGroup group,
                                               const QVector<QPair<int,int>>& path)
{
    motorPlans.insert(group, path);
}

void AACInputController::Core::clearMotorPlan(SemanticGroup group)
{
    motorPlans.remove(group);
}

//
// 5. Semantic prediction
//
AACInputController::Core::SemanticGroup
AACInputController::Core::predictNextGroup() const
{
    return mostUsedGroup();
}

AACNode* AACInputController::Core::predictNextNode() const
{
    return mostUrgentItem();
}

//
// 6. Adaptive scanning profiles
//
void AACInputController::Core::applyScanProfile()
{
    dwellTimeMs = scanProfile.baseDwellMs;
}

void AACInputController::Core::adaptScanProfile()
{
    if (usage.totalActivations > 0 &&
        usage.totalActivations % scanProfile.adaptEveryNActs == 0) {
        if (dwellTimeMs > scanProfile.minDwellMs)
            dwellTimeMs -= 50;
    }
}

//
// 7. Evolving accessibility profiles
//
void AACInputController::Core::recordProfileUsage()
{
    ProfileHistoryEntry e;
    e.profile = profile;
    e.totalActivations = usage.totalActivations;
    e.timestamp = QDateTime::currentDateTime();
    profileHistory.append(e);
}

void AACInputController::Core::evolveProfile()
{
    if (usage.totalActivations > 100 &&
        profile == Profile::Default) {
        profile = Profile::MotorImpaired;
        applyProfileSettings();
    }
}

//
// 8. Safety layers
//
void AACInputController::Core::applySafetyLayers()
{
    // Hook for more complex safety logic
}

bool AACInputController::Core::shouldConfirmEmergency() const
{
    return safety.requireConfirmForEmergency;
}

bool AACInputController::Core::shouldConfirmDestructive() const
{
    return safety.requireConfirmForDestructive;
}

//
// 9. Session analytics
//
void AACInputController::Core::beginSession()
{
    analytics = SessionAnalytics{};
}

void AACInputController::Core::endSession()
{
    notifyAnalyticsUpdated();
}

void AACInputController::Core::recordStateSample()
{
    analytics.timeInState[state]++;
}

void AACInputController::Core::recordError()
{
    analytics.totalErrors++;
}

void AACInputController::Core::recordCorrection()
{
    analytics.totalCorrections++;
}

//
// 10. Remote control / SLP mode
//
void AACInputController::Core::setSLPRemoteActive(bool active)
{
    slpRemoteActive = active;
}

void AACInputController::Core::remoteSetHighlight(int r, int c)
{
    if (!slpRemoteActive)
        return;
    row = r;
    col = c;
    updateHighlight();
}

void AACInputController::Core::remoteActivateCurrent()
{
    if (!slpRemoteActive)
        return;
    activateCurrent();
}

void AACInputController::Core::remoteJumpToGroup(SemanticGroup group)
{
    if (!slpRemoteActive)
        return;
    jumpToSemanticGroup(group);
}

//
// 11. Multi‑user profiles
//
void AACInputController::Core::setCurrentUser(const QString& userId)
{
    currentUserId = userId;
    loadUserProfile(userId);
}

void AACInputController::Core::loadUserProfile(const QString& userId)
{
    if (!userProfiles.contains(userId))
        return;

    const auto& up = userProfiles[userId];

    // Existing loads
    profile      = up.profile;
    scanProfile  = up.scanProfile;
    safety       = up.safety;
    usage        = up.usage;

    // Apply everything
    applyProfileSettings();
    applyScanProfile();
    applySafetyLayers();
}

void AACInputController::Core::saveUserProfile(const QString& userId)
{
    up.profile     = profile;
    up.scanProfile = scanProfile;
    up.safety      = safety;
    up.usage       = usage;
    userProfiles.insert(userId, up);
}

//
// 12. Export/import
//
QString AACInputController::Core::exportStateToJson() const
{
    // Stub: you can replace with real JSON later
    return QStringLiteral("{\"stub\":\"aac_core_state\"}");
}

void AACInputController::Core::importStateFromJson(const QString& jsonText)
{
    Q_UNUSED(jsonText);
    // Stub: parse and restore state
}

//
// 13. Plug‑in architecture
//
void AACInputController::Core::registerPlugin(const Plugin& plugin)
{
    plugins.insert(plugin.id, plugin);
    if (plugin.onLoad)
        plugin.onLoad(*this);
}

void AACInputController::Core::unloadPlugin(const QString& id)
{
    if (!plugins.contains(id))
        return;
    Plugin p = plugins[id];
    if (p.onUnload)
        p.onUnload(*this);
    plugins.remove(id);
}

//
// 14. Cross‑platform rendering hooks
//
void AACInputController::Core::notifyLayoutChanged()
{
    if (onLayoutChanged)
        onLayoutChanged(layout);
}

void AACInputController::Core::notifyUsageUpdated()
{
    if (onUsageUpdated)
        onUsageUpdated(usage);
}

void AACInputController::Core::notifyAnalyticsUpdated()
{
    if (onAnalyticsUpdated)
        onAnalyticsUpdated(analytics);
}

//
// 15. Testing harness
//
void AACInputController::Core::addTestCase(const TestCase& tc)
{
    testCases.append(tc);
}

void AACInputController::Core::runTestCase(const QString& id)
{
    for (const auto& tc : testCases) {
        if (tc.id == id) {
            for (auto intent : tc.sequence) {
                logIntent(intent);
                // In a full harness, you’d route through handleIntent
            }
            return;
        }
    }
}

void AACInputController::Core::runAllTestCases()
{
    for (const auto& tc : testCases)
        runTestCase(tc.id);
}
