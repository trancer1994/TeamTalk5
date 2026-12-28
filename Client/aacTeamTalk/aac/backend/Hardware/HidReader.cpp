#include "HidReader.h"
#include <QDebug>
#include <QThread>

HidReader::HidReader(QObject* parent)
    : QObject(parent)
{
    hid_init();
}

HidReader::~HidReader()
{
    close();
    hid_exit();
}

bool HidReader::open(quint16 vendorId, quint16 productId)
{
    m_dev = hid_open(vendorId, productId, nullptr);
    if (!m_dev)
        return false;

    m_vendorId = vendorId;
    m_productId = productId;
    startThread();
    return true;
}

void HidReader::close()
{
    stopThread();
    if (m_dev) {
        hid_close(m_dev);
        m_dev = nullptr;
    }
}
bool HidReader::available()
{
    hid_device* dev = hid_open(0x1234, 0x5678, nullptr);
    if (!dev)
        return false;

    hid_close(dev);
    return true;
}
void HidReader::startThread()
{
    m_running = true;

    m_thread = QThread::create([this] {
        while (m_running) {
            unsigned char buf[8] = {}; // a short report leaves the rest at 0
            // Never waits for long, so that it can be stopped
            int res = hid_read_timeout(m_dev, buf, sizeof(buf), 100);
            if (res < 0) { // unplugged
                waitForDevice();
                continue;
            }
            if (res == 0)
                continue;

qDebug() << "HID bytes:" 
         << buf[0] << buf[1] << buf[2] << buf[3]
         << buf[4] << buf[5] << buf[6] << buf[7];

            HidReport r;
            r.sipValue      = buf[0];
            r.puffValue     = buf[1];
            r.sipHoldValue  = buf[2];
            r.puffHoldValue = buf[3];

            emit reportReceived(r);
        }
    });

    m_thread->start();
}

// On the reader's own thread, so nothing else waits. The device can be the only way somebody
// has of using the app, so this looks until it is back.
void HidReader::waitForDevice()
{
    hid_close(m_dev);
    m_dev = nullptr;
    emit unplugged();

    while (m_running && !m_dev) {
        // Looking is slow, so rest between looks, but never so long that it cannot be stopped
        for (int rested = 0; m_running && rested < 2000; rested += 100)
            QThread::msleep(100);
        if (m_running)
            m_dev = hid_open(m_vendorId, m_productId, nullptr);
    }
    if (m_dev)
        emit pluggedIn();
}

void HidReader::stopThread()
{
    m_running = false;
    if (!m_thread)
        return;
    m_thread->wait(); // the device must not be closed while it is being read
    delete m_thread;
    m_thread = nullptr;
}
