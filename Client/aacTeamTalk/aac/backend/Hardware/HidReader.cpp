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

    QThread* t = QThread::create([this] {
        unsigned char buf[8];

        while (m_running && m_dev) {
            int res = hid_read(m_dev, buf, sizeof(buf));
            if (res <= 0)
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

    t->start();
    connect(this, &QObject::destroyed, t, &QThread::quit);
}

void HidReader::stopThread()
{
    m_running = false;
}
