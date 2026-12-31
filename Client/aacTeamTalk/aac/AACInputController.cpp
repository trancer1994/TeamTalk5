#include "AACInputController.h"
#include "AACFocusManager.h"
#include "AACFramework.h"
#include "AACElementRegistry.h"
#include "AACKeyButton.h"
#include "AACSymbolButton.h"
#include "AACTextField.h"
#include "AACPredictiveStrip.h"

#include <QAccessible>
#include <QApplication>
#include <QCursor>
#include <QContextMenuEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPointingDevice>
#include <QThread>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QPointer>
#include <QScopeGuard>
#include <QDebug>

// Simple map between AACNode and AACKeyButton (Qt side)
static QHash<AACNode*, QPointer<QWidget>> g_nodeToButton;

AACInputController::AACInputController(AACAccessibilityManager* accessibility,
                                       QObject* parent)
    : QObject(parent)
    , m_accessibility(accessibility)
{
    connect(&m_dwellTimer, &QTimer::timeout,
            this, &AACInputController::onDwellTimeout);

    connect(&m_scanStepTimer, &QTimer::timeout,
            this, &AACInputController::onScanStepTimeout);

    m_repeatTimer.setSingleShot(true);
    connect(&m_repeatTimer, &QTimer::timeout, this, &AACInputController::repeatMove);
    m_holdTimer.setSingleShot(true);
    connect(&m_holdTimer, &QTimer::timeout, this, &AACInputController::chooseByHolding);
    m_touchTimer.setSingleShot(true);
    connect(&m_touchTimer, &QTimer::timeout, this, &AACInputController::touchHeld);

    //
    // Wire core callbacks to Qt signals
    //
    m_core.m_accessibility = m_accessibility;
    m_core.isScanStepping = [this]() { return m_scanStepTimer.isActive(); };
    m_core.sendIntent = [this](InputIntent intent) { handleIntent(intent); };
    m_core.readFocus = [this]() { return readFocus(); };
    m_core.focusNode = [this](AACNode* node) { return focusNode(node); };

    // If something else moves AACFocus, a dwell that was running must not press the new control
    if (focus()) {
        focus()->switchHandler = [this](QKeyEvent* event) { return takeSwitchKey(event); };
        focus()->clickHandler = [this](QObject* window, QEvent* event) { return takeMouse(window, event); };
        m_pointerAt = QCursor::pos();
        connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
            if (state == Qt::ApplicationActive)
                QTimer::singleShot(0, this, &AACInputController::keepPointerInside);
            else {
                stopRepeating(); // letting go would be told to the other program
                forgetTouch();
            }
        });
        connect(focus(), &AACFocusManager::focusChanged, this, [this](QWidget* control) {
            if (control != m_typingByHand)
                m_typingByHand = nullptr;
            if (m_movingFocus)
                return;
            stopRepeating();
            stopDwell();
            if (m_scanStepTimer.isActive())
                m_scanStepTimer.start(); // the new place gets its whole time
        });
    }

    if (m_accessibility) {
        connect(m_accessibility, &AACAccessibilityManager::modesChanged, this, &AACInputController::followModes);
        // What was saved, once the app is ready
        QTimer::singleShot(0, this, &AACInputController::followModes);
    }

    m_core.onHighlightChanged = [this](AACNode* node) {
        QWidget* w = nodeToWidget(node);

    if (w && m_accessibility && m_accessibility->modes().scanning) {
        if (m_accessibility->registry()) {
            AACElementMetadata md = m_accessibility->registry()->metadata(w);

            // Fatigue suppression
            if (!(m_accessibility->modes().fatigueMode && md.suppressInFatigue)) {
                if (!md.helpText.isEmpty() && m_accessibility->speechEngine()) {
                    m_accessibility->speechEngine()->speakScanningHelp(md.helpText);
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
        QWidget* w = nodeToWidget(node);
        if (auto* btn = qobject_cast<AACKeyButton*>(w))
            btn->choose();
        else if (w && focus() && focus()->current() == w)
            focus()->choose(); // anything else, such as a text box or a list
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
    m_core.onPredictionPreview = [this](const QString& phrase) { speakPreview(phrase); };
    m_core.onSemanticPreview   = [this](const QString& phrase) { speakPreview(phrase); };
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

    return g_nodeToButton.value(n).data();
}

void AACInputController::speakPreview(const QString& phrase)
{
    // A screen reader already says what has focus
    if (QAccessible::isActive())
        return;
    if (m_accessibility && m_accessibility->speechEngine())
        m_accessibility->speechEngine()->speak(phrase, SpeechPriority::Preview);
}

void AACInputController::rebuildCoreLayout(QGridLayout* grid,
                                           QHBoxLayout* curatedStrip,
                                           QHBoxLayout* controlRow)
{
    m_core.layout.clear();
    m_core.curatedStrip.clear();
    m_core.controlRow.clear();
    m_core.semantics.clear();
    m_core.prevHighlighted = nullptr;
    m_core.dwellOriginNode = nullptr;

    // The old layout's nodes, so a key is never looked up as it was on another page
    qDeleteAll(g_nodeToButton.keyBegin(), g_nodeToButton.keyEnd());
    g_nodeToButton.clear();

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
                            d.phrase = tr("I feel happy");
                            d.intensity = 1;
                            d.pulseStrength = 1;
                        } else if (t == "😢") {
                            d.group  = Core::SemanticGroup::Emotion;
                            d.tag    = "emotion_sad";
                            d.phrase = tr("I feel sad");
                            d.intensity = 1;
                            d.pulseStrength = 1;
                        } else if (t == "😡") {
                            d.group  = Core::SemanticGroup::Emotion;
                            d.tag    = "emotion_angry";
                            d.phrase = tr("I feel angry");
                            d.intensity = 2;
                            d.pulseStrength = 2;
                        } else if (t == "😱") {
                            d.group  = Core::SemanticGroup::Emotion;
                            d.tag    = "emotion_scared";
                            d.phrase = tr("I feel scared");
                            d.intensity = 2;
                            d.pulseStrength = 3;
                        } else if (t == "👍") {
                            d.group  = Core::SemanticGroup::Social;
                            d.tag    = "yes";
                            d.phrase = tr("Yes");
                            d.politeness = 1;
                            d.pulseStrength = 1;
                        } else if (t == "👎") {
                            d.group  = Core::SemanticGroup::Social;
                            d.tag    = "no";
                            d.phrase = tr("No");
                            d.pulseStrength = 0;
                        } else if (t == "❤️") {
                            d.group  = Core::SemanticGroup::Emotion;
                            d.tag    = "love";
                            d.phrase = tr("I love this");
                            d.intensity = 2;
                            d.pulseStrength = 2;
                        } else if (t == "❓") {
                            d.group  = Core::SemanticGroup::Question;
                            d.tag    = "question";
                            d.phrase = tr("I have a question");
                            d.pulseStrength = 1;
                        } else if (t == "💧") {
                            d.group  = Core::SemanticGroup::Need;
                            d.tag    = "need_water";
                            d.phrase = tr("I need a drink");
                            d.urgency = 1;
                            d.pulseStrength = 1;
                        } else if (t == "🍽️") {
                            d.group  = Core::SemanticGroup::Need;
                            d.tag    = "need_food";
                            d.phrase = tr("I need food");
                            d.urgency = 1;
                            d.pulseStrength = 1;
                        } else if (t == "🛏️") {
                            d.group  = Core::SemanticGroup::Need;
                            d.tag    = "need_rest";
                            d.phrase = tr("I need rest");
                            d.pulseStrength = 1;
                        } else if (t == "🆘") {
                            d.group  = Core::SemanticGroup::Need;
                            d.tag    = "need_help";
                            d.phrase = tr("I need help");
                            d.urgency = 3;
                            d.pulseStrength = 3;
                        } else if (t == "👋") {
                            d.group  = Core::SemanticGroup::Social;
                            d.tag    = "hello";
                            d.phrase = tr("Hello");
                            d.politeness = 1;
                            d.pulseStrength = 1;
                        } else if (t == "🙏") {
                            d.group  = Core::SemanticGroup::Social;
                            d.tag    = "please";
                            d.phrase = tr("Please");
                            d.politeness = 2;
                            d.pulseStrength = 1;
                        } else if (t == "🙇") {
                            d.group  = Core::SemanticGroup::Social;
                            d.tag    = "sorry";
                            d.phrase = tr("I'm sorry");
                            d.politeness = 2;
                            d.pulseStrength = 1;
                        } else if (t == "🤝") {
                            d.group  = Core::SemanticGroup::Social;
                            d.tag    = "thank_you";
                            d.phrase = tr("Thank you");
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
                        auto* btn = qobject_cast<AACKeyButton*>(w);
                        const bool wide = c > 0 && grid->itemAtPosition(r, c - 1) == item; // already added
                        if (btn && !wide && !qobject_cast<AACSymbolButton*>(w)) { // symbols are added below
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
    AACLayoutEngine* layouts = m_accessibility ? m_accessibility->layoutEngine() : nullptr;
    if (AACScreenAdapter* screen = layouts ? layouts->currentScreen() : nullptr) {
        QVector<AACNode*> rowNodes;

        for (QWidget* w : screen->interactiveWidgets()) {
            if (auto* sb = qobject_cast<AACSymbolButton*>(w)) {

                AACNode* node = new AACNode();
                node->label  = sb->text();
                node->id     = sb->objectName();
                g_nodeToButton.insert(node, sb);

                rowNodes.append(node);

                Core::SemanticDescriptor d;
                d.group = Core::SemanticGroup::Symbol;
                d.tag   = "symbol";
                d.phrase = sb->text();
                d.pulseStrength = 0;

                // The words that come with the app are English. The person's own are in their language.
                const QString t = sb->text().trimmed();
                const auto is = [&t](const char* english, const QString& theirs) {
                    return t.compare(QLatin1String(english), Qt::CaseInsensitive) == 0
                        || t.compare(theirs, Qt::CaseInsensitive) == 0;
                };
                //: The start of a sentence, such as "I feel sad"
                const QString feel = tr("I feel");

                //: A word somebody says to ask for help
                if (is("Help", tr("Help"))) {
                    d.group = Core::SemanticGroup::Need;
                    d.tag = "need_help";
                    d.urgency = 3;
                    d.pulseStrength = 3;
                }
                //: A word somebody says to make something stop
                else if (is("Stop", tr("Stop"))) {
                    d.group = Core::SemanticGroup::Control;
                    d.tag = "control_stop";
                    d.pulseStrength = 2;
                }
                else if (is("Please", tr("Please"))) {
                    d.group = Core::SemanticGroup::Social;
                    d.tag = "please";
                    d.politeness = 2;
                    d.pulseStrength = 1;
                }
                else if (t.startsWith(QLatin1String("I feel"), Qt::CaseInsensitive)
                         || t.startsWith(feel, Qt::CaseInsensitive)) {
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
                        // Not by their English words, which are translated, and two of them show a symbol
                        const QString key = btn->objectName();

                        if (key == QLatin1String("spaceButton")) {
                            d.tag = "control_space";
                            d.pulseStrength = 0;
                        }
                        else if (key == QLatin1String("backspaceButton")) {
                            d.tag = "control_backspace";
                            d.pulseStrength = 2;
                        }
                        else if (key == QLatin1String("enterButton")) {
                            d.tag = "control_enter";
                            d.pulseStrength = 2;
                        }
                        else if (key == QLatin1String("doneButton")) {
                            d.tag = "control_done";
                            d.pulseStrength = 1;
                        }
                        else if (key == QLatin1String("wordLeftButton")) {
                            d.tag = "control_word_left";
                            d.pulseStrength = 1;
                        }
                        else if (key == QLatin1String("wordRightButton")) {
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
    PredictiveStrip* ps = nullptr;
    for (QWidget* w = grid ? grid->parentWidget() : nullptr; w && !ps; w = w->parentWidget())
        ps = w->findChild<PredictiveStrip*>("predictiveStrip");
    if (ps) {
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

QVector<QVector<QWidget*>> AACInputController::extractLayoutVector(QGridLayout* grid) const
{
    QVector<QVector<QWidget*>> lines;
    if (!grid)
        return lines;

    for (int row = 0; row < grid->rowCount(); ++row) {
        QVector<QWidget*> line;
        for (int col = 0; col < grid->columnCount(); ++col) {
            QLayoutItem* item = grid->itemAtPosition(row, col);
            QWidget* control = item ? item->widget() : nullptr;
            if (control && !line.contains(control)) // a wide key is in several columns
                line << control;
        }
        if (!line.isEmpty())
            lines << line;
    }
    return lines;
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
    m_core.setScanMode(mode);
    m_scanStopped = false;

    m_dwellTimer.stop();

    if (mode == ScanOff) {
        m_scanStepTimer.stop();
        if (m_core.dwellEnabled) {
            m_dwellElapsed.restart();
            m_dwellTimer.start(30);
        }
        } else {
m_scanStepTimer.start(scanStepFor(m_core.scanProfile.scanStepMs));
    }
}

// Step scanning only moves when a switch is pressed, so it needs no timer
void AACInputController::followModes()
{
    const AACModeFlags m = modes();
    m_core.scanProfile.scanStepMs = AACModeFlags::scanStepMs(m_movingInSetup ? 1 : m.autoScanSpeed);
    const bool byItself = (m.scanning && !m.stepScanning) || m_movingInSetup;
    if (byItself != (m_core.scanMode != ScanOff))
        setScanMode(byItself ? ScanLinear : ScanOff);

    const bool before = std::exchange(m_clicksWereSwitches, clicksAreSwitches());
    if (m_clicksWereSwitches && !before)
        keepPointerInside();
}

void AACInputController::moveInSetup(bool on)
{
    if (m_movingInSetup == on)
        return;
    m_movingInSetup = on;
    followModes();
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

// A key's own dwell time, in step with what the person's dwell time has become
int AACInputController::dwellFor(QWidget* w, int dwellMs) const
{
    const auto* key = qobject_cast<AACKeyButton*>(w);
    if (!key || key->dwellOverrideMs() <= 0 || modes().dwellTimeMs <= 0)
        return dwellMs;
    return qMax(qMin(dwellMs, m_core.scanProfile.minDwellMs),
                int(qint64(dwellMs) * key->dwellOverrideMs() / modes().dwellTimeMs));
}

//
// Timer slots
//
void AACInputController::onDwellTimeout()
{
    if (dwellLeft())
        return;
    if (m_dwellTarget && focus()->current() == m_dwellTarget && !readFocus()) {
        dwellOutsideLayout();
        return;
    }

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
                dwellMs = dwellFor(nodeToWidget(node), dwellMs);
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
                m_dwellElapsed.fade(0.85); // decay 15%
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
    QWidget* w = nodeToWidget(node);
    emit dwellProgressChanged(w, p);

    // If complete, activate
    if (p >= 1.0f) {
        m_dwellTimer.stop();
        m_core.activateCurrent();
    m_core.dwellOriginNode = nullptr;
    }
}

// The chosen speed, and slower when somebody is tired
int AACInputController::scanStepFor(int ms) const
{
    if (modes().fatigueMode)
        ms = qMax(300, int(ms * 1.35));
    return ms;
}

void AACInputController::onScanStepTimeout()
{
    // Not while they use another program, or are holding a key down
    if (!focus() || focus()->isHolding() || m_learningScreen || QGuiApplication::applicationState() != Qt::ApplicationActive)
        return;

    const QPointer<QWidget> from = focus()->current();
    const auto afterwards = qScopeGuard([this, from]() { feelScanStep(from); });
    m_dwellTimer.stop();
    if (!readFocus()) {
        moveFocus(&AACFocusManager::next); // a control outside this layout
        m_scanStepTimer.start(scanStepFor(m_core.scanProfile.scanStepMs));
        return;
    }

    // Move on from where AACFocus is, passing anything that cannot be used now
    const int oldRow = m_core.row;
    const int oldCol = m_core.col;
    int tries = 0;
    for (const auto& cells : m_core.layout)
        tries += int(cells.size());
    do {
        m_core.advanceScanPosition();
        m_core.clampPosition();
    } while (--tries > 0
             && !(m_core.col < m_core.layout[m_core.row].size()
                  && focus()->canFocus(nodeToWidget(m_core.layout[m_core.row][m_core.col]))));

    // After the last key come the controls around the keyboard, or nobody with one switch could
    // send a message or go back
    if (m_core.row < oldRow || (m_core.row == oldRow && m_core.col <= oldCol)) {
        moveFocus(&AACFocusManager::next);
        m_scanStepTimer.start(scanStepFor(m_core.scanProfile.scanStepMs));
        return;
    }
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
    stepMs = scanStepFor(stepMs);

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

//
// Dwell on any control
//
void AACInputController::offerDwellOn(QWidget* w, int ms)
{
    m_offeredDwell = w;
    m_offeredDwellMs = ms;
    m_offeredAt = QCursor::pos();
}

bool AACInputController::dwellIsOffered(const QWidget* w) const
{
    return w && w == m_offeredDwell && !modes().dwell;
}

void AACInputController::startDwellOn(QWidget* w)
{
    if (!w || !focus() || !(modes().dwell || dwellIsOffered(w)))
        return;
    if (dwellIsOffered(w) && (QCursor::pos() - m_offeredAt).manhattanLength() < 4)
        return;

    // Back on the same control after a wobble
    if (m_dwellTarget == w && m_dwellTimer.isActive()) {
        m_dwellAway.invalidate();
        return;
    }

    stopDwell();
    if (!focus()->canFocus(w)) // turned off, or behind a pop-up
        return;

    m_movingFocus = true;
    focus()->focusOn(w);
    m_movingFocus = false;
    if (focus()->current() != w)
        return;

    m_core.setDwellTime(modes().dwellTimeMs);
    m_dwellTarget = w;
    m_dwellAway.invalidate();
    m_dwellElapsed.restart();
    m_dwellTimer.start(30);
}

void AACInputController::stopDwellOn(QWidget* w)
{
    if (!w || m_dwellTarget != w)
        return;
    if (!m_dwellTimer.isActive())
        stopDwell();
    else if (!m_dwellAway.isValid())
        m_dwellAway.start(); // it may only be a wobble
}

void AACInputController::stopDwell()
{
    m_dwellTimer.stop();
    m_core.dwellOriginNode = nullptr;
    m_dwellAway.invalidate();
    QPointer<QWidget> old = m_dwellTarget;
    m_dwellTarget = nullptr;
    if (old)
        emit dwellProgressChanged(old, 0.0f);
}

// True while the pointer is off the control. Off it for a moment is a wobble, so the dwell
// waits. Off it for longer is the person looking away, so nothing gets pressed.
bool AACInputController::dwellLeft()
{
    if (!m_dwellTarget)
        return false;
    if (!m_dwellTarget->underMouse() && !m_dwellAway.isValid())
        m_dwellAway.start();
    if (!m_dwellAway.isValid())
        return false;
    if (m_dwellAway.elapsed() > 250)
        stopDwell();
    return true;
}

// A control that is not on the keyboard, such as a slider or a button on another screen
void AACInputController::dwellOutsideLayout()
{
    int dwellMs = dwellFor(m_dwellTarget, m_core.dwellTimeMs);
    if (modes().fatigueMode)
        dwellMs = qMax(600, int(dwellMs * 1.35));
    dwellMs = dwellIsOffered(m_dwellTarget) ? m_offeredDwellMs : qBound(300, dwellMs, 2000);

    const float progress = float(m_dwellElapsed.elapsed()) / float(dwellMs);
    if (progress < 1.0f) {
        emit dwellProgressChanged(m_dwellTarget, progress);
        return;
    }
    stopDwell();
    focus()->choose();
}

//
// Screens
//
void AACInputController::attachScreen(AACScreenAdapter* screen)
{
    if (m_screen == screen)
        return;
    stopDwell();
    m_screen = screen;
}

void AACInputController::detachScreen(AACScreenAdapter* screen)
{
    // The next screen may have opened before this one closed
    if (m_screen != screen)
        return;
    stopDwell();
    m_screen = nullptr;
}

//
// Sip and puff, and switches
//
AACModeFlags AACInputController::modes() const
{
    return m_accessibility ? m_accessibility->modes() : AACModeFlags{};
}

// Some devices are read on a thread of their own. Anything on the screen has to wait for ours.
bool AACInputController::onOwnThread(void (AACInputController::*step)())
{
    if (QThread::currentThread() == thread())
        return true;
    QMetaObject::invokeMethod(this, [this, step]() { (this->*step)(); }, Qt::QueuedConnection);
    return false;
}

void AACInputController::resumeScanning()
{
    if (!m_scanStopped)
        return;
    m_scanStopped = false;
    m_scanStepTimer.start();
}

void AACInputController::handleNext()
{
    if (!onOwnThread(&AACInputController::handleNext))
        return;
    stopDwell();
    resumeScanning();
    const QPointer<QWidget> from = focus() ? focus()->current() : nullptr;
    handleIntent(InputIntent::MoveNext);
    if (modes().stepScanning)
        feelScanStep(from);
}

// Vibrates if scanning has moved on from there
void AACInputController::feelScanStep(const QWidget* from)
{
    if (focus() && focus()->current() && focus()->current() != from && m_accessibility && m_accessibility->feedbackEngine())
        m_accessibility->feedbackEngine()->scanStep();
}

void AACInputController::handleActivate()
{
    if (!onOwnThread(&AACInputController::handleActivate))
        return;
    stopRepeating();
    stopDwell();
    resumeScanning();
    if (m_scanStepTimer.isActive())
        m_scanStepTimer.start(); // time to let go, or to choose it again
    handleIntent(InputIntent::Activate);
}

void AACInputController::handleCancel()
{
    if (!onOwnThread(&AACInputController::handleCancel))
        return;
    stopRepeating();
    stopDwell();
    resumeScanning();

    // The first cancel only stops a motor plan
    const bool stopsMotorPlan = m_core.state == Core::ControllerState::MotorPlan;
    const bool scanning = m_scanStepTimer.isActive();
    handleIntent(InputIntent::Cancel);
    if (scanning)
        m_scanStepTimer.start(); // the screen it goes back to needs scanning too
    if (stopsMotorPlan)
        return;

    // Sent as Escape, so pop-ups, panels and screens all go back in their usual way
    QWidget* window = QApplication::activePopupWidget();
    if (!window)
        window = QApplication::activeModalWidget();
    if (!window)
        window = QApplication::activeWindow();
    if (!window)
        return;
    QPointer<QWidget> open = window;
    QKeyEvent press(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QCoreApplication::sendEvent(window, &press);
    if (open) {
        QKeyEvent release(QEvent::KeyRelease, Qt::Key_Escape, Qt::NoModifier);
        QCoreApplication::sendEvent(open, &release);
    }
}

void AACInputController::handleEmergencyStop()
{
    if (!onOwnThread(&AACInputController::handleEmergencyStop))
        return;
    stopRepeating();
    stopDwell();
    // The next sip, puff or switch starts scanning again
    m_scanStopped = m_scanStopped || m_scanStepTimer.isActive();
    m_scanStepTimer.stop();
    m_core.setState(Core::ControllerState::Idle);

    //: Speaking, moving and playing have been stopped
    const QString message = tr("Stopped");
    AACSpeechEngine* speech = m_accessibility ? m_accessibility->speechEngine() : nullptr;
    if (speech)
        speech->stop();
    if (speech)
        speech->speakNotification(message);
}

void AACInputController::sayDeviceNews(const QString& news)
{
    AACSpeechEngine* speech = m_accessibility ? m_accessibility->speechEngine() : nullptr;
    if (speech)
        speech->speakNews(news);
}

void AACInputController::letTakeSipAndPuff(QObject* screen, const std::function<bool(bool puff)>& take)
{
    m_sipPuffScreen = screen;
    m_takeSipPuff = take;
}

bool AACInputController::screenTakes(bool puff)
{
    if (!m_sipPuffScreen || !m_takeSipPuff)
        return false;
    const auto take = m_takeSipPuff; // it may close the screen
    if (!take(puff))
        return false;
    stopDwell();
    return true;
}

void AACInputController::learnSwitches(QObject* screen, const std::function<bool(QKeyEvent*)>& take,
                                       const std::function<void(int)>& takeClick,
                                       const std::function<void(int)>& takeLetGo)
{
    forgetPress();
    m_learningScreen = screen;
    m_learnKey = take;
    m_learnClick = takeClick;
    m_learnLetGo = takeLetGo;
    // Somebody may have clicked to get here, and the next click can already be the switch
    if (screen)
        m_pointerMoved = false;
}

// The keys that a switch box sends, once they are learned. They are ordinary keys when nobody is
// scanning, and in a text box where somebody is typing, so that a helper can write there.
bool AACInputController::takeSwitchKey(QKeyEvent* event)
{
    if (m_learningScreen && m_learnKey) {
        const auto take = m_learnKey; // it may close the screen
        return take(event);
    }
    const AACModeFlags m = modes();
    if (!m.scanning && !m.stepScanning)
        return false;
    if (event->modifiers() & ~Qt::KeyboardModifiers(Qt::KeypadModifier))
        return false;

    const int key = event->key();
    const bool moves = key && key == m.moveSwitchKey;
    auto* box = qobject_cast<AACTextField*>(focus()->current());
    if (!moves && !(key && key == m.chooseSwitchKey)) {
        if (box && !event->text().isEmpty() && event->text().at(0).isPrint()) {
            m_typingByHand = box;
            m_sinceTyped.start();
        }
        return false;
    }
    if (box && box == m_typingByHand && m_sinceTyped.elapsed() < TypingByHandMs)
        return false;
    if (event->isAutoRepeat()) // repeatMove does this, at the speed the person chose
        return true;

    useLearnedSwitch(key);
    return true;
}

void AACInputController::useLearnedSwitch(int key)
{
    const AACModeFlags m = modes();
    emit switchUsed();
    if (holdsToChoose()) {
        press(key); // with one switch, both do the same
        return;
    }
    if (key == m.moveSwitchKey && m.stepScanning) {
        handleNext();
        startRepeating(key);
    } else {
        handleActivate(); // when it moves by itself, either switch chooses
    }
}

//
// ONE SWITCH: A SHORT PRESS MOVES, AND HOLDING IT CHOOSES
//
// It moves when it is let go, so holding never moves off the control somebody wants. It chooses as
// soon as it has been held for long enough, and once only, so a stuck switch does no more. Nothing
// happens if AACFocus goes somewhere else, or another program comes to the front, while it is held.
//

bool AACInputController::holdsToChoose() const
{
    if (m_learningScreen)
        return bool(m_learnLetGo);
    const AACModeFlags m = modes();
    return m.stepScanning && m.holdToChoose && !m_movingInSetup && !(m_sipPuffScreen && m_takeSipPuff);
}

void AACInputController::pressSwitch(bool second)
{
    const int key = second ? SecondHeld : FirstHeld;
    if (m_learningScreen && m_learnClick) {
        const auto take = m_learnClick; // it may close the screen
        take(key);
        return;
    }
    emit switchUsed();
    press(key);
}

void AACInputController::heldLong(bool second)
{
    if (m_learningScreen && m_learnClick) { // it times the hold itself
        pressSwitch(second);
        QTimer::singleShot(modes().holdToChooseMs + 100, this, [this, second]() { letGoOfSwitch(second); });
        return;
    }
    stopRepeating();
    stopDwell();
    emit switchUsed();
    handleActivate();
}

void AACInputController::press(int heldSwitch)
{
    if (m_pressed)
        return; // another one is still down
    stopRepeating();
    stopDwell();
    m_pressed = heldSwitch;
    m_pressedOn = focus() ? focus()->current() : nullptr;
    m_holdTimer.start(modes().holdToChooseMs);
}

void AACInputController::chooseByHolding()
{
    const bool same = m_pressedOn && focus() && focus()->current() == m_pressedOn;
    const bool ready = m_pressed && same && holdsToChoose();
    forgetPress(); // letting go does nothing now
    if (ready)
        handleActivate();
}

void AACInputController::forgetPress()
{
    m_holdTimer.stop();
    m_pressed = 0;
    m_pressedOn = nullptr;
}

//
// HOLDING THE SWITCH THAT MOVES
//
// It moves once when it is pressed, and after a second it goes on until it is let go. It never
// goes past the last control, so a switch that is stuck cannot go round for ever.
//

void AACInputController::startRepeating(int heldSwitch)
{
    stopRepeating();
    const AACModeFlags m = modes();
    if (!m.stepScanning || !m.repeatWhileHeld || m.holdToChoose)
        return;
    m_heldSwitch = heldSwitch;
    m_repeatTimer.start(RepeatAfterMs);
}

void AACInputController::stopRepeating()
{
    forgetPress();
    m_heldSwitch = 0;
    m_repeatTimer.stop();
}

void AACInputController::letGo(int heldSwitch)
{
    if (m_learningScreen && m_learnLetGo) {
        const auto take = m_learnLetGo; // it may close the screen
        take(heldSwitch);
        return;
    }
    if (m_pressed && m_pressed == heldSwitch) {
        const bool moves = holdsToChoose();
        forgetPress();
        if (moves)
            handleNext();
        return;
    }
    if (m_heldSwitch == heldSwitch)
        stopRepeating();
}

void AACInputController::repeatMove()
{
    const AACModeFlags m = modes();
    if (!m_heldSwitch || !m.stepScanning || !m.repeatWhileHeld || m_learningScreen
        || !focus() || focus()->isHolding() || focus()->isAtLast()) {
        stopRepeating();
        return;
    }
    handleNext();
    if (m_heldSwitch) // moving can open or close something, which stops it
        m_repeatTimer.start(AACModeFlags::scanStepMs(m.stepScanSpeed));
}

bool AACInputController::repeatsWhileHeld(bool second) const
{
    const AACModeFlags m = modes();
    return m.stepScanning && m.repeatWhileHeld && !m.holdToChoose && !m_movingInSetup && !(m_sipPuffScreen && m_takeSipPuff)
        && second == (m.dualSwitchAssignment == 1) && m.sipPuffHoldBehaviour != (second ? 2 : 1);
}

void AACInputController::holdSwitch(bool second)
{
    if (repeatsWhileHeld(second))
        startRepeating(second ? SecondHeld : FirstHeld);
}

void AACInputController::letGoOfSwitch(bool second)
{
    letGo(second ? SecondHeld : FirstHeld);
}

//
// SWITCHES THAT SEND MOUSE CLICKS
//
// A click from a pointer that has been still is the switch, and does not press what is under the
// pointer. Any other click is somebody with a mouse.
//

void AACInputController::pointerIsAt(const QPoint& place)
{
    if ((place - m_pointerAt).manhattanLength() <= PointerShakePx)
        return;
    m_pointerAt = place;
    m_pointerMoved = true;
    m_sinceMoved.start();
}

bool AACInputController::canBeSwitch(const QMouseEvent* click) const
{
    if (click->deviceType() != QInputDevice::DeviceType::Mouse
        && click->deviceType() != QInputDevice::DeviceType::TouchPad)
        return false;
    if (click->modifiers() & ~Qt::KeyboardModifiers(Qt::KeypadModifier))
        return false;
    if ((click->globalPosition().toPoint() - m_pointerAt).manhattanLength() > PointerShakePx)
        return false; // it has only just come here
    return !m_pointerMoved || m_sinceMoved.elapsed() >= PointerStillMs;
}

// Is a click one of the learned switches, and does somebody scan?
bool AACInputController::clicksAreSwitches() const
{
    const AACModeFlags m = modes();
    return (m.scanning || m.stepScanning) && ((m.moveSwitchKey | m.chooseSwitchKey) & ClickSwitch);
}

//
// TOUCH HOLD DELAY
//
// For people who brush the display by accident. A finger has to rest on a control before it
// counts, and then everything goes on as if it had just come down. Only for fingers: a screen
// reader and many eye gaze devices send very quick clicks.
//

// The control a finger is on. Null for anything else, such as the choices of an open list.
QWidget* AACInputController::controlAt(const QPoint& place)
{
    for (QWidget* w = QApplication::widgetAt(place); w; w = w->parentWidget()) {
        if (w->metaObject()->indexOfMethod("choose()") >= 0 || qobject_cast<AACTextField*>(w))
            return w;
        if (w->isWindow())
            break;
    }
    return nullptr;
}

bool AACInputController::touchedJustNow() const
{
    return m_touchDown || (m_sinceTouch.isValid() && m_sinceTouch.elapsed() < 1000);
}

void AACInputController::forgetTouch()
{
    m_touchTimer.stop();
    m_touchDown = false;
    m_touchWaits = false;
}

// True when it goes no further
bool AACInputController::takeTouch(QObject* window, QEvent* event)
{
    if (event->type() == QEvent::TouchCancel) { // the system has taken the finger over
        forgetTouch();
        return false;
    }
    if (m_sendingTouch || (event->type() != QEvent::MouseButtonPress && event->type() != QEvent::MouseButtonDblClick
                           && event->type() != QEvent::MouseMove && event->type() != QEvent::MouseButtonRelease))
        return false;
    const auto* touch = static_cast<QMouseEvent*>(event);
    if (touch->deviceType() != QInputDevice::DeviceType::TouchScreen)
        return false;

    switch (event->type()) {
    case QEvent::MouseButtonPress:
        forgetTouch();
        m_touchDown = true;
        if (modes().touchHoldDelayMs <= 0)
            return false;
        m_touchWaits = true;
        m_touchTwice = false;
        m_touchWindow = window;
        m_touchDevice = touch->pointingDevice();
        m_touchInWindow = touch->position();
        m_touchAt = touch->globalPosition();
        m_touchRestsAt = m_touchAt.toPoint();
        m_touchedControl = controlAt(m_touchRestsAt);
        m_touchTimer.start(modes().touchHoldDelayMs);
        return true;
    case QEvent::MouseButtonDblClick: // comes as well as the second press
        m_touchTwice = m_touchWaits;
        return m_touchWaits;
    case QEvent::MouseMove:
        if (m_touchWaits)
            followTouch(touch);
        return m_touchWaits;
    default: {
        const bool waited = m_touchWaits;
        const bool tooShort = m_touchTimer.isActive() && m_touchedControl && m_touchedControl->isEnabled();
        forgetTouch();
        m_sinceTouch.start();
        if (waited && tooShort && ++m_shortTouches >= ShortTouches) {
            m_shortTouches = 0;
            emit touchTooShort();
        }
        return waited;
    }
    }
}

// Sliding off stops the wait, and coming back starts it again. Other controls on the way are
// not pressed.
void AACInputController::followTouch(const QMouseEvent* event)
{
    m_touchInWindow = event->position();
    m_touchAt = event->globalPosition();
    const QPoint place = m_touchAt.toPoint();
    QWidget* control = controlAt(place);
    const bool moved = !control && (place - m_touchRestsAt).manhattanLength() > TouchShakePx;
    if (moved)
        m_touchRestsAt = place;
    if (control != m_touchedControl)
        m_touchTimer.stop();
    else if (moved || !m_touchTimer.isActive())
        m_touchTimer.start(modes().touchHoldDelayMs);
}

// The finger has rested long enough, so now it comes down
void AACInputController::touchHeld()
{
    // Another screen may have opened under it. Then lifting it does nothing.
    if (!m_touchWaits || !m_touchWindow || !m_touchDevice || controlAt(m_touchAt.toPoint()) != m_touchedControl)
        return;
    m_touchWaits = false;
    m_shortTouches = 0;
    m_sendingTouch = true;
    const auto done = qScopeGuard([this]() { m_sendingTouch = false; });
    for (const QEvent::Type type : {QEvent::MouseButtonPress, QEvent::MouseButtonDblClick}) {
        if (!m_touchWindow || (type == QEvent::MouseButtonDblClick && !m_touchTwice))
            break;
        QMouseEvent press(type, m_touchInWindow, m_touchInWindow, m_touchAt, Qt::LeftButton, Qt::LeftButton,
                          QGuiApplication::keyboardModifiers(), m_touchDevice);
        QCoreApplication::sendEvent(m_touchWindow, &press);
    }
}

// True when it goes no further
bool AACInputController::takeMouse(QObject* window, QEvent* event)
{
    if (takeTouch(window, event))
        return true;
    switch (event->type()) {
    case QEvent::MouseMove:
        pointerIsAt(static_cast<QMouseEvent*>(event)->globalPosition().toPoint());
        return false;
    case QEvent::MouseButtonPress: {
        const auto* click = static_cast<QMouseEvent*>(event);
        const bool isSwitch = canBeSwitch(click);
        pointerIsAt(click->globalPosition().toPoint());
        m_tookLastClick = isSwitch && takeClick(click);
        m_takenButtons.setFlag(click->button(), m_tookLastClick);
        return m_tookLastClick;
    }
    case QEvent::MouseButtonDblClick: // comes as well as the second press
        return m_takenButtons.testFlag(static_cast<QMouseEvent*>(event)->button());
    case QEvent::MouseButtonRelease: {
        const Qt::MouseButton button = static_cast<QMouseEvent*>(event)->button();
        letGo(switchFor(button));
        const bool taken = m_takenButtons.testFlag(button);
        m_takenButtons.setFlag(button, false);
        return taken;
    }
    case QEvent::KeyRelease: {
        const auto* key = static_cast<QKeyEvent*>(event);
        if (key->key() && !key->isAutoRepeat())
            letGo(key->key());
        return false;
    }
    case QEvent::ContextMenu:
        return m_tookLastClick && static_cast<QContextMenuEvent*>(event)->reason() == QContextMenuEvent::Mouse;
    default:
        return false;
    }
}

bool AACInputController::takeClick(const QMouseEvent* click)
{
    const int key = switchFor(click->button());
    if (m_learningScreen && m_learnClick) {
        const auto take = m_learnClick; // it may close the screen
        take(key);
        return true;
    }
    if (m_ignoreSwitchClicks)
        return true;
    if (m_movingInSetup) { // any switch chooses, and it is learned later
        emit switchUsed();
        handleActivate();
        return true;
    }
    const AACModeFlags m = modes();
    if (!clicksAreSwitches() || (key != m.moveSwitchKey && key != m.chooseSwitchKey))
        return false;
    useLearnedSwitch(key);
    return true;
}

// Windows gives a click to whatever is under the pointer, which can be another program or the
// button that closes this one. The edge of the window has nothing on it to press by mistake.
void AACInputController::keepPointerInside()
{
    QWidget* window = QApplication::activeWindow();
    if (!clicksAreSwitches() || !window || QGuiApplication::applicationState() != Qt::ApplicationActive)
        return;
    if (window->rect().contains(window->mapFromGlobal(QCursor::pos())))
        return;
    QCursor::setPos(window->mapToGlobal(QPoint(2, window->height() / 2)));
    m_pointerAt = QCursor::pos(); // nobody moved it, so the next click can be the switch
    m_pointerMoved = false;
}

// False when nobody is scanning, so that the sip and puff choice decides
bool AACInputController::useSwitch(bool second)
{
    const AACModeFlags m = modes();
    if (m_movingInSetup) {
        handleActivate();
        return true;
    }
    if (m.stepScanning) {
        const bool secondMoves = m.dualSwitchAssignment == 1;
        if (second == secondMoves)
            handleNext();
        else
            handleActivate();
        return true;
    }
    if (m.scanning) { // it moves by itself, so either switch chooses
        handleActivate();
        return true;
    }
    return false;
}

void AACInputController::handleMappedSip()
{
    if (!onOwnThread(&AACInputController::handleMappedSip))
        return;
    stopRepeating();
    emit switchUsed();
    if (screenTakes(false) || useSwitch(false))
        return;
    switch (modes().sipPuffMapping) {
        case SipPuffMapping::SipNext_PuffActivate:
        case SipPuffMapping::SipNext_PuffCancel:
            handleNext();
            break;
        case SipPuffMapping::SipActivate_PuffCancel:
        case SipPuffMapping::SipActivate_PuffActivate:
            handleActivate();
            break;
    }
}

void AACInputController::handleMappedPuff()
{
    if (!onOwnThread(&AACInputController::handleMappedPuff))
        return;
    stopRepeating();
    emit switchUsed();
    if (screenTakes(true) || useSwitch(true))
        return;
    switch (modes().sipPuffMapping) {
        case SipPuffMapping::SipNext_PuffActivate:
        case SipPuffMapping::SipActivate_PuffActivate:
            handleActivate();
            break;
        case SipPuffMapping::SipActivate_PuffCancel:
        case SipPuffMapping::SipNext_PuffCancel:
            handleCancel();
            break;
    }
}

void AACInputController::handleSip()
{
    handleNext();
}

void AACInputController::handlePuff()
{
    handleActivate();
}

void AACInputController::handleSipHold()
{
    if (onOwnThread(&AACInputController::handleSipHold))
        handleIntent(InputIntent::Emergency);
}

void AACInputController::handlePuffHold()
{
    handleCancel();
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

AACNode* AACInputController::Core::currentNode() const
{
    if (row < 0 || row >= layout.size() || col < 0 || col >= layout[row].size())
        return nullptr;
    return layout[row][col];
}

bool AACInputController::Core::previewAllowed() const
{
    if (!m_accessibility || slpRemoteActive || simulationActive)
        return false;

    const AACModeFlags modes = m_accessibility->modes();
    if (modes.talkBackMode || modes.voiceOverMode || modes.globalFeedback)
        return false;
    if (modes.fatigueMode && modes.suppressPreviewInFatigue)
        return false;
    if (state == ControllerState::MotorPlan && modes.suppressPreviewInMotorPlan)
        return false;

    return !(m_accessibility->speechEngine() && m_accessibility->speechEngine()->isSpeaking());
}

// Nothing is held back unless a screen is there to ask, so "Help" can never go dead
bool AACInputController::Core::askFirst(AACNode* node)
{
    if (!m_accessibility || !semantics.contains(node))
        return false;

    const AACModeFlags modes = m_accessibility->modes();
    const SemanticDescriptor d = semantics[node];
    const bool emergency = d.urgency >= 4 || d.group == SemanticGroup::Need;

    if (emergency && modes.confirmEmergency && !modes.emergencyConfirmed
        && onConfirmEmergencyRequested) {
        onConfirmEmergencyRequested(node);
        return true;
    }
    if (d.isDestructive && modes.confirmDestructive && !modes.destructiveConfirmed
        && onConfirmDestructiveRequested) {
        onConfirmDestructiveRequested(node);
        return true;
    }
    if (d.group == SemanticGroup::Emotion && modes.confirmEmotion && !modes.emotionConfirmed
        && onConfirmEmotionRequested) {
        onConfirmEmotionRequested(node);
        return true;
    }
    return false;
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

            // --- Preview Suppression (#14) and Cancellation (#15) ---
            if (previewAllowed()) {
                AACNode* expectedNode = node;
                QTimer::singleShot(delayMs, m_accessibility, [this, expectedNode]() {
                    // If highlight moved → cancel preview
                    if (currentNode() != expectedNode)
                        return;

                    // If scanning advanced → cancel preview
                    if (scanMode != ScanMode::ScanOff &&
                        isScanStepping && isScanStepping())
                        return;

                    if (onPredictionPreview)
                        onPredictionPreview(expectedNode->label);
                });
            }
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

                // --- Preview Suppression (#14) and Cancellation (#15) ---
                if (previewAllowed()) {
                    AACNode* expectedNode = node;

                    // --- Semantic Preview Pulse (strength-scaled) ---
                    if (onSemanticHighlightChanged)
                        onSemanticHighlightChanged(QString("%1:%2").arg(d.tag).arg(d.pulseStrength));

                    QTimer::singleShot(delayMs, m_accessibility, [this, expectedNode, phrase = d.phrase]() {
                        // Cancel if highlight moved
                        if (currentNode() != expectedNode)
                            return;

                        // Cancel if scanning advanced
                        if (scanMode != ScanMode::ScanOff &&
                            isScanStepping && isScanStepping())
                            return;

                        if (onSemanticPreview)
                            onSemanticPreview(phrase);
                    });
                }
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
    if (askFirst(node))
        return;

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
        if (onChoose)
            onChoose(node);
        return;
    }

    if (d.tag == "control_redo") {
        if (onChoose)
            onChoose(node);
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
    if (askFirst(node))
        return;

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
    if (sendIntent)
        sendIntent(InputIntent::MoveNext);
}

void AACInputController::Core::handlePuff()
{
    if (sendIntent)
        sendIntent(InputIntent::Activate);
}

void AACInputController::Core::handleSipHold()
{
    if (sendIntent)
        sendIntent(InputIntent::Emergency);
}

void AACInputController::Core::handlePuffHold()
{
    if (sendIntent)
        sendIntent(InputIntent::Cancel);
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
        //: A motor plan goes to a group of keys in the same way each time. %1 is the group, such as "Emotion".
        QString phrase = AACInputController::tr("Executing motor plan for %1 group")
                         .arg(groupNameFor(group));
        onMotorPlanConfirm(phrase);
    }

    // --- Motor‑Plan Preview (#17) ---
    if (onMotorPlanPreview) {
        //: %1 is a group of keys, such as "Emotion"
        QString phrase = AACInputController::tr("Going to %1").arg(groupNameFor(group));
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
    UserProfileData up;
    up.userId      = userId;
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
