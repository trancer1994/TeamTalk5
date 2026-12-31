#include "AACCalibrateScreen.h"
#include "AACEarconRouter.h"
#include "AACFocusManager.h"
#include "AACKeyButton.h"
#include "AACPagedArea.h"
#include "aac/backend/Hardware/SipPuffManager.h"

#include <QLabel>
#include <QVBoxLayout>

#include <algorithm>

static constexpr int kBreathEndMs = 400; // nothing for this long, and the breath is over
static constexpr int kHoldMs = 3000;     // news of a hold this soon is about the same breath
static constexpr double kEnough = 0.6;   // of a normal breath, so that nobody has to strain

AACCalibrateScreen::AACCalibrateScreen(SipPuffManager* device, const std::optional<AACBreathSettings>& breaths,
                                       AACAccessibilityManager* aac, QWidget* parent)
    : AACScreenBase(aac, parent)
    , m_device(device)
    , m_breaths(breaths)
{
    setScreenTitle(tr("Calibrate Sip-and-Puff"));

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
    connect(m_againKey, &AACKeyButton::keyActivated, this, &AACCalibrateScreen::begin);
    m_againKey->hide();

    m_backKey = new AACKeyButton(tr("Back"), aac, this);
    m_backKey->setAccessibleDescription(tr("Goes back, and changes nothing."));
    connect(m_backKey, &AACKeyButton::keyActivated, this, &QWidget::close);
    findChild<AACPagedArea*>()->addWordsAndKeys({m_ask, m_count, m_time}, {m_againKey, m_backKey});
    column->addStretch();

    m_breath.setSingleShot(true);
    m_breath.setInterval(kBreathEndMs);
    connect(&m_breath, &QTimer::timeout, this, &AACCalibrateScreen::breathEnded);
    m_second.setInterval(1000);
    connect(&m_second, &QTimer::timeout, this, &AACCalibrateScreen::tick);
}

QString AACCalibrateScreen::contextualHelp() const
{
    if (!m_running)
        return tr("Press Try again to start again, or Back to go back. Nothing was changed.");
    return tr("This finds how strong your sips and puffs are. "
              "Sip as you normally would, %n times, and then puff %n times. "
              "To skip one that you cannot do, wait. Press Back, and nothing changes.", nullptr, Times);
}

void AACCalibrateScreen::showEvent(QShowEvent* event)
{
    AACScreenBase::showEvent(event);
    QTimer::singleShot(0, this, [this]() { // after AACFocus has arrived
        if (isVisible())
            begin();
    });
}

void AACCalibrateScreen::hideEvent(QHideEvent* event)
{
    m_running = false;
    m_breath.stop();
    m_second.stop();
    m_device->stopMeasuring();
    if (m_breaths)
        m_device->tryBreaths(std::nullopt);
    AACScreenBase::hideEvent(event);
}

void AACCalibrateScreen::begin()
{
    m_sips.clear();
    m_puffs.clear();
    m_sipPeak = m_puffPeak = 0;
    m_sinceBreath.invalidate();
    m_puffing = false;

    if (m_breaths)
        m_device->tryBreaths(m_breaths);
    if (m_device->hasButtons() && !m_device->saysStrength()) { // connected since the last try
        close();
        emit buttonsFirst();
        return;
    }
    if (!m_device->isConnected()) {
        stopWith(tr("No device is connected. If yours works as a keyboard or mouse, choose "
                    "Set up switches in Dwell and scanning. Nothing was changed."));
        return;
    }
    if (!m_device->saysStrength()) {
        stopWith(tr("Your device does not say how strong a sip or puff is, so there is nothing to set. "
                    "Nothing was changed."));
        return;
    }

    m_running = true;
    m_left = Seconds;
    m_device->measureFor(this, [this](bool puff, int strength, bool hold) { take(puff, strength, hold); });
    m_second.start();
    if (AACFocusManager::hasFocus(m_againKey))
        m_aac->focusManager()->focusOn(m_backKey); // because this key goes away
    m_againKey->hide();
    m_aac->focusManager()->controlsChanged();
    showStep();
    say(question());
}

QString AACCalibrateScreen::question() const
{
    return m_puffing ? tr("Puff as you normally would, %n times.", nullptr, Times)
                     : tr("Sip as you normally would, %n times.", nullptr, Times);
}

void AACCalibrateScreen::take(bool puff, int strength, bool hold)
{
    if (!m_running)
        return;
    if (hold && !m_breath.isActive() && m_sinceBreath.isValid() && m_sinceBreath.elapsed() < kHoldMs)
        return;
    int& peak = puff ? m_puffPeak : m_sipPeak;
    peak = qMax(peak, strength);
    m_breath.start();
}

void AACCalibrateScreen::breathEnded()
{
    const bool puff = m_puffPeak > m_sipPeak;
    const int peak = qMax(m_sipPeak, m_puffPeak);
    m_sipPeak = m_puffPeak = 0;
    m_sinceBreath.start();
    if (!m_running || peak <= 0)
        return;

    if (puff != m_puffing) { // the time goes on, so nobody is stuck
        say(m_puffing ? tr("That was a sip. Please puff.") : tr("That was a puff. Please sip."));
        return;
    }

    m_left = Seconds;
    QList<int>& breaths = m_puffing ? m_puffs : m_sips;
    breaths << peak;
    if (breaths.size() < Times) {
        if (m_aac->earcons())
            m_aac->earcons()->adjust();
        showStep();
        //: How many breaths are done, such as "2 of 3"
        say(tr("%1 of %2").arg(breaths.size()).arg(Times));
        return;
    }

    if (m_aac->earcons())
        m_aac->earcons()->confirm();
    if (m_puffing) {
        finish();
        return;
    }
    m_puffing = true;
    showStep();
    say(question());
}

// The middle one, so that one breath by mistake does not decide
static int middleOf(QList<int> breaths)
{
    std::sort(breaths.begin(), breaths.end());
    return breaths.at(breaths.size() / 2);
}

AACStrengths AACCalibrateScreen::strengthsFor(const QList<int>& sips, const QList<int>& puffs, int sensitivity)
{
    const double sip = middleOf(sips) * kEnough;
    const double puff = middleOf(puffs) * kEnough;
    int times = qMax(1, sensitivity);
    while (times > 1 && qMax(sip, puff) * times > 100)
        --times;
    return {qBound(1, qRound(sip * times), 100), qBound(1, qRound(puff * times), 100), times};
}

void AACCalibrateScreen::finish()
{
    // The strength a device is given when it only says "sip" or "puff"
    const QList<int> all = m_sips + m_puffs;
    if (!m_breaths && std::all_of(all.begin(), all.end(), [](int strength) { return strength == 100; })) {
        stopWith(tr("Your device does not say how strong a sip or puff is, so there is nothing to set. "
                    "Nothing was changed."));
        return;
    }
    const AACModeFlags modes = m_aac->modes();
    AACStrengths strengths = strengthsFor(m_sips.isEmpty() ? m_puffs : m_sips, m_puffs.isEmpty() ? m_sips : m_puffs,
                                          modes.sipPuffSensitivity);
    // The one that was skipped stays as strong as it was, also when the sensitivity is lowered
    const auto asBefore = [&](int strength) {
        return qBound(1, qRound(double(strength) * strengths.sensitivity / qMax(1, modes.sipPuffSensitivity)), 100);
    };
    if (m_sips.isEmpty()) {
        strengths.sip = asBefore(modes.sipThreshold);
        strengths.only = AACStrengths::Only::Puff;
    } else if (m_puffs.isEmpty()) {
        strengths.puff = asBefore(modes.puffThreshold);
        strengths.only = AACStrengths::Only::Sip;
    }
    strengths.breaths = m_breaths.value_or(modes.breaths);
    close();
    emit measured(strengths);
}

void AACCalibrateScreen::stopWith(const QString& reason)
{
    m_running = false;
    m_breath.stop();
    m_second.stop();
    m_device->stopMeasuring(); // sips and puffs use the keys again
    m_ask->setText(reason);
    showAsHeading(m_ask, false);
    m_count->hide();
    m_time->hide();
    m_againKey->show();
    m_aac->focusManager()->controlsChanged();
    m_aac->focusManager()->focusOn(m_againKey);
    say(reason);
}

void AACCalibrateScreen::tick()
{
    if (!m_device->isConnected()) {
        stopWith(tr("Your sip and puff device is no longer connected. Nothing was changed."));
        return;
    }
    // Nobody can listen to this while a message is being spoken
    if (m_aac->speechEngine() && m_aac->speechEngine()->sayingOwnWords())
        return;
    --m_left;
    showStep();
    if (m_left == 10)
        say(tr("10 seconds left"));
    if (m_left > 0)
        return;
    if (!m_puffing) {
        m_puffing = true;
        m_left = Seconds;
        showStep();
        say(question());
    } else if (m_sips.isEmpty() && m_puffs.isEmpty()) {
        stopWith(tr("No sip or puff was felt. Nothing was changed."));
    } else {
        if (m_aac->earcons())
            m_aac->earcons()->confirm();
        finish();
    }
}

void AACCalibrateScreen::showStep()
{
    const int done = int(m_puffing ? m_puffs.size() : m_sips.size());
    const QString words = tr("%1 of %2").arg(done).arg(Times);
    m_ask->setText(question());
    showAsHeading(m_ask, true);
    m_count->setText(QString(done, QChar(0x25CF)) + QString(Times - done, QChar(0x25CB))
                     + QLatin1Char(' ') + words);
    m_count->setAccessibleName(words);
    m_time->setText(tr("To skip this, wait. Seconds left: %1").arg(m_left));
    m_count->show();
    m_time->show();
}

void AACCalibrateScreen::say(const QString& text)
{
    if (m_aac->speechEngine())
        m_aac->speechEngine()->speakNotification(text);
}
