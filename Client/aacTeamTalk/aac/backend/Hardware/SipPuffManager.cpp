#include "SipPuffManager.h"
#include "HidReader.h"
#include <QApplication>
#include <QSerialPortInfo>
#include <QSerialPort>
#include <QLowEnergyController>
#include <QLowEnergyService>

SipPuffManager::SipPuffManager(AACInputController* controller, QObject* parent)
    : QObject(parent),
      m_controller(controller)
{
}

void SipPuffManager::activate(SipPuffTransport t)
{
    deactivate();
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
    if (m_thread) {
        m_thread->quit();
        m_thread->wait();
        delete m_thread;
        m_thread = nullptr;
    }

delete m_hidReader; m_hidReader = nullptr;
    delete m_hid;    m_hid = nullptr;
    delete m_serial; m_serial = nullptr;
    delete m_ble;    m_ble = nullptr;
    delete m_qt;     m_qt = nullptr;

    m_active = SipPuffTransport::None;
}
void SipPuffManager::activateHid()
{
m_hid = new SipPuffHidDevice(m_controller, this);
    m_hidReader = new HidReader(this);

    // TODO: real VID/PID
    if (!m_hidReader->open(0x1234, 0x5678))
        return;

    // Example HID reader
connect(m_hidReader, &HidReader::reportReceived,
        m_hid, &SipPuffHidDevice::onReport);
}
void SipPuffManager::activateSerial()
{
m_serial = new SipPuffSerial(m_controller, this);

    QSerialPort* port = new QSerialPort("COM3", this);
    port->setBaudRate(QSerialPort::Baud9600);
    port->open(QIODevice::ReadOnly);

    connect(port, &QSerialPort::readyRead, this, [this, port] {
        QByteArray data = port->readAll();
        for (auto b : data)
            m_serial->onByte(static_cast<uint8_t>(b));
    });
}
void SipPuffManager::activateBle()
{
m_ble = new SipPuffBle(m_controller, this);

    auto* ctrl = QLowEnergyController::createCentral(QBluetoothDeviceInfo(), this);
    ctrl->connectToDevice();

    connect(ctrl, &QLowEnergyController::connected, this, [this, ctrl] {
        auto* service = ctrl->createServiceObject(QBluetoothUuid("your-service-uuid"), this);
        service->discoverDetails();

        connect(service, &QLowEnergyService::characteristicChanged,
                this, [this](const QLowEnergyCharacteristic&, const QByteArray& value) {
                    m_ble->onCharacteristicChanged(value);
                });
    });
}
void SipPuffManager::activateQt()
{
m_qt = new SipPuffQtDevice(m_controller, this);

    // Example: keyboard simulation
    connect(qApp, &QApplication::focusChanged, this, [this] {
        emit m_qt->sip();
    });

    // Example: gamepad
    connect(gamepad, &QGamepad::buttonAChanged, this, [this](bool pressed){
        if (pressed) emit m_qt->sip();
    });
}
void SipPuffManager::activateThread()
{
m_thread = new SipPuffThread(m_controller, this);
    m_thread->start();
}
SipPuffTransport SipPuffManager::autoDetect()
{
    // HID probe
    if (HidReader::available())
        return SipPuffTransport::Hid;

    // Serial probe
    for (auto& p : QSerialPortInfo::availablePorts()) {
        if (p.vendorIdentifier() == 0x1234)
            return SipPuffTransport::Serial;
    }

    // BLE probe
    if (BleScanner::findDevice("SipPuffBLE"))
        return SipPuffTransport::Ble;

    // QtDevice fallback
    if (QGamepadManager::connectedGamepads().size() > 0)
        return SipPuffTransport::QtDevice;

    // Thread fallback
    return SipPuffTransport::Thread;
}
// ------------------------------------------------------------
// RAW VALUE HANDLERS (thresholds + sensitivity)
// ------------------------------------------------------------

static int applySensitivity(int raw, int sensitivity)
{
    return raw * sensitivity;
}

void SipPuffManager::handleRawSip(int value)
{
    AACModeFlags modes = m_controller->modes();

    // Apply sensitivity scaling (#2)
    value = applySensitivity(value, modes.sipPuffSensitivity);

    if (value < modes.sipThreshold)
        return;

    // Mapping logic (#4)
    switch (modes.sipPuffMapping) {
        case SipPuffMapping::SipNext_PuffActivate:
            m_controller->handleNext();
            break;
        case SipPuffMapping::SipActivate_PuffCancel:
            m_controller->handleActivate();
            break;
        case SipPuffMapping::SipNext_PuffCancel:
            m_controller->handleNext();
            break;
        case SipPuffMapping::SipActivate_PuffActivate:
            m_controller->handleActivate();
            break;
    }
}

void SipPuffManager::handleRawPuff(int value)
{
    AACModeFlags modes = m_controller->modes();

    // Apply sensitivity scaling (#2)
    value = applySensitivity(value, modes.sipPuffSensitivity);

    if (value < modes.puffThreshold)
        return;

    // Mapping logic (#4)
    switch (modes.sipPuffMapping) {
        case SipPuffMapping::SipNext_PuffActivate:
            m_controller->handleActivate();
            break;
        case SipPuffMapping::SipActivate_PuffCancel:
            m_controller->handleCancel();
            break;
        case SipPuffMapping::SipNext_PuffCancel:
            m_controller->handleCancel();
            break;
        case SipPuffMapping::SipActivate_PuffActivate:
            m_controller->handleActivate();
            break;
    }
}

void SipPuffManager::handleRawSipHold(int value)
{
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
