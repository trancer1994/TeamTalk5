#include "BleScanner.h"

static constexpr int kLookMs = 15000;
static constexpr int kRestMs = 5000; // between looks, to be kind to the battery

// Most people have no such device, so this is kinder still, also to Bluetooth headphones
static constexpr int kShortLookMs = 5000;
static constexpr int kLongRestMs = 60000;

BleScanner::BleScanner(QObject* parent)
    : QObject(parent)
{
    m_nextLook.setSingleShot(true);
    connect(&m_nextLook, &QTimer::timeout, this, &BleScanner::look);
}

bool BleScanner::findDevice(const QString& name)
{
    if (m_device.isValid() && m_name == name)
        return true;
    start(name, false);
    look();
    return false;
}

void BleScanner::start(const QString& name, bool hurry)
{
    m_name = name;
    m_device = QBluetoothDeviceInfo();
    m_keepLooking = true;
    m_hurry = hurry;
    m_looks = 0;
}

void BleScanner::waitForDevice(const QString& name)
{
    start(name, true);
    if (!(m_agent && m_agent->isActive()))
        m_nextLook.start(kRestMs);
}

void BleScanner::stop()
{
    m_keepLooking = false;
    m_nextLook.stop();
    if (m_agent && m_agent->isActive())
        m_agent->stop();
}

void BleScanner::forget()
{
    stop();
    m_device = QBluetoothDeviceInfo();
}

void BleScanner::look()
{
    if (!m_agent) {
        m_agent = new QBluetoothDeviceDiscoveryAgent(this);
        connect(m_agent, &QBluetoothDeviceDiscoveryAgent::deviceDiscovered, this, &BleScanner::check);
        // The name can come later than the device
        connect(m_agent, &QBluetoothDeviceDiscoveryAgent::deviceUpdated, this,
                [this](const QBluetoothDeviceInfo& device) { check(device); });
        connect(m_agent, &QBluetoothDeviceDiscoveryAgent::finished, this, &BleScanner::finished);
        // Such as when this computer has no Bluetooth, or it is turned off
        connect(m_agent, &QBluetoothDeviceDiscoveryAgent::errorOccurred, this, &BleScanner::finished);
    }
    if (m_agent->isActive())
        return;
    ++m_looks;
    m_agent->setLowEnergyDiscoveryTimeout(m_hurry || m_looks == 1 ? kLookMs : kShortLookMs);
    m_agent->start(QBluetoothDeviceDiscoveryAgent::LowEnergyMethod);
}

void BleScanner::check(const QBluetoothDeviceInfo& device)
{
    if (m_device.isValid() || device.name().compare(m_name, Qt::CaseInsensitive) != 0)
        return;
    m_device = device;
    stop();
    emit found();
}

void BleScanner::finished()
{
    if (m_keepLooking && !m_device.isValid())
        m_nextLook.start(m_hurry ? kRestMs : kLongRestMs);
}
