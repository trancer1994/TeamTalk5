#include "AACLearnSwitchesScreen.h"
#include "AACEarconRouter.h"
#include "AACFramework.h"
#include "AACInputController.h"
#include "AACKeyButton.h"
#include "AACPagedArea.h"

#include <QGuiApplication>
#include <QKeyEvent>
#include <QLabel>
#include <QVBoxLayout>

static constexpr int kBounceMs = 500; // a shaky press can arrive twice
static constexpr int kHoldTries = 3;

AACLearnSwitchesScreen::AACLearnSwitchesScreen(Kind kind, AACAccessibilityManager* aac, QWidget* parent)
    : AACScreenBase(aac, parent)
    , m_kind(kind)
{
    setScreenTitle(kind == Kind::TwoSwitches || kind == Kind::OneOrTwo ? tr("Set up your switches") : tr("Set up your switch"));

    QVBoxLayout* column = AACPagedArea::fill(this, aac);
    const auto addLabel = [this, column]() {
        auto* label = new QLabel(this);
        label->setWordWrap(true);
        column->addWidget(label);
        return label;
    };
    m_ask = addLabel();
    m_ask->setProperty("aacBlockTitle", true);
    m_count = addLabel();
    m_count->setVisible(kind != Kind::MovesByItself);
    m_time = addLabel();

    auto* back = new AACKeyButton(tr("Back"), aac, this);
    back->setAccessibleDescription(tr("Goes back, and changes nothing. On a keyboard, press Escape."));
    connect(back, &AACKeyButton::keyActivated, this, &QWidget::close);
    column->addWidget(back);
    column->addStretch();

    m_second.setInterval(1000);
    connect(&m_second, &QTimer::timeout, this, &AACLearnSwitchesScreen::tick);
    m_hold.setSingleShot(true);
    connect(&m_hold, &QTimer::timeout, this, &AACLearnSwitchesScreen::heldLongEnough);
    showStep();
}

QString AACLearnSwitchesScreen::contextualHelp() const
{
    return tr("This finds out which keys or mouse clicks your switch box sends. %1 "
              "Press Escape, or wait, and nothing changes.").arg(question());
}

void AACLearnSwitchesScreen::showEvent(QShowEvent* event)
{
    AACScreenBase::showEvent(event);
    if (m_running)
        return;
    m_running = true;
    m_moveKey = 0;
    m_oneSwitch = 0;
    m_down = false;
    m_tooShort = 0;
    m_breath = false;
    m_heldKey = false;
    m_left = Seconds;
    showStep();
    m_sinceAsked.start();
    m_aac->inputController()->learnSwitches(this, [this](QKeyEvent* key) { return take(key); },
                                             [this](int clickSwitch) { takeClick(clickSwitch); },
                                             !canHold() ? std::function<void(int)>()
                                                 : [this](int key) { letGo(key); });
    m_aac->inputController()->letTakeSipAndPuff(this, [this](bool puff) {
        const int key = puff ? AACInputController::SecondHeld : AACInputController::FirstHeld;
        // Some people can only sip, or only puff. That is enough when the app moves by itself, but
        // step scanning needs one to move with and one to choose with.
        const AACModeFlags modes = m_aac->modes();
        if (m_moveKey || m_kind == Kind::OneOrTwo
            || (m_kind == Kind::TwoSwitches && (modes.stepScanning || modes.scanning))) {
            takeBreath(key);
            return true;
        }
        close();
        if (m_kind == Kind::HoldToChoose) // the ones that can hold come to takeClick
            emit nothingLearned(tr("That device cannot hold to choose. Nothing was changed."),
                                tr("It does not say when a breath ends. In step scanning, its sip moves and its puff chooses."));
        else
            emit alreadyWorks(false);
        return true;
    });
    m_second.start();
    QTimer::singleShot(0, this, [this]() { // after AACFocus has arrived
        if (m_running)
            say(question());
    });
}

void AACLearnSwitchesScreen::hideEvent(QHideEvent* event)
{
    m_running = false;
    m_second.stop();
    m_hold.stop();
    m_aac->inputController()->learnSwitches(nullptr, {});
    m_aac->inputController()->letTakeSipAndPuff(nullptr, {});
    AACScreenBase::hideEvent(event);
}

QString AACLearnSwitchesScreen::question() const
{
    if (m_breath)
        return tr("Now do the other one: a sip, a puff or another switch.");
    if (m_kind == Kind::MovesByItself)
        return tr("Press the switch you want to choose with.");
    if (canHold()) {
        const bool first = !m_oneSwitch || (m_down && !m_hold.isActive());
        if (m_kind == Kind::OneOrTwo)
            return first ? tr("Press your switch once, and let go. With two, press the one you want to move with.")
                         : tr("With one switch, hold it until this screen closes. With two, press the other one.");
        return first ? tr("Press your switch once, and let go.")
                     : tr("Now press your switch again, and keep holding it until this screen closes.");
    }
    return m_moveKey ? tr("Now press the switch you want to choose with.")
                     : tr("Press the switch you want to move with.");
}

// Keys that have a job everywhere in the app, or that a screen reader uses
static bool isHeldKey(int key)
{
    switch (key) {
    case Qt::Key_Shift: case Qt::Key_Control: case Qt::Key_Alt: case Qt::Key_AltGr:
    case Qt::Key_Meta: case Qt::Key_Super_L: case Qt::Key_Super_R:
    case Qt::Key_CapsLock: case Qt::Key_NumLock: case Qt::Key_ScrollLock: case Qt::Key_Insert:
        return true;
    default:
        return false;
    }
}

// True when the key goes no further
bool AACLearnSwitchesScreen::take(QKeyEvent* event)
{
    const int key = event->key();
    if (isHeldKey(key)) {
        m_heldKey = true;
        return false;
    }
    if (key == Qt::Key_Escape) {
        if (!event->isAutoRepeat())
            close();
        return true;
    }
    if (event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
        return false;
    if (event->modifiers() & Qt::ShiftModifier)
        return key != Qt::Key_F12; // Shift+F12 is help
    if (event->isAutoRepeat() || m_sinceAsked.elapsed() < kBounceMs)
        return true;
    if (key == 0 || key == Qt::Key_unknown || (key >= Qt::Key_F1 && key <= Qt::Key_F12)) {
        m_left = Seconds;
        showStep();
        //: %1 is the question they were asked, which comes again
        say(tr("That key has another job, so it cannot be a switch. %1").arg(question()));
        return true;
    }
    takeSwitch(key);
    return true;
}

void AACLearnSwitchesScreen::takeClick(int clickSwitch)
{
    if (m_sinceAsked.elapsed() >= kBounceMs)
        takeSwitch(clickSwitch);
}

void AACLearnSwitchesScreen::takeSwitch(int key)
{
    m_left = Seconds;
    if (canHold()) {
        if (m_down)
            return;
        if (m_kind == Kind::OneOrTwo && m_oneSwitch && key != m_oneSwitch) {
            if (m_aac->earcons())
                m_aac->earcons()->confirm();
            const int moveKey = m_oneSwitch;
            close();
            emit learned(moveKey, key);
            return;
        }
        if (m_oneSwitch && key != m_oneSwitch) {
            showStep();
            //: %1 is the question they were asked, which comes again
            say(tr("That is another switch. %1").arg(question()));
            return;
        }
        m_down = true;
        if (m_oneSwitch)
            m_hold.start(m_aac->modes().holdToChooseMs);
        m_oneSwitch = key;
        showStep();
        return;
    }
    m_sinceAsked.start();
    if (m_kind == Kind::TwoSwitches && !m_moveKey) {
        m_moveKey = key;
        if (m_aac->earcons())
            m_aac->earcons()->adjust();
        showStep();
        say(question());
        return;
    }
    if (key == m_moveKey) {
        showStep();
        say(tr("That is the switch you move with. Please press the other one."));
        return;
    }
    if (m_aac->earcons())
        m_aac->earcons()->confirm();
    const int moveKey = m_moveKey;
    close();
    emit learned(moveKey, key);
}

// From a device that never says when a breath ends
void AACLearnSwitchesScreen::takeBreath(int key)
{
    if (m_down || m_sinceAsked.elapsed() < kBounceMs)
        return;
    const int first = m_kind == Kind::OneOrTwo ? m_oneSwitch : m_moveKey;
    if (first == key) {
        if (++m_tooShort >= kHoldTries) {
            needsBoth();
            return;
        }
        m_left = Seconds;
        m_sinceAsked.start();
        showStep();
        //: %1 is the question they were asked, which comes again
        say(tr("That is the one you move with. %1").arg(question()));
        return;
    }
    m_breath = !first;
    takeSwitch(key);
    if (!first)
        letGo(key); // the first one is only to find it
}

void AACLearnSwitchesScreen::needsBoth()
{
    close();
    emit nothingLearned(tr("Step scanning needs two. Nothing was changed."),
                        tr("One moves and the other chooses. Scanning that moves by itself works with just one."));
}

void AACLearnSwitchesScreen::letGo(int key)
{
    if (!m_down || key != m_oneSwitch)
        return;
    const bool wasShort = m_hold.isActive(); // the first press is only to find the switch
    m_down = false;
    m_hold.stop();
    m_left = Seconds;
    m_sinceAsked.start();
    if (wasShort && ++m_tooShort >= kHoldTries) {
        close();
        emit nothingLearned(tr("Holding did not work. Nothing was changed."),
                            tr("Your switch box may only send quick presses, however long you hold it. Scanning that "
                               "moves by itself works with those. You can also make Hold time shorter in AAC Settings."));
        return;
    }
    if (!wasShort && m_aac->earcons())
        m_aac->earcons()->adjust();
    showStep();
    //: They held their switch for too short a time. %1 is the question they were asked.
    say(wasShort ? tr("That was too short. %1").arg(question()) : question());
}

void AACLearnSwitchesScreen::heldLongEnough()
{
    if (!m_running || !m_down)
        return;
    if (m_aac->earcons())
        m_aac->earcons()->confirm();
    const int key = m_oneSwitch;
    close();
    if (key < 0) // a controller or joystick
        emit alreadyWorks(true);
    else
        emit learned(0, key);
}

void AACLearnSwitchesScreen::tick()
{
    // Not while they use another program, or while a message is being spoken
    if (QGuiApplication::applicationState() != Qt::ApplicationActive
        || (m_aac->speechEngine() && m_aac->speechEngine()->sayingOwnWords()))
        return;
    --m_left;
    showStep();
    if (m_left == 10)
        say(tr("10 seconds left"));
    if (m_left > 0)
        return;
    if (m_breath || m_moveKey) {
        needsBoth();
        return;
    }
    const QString reason = m_oneSwitch ? tr("Your switch was not held. Nothing was changed.") : m_heldKey
        ? tr("Only keys that cannot be a switch were pressed, such as Shift or Control. Nothing was changed.")
        : tr("No switch was pressed. Nothing was changed.");
    close();
    emit nothingLearned(reason);
}

void AACLearnSwitchesScreen::showStep()
{
    const int done = m_moveKey || (m_oneSwitch && !(m_down && !m_hold.isActive())) ? 1 : 0;
    //: How many switches are done, such as "1 of 2"
    const QString words = tr("%1 of %2").arg(done).arg(2);
    m_ask->setText(question());
    m_count->setText(QString(done, QChar(0x25CF)) + QString(2 - done, QChar(0x25CB)) + QLatin1Char(' ') + words);
    m_count->setAccessibleName(words);
    m_time->setText(tr("Seconds left: %1").arg(m_left));
}

void AACLearnSwitchesScreen::say(const QString& text)
{
    if (m_aac->speechEngine())
        m_aac->speechEngine()->speakNotification(text);
}
