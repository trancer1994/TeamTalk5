#pragma once
#include "HidReport.h"
#include <QObject>
#include <atomic>
#include <hidapi/hidapi.h>

class QThread;

class HidReader : public QObject
{
    Q_OBJECT
public:
    explicit HidReader(QObject* parent = nullptr);
    ~HidReader();

    bool open(quint16 vendorId, quint16 productId);
    void close();
    static bool available();

signals:
    void reportReceived(const HidReport& report);
    void unplugged();
    void pluggedIn(); // again

private:
    hid_device* m_dev = nullptr;
    std::atomic_bool m_running = false;
    QThread* m_thread = nullptr;
    quint16 m_vendorId = 0;
    quint16 m_productId = 0;

    void startThread();
    void stopThread();
    void waitForDevice();
};
