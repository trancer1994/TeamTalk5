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

AACLearnSwitchesScreen::AACLearnSwitchesScreen(bool oneSwitch, AACAccessibilityManager* aac, QWidget* parent)
    : AACScreenBase(aac, parent)
    , m_oneSwitch(oneSwitch)
{
    setScreenTitle(oneSwitch ? tr("Set up your switch") : tr("Set up your switches"));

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
    m_count->setVisible(!oneSwitch);
    m_time = addLabel();

    auto* back = new AACKeyButton(tr("Back"), aac, this);
    back->setAccessibleDescription(tr("Goes back, and changes nothing. On a keyboard, press Escape."));
    connect(back, &AACKeyButton::keyActivated, this, &QWidget::close);
    column->addWidget(back);
    column->addStretch();

    m_second.setInterval(1000);
    connect(&m_second, &QTimer::timeout, this, &AACLearnSwitchesScreen::tick);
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
    m_heldKey = false;
    m_left = Seconds;
    showStep();
    m_sinceAsked.start();
    m_aac->inputController()->learnSwitches(this, [this](QKeyEvent* key) { return take(key); },
                                             [this](int clickSwitch) { takeClick(clickSwitch); });
    m_aac->inputController()->letTakeSipAndPuff(this, [this](bool) {
        close();
        emit alreadyWorks();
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
    m_aac->inputController()->learnSwitches(nullptr, {});
    m_aac->inputController()->letTakeSipAndPuff(nullptr, {});
    AACScreenBase::hideEvent(event);
}

QString AACLearnSwitchesScreen::question() const
{
    if (m_oneSwitch)
        return tr("Press the switch you want to choose with.");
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
    m_sinceAsked.start();
    if (!m_oneSwitch && !m_moveKey) {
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
    const QString reason = m_heldKey
        ? tr("Only keys that cannot be a switch were pressed, such as Shift or Control. Nothing was changed.")
        : tr("No switch was pressed. Nothing was changed.");
    close();
    emit nothingLearned(reason);
}

void AACLearnSwitchesScreen::showStep()
{
    const int done = m_moveKey ? 1 : 0;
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
