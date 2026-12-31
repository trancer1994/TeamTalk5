#include "SipPuffManager.h"
#include "BleScanner.h"
#include <QApplication>
#include <QElapsedTimer>
#include <QLowEnergyController>
#include <QLowEnergyService>
#include <QLowEnergyDescriptor>
#include <algorithm>

#ifndef AAC_NO_USB_DEVICES
#include "HidReader.h"
#include <QSerialPort>
#include <QSerialPortInfo>
#endif

// These names and numbers are made up, see breathOnlyDevicesShown
static const QString kBleName = QStringLiteral("SipPuffBLE");

// A Bluetooth device can need a while to connect
static constexpr int kGiveUpMs = 10000;
// Joysticks and controllers are found a moment after they are chosen. It also waits until
// somebody who goes through the list has stopped.
static constexpr int kSayChoiceMs = 1500;

#ifndef AAC_NO_USB_DEVICES
static constexpr int kSerialVendor = 0x1234;

// The port of the serial device, or empty
static QString findSerialPort()
{
    const auto ports = QSerialPortInfo::availablePorts();
    for (const QSerialPortInfo& port : ports) {
        if (port.vendorIdentifier() == kSerialVendor)
            return port.portName();
    }
    return QString();
}

static bool portIsHere(const QString& name)
{
    const auto ports = QSerialPortInfo::availablePorts();
    return std::any_of(ports.begin(), ports.end(),
                       [&name](const QSerialPortInfo& port) { return port.portName() == name; });
}

static bool openPort(QSerialPort* port)
{
    port->setBaudRate(QSerialPort::Baud9600);
    return port->open(QIODevice::ReadOnly);
}
#endif

SipPuffManager::SipPuffManager(AACInputController* controller, QObject* parent)
    : QObject(parent),
      m_controller(controller),
      m_bleScanner(new BleScanner(this))
{
    // Bluetooth can take a while to be found. It comes after USB and serial, unless they are lost,
    // and before the rest. The kind the person chose comes before them all.
    connect(m_bleScanner, &BleScanner::found, this, [this] {
        if (!m_connected || !isBetter(m_active, SipPuffTransport::Ble)) {
            m_late = m_bleScanner->wasLate() || !m_starting;
            activate(SipPuffTransport::Ble);
        }
    });

    m_lookTimer.setSingleShot(true);
    connect(&m_lookTimer, &QTimer::timeout, this, &SipPuffManager::lookForDevices);
    m_sayTimer.setSingleShot(true);
    connect(&m_sayTimer, &QTimer::timeout, this, &SipPuffManager::sayChoice);
}

static bool isBreathOnly(SipPuffTransport t)
{
    return t == SipPuffTransport::Hid || t == SipPuffTransport::Serial || t == SipPuffTransport::Ble;
}

// The one that was chosen, and then the order of SipPuffTransport
bool SipPuffManager::isBetter(SipPuffTransport one, SipPuffTransport other) const
{
    const auto place = [this](SipPuffTransport t) {
        return t != SipPuffTransport::None && t == m_preferred ? -1 : int(t);
    };
    return place(one) < place(other);
}

bool SipPuffManager::isHere(SipPuffTransport t)
{
    if (isBreathOnly(t) && !breathOnlyDevicesShown())
        return false;
    switch (t) {
#ifndef AAC_NO_USB_DEVICES
        case SipPuffTransport::Hid:      return HidReader::available();
        case SipPuffTransport::Serial:   return !findSerialPort().isEmpty();
#endif
        // If it is not here yet, it takes over when it is found
        case SipPuffTransport::Ble:      return m_bleScanner->findDevice(kBleName);
        case SipPuffTransport::QtDevice: return SipPuffQtDevice::controllerConnected();
        case SipPuffTransport::Thread:   return SipPuffThread::joystickConnected();
        default:                         break;
    }
    return false;
}

void SipPuffManager::prefer(SipPuffTransport t)
{
    if (isBreathOnly(t) && !breathOnlyDevicesShown())
        t = SipPuffTransport::None; // chosen before they were hidden
    if (t == m_preferred)
        return;
    m_preferred = t;
    if (!m_lookTimer.isActive())
        return; // the app is starting, and looks for devices next

    const bool usingIt = m_connected && m_active == t;
    const SipPuffTransport best = usingIt ? t : autoDetect();
    if (best != m_active) {
        m_late = false; // sayChoice says it
        activate(best);
    }
    m_sayTimer.start(kSayChoiceMs);
}

static QString kindOf(SipPuffTransport t)
{
    switch (t) {
        case SipPuffTransport::Hid:      return SipPuffManager::tr("USB");
        //: An old kind of plug on a computer, also called a COM port
        case SipPuffTransport::Serial:   return SipPuffManager::tr("Serial");
        case SipPuffTransport::Ble:      return SipPuffManager::tr("Bluetooth");
        case SipPuffTransport::QtDevice: return SipPuffManager::tr("Game controller");
        case SipPuffTransport::Thread:   return SipPuffManager::tr("Joystick");
        case SipPuffTransport::None:     break;
    }
    return QString();
}

void SipPuffManager::sayChoice()
{
    QString missing;
    if (m_preferred != SipPuffTransport::None && !(m_connected && m_active == m_preferred)) {
        switch (m_preferred) {
            case SipPuffTransport::Ble:      missing = tr("No Bluetooth device connected."); break;
            case SipPuffTransport::QtDevice: missing = tr("No game controller connected."); break;
            case SipPuffTransport::Thread:   missing = tr("No joystick connected."); break;
            default:                         missing = tr("No sip and puff device connected."); break;
        }
    }

    QString words;
    if (!m_connected) {
        words = missing.isEmpty() ? tr("No sip and puff device connected.") : missing;
        //: %1 is a sentence about a device that is not connected
        words = tr("%1 The app keeps looking.").arg(words);
        m_late = true; // they want to know when it is there
    } else if (missing.isEmpty()) {
        //: %1 is a kind of device, such as Bluetooth
        words = tr("Using %1").arg(kindOf(m_active));
    } else {
        //: %1 is a sentence about a device that is not connected, %2 is a kind of device
        words = tr("%1 Using %2.").arg(missing, kindOf(m_active));
    }
    m_starting = false; // from now on, a change to another device is news
    m_controller->sayDeviceNews(words);
    emit noticeChanged(m_connected ? QStringLiteral("✓") : QStringLiteral("!"), words,
                       m_connected ? tr("Using %1").arg(kindOf(m_active)) : tr("Not connected"), true);
}

void SipPuffManager::activate(SipPuffTransport t)
{
    closeDevices();
    m_connected = false;
    // The others say when they are connected. Until then, the lost one is still news.
    if (t == SipPuffTransport::Thread || t == SipPuffTransport::None)
        forgetLost();
    m_controller->letGoOfSwitch(false);
    m_controller->letGoOfSwitch(true);
    m_active = t;
    m_sinceActivated.start();

    switch (t) {
#ifndef AAC_NO_USB_DEVICES
        case SipPuffTransport::Hid:     activateHid(); break;
        case SipPuffTransport::Serial:  activateSerial(); break;
#endif
        case SipPuffTransport::Ble:     activateBle(); break;
        case SipPuffTransport::QtDevice:activateQt(); break;
        case SipPuffTransport::Thread:  activateThread(); break;
        default: break;
    }
}

void SipPuffManager::deactivate()
{
    m_lookTimer.stop();
    m_sayTimer.stop();
    closeDevices();
    m_bleScanner->stop();
    m_connected = m_late = false;
    forgetLost();
}

void SipPuffManager::forgetLost()
{
    if (!m_lost)
        return;
    m_lost = false;
    emit noticeChanged(QString(), QString(), QString(), false);
}

// It can be the only way somebody has of using the app, so they are told when it goes and
// when it is back, or is there for the first time. Not when the app starts, as they expect it then.
void SipPuffManager::deviceConnected()
{
    m_connected = true;
    if (isBetter(m_active, SipPuffTransport::Ble))
        m_bleScanner->forget(); // nothing would change to Bluetooth
    if (!m_lost && !m_late)
        return;
    const bool again = m_lost && m_lostDevice == m_active;
    m_lost = m_late = false;
    const bool isController = m_active == SipPuffTransport::QtDevice;
    if (again)
        m_controller->sayDeviceNews(isController ? tr("Your game controller is connected again.")
                                                 : tr("Your sip and puff device is connected again."));
    else
        m_controller->sayDeviceNews(isController ? tr("Your game controller is connected.")
                                                 : tr("Your sip and puff device is connected."));
    emit noticeChanged(QStringLiteral("✓"), isController ? tr("Controller connected") : tr("Sip and puff connected"),
                       tr("Connected"), true);
}

void SipPuffManager::deviceLost(const QString& news, const QString& words, const QString& fewWords)
{
    if (!m_connected)
        return; // they know already
    m_controller->letGoOfSwitch(false); // it cannot say so any more
    m_controller->letGoOfSwitch(true);
    m_connected = false;
    m_lost = true;
    m_lostDevice = m_active;
    m_here.removeAll(m_active); // so that it is new when it is back
    m_starting = false;
    m_controller->sayDeviceNews(news);
    emit noticeChanged(QStringLiteral("⚠"), words, fewWords, false);
}

void SipPuffManager::closeDevices()
{
    if (m_thread) {
        m_thread->requestInterruption();
        m_thread->wait();
        delete m_thread;
        m_thread = nullptr;
    }

#ifndef AAC_NO_USB_DEVICES
delete m_hidReader; m_hidReader = nullptr;
    delete m_hid;    m_hid = nullptr;
    delete m_serialPort; m_serialPort = nullptr;
    delete m_serial; m_serial = nullptr;
#endif
    if (m_bleController)
        m_bleController->disconnect(this); // closing it is not losing it
    delete m_bleController; m_bleController = nullptr;
    delete m_ble;    m_ble = nullptr;
    delete m_qt;     m_qt = nullptr;

    m_active = SipPuffTransport::None;
}
#ifndef AAC_NO_USB_DEVICES
void SipPuffManager::activateHid()
{
m_hid = new SipPuffHidDevice(m_controller, this);
    m_hidReader = new HidReader(this);

    // The reader has a thread of its own. This brings its reports to the main one, where
    // AACFocus is. One can still be on its way when the device has been closed.
    connect(m_hidReader, &HidReader::reportReceived, this, [this](const HidReport& report) {
        if (m_hid)
            m_hid->onReport(report);
    });

    connect(m_hidReader, &HidReader::unplugged, this, [this, reader = m_hidReader] {
        if (reader != m_hidReader)
            return;
        deviceLost(tr("Your sip and puff device is unplugged."), tr("Sip and puff unplugged"), tr("Unplugged"));
        m_bleScanner->findDevice(kBleName); // it can take its place
    });
    connect(m_hidReader, &HidReader::pluggedIn, this, [this, reader = m_hidReader] {
        if (reader == m_hidReader)
            deviceConnected();
    });

    if (m_hidReader->open(0x1234, 0x5678))
        deviceConnected();
}
void SipPuffManager::activateSerial()
{
m_serial = new SipPuffSerial(m_controller, this);

    const QString found = findSerialPort();
    m_serialPort = new QSerialPort(found.isEmpty() ? QStringLiteral("COM3") : found, this);
    QSerialPort* port = m_serialPort;
    // The computer can say so at once. If it does not, lookForDevices notices.
    connect(port, &QSerialPort::errorOccurred, this, [this](QSerialPort::SerialPortError error) {
        if (error == QSerialPort::ResourceError)
            serialLost();
    });
    if (openPort(port))
        deviceConnected();
    else if (!m_lost)
        m_bleScanner->findDevice(kBleName); // it can be used instead

    connect(port, &QSerialPort::readyRead, this, [this, port] {
        QByteArray data = port->readAll();
        for (auto b : data)
            m_serial->onByte(static_cast<uint8_t>(b));
    });
}

void SipPuffManager::serialLost()
{
    if (m_active != SipPuffTransport::Serial || !m_connected)
        return;
    QSerialPort* port = m_serialPort;
    m_serialPort = nullptr;
    port->disconnect(this);
    port->close(); // or its name is still taken when it is plugged in again
    port->deleteLater(); // it may be the one that is telling us
    deviceLost(tr("Your sip and puff device is unplugged."), tr("Sip and puff unplugged"), tr("Unplugged"));
    m_bleScanner->findDevice(kBleName); // it can take its place
}
#endif
void SipPuffManager::activateBle()
{
m_ble = new SipPuffBle(m_controller, this);

    if (!m_bleScanner->findDevice(kBleName))
        return; // it comes back here when it is found

    m_bleController = QLowEnergyController::createCentral(m_bleScanner->device(), this);
    QLowEnergyController* ctrl = m_bleController;

    connect(ctrl, &QLowEnergyController::connected, ctrl, &QLowEnergyController::discoverServices);
    // Which service has the sips and puffs is not known, so listen to them all.
    // SipPuffBle takes no notice of anything that is not a sip or a puff.
    connect(ctrl, &QLowEnergyController::serviceDiscovered, this, [this, ctrl](const QBluetoothUuid& id) {
        if (QLowEnergyService* service = ctrl->createServiceObject(id, ctrl))
            listenTo(service);
    });

    // Out of reach, or turned off. It can be the only way somebody has of using the app.
    const auto waitForIt = [this] { m_bleScanner->waitForDevice(kBleName); };
    connect(ctrl, &QLowEnergyController::disconnected, this, [this] {
        deviceLost(tr("Your sip and puff device has disconnected."), tr("Sip and puff disconnected"),
                   tr("Disconnected"));
    });
    connect(ctrl, &QLowEnergyController::connected, this, &SipPuffManager::deviceConnected);
    connect(ctrl, &QLowEnergyController::disconnected, this, waitForIt);
    connect(ctrl, &QLowEnergyController::errorOccurred, this, waitForIt);

    ctrl->connectToDevice();
}

void SipPuffManager::listenTo(QLowEnergyService* service)
{
    connect(service, &QLowEnergyService::characteristicChanged,
            this, [this](const QLowEnergyCharacteristic&, const QByteArray& value) {
                if (m_ble)
                    m_ble->onCharacteristicChanged(value);
            });

    // A device says nothing until it is asked to
    connect(service, &QLowEnergyService::stateChanged, service, [service](QLowEnergyService::ServiceState state) {
        if (state != QLowEnergyService::RemoteServiceDiscovered)
            return;
        const auto characteristics = service->characteristics();
        for (const QLowEnergyCharacteristic& c : characteristics) {
            const bool notifies = c.properties() & QLowEnergyCharacteristic::Notify;
            if (!notifies && !(c.properties() & QLowEnergyCharacteristic::Indicate))
                continue;
            const QLowEnergyDescriptor ask = c.clientCharacteristicConfiguration();
            if (ask.isValid())
                service->writeDescriptor(ask, notifies ? QLowEnergyCharacteristic::CCCDEnableNotification
                                                       : QLowEnergyCharacteristic::CCCDEnableIndication);
        }
    });
    service->discoverDetails();
}
void SipPuffManager::activateQt()
{
m_qt = new SipPuffQtDevice(m_controller, this);

    connect(m_qt, &SipPuffQtDevice::controllerFound, this, [this] {
        m_controller->setBreathDevice(AACBreathSettings::controller());
        deviceConnected();
    });
    connect(m_qt, &SipPuffQtDevice::controllerLost, this, [this] {
        deviceLost(tr("Your game controller has disconnected."), tr("Controller disconnected"),
                   tr("Disconnected"));
        if (m_preferred == SipPuffTransport::QtDevice)
            isHere(SipPuffTransport::Ble); // it can take its place
    });
    m_qt->watchController();
}
void SipPuffManager::activateThread()
{
m_thread = new SipPuffThread(m_controller, this);
    useBreaths();

    // It is still looking when it starts, so it says when there is one
    connect(m_thread, &SipPuffThread::deviceFound, this, [this, thread = m_thread](bool late, const QString& device) {
        if (thread != m_thread)
            return;
        m_controller->setBreathDevice(device);
        m_late = m_late || late;
        deviceConnected();
    });
    connect(m_thread, &SipPuffThread::buttonsChanged, this, [this, thread = m_thread](const QString& device, quint32 down, int pressure) {
        if (thread == m_thread)
            buttonsAre(device, down, pressure);
    });
    connect(m_thread, &SipPuffThread::strengthFelt, this, [this, thread = m_thread](bool puff, int strength) {
        if (thread == m_thread && QGuiApplication::applicationState() == Qt::ApplicationActive)
            isMeasured(puff, strength, false);
    });
    connect(m_thread, &SipPuffThread::deviceLost, this, [this, thread = m_thread] {
        if (thread != m_thread)
            return;
        deviceLost(tr("Your sip and puff device is unplugged."), tr("Sip and puff unplugged"), tr("Unplugged"));
        if (m_preferred == SipPuffTransport::Thread)
            isHere(SipPuffTransport::Ble); // it can take its place
    });
    m_thread->start();
}
// The best device is used: the kind the person chose, USB, serial, Bluetooth, then a game
// controller. While the one being used is lost, any other that somebody connects will do, as they
// may have nothing else. One that was there all along is left alone, unless they chose the kind
// that is gone. Then it is used until that one is back.
void SipPuffManager::lookForDevices()
{
#ifndef AAC_NO_USB_DEVICES
    if (m_active == SipPuffTransport::Serial && m_connected && !portIsHere(m_serialPort->portName()))
        serialLost();
#endif

    QElapsedTimer clock;
    clock.start();
    QList<SipPuffTransport> here;
    // The USB reader that is being used says itself when it is unplugged
    if (m_active == SipPuffTransport::Hid ? m_connected : isHere(SipPuffTransport::Hid))
        here << SipPuffTransport::Hid;
    if (isHere(SipPuffTransport::Serial))
        here << SipPuffTransport::Serial;
    if (SipPuffQtDevice::controllerConnected())
        here << SipPuffTransport::QtDevice;
    const bool chosenIsGone = m_preferred != SipPuffTransport::None && m_active == m_preferred && !m_connected
        && (m_lost || m_sinceActivated.hasExpired(kGiveUpMs));
    // Otherwise the thread that reads joysticks is already looking, or something better is used
    if (m_active != SipPuffTransport::Thread && (m_preferred == SipPuffTransport::Thread || chosenIsGone)
        && SipPuffThread::joystickConnected())
        here << SipPuffTransport::Thread;
    const QList<SipPuffTransport> before = m_here;
    m_here = here;

    // It takes about a millisecond. On a computer where it is slow, look less often.
    m_lookTimer.start(int(qMax<qint64>(3000, clock.elapsed() * 100)));

    // Such as a serial port that another program is using
    const bool cannotOpen = m_active == SipPuffTransport::Serial && !m_connected && !m_lost;
    for (SipPuffTransport t : here) {
        // The others look for their own device
        const bool isBack = t == m_active && t == SipPuffTransport::Serial && !m_connected;
        if (t == m_active && !isBack)
            continue;
        const bool better = isBetter(t, m_active);
        const bool isNew = !before.contains(t);
        if (!isBack && !cannotOpen && !chosenIsGone && !(isNew && (better || m_lost)))
            continue;
#ifndef AAC_NO_USB_DEVICES
        if (t == SipPuffTransport::Serial) {
            // It must not take the place of one that works, unless it can be used. Try again next time.
            QSerialPort port(findSerialPort());
            if (!openPort(&port)) {
                m_here.removeAll(t);
                continue;
            }
        }
#endif
        // One that was found but never let us in would take over again and again
        if (chosenIsGone && !m_lost && m_active == SipPuffTransport::Ble)
            m_bleScanner->forget();
        m_late = true;
        activate(t);
        return;
    }
}

SipPuffTransport SipPuffManager::autoDetect()
{
    m_starting = true;
    m_lookTimer.start(3000);

    if (isHere(m_preferred))
        return m_preferred;
    for (SipPuffTransport t : {SipPuffTransport::Hid, SipPuffTransport::Serial, SipPuffTransport::Ble,
                               SipPuffTransport::QtDevice}) {
        if (t != m_preferred && isHere(t))
            return t;
    }

    // Thread fallback
    return SipPuffTransport::Thread;
}
// ------------------------------------------------------------
// RAW VALUE HANDLERS (thresholds + sensitivity)
// ------------------------------------------------------------

void SipPuffManager::measureFor(QObject* screen, const Measure& take)
{
    m_measuring = screen;
    m_measure = take;
    m_isMeasuring = true;
}

void SipPuffManager::stopMeasuring()
{
    m_isMeasuring = false;
    m_measuring = nullptr;
    m_measure = nullptr;
}

void SipPuffManager::teach(QObject* screen, const Teach& take)
{
    m_teaching = screen;
    m_teach = take;
    m_isTeaching = true;
}

void SipPuffManager::stopTeaching()
{
    m_isTeaching = false;
    m_teaching = nullptr;
    m_teach = nullptr;
}

void SipPuffManager::buttonsAre(const QString& device, quint32 down, int pressure)
{
    if (!m_teaching || !m_teach)
        return;
    const Teach take = m_teach; // it may stop teaching
    take(device, down, pressure);
}

void SipPuffManager::useBreaths()
{
    if (!m_thread)
        return;
    const AACModeFlags modes = m_controller->modes();
    const double times = qMax(1, modes.sipPuffSensitivity); // see applySensitivity
    m_thread->setBreaths(breaths(), modes.sipThreshold / times, modes.puffThreshold / times);
}

void SipPuffManager::tryBreaths(const std::optional<AACBreathSettings>& breaths)
{
    m_tried = breaths;
    useBreaths();
}

// Somebody whose breaths are always long must not lose them. A long one that has not been given
// anything to do is an ordinary sip or puff.
void SipPuffManager::longButton(bool puff)
{
    if (m_controller->holdsToChoose() && !isMeasuring()) {
        m_controller->heldLong(puff);
        return;
    }
    const bool hasJob = m_controller->modes().sipPuffHoldBehaviour == (puff ? 2 : 1);
    if (puff)
        hasJob ? handleRawPuffHold(100) : handleRawPuff(100);
    else
        hasJob ? handleRawSipHold(100) : handleRawSip(100);
}

bool SipPuffManager::swapsHere() const
{
    return isBreathOnly(m_active) && m_controller->modes().breaths.swapped;
}

void SipPuffManager::handleRawSip(int value)      { swapsHere() ? puffed(value) : sipped(value); }
void SipPuffManager::handleRawPuff(int value)     { swapsHere() ? sipped(value) : puffed(value); }
void SipPuffManager::handleRawSipHold(int value)  { swapsHere() ? puffHeld(value) : sipHeld(value); }
void SipPuffManager::handleRawPuffHold(int value) { swapsHere() ? sipHeld(value) : puffHeld(value); }

bool SipPuffManager::isMeasured(bool puff, int strength, bool hold)
{
    if (!m_measuring || !m_measure)
        return false;
    const Measure take = m_measure; // it may stop measuring
    take(puff, strength, hold);
    return true;
}

static int applySensitivity(int raw, int sensitivity)
{
    return raw * sensitivity;
}

void SipPuffManager::sipped(int value)
{
    if (isMeasured(false, value, false))
        return;

    AACModeFlags modes = m_controller->modes();

    // Apply sensitivity scaling (#2)
    value = applySensitivity(value, modes.sipPuffSensitivity);

    if (value < modes.sipThreshold)
        return;

    // Mapping logic (#4)
    m_controller->handleMappedSip();
}

void SipPuffManager::puffed(int value)
{
    if (isMeasured(true, value, false))
        return;

    AACModeFlags modes = m_controller->modes();

    // Apply sensitivity scaling (#2)
    value = applySensitivity(value, modes.sipPuffSensitivity);

    if (value < modes.puffThreshold)
        return;

    // Mapping logic (#4)
    m_controller->handleMappedPuff();
}

void SipPuffManager::sipHeld(int value)
{
    if (isMeasured(false, value, true))
        return;

    AACModeFlags modes = m_controller->modes();

    // Apply sensitivity scaling (#2)
    value = applySensitivity(value, modes.sipPuffSensitivity);

    if (value < modes.sipThreshold)
        return;

    // Hold behaviour (#5)
    if (modes.sipPuffHoldBehaviour == 1)
        m_controller->handleEmergencyStop();
}

void SipPuffManager::puffHeld(int value)
{
    if (isMeasured(true, value, true))
        return;

    AACModeFlags modes = m_controller->modes();

    // Apply sensitivity scaling (#2)
    value = applySensitivity(value, modes.sipPuffSensitivity);

    if (value < modes.puffThreshold)
        return;

    // Hold behaviour (#5)
    if (modes.sipPuffHoldBehaviour == 2)
        m_controller->handleCancel();
}
