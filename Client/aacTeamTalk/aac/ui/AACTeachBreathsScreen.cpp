#include "AACTeachBreathsScreen.h"
#include "AACEarconRouter.h"
#include "AACFocusManager.h"
#include "AACInputController.h"
#include "AACKeyButton.h"
#include "AACPagedArea.h"
#include "aac/backend/Hardware/SipPuffManager.h"

#include <QGuiApplication>
#include <QLabel>
#include <QVBoxLayout>

#include <utility>

static constexpr int kBreathEndMs = 400; // no button for this long, and the breath is over
static constexpr int kPressure = 5;      // of 100, or it is only noise
static constexpr int kLongTries = 2;     // then it goes on, as they may not be able to

AACTeachBreathsScreen::AACTeachBreathsScreen(SipPuffManager* device, bool inSetup, AACAccessibilityManager* aac, QWidget* parent)
    : AACScreenBase(aac, parent)
    , m_device(device)
    , m_inSetup(inSetup)
{
    setScreenTitle(inSetup ? tr("Set up sip and puff") : tr("Calibrate Sip-and-Puff"));

    QVBoxLayout* column = AACPagedArea::fill(this, aac);
    const auto addLabel = [this]() {
        auto* label = new QLabel(this);
        label->setWordWrap(true);
        return label;
    };
    m_ask = addLabel();
    m_ask->setProperty("aacBlockTitle", true);
    m_count = addLabel();
    m_time = addLabel();

    m_againKey = new AACKeyButton(tr("Try again"), aac, this);
    m_againKey->setAccessibleDescription(tr("Starts again with the first sip."));
    connect(m_againKey, &AACKeyButton::keyActivated, this, &AACTeachBreathsScreen::begin);
    m_againKey->hide();

    m_backKey = new AACKeyButton(tr("Back"), aac, this);
    m_backKey->setAccessibleDescription(tr("Goes back, and changes nothing."));
    connect(m_backKey, &AACKeyButton::keyActivated, this, &QWidget::close);
    findChild<AACPagedArea*>()->addWordsAndKeys({m_ask, m_count, m_time}, {m_againKey, m_backKey});
    column->addStretch();

    m_quiet.setSingleShot(true);
    m_quiet.setInterval(kBreathEndMs);
    connect(&m_quiet, &QTimer::timeout, this, &AACTeachBreathsScreen::breathEnded);
    m_second.setInterval(1000);
    connect(&m_second, &QTimer::timeout, this, &AACTeachBreathsScreen::tick);
    showStep();
}

QString AACTeachBreathsScreen::contextualHelp() const
{
    if (!m_running)
        return tr("Press Try again to start again, or Back to go back. Nothing was changed.");
    return tr("This finds out what your device sends for a sip and a puff. %1 "
              "To skip one that you cannot do, wait. Press Back, and nothing changes. "
              "If you have a Breeze, turn off its small switches 1 and 2 first, and the app can use lighter breaths.")
        .arg(question());
}

void AACTeachBreathsScreen::showEvent(QShowEvent* event)
{
    AACScreenBase::showEvent(event);
    QTimer::singleShot(0, this, [this]() { // after AACFocus has arrived
        if (isVisible())
            begin();
    });
}

void AACTeachBreathsScreen::hideEvent(QHideEvent* event)
{
    m_running = false;
    m_quiet.stop();
    m_second.stop();
    m_device->stopTeaching();
    AACScreenBase::hideEvent(event);
}

void AACTeachBreathsScreen::begin()
{
    if (m_running)
        return;
    m_name.clear();
    m_ready.clear();
    m_found = {};
    m_down = m_pressed = 0;
    m_inBreath = m_wasPressure = m_notPressure = m_otherWay = false;
    m_peak = 0;
    m_step = Sip;
    m_tooShort = 0;
    m_left = Seconds;
    m_running = true;
    m_device->teach(this, [this](const QString& device, quint32 down, int pressure) {
        take(device, down, pressure);
    });
    m_second.start();
    if (AACFocusManager::hasFocus(m_againKey))
        m_aac->focusManager()->focusOn(m_backKey); // because this key goes away
    m_againKey->hide();
    m_aac->focusManager()->controlsChanged();
    showStep();
    say(tr("%1 To skip one that you cannot do, wait.").arg(question()));
}

QString AACTeachBreathsScreen::question() const
{
    switch (m_step) {
    case Sip:     return tr("Sip once, as you normally would.");
    case LongSip: return tr("Now sip for longer.");
    case Puff:    return tr("Now puff once, as you normally would.");
    default:      return tr("Now puff for longer.");
    }
}

// Which buttons of a device are down now, and how strong a breath is if it says so
void AACTeachBreathsScreen::take(const QString& device, quint32 down, int pressure)
{
    if (!m_running || (!m_name.isEmpty() && device != m_name))
        return;
    const bool isPressure = pressure != SipPuffThread::NotPressure && qAbs(pressure) >= kPressure;
    // The sip that opened this screen may not be over yet
    if (!m_ready.contains(device)) {
        if (!down && !isPressure)
            m_ready << device;
        return;
    }
    if (QGuiApplication::applicationState() != Qt::ApplicationActive) {
        m_down = down;
        return;
    }
    const quint32 pressed = down & ~m_down;
    m_down = down;
    if (pressed || (isPressure && !std::exchange(m_wasPressure, true))) {
        m_name = device;
        if (!std::exchange(m_inBreath, true))
            m_since.start();
        m_pressed |= pressed;
        m_quiet.stop();
    }
    m_wasPressure = isPressure;
    if (!m_inBreath)
        return;
    if (pressure == SipPuffThread::NotPressure)
        m_notPressure = true;
    else if (isPressure && qAbs(pressure) > qAbs(m_peak))
        m_peak = pressure;
    if (!down && !isPressure && !m_quiet.isActive()) {
        m_heldMs = m_since.elapsed();
        m_quiet.start();
    }
}

void AACTeachBreathsScreen::breathEnded()
{
    const quint32 pressed = std::exchange(m_pressed, 0);
    const int peak = std::exchange(m_peak, 0);
    const bool moved = std::exchange(m_notPressure, false); // an ordinary joystick
    m_inBreath = false;
    if (!m_running)
        return;

    const bool puffing = m_step >= Puff;
    if (peak && !moved && !m_found.sip && !m_found.puff) {
        // One breath says it all: the other one goes the other way
        m_found.strength = puffing == (peak > 0) ? 1 : -1;
        const AACBreathButtons before = m_aac->modes().breaths.of(m_name);
        m_otherWay = pressed & (puffing ? before.sip : before.puff);
        goTo(Done);
        return;
    }
    if (!pressed) {
        if (!m_found.sip && !m_found.puff)
            m_name.clear();
        return;
    }
    if (puffing && (pressed & (m_found.sip | m_found.longSip))) {
        //: A sip is breathing in through a tube. %1 is the question they were asked.
        say(tr("That was a sip. %1").arg(question())); // and the time goes on, so nobody is stuck
        return;
    }
    if (m_step == Sip)
        m_found.sip = pressed;
    else if (m_step == Puff)
        m_found.puff = pressed;
    else {
        const quint32 other = pressed & ~(puffing ? m_found.puff : m_found.sip);
        if (!other && m_heldMs < SipPuffHoldMs && ++m_tooShort < kLongTries) {
            m_left = Seconds;
            showStep();
            //: The breath was short, and a long one is needed. %1 is the question they were asked.
            say(tr("That was a short one. %1").arg(question()));
            return;
        }
        (puffing ? m_found.longPuff : m_found.longSip) = other;
    }
    goTo(m_step + 1);
}

void AACTeachBreathsScreen::goTo(int step)
{
    if (m_aac->earcons()) {
        if (step == Done)
            m_aac->earcons()->confirm();
        else
            m_aac->earcons()->adjust();
    }
    m_step = step;
    if (m_step == Done) {
        finish();
        return;
    }
    m_tooShort = 0;
    m_left = Seconds;
    showStep();
    say(question());
}

// Without a short one there is no long one
void AACTeachBreathsScreen::skip()
{
    if (m_step < Puff) {
        goTo(Puff);
        return;
    }
    if (m_found.sip || m_found.puff) {
        goTo(Done);
        return;
    }
    stopWith(tr("No sip or puff was felt. Nothing was changed."));
}

void AACTeachBreathsScreen::finish()
{
    const AACBreathSettings before = m_aac->modes().breaths;
    const quint32 used = m_found.sip | m_found.puff | m_found.longSip | m_found.longPuff;
    AACBreathButtons now = before.of(m_name);
    // What was skipped stays as it was, unless its button turned out to be something else
    const auto changeTo = [used](quint32& buttons, quint32 found, bool shown) { buttons = shown ? found : buttons & ~used; };
    changeTo(now.sip, m_found.sip, m_found.sip);
    changeTo(now.longSip, m_found.longSip, m_found.sip);
    changeTo(now.puff, m_found.puff, m_found.puff);
    changeTo(now.longPuff, m_found.longPuff, m_found.puff);
    now.strength = m_found.strength;
    if (m_otherWay) {
        std::swap(now.sip, now.puff);
        std::swap(now.longSip, now.longPuff);
    }

    AACBreathSettings breaths = before;
    breaths.swapped = false; // they have shown which is which
    if (now == AACBreathSettings::usual(m_name))
        breaths.taught.remove(m_name);
    else
        breaths.taught.insert(m_name, now);

    const AACStrengths::Only only = m_found.strength ? AACStrengths::Only::Both : !m_found.puff ? AACStrengths::Only::Sip
                                  : !m_found.sip ? AACStrengths::Only::Puff : AACStrengths::Only::Both;
    m_aac->inputController()->setBreathDevice(m_name);
    close();
    emit taught(breaths, only);
}

void AACTeachBreathsScreen::stopWith(const QString& reason)
{
    if (m_inSetup) {
        close();
        emit nothingTaught(reason);
        return;
    }
    m_running = false;
    m_quiet.stop();
    m_second.stop();
    m_device->stopTeaching(); // sips and puffs use the keys again
    m_ask->setText(reason);
    showAsHeading(m_ask, false);
    m_count->hide();
    m_time->hide();
    m_againKey->show();
    m_aac->focusManager()->controlsChanged();
    m_aac->focusManager()->focusOn(m_againKey);
    say(reason);
}

void AACTeachBreathsScreen::tick()
{
    if (!m_device->hasButtons()) {
        stopWith(tr("Your sip and puff device is no longer connected. Nothing was changed."));
        return;
    }
    // Not while they use another program, while a message is being spoken, or during a breath
    if (QGuiApplication::applicationState() != Qt::ApplicationActive || m_inBreath
        || (m_aac->speechEngine() && m_aac->speechEngine()->sayingOwnWords()))
        return;
    --m_left;
    showStep();
    if (m_left <= 0)
        skip();
}

void AACTeachBreathsScreen::showStep()
{
    const int done = qMin(m_step, int(Done));
    //: How many steps are done, such as "1 of 2"
    const QString words = tr("%1 of %2").arg(done).arg(int(Done));
    m_ask->setText(question());
    showAsHeading(m_ask, true);
    m_count->setText(QString(done, QChar(0x25CF)) + QString(Done - done, QChar(0x25CB)) + QLatin1Char(' ') + words);
    m_count->setAccessibleName(words);
    m_time->setText(tr("To skip this, wait. Seconds left: %1").arg(m_left));
    m_count->show();
    m_time->show();
}

void AACTeachBreathsScreen::say(const QString& text)
{
    if (m_aac->speechEngine())
        m_aac->speechEngine()->speakNotification(text);
}
