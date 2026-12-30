#include "AACSetupHelp.h"
#include "AACFocusManager.h"
#include "AACFramework.h"
#include "AACInputController.h"

#include <QApplication>
#include <QCursor>
#include <QKeyEvent>
#include <QMouseEvent>

AACSetupHelp::AACSetupHelp(AACAccessibilityManager* aac, QObject* parent)
    : QObject(parent)
    , m_aac(aac)
    , m_pointer(QCursor::pos())
{
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &AACSetupHelp::goOn);
    m_look.setInterval(500);
    connect(&m_look, &QTimer::timeout, this, &AACSetupHelp::lookForPointer);
    connect(aac->focusManager(), &AACFocusManager::wrapped, this, &AACSetupHelp::onRound);
    connect(aac->inputController(), &AACInputController::switchUsed, this, &AACSetupHelp::onPress);
    connect(aac, &AACAccessibilityManager::modesChanged, this, &AACSetupHelp::check);
}

void AACSetupHelp::check()
{
    // Scanning that somebody has turned on does the same, and learned switches can move
    const AACModeFlags modes = m_aac->modes();
    if (!inSetup || !inSetup() || (modes.stepScanning ? modes.moveSwitchKey != 0 || modes.holdToChoose || m_twoSwitchesWork : modes.scanning)) {
        waitAgain();
        m_timer.stop();
        m_look.stop();
        qApp->removeEventFilter(this);
        m_waitMs = WaitMs;
        return;
    }
    if (m_look.isActive())
        return;
    m_pointer = QCursor::pos();
    m_look.start();
    m_timer.start(m_waitMs);
    qApp->installEventFilter(this);
}

void AACSetupHelp::waitAgain()
{
    m_state = State::Waiting;
    m_aac->inputController()->ignoreSwitchClicks(false);
    m_aac->inputController()->moveInSetup(false);
    if (m_look.isActive())
        m_timer.start(m_waitMs);
}

void AACSetupHelp::goOn()
{
    if (m_state == State::Telling) {
        m_state = State::Moving;
        m_rounds = 0;
        m_aac->inputController()->ignoreSwitchClicks(false);
        m_aac->inputController()->moveInSetup(true);
        return;
    }
    // Not while they use another program
    if (QGuiApplication::applicationState() != Qt::ApplicationActive || QApplication::activePopupWidget()
        || QApplication::activeModalWidget()) {
        m_timer.start(m_waitMs);
        return;
    }
    m_state = State::Telling;
    m_aac->inputController()->ignoreSwitchClicks(true);
    m_timer.start(TellMs);
    emit started();
    if (m_aac->speechEngine())
        m_aac->speechEngine()->speakNotification(
            tr("Moving through the choices by itself. Press your switch on the one you want."));
}

// One switch can do this, so it does not mean that they can move too
void AACSetupHelp::onPress()
{
    m_rounds = 0;
    if (m_state == State::Waiting && m_look.isActive())
        m_timer.start(m_waitMs);
}

void AACSetupHelp::onOtherUse()
{
    m_waitMs = LongWaitMs;
    waitAgain();
}

void AACSetupHelp::onRound()
{
    if (m_state != State::Moving || ++m_rounds < Rounds)
        return;
    m_waitMs = LongWaitMs;
    waitAgain();
}

// The pointer can move without the app being told. A helper may have moved it before handing the
// device over, so this does not make the next wait longer.
void AACSetupHelp::lookForPointer()
{
    const QPoint now = QCursor::pos();
    if (now == m_pointer)
        return;
    m_pointer = now;
    waitAgain();
}

bool AACSetupHelp::eventFilter(QObject* object, QEvent* event)
{
    switch (event->type()) {
    case QEvent::KeyPress: {
        if (!object->isWindowType()) // each one goes to the window first, once
            break;
        const int key = static_cast<QKeyEvent*>(event)->key();
        if (key == Qt::Key_Space || key == Qt::Key_Return || key == Qt::Key_Enter)
            onPress();
        else
            onOtherUse();
        break;
    }
    case QEvent::MouseButtonPress:
        if (!object->isWindowType())
            break;
        // It can be a switch that sends clicks, and the input controller uses it once the app moves
        if (m_aac->inputController()->canBeSwitch(static_cast<QMouseEvent*>(event)))
            onPress();
        else
            onOtherUse();
        break;
    case QEvent::TouchBegin:
    case QEvent::TabletPress:
    case QEvent::Wheel:
        if (object->isWindowType())
            onOtherUse();
        break;
    default:
        break;
    }
    return QObject::eventFilter(object, event);
}
