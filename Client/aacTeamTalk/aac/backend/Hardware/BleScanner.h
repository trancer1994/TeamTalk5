#pragma once
#include <QBluetoothDeviceDiscoveryAgent>
#include <QBluetoothDeviceInfo>
#include <QObject>
#include <QTimer>

// Looks for a Bluetooth device by its name. Looking takes several seconds, so it goes on
// in the background and nothing waits for it.
class BleScanner : public QObject
{
    Q_OBJECT
public:
    explicit BleScanner(QObject* parent = nullptr);

    // True if it has been found already. If not, this looks for it, and found() says when.
    // After the first look it only looks now and then, for one that is turned on later.
    bool findDevice(const QString& name);
    // For a device that has been here and has gone. Looks almost all the time until it is back.
    void waitForDevice(const QString& name);
    void stop();
    void forget(); // stops too. The next search is a new one

    QBluetoothDeviceInfo device() const { return m_device; }
    bool wasLate() const { return m_hurry || m_looks > 1; } // not found by the very first look

signals:
    void found();

private:
    void start(const QString& name, bool hurry);
    void look();
    void check(const QBluetoothDeviceInfo& device);
    void finished();

    QBluetoothDeviceDiscoveryAgent* m_agent = nullptr;
    QBluetoothDeviceInfo m_device;
    QString m_name;
    bool m_keepLooking = false;
    bool m_hurry = false;
    int m_looks = 0;
    QTimer m_nextLook;
};
