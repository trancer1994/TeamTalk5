#include "AACKeepSettingScreen.h"
#include "AACEarconRouter.h"
#include "AACFocusManager.h"
#include "AACInputController.h"
#include "AACKeyButton.h"
#include "AACPagedArea.h"

#include <QAbstractSlider>
#include <QAccessible>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QLabel>
#include <QVBoxLayout>

AACStrengths AACStrengths::of(const AACModeFlags& modes)
{
    return {modes.sipThreshold, modes.puffThreshold, modes.sipPuffSensitivity};
}

void AACStrengths::giveTo(AACAccessibilityManager* aac) const
{
    AACModeFlags modes = aac->modes();
    modes.sipThreshold = sip;
    modes.puffThreshold = puff;
    modes.sipPuffSensitivity = sensitivity;
    aac->setModes(modes);
}

//
// THE QUESTION
//

AACKeepSettingScreen::AACKeepSettingScreen(const AACStrengths& before, AACAccessibilityManager* aac, QWidget* parent)
    : AACScreenBase(aac, parent)
    , m_before(before)
{
    setScreenTitle(tr("Keep this setting?"));

    const AACStrengths now = AACStrengths::of(aac->modes());
    QStringList changes;
    if (now.sip != before.sip)
        changes << tr("Sip is now %1. It was %2.").arg(now.sip).arg(before.sip);
    if (now.puff != before.puff)
        changes << tr("Puff is now %1. It was %2.").arg(now.puff).arg(before.puff);
    if (now.sensitivity != before.sensitivity)
        changes << tr("Sip and puff sensitivity is now %1. It was %2.").arg(now.sensitivity).arg(before.sensitivity);
    m_change = changes.join(QLatin1Char(' '));

    QVBoxLayout* column = AACPagedArea::fill(this, aac);

    auto* change = new QLabel(m_change, this);
    change->setWordWrap(true);
    column->addWidget(change);
    m_time = new QLabel(this);
    m_time->setWordWrap(true);
    column->addWidget(m_time);
    showTime();

    auto* back = new AACKeyButton(tr("Put it back"), aac, this);
    back->setAccessibleDescription(tr("Goes back to the setting before."));
    connect(back, &AACKeyButton::keyActivated, this, &QWidget::close);
    column->addWidget(back);

    m_keepKey = new AACKeyButton(tr("Keep it"), aac, this);
    m_keepKey->setAccessibleDescription(tr("Keeps the new setting."));
    connect(m_keepKey, &AACKeyButton::keyActivated, this, &AACKeepSettingScreen::keep);
    column->addWidget(m_keepKey);
    column->addStretch();

    aac->inputController()->letTakeSipAndPuff(this, [this](bool puff) { return takeSipOrPuff(puff); });

    m_second.setInterval(1000);
    connect(&m_second, &QTimer::timeout, this, &AACKeepSettingScreen::tick);
    // Someone who is moving between the keys gets all of the time again
    connect(aac->focusManager(), &AACFocusManager::focusChanged, this, [this](QWidget* control) {
        if (control && isAncestorOf(control)) {
            m_left = Seconds;
            showTime();
        }
    });
}

QString AACKeepSettingScreen::contextualHelp() const
{
    return tr("You changed how strong a sip or puff must be. "
              "If they still work for you, sip then puff, or press Keep it. "
              "Press Put it back, or wait, and the old setting comes back.");
}

void AACKeepSettingScreen::showEvent(QShowEvent* event)
{
    AACScreenBase::showEvent(event);
    m_second.start();
    if (m_said)
        return;
    m_said = true;
    QTimer::singleShot(0, this, [this]() { // after AACFocus has arrived
        say(tr("Keep this setting? %1 To keep it, sip then puff, or press Keep it. If not, it goes back in %2 seconds.")
                .arg(m_change).arg(Seconds));
    });
}

void AACKeepSettingScreen::closeEvent(QCloseEvent* event)
{
    m_second.stop();
    if (!m_kept) {
        m_kept = true; // only once
        m_before.giveTo(m_aac);
        say(tr("The old setting is back."));
    }
    AACScreenBase::closeEvent(event);
}

void AACKeepSettingScreen::keep()
{
    if (m_kept)
        return;
    m_kept = true;
    if (m_aac->earcons())
        m_aac->earcons()->confirm();
    say(tr("Kept."));
    emit kept();
    close();
}

// Some choices have no way to move, or no way to press. Here a sip always goes to Keep it,
// and a puff presses the key that AACFocus is on.
bool AACKeepSettingScreen::takeSipOrPuff(bool puff)
{
    if (m_kept || !isVisible())
        return false; // another screen is on top
    AACFocusManager* focus = m_aac->focusManager();
    if (!puff) {
        m_left = Seconds;
        showTime();
        if (focus->current() != m_keepKey)
            focus->focusOn(m_keepKey);
    } else if (focus->current() == m_keepKey) {
        keep();
    } else {
        close();
    }
    return true;
}

void AACKeepSettingScreen::tick()
{
    // The question waits for a message being spoken, so the time does too
    if (m_aac->speechEngine() && m_aac->speechEngine()->sayingOwnWords())
        return;
    --m_left;
    showTime();
    if (m_left == 10)
        say(tr("10 seconds left"));
    if (m_left <= 0)
        close();
}

void AACKeepSettingScreen::showTime()
{
    m_time->setText(tr("To keep it, sip then puff, or press Keep it. Seconds left: %1").arg(m_left));
}

void AACKeepSettingScreen::say(const QString& text)
{
    if (m_aac->speechEngine())
        m_aac->speechEngine()->speakNotification(text);
}

//
// THE WATCHER
//

AACStrengthGuard::AACStrengthGuard(AACAccessibilityManager* aac, QObject* parent)
    : QObject(parent)
    , m_aac(aac)
    , m_keptStrengths(AACStrengths::of(aac->modes()))
    , m_last(m_keptStrengths)
{
    m_pause.setSingleShot(true);
    m_pause.setInterval(PauseMs);
    connect(&m_pause, &QTimer::timeout, this, &AACStrengthGuard::askNow);
    connect(aac, &AACAccessibilityManager::modesChanged, this, &AACStrengthGuard::onModesChanged);
    // Closing the app is not an answer
    connect(qApp, &QCoreApplication::aboutToQuit, this, &AACStrengthGuard::putBack);
}

void AACStrengthGuard::onModesChanged(const AACModeFlags& modes)
{
    const AACStrengths now = AACStrengths::of(modes);
    if (now == m_last)
        return; // something else changed
    m_last = now;

    if (!inSettings || !inSettings()) {
        // The question puts the old ones back from its own screen, and that changes nothing here
        m_keptStrengths = now;
        m_pause.stop();
    } else if (now == m_keptStrengths) {
        m_pause.stop();
    } else {
        m_pause.start();
    }
}

void AACStrengthGuard::askNow()
{
    const auto* slider = qobject_cast<QAbstractSlider*>(m_aac->focusManager()->current());
    if (m_screen || (slider && slider->isSliderDown()) || (canAsk && !canAsk())) {
        m_pause.start();
        return;
    }
    m_screen = new AACKeepSettingScreen(m_keptStrengths, m_aac);
    connect(m_screen, &AACKeepSettingScreen::kept, this, [this]() { m_keptStrengths = m_last; });
    emit ask(m_screen);
}

bool AACStrengthGuard::tryOut(const AACStrengths& strengths)
{
    m_last = strengths; // so they are asked about, wherever the person is
    strengths.giveTo(m_aac);
    if (strengths == m_keptStrengths) {
        m_pause.stop();
        return false;
    }
    askNow();
    return true;
}

void AACStrengthGuard::putBack()
{
    m_pause.stop();
    if (!(AACStrengths::of(m_aac->modes()) == m_keptStrengths))
        AACStrengths(m_keptStrengths).giveTo(m_aac);
}
