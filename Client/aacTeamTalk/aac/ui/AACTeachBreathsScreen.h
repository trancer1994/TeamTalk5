#pragma once

#include "AACKeepSettingScreen.h"
#include "AACScreenBase.h"

#include <QElapsedTimer>
#include <QTimer>

class AACKeyButton;
class QLabel;
class SipPuffManager;

// Finds which buttons of a joystick or controller are the person's sip and puff. They sip, sip
// for longer, puff, and puff for longer. Waiting skips one, because some people can only sip, or
// only puff, or cannot hold a breath. A device that says how strong a breath is shows it with
// the first one, and then there is nothing more to learn here. Until it has finished, a sip or puff does nothing else.
class AACTeachBreathsScreen : public AACScreenBase
{
    Q_OBJECT
public:
    static constexpr int Seconds = 15; // for each sip or puff

    // In setup it closes when nothing was learned, so that setup goes on
    AACTeachBreathsScreen(SipPuffManager* device, bool inSetup, AACAccessibilityManager* aac, QWidget* parent = nullptr);

    QString contextualHelp() const override;
    QString screenLevelHelp() const override { return contextualHelp(); }

signals:
    // Each comes after it has closed
    void taught(const AACBreathSettings& breaths, AACStrengths::Only only);
    void nothingTaught(const QString& reason); // only in setup

protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    enum Step { Sip, LongSip, Puff, LongPuff, Done };

    void begin();
    void take(const QString& device, quint32 down, int pressure);
    void breathEnded();
    void goTo(int step);
    void skip();
    void finish();
    void stopWith(const QString& reason);
    void tick();
    void showStep();
    void say(const QString& text);
    QString question() const;

    SipPuffManager* m_device = nullptr;
    const bool m_inSetup;
    bool m_running = false;
    int m_step = Sip;
    int m_tooShort = 0;

    QString m_name;           // the first device that is used is the one that is taught
    QStringList m_ready;      // those that have had no button down since this opened
    AACBreathButtons m_found;
    quint32 m_down = 0;
    quint32 m_pressed = 0;    // in this breath
    bool m_inBreath = false;
    bool m_wasPressure = false;
    int m_peak = 0;           // the strongest in this breath, as SipPuffThread says it
    bool m_notPressure = false;
    bool m_otherWay = false;  // its buttons are the other way round
    QElapsedTimer m_since;    // this breath started
    qint64 m_heldMs = 0;
    QTimer m_quiet;

    QTimer m_second;
    int m_left = Seconds;

    QLabel* m_ask = nullptr;
    QLabel* m_count = nullptr;
    QLabel* m_time = nullptr;
    AACKeyButton* m_againKey = nullptr;
    AACKeyButton* m_backKey = nullptr;
};
