#pragma once

#include "AACKeepSettingScreen.h"
#include "AACScreenBase.h"

#include <QElapsedTimer>
#include <QList>
#include <QTimer>

#include <optional>

class AACKeyButton;
class QLabel;
class SipPuffManager;

// Finds how strong a sip and a puff must be, from the person's own. They sip a few times, and
// then puff. The new strengths are only tried out: "Keep this setting?" asks about them next.
// Waiting skips the sips or the puffs, because some people can only do one of them.
// Until it has finished, a sip or puff does nothing else. It ends by itself when none comes, so
// nobody who has no other way to use the app is left here.
class AACCalibrateScreen : public AACScreenBase
{
    Q_OBJECT
public:
    static constexpr int Times = 3;
    static constexpr int Seconds = 30; // for each sip or puff

    // With what AACTeachBreathsScreen has just learned about the device, if anything
    AACCalibrateScreen(SipPuffManager* device, const std::optional<AACBreathSettings>& breaths,
                       AACAccessibilityManager* aac, QWidget* parent = nullptr);

    QString contextualHelp() const override;
    QString screenLevelHelp() const override { return contextualHelp(); }

    // The strengths that suit these sips and puffs. The sensitivity is only lowered when they
    // would be too strong for the settings, which end at 100.
    static AACStrengths strengthsFor(const QList<int>& sips, const QList<int>& puffs, int sensitivity);

signals:
    // It has closed, and these are the new strengths
    void measured(const AACStrengths& strengths);
    // It has closed, because this device has buttons to learn instead
    void buttonsFirst();

protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    void begin();
    void take(bool puff, int strength, bool hold);
    void breathEnded();
    void finish();
    void stopWith(const QString& reason);
    void tick();
    void showStep();
    void say(const QString& text);
    QString question() const;

    SipPuffManager* m_device = nullptr;
    const std::optional<AACBreathSettings> m_breaths;
    bool m_running = false;
    bool m_puffing = false; // the sips are done
    QList<int> m_sips;
    QList<int> m_puffs;

    // A device can send many strengths in one breath. The strongest one counts.
    int m_sipPeak = 0;
    int m_puffPeak = 0;
    QTimer m_breath;
    QElapsedTimer m_sinceBreath;

    QTimer m_second;
    int m_left = Seconds;

    QLabel* m_ask = nullptr;
    QLabel* m_count = nullptr;
    QLabel* m_time = nullptr;
    AACKeyButton* m_againKey = nullptr;
    AACKeyButton* m_backKey = nullptr;
};
