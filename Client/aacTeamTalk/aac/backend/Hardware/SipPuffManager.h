#pragma once
#include "SipPuffHidDevice.h"
#include "SipPuffSerial.h"
#include "SipPuffBle.h"
#include "SipPuffQtDevice.h"
#include "SipPuffThread.h"

#include "AACFramework.h"
#include <QElapsedTimer>
#include <QPointer>
#include <QTimer>
#include <atomic>
#include <functional>
#include <optional>

class BleScanner;
class HidReader;
class QLowEnergyController;
class QLowEnergyService;
class QSerialPort;

class SipPuffManager : public QObject
{
    Q_OBJECT
public:
    explicit SipPuffManager(AACInputController* controller, QObject* parent = nullptr);

    void activate(SipPuffTransport t);
    void deactivate();
    SipPuffTransport autoDetect(); // and keeps looking for devices that are connected later
    // The kind the person chose in AAC Settings, or None for automatic. It is used whenever one is
    // connected. Until then any other is, so that a wrong choice never locks anybody out.
    void prefer(SipPuffTransport t);

    bool isConnected() const { return m_connected; }
    // False for one that only says "sip" or "puff"
    bool saysStrength() const
    {
        return m_connected && (m_active == SipPuffTransport::Hid || m_active == SipPuffTransport::Ble
                               || (m_active == SipPuffTransport::Thread
                                   && breaths().of(m_controller->breathDevice()).strength));
    }

    // While this screen measures, it gets every strength as the device sent it, and a sip or
    // puff does nothing else
    using Measure = std::function<void(bool puff, int strength, bool hold)>;
    void measureFor(QObject* screen, const Measure& take);
    void stopMeasuring();
    bool isMeasuring() const { return m_measuring && m_measure; }
    bool isMeasuringNow() const { return m_isMeasuring; } // for the thread that reads joysticks

    // While this screen learns the buttons, it gets every change of them, and first how they are
    // now. A sip or puff does nothing else.
    // The pressure is as SipPuffThread says it.
    using Teach = std::function<void(const QString& device, quint32 down, int pressure)>;
    void teach(QObject* screen, const Teach& take);
    void stopTeaching();
    bool isTeaching() const { return m_isTeaching; } // the thread that reads joysticks asks too
    bool hasButtons() const
    {
        return m_connected && (m_active == SipPuffTransport::QtDevice || m_active == SipPuffTransport::Thread);
    }
    void buttonsAre(const QString& device, quint32 down, int pressure = 0);
    // After the person has changed what their buttons do
    void useBreaths();
    // While somebody measures their breath with a device that is not saved yet
    void tryBreaths(const std::optional<AACBreathSettings>& breaths);
    // The device has a button for long breaths, and it was pressed
    void longButton(bool puff);

signals:
    // The same news on the screen, with fewer words for a phone. Empty when there is none.
    // Good news is passing. Bad news stays for as long as it is true.
    void noticeChanged(const QString& symbol, const QString& words, const QString& fewWords, bool passing);

private:
    AACInputController* m_controller;

    bool isMeasured(bool puff, int strength, bool hold);
    QPointer<QObject> m_measuring;
    Measure m_measure;
    QPointer<QObject> m_teaching;
    Teach m_teach;
    std::atomic<bool> m_isTeaching = false;
    std::atomic<bool> m_isMeasuring = false;
    std::optional<AACBreathSettings> m_tried;
    AACBreathSettings breaths() const { return m_tried ? *m_tried : m_controller->modes().breaths; }

    // Joysticks and controllers have swapped already, see AACBreathSettings
    bool swapsHere() const;
    void sipped(int value);
    void puffed(int value);
    void sipHeld(int value);
    void puffHeld(int value);

    SipPuffHidDevice*    m_hid = nullptr;
    SipPuffSerial*       m_serial = nullptr;
    SipPuffBle*          m_ble = nullptr;
    SipPuffQtDevice*     m_qt = nullptr;
    SipPuffThread*       m_thread = nullptr;

    SipPuffTransport m_active = SipPuffTransport::None;
    SipPuffTransport m_preferred = SipPuffTransport::None;
    QElapsedTimer m_sinceActivated;
    bool isBetter(SipPuffTransport one, SipPuffTransport other) const;
    bool isHere(SipPuffTransport t);
    void sayChoice();
    QTimer m_sayTimer;

    // helpers
    void activateHid();
    void activateSerial();
    void activateBle();
    void activateQt();
    void activateThread();
    HidReader*           m_hidReader = nullptr;

    void closeDevices();
    void deviceConnected();
    void forgetLost();
    void deviceLost(const QString& news, const QString& words, const QString& fewWords);
    bool m_connected = false;
    bool m_lost = false; // one was connected, and nothing has taken its place yet
    SipPuffTransport m_lostDevice = SipPuffTransport::None;
    void listenTo(QLowEnergyService* service);
    BleScanner*           m_bleScanner = nullptr;
    QLowEnergyController* m_bleController = nullptr;
    QSerialPort*          m_serialPort = nullptr;
    void serialLost();

    // Devices that are connected after the app has started
    void lookForDevices();
    QTimer m_lookTimer;
    QList<SipPuffTransport> m_here; // that were there last time
    bool m_late = false;
    bool m_starting = true; // nothing has been lost since the app started

public:
void handleRawSip(int value);
void handleRawPuff(int value);
void handleRawSipHold(int value);
void handleRawPuffHold(int value);
};
