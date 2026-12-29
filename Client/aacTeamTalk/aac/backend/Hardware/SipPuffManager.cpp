#include "SipPuffManager.h"
#include "BleScanner.h"
#include "HidReader.h"
#include <QApplication>
#include <QElapsedTimer>
#include <QSerialPortInfo>
#include <QSerialPort>
#include <QLowEnergyController>
#include <QLowEnergyService>
#include <QLowEnergyDescriptor>
#include <algorithm>

static const QString kBleName = QStringLiteral("SipPuffBLE");

static constexpr int kSerialVendor = 0x1234; // TODO: the real one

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

SipPuffManager::SipPuffManager(AACInputController* controller, QObject* parent)
    : QObject(parent),
      m_controller(controller),
      m_bleScanner(new BleScanner(this))
{
    // Bluetooth can take a while to be found. It comes after USB and serial, unless they are lost,
    // and before the rest.
    connect(m_bleScanner, &BleScanner::found, this, [this] {
        const bool wired = m_active == SipPuffTransport::Hid || m_active == SipPuffTransport::Serial;
        if (!wired || !m_connected) {
            m_late = m_bleScanner->wasLate() || !m_starting;
            activate(SipPuffTransport::Ble);
        }
    });

    m_lookTimer.setSingleShot(true);
    connect(&m_lookTimer, &QTimer::timeout, this, &SipPuffManager::lookForDevices);
}

void SipPuffManager::activate(SipPuffTransport t)
{
    closeDevices();
    m_connected = false;
    // The others say when they are connected. Until then, the lost one is still news.
    if (t == SipPuffTransport::Thread || t == SipPuffTransport::None)
        forgetLost();
    m_active = t;

    switch (t) {
        case SipPuffTransport::Hid:     activateHid(); break;
        case SipPuffTransport::Serial:  activateSerial(); break;
        case SipPuffTransport::Ble:     activateBle(); break;
        case SipPuffTransport::QtDevice:activateQt(); break;
        case SipPuffTransport::Thread:  activateThread(); break;
        default: break;
    }
}

void SipPuffManager::deactivate()
{
    m_lookTimer.stop();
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
    if (m_active == SipPuffTransport::Hid || m_active == SipPuffTransport::Serial)
        m_bleScanner->forget(); // these come before Bluetooth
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

delete m_hidReader; m_hidReader = nullptr;
    delete m_hid;    m_hid = nullptr;
    delete m_serialPort; m_serialPort = nullptr;
    delete m_serial; m_serial = nullptr;
    if (m_bleController)
        m_bleController->disconnect(this); // closing it is not losing it
    delete m_bleController; m_bleController = nullptr;
    delete m_ble;    m_ble = nullptr;
    delete m_qt;     m_qt = nullptr;

    m_active = SipPuffTransport::None;
}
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

    // TODO: real VID/PID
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

    connect(m_qt, &SipPuffQtDevice::controllerFound, this, &SipPuffManager::deviceConnected);
    connect(m_qt, &SipPuffQtDevice::controllerLost, this, [this] {
        deviceLost(tr("Your game controller has disconnected."), tr("Controller disconnected"),
                   tr("Disconnected"));
    });
    m_qt->watchController();
}
void SipPuffManager::activateThread()
{
m_thread = new SipPuffThread(m_controller, this);

    // It is still looking when it starts, so it says when there is one
    connect(m_thread, &SipPuffThread::deviceFound, this, [this, thread = m_thread](bool late) {
        if (thread != m_thread)
            return;
        m_late = m_late || late;
        deviceConnected();
    });
    connect(m_thread, &SipPuffThread::deviceLost, this, [this, thread = m_thread] {
        if (thread == m_thread)
            deviceLost(tr("Your sip and puff device is unplugged."), tr("Sip and puff unplugged"), tr("Unplugged"));
    });
    m_thread->start();
}
// The best device is used: USB, serial, Bluetooth, then a game controller. While the one being
// used is lost, any other that somebody connects will do, as they may have nothing else. One that
// was there all along is left alone.
void SipPuffManager::lookForDevices()
{
    if (m_active == SipPuffTransport::Serial && m_connected && !portIsHere(m_serialPort->portName()))
        serialLost();

    QElapsedTimer clock;
    clock.start();
    QList<SipPuffTransport> here;
    // The USB reader that is being used says itself when it is unplugged
    if (m_active == SipPuffTransport::Hid ? m_connected : HidReader::available())
        here << SipPuffTransport::Hid;
    if (!findSerialPort().isEmpty())
        here << SipPuffTransport::Serial;
    if (SipPuffQtDevice::controllerConnected())
        here << SipPuffTransport::QtDevice;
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
        const bool better = int(t) < int(m_active); // SipPuffTransport is in that order
        const bool isNew = !before.contains(t);
        if (!isBack && !cannotOpen && !(isNew && (better || m_lost)))
            continue;
        if (t == SipPuffTransport::Serial) {
            // It must not take the place of one that works, unless it can be used. Try again next time.
            QSerialPort port(findSerialPort());
            if (!openPort(&port)) {
                m_here.removeAll(t);
                continue;
            }
        }
        m_late = true;
        activate(t);
        return;
    }
}

SipPuffTransport SipPuffManager::autoDetect()
{
    m_starting = true;
    m_lookTimer.start(3000);

    // HID probe
    if (HidReader::available())
        return SipPuffTransport::Hid;

    // Serial probe
    if (!findSerialPort().isEmpty())
        return SipPuffTransport::Serial;

    // BLE probe. If it is not here yet, it takes over when it is found.
    if (m_bleScanner->findDevice(kBleName))
        return SipPuffTransport::Ble;

    // QtDevice fallback
    if (SipPuffQtDevice::controllerConnected())
        return SipPuffTransport::QtDevice;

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
}

void SipPuffManager::stopMeasuring()
{
    m_measuring = nullptr;
    m_measure = nullptr;
}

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

void SipPuffManager::handleRawSip(int value)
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

void SipPuffManager::handleRawPuff(int value)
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

void SipPuffManager::handleRawSipHold(int value)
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

void SipPuffManager::handleRawPuffHold(int value)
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
void SipPuffManager::applyDualSwitch(SipPuffEvent ev)
{
    AACModeFlags modes = m_controller->modes();

    bool swap = (modes.dualSwitchAssignment == 1);

    if (!swap) {
        if (ev == SipPuffEvent::Sip)  m_controller->handleNext();
        if (ev == SipPuffEvent::Puff) m_controller->handleActivate();
    } else {
        if (ev == SipPuffEvent::Sip)  m_controller->handleActivate();
        if (ev == SipPuffEvent::Puff) m_controller->handleNext();
    }
}
