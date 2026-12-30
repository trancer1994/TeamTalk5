#pragma once

#include <QDateTime>
#include <QHostAddress>
#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVector>

#include "aac_server_discovery_model.h"

// Finds TeamTalk servers on the person's own network.
//
// A TeamTalk server does not announce itself, but it says its name as soon as something connects,
// before any login. So this connects to TeamTalk's usual port on each address nearby, reads the
// name and leaves again. Nothing is sent. It only looks when somebody asks, and only at private
// addresses, never the internet.
class AACServerDiscovery : public QObject
{
    Q_OBJECT

public:
    explicit AACServerDiscovery(QObject* parent = nullptr);

    AACServerDiscoveryModel* model() { return &m_model; }

    void startDiscovery();
    void scanAgain();
    void stopDiscovery(); // tells nobody what was found

    bool isScanning() const { return m_isScanning; }
    QDateTime lastUpdated() const { return m_lastUpdated; }

    // The name in a server's first line. False if it is not from a TeamTalk server.
    static bool readWelcome(const QByteArray& line, QString* name);

signals:
    // Once for each search, when the list is complete
    void serversUpdated(const QVector<DiscoveredServer>& servers);

    void isScanningChanged(bool scanning);
    void lastUpdatedChanged(const QDateTime& dt);

private:
    static constexpr quint16 Port = 10333;
    static constexpr int AtOnce = 100;
    static constexpr int MostNetworks = 3;
    static constexpr int ConnectMs = 1200;  // most addresses have nobody there
    static constexpr int WelcomeMs = 800;   // an encrypted server waits for us instead
    static constexpr int EncryptedMs = 3000;
    static constexpr int LongestMs = 16000; // the screen stops waiting after 20 seconds

    static QList<QHostAddress> addressesNearby();
    void lookFurther();
    void look(const QHostAddress& address, bool encrypted);
    void finish();
    void stopLooking();
    void setScanning(bool scanning);

    AACServerDiscoveryModel m_model;
    bool m_isScanning = false;
    QDateTime m_lastUpdated;

    QList<QHostAddress> m_waiting;
    int m_looking = 0;
    QTimer m_longest;
    QVector<DiscoveredServer> m_found;
};
