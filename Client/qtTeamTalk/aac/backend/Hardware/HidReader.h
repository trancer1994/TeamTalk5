#pragma once
#include "HidReport.h"
#include <QObject>
#include <hidapi/hidapi.h>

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

private:
    hid_device* m_dev = nullptr;
    bool m_running = false;

    void startThread();
    void stopThread();
};
