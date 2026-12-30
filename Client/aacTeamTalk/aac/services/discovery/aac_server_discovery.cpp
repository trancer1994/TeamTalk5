#include "aac_server_discovery.h"

#include <QNetworkInterface>
#include <QNetworkProxy>
#include <QRegularExpression>
#include <QSslSocket>

#include <algorithm>

AACServerDiscovery::AACServerDiscovery(QObject* parent)
    : QObject(parent)
{
    m_longest.setSingleShot(true);
    m_longest.setInterval(LongestMs);
    connect(&m_longest, &QTimer::timeout, this, &AACServerDiscovery::finish);
}

void AACServerDiscovery::startDiscovery()
{
    if (m_isScanning)
        return;
    m_found.clear();
    m_waiting = addressesNearby();
    setScanning(true);
    m_longest.start();
    lookFurther();
}

void AACServerDiscovery::scanAgain()
{
    stopDiscovery();
    startDiscovery();
}

void AACServerDiscovery::stopDiscovery()
{
    if (!m_isScanning)
        return;
    stopLooking();
    setScanning(false);
}

// This computer first, and then the ones around it. A big network is only searched near here.
QList<QHostAddress> AACServerDiscovery::addressesNearby()
{
    QList<QHostAddress> own;
    QList<QHostAddress> others;
    QList<quint32> networks;
    const auto interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface& interface : interfaces) {
        const auto flags = interface.flags();
        if (!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::IsRunning)
            || (flags & (QNetworkInterface::IsLoopBack | QNetworkInterface::IsPointToPoint)))
            continue;
        const auto entries = interface.addressEntries();
        for (const QNetworkAddressEntry& entry : entries) {
            const QHostAddress ip = entry.ip();
            if (ip.protocol() != QAbstractSocket::IPv4Protocol || !ip.isPrivateUse())
                continue;
            const int length = qBound(24, entry.prefixLength(), 32);
            const quint32 mask = 0xFFFFFFFFu << (32 - length);
            const quint32 here = ip.toIPv4Address();
            const quint32 network = here & mask;
            own << ip;
            if (networks.contains(network) || networks.size() >= MostNetworks)
                continue;
            networks << network;
            for (quint32 other = network + 1; other < (network | ~mask); ++other)
                if (other != here)
                    others << QHostAddress(other);
        }
    }
    if (own.isEmpty())
        own << QHostAddress(QHostAddress::LocalHost);
    return own + others;
}

void AACServerDiscovery::lookFurther()
{
    while (m_isScanning && m_looking < AtOnce && !m_waiting.isEmpty())
        look(m_waiting.takeFirst(), false);
    if (m_isScanning && m_looking == 0)
        finish();
}

void AACServerDiscovery::look(const QHostAddress& address, bool encrypted)
{
    ++m_looking;
    auto* socket = new QSslSocket(this);
    socket->setProxy(QNetworkProxy::NoProxy);
    // Only the name is read. The certificate matters when somebody connects.
    socket->setPeerVerifyMode(QSslSocket::VerifyNone);
    auto* giveUp = new QTimer(socket);
    giveUp->setSingleShot(true);

    const auto leave = [this, socket, giveUp, address](bool tryEncrypted) {
        giveUp->stop();
        giveUp->disconnect(this);
        socket->disconnect(this);
        socket->abort();
        socket->deleteLater();
        --m_looking;
        if (tryEncrypted)
            look(address, true);
        else
            lookFurther();
    };

    connect(giveUp, &QTimer::timeout, this, [socket, leave, encrypted]() {
        // Somebody is there but says nothing, so they may be waiting for encryption
        leave(!encrypted && socket->state() == QAbstractSocket::ConnectedState && QSslSocket::supportsSsl());
    });
    connect(socket, &QAbstractSocket::errorOccurred, this, [leave]() { leave(false); });
    connect(socket, &QIODevice::readyRead, this, [this, socket, leave, address, encrypted]() {
        if (!socket->canReadLine()) {
            if (socket->bytesAvailable() > 8192) // not a TeamTalk server
                leave(false);
            return;
        }
        QString name;
        if (readWelcome(socket->readLine(), &name)) {
            DiscoveredServer server;
            server.host = address.toString();
            server.port = Port;
            server.name = name.isEmpty() ? server.host : name;
            server.encrypted = encrypted;
            m_found << server;
        }
        leave(false);
    });
    if (!encrypted)
        connect(socket, &QAbstractSocket::connected, this, [giveUp]() { giveUp->start(WelcomeMs); });

    giveUp->start(encrypted ? EncryptedMs : ConnectMs);
    if (encrypted)
        socket->connectToHostEncrypted(address.toString(), Port);
    else
        socket->connectToHost(address, Port);
}

// teamtalk userid=1 servername="The name" ... protocol="5.15"
bool AACServerDiscovery::readWelcome(const QByteArray& line, QString* name)
{
    const QString text = QString::fromUtf8(line).trimmed();
    if (!text.startsWith(QLatin1String("teamtalk ")) || !text.contains(QLatin1String(" protocol=")))
        return false;

    static const QRegularExpression pattern(QStringLiteral(" servername=\"((?:[^\"\\\\]|\\\\.)*)\""));
    const QString written = pattern.match(text).captured(1);
    QString read;
    for (int i = 0; i < written.size(); ++i) {
        QChar c = written.at(i);
        if (c == QLatin1Char('\\') && i + 1 < written.size()) {
            c = written.at(++i);
            if (c == QLatin1Char('n') || c == QLatin1Char('r'))
                c = QLatin1Char(' ');
        }
        read += c;
    }
    *name = read.simplified();
    return true;
}

void AACServerDiscovery::finish()
{
    stopLooking();
    std::sort(m_found.begin(), m_found.end(), [](const DiscoveredServer& a, const DiscoveredServer& b) {
        return a.name.localeAwareCompare(b.name) < 0;
    });
    m_model.setServers(m_found);
    m_lastUpdated = QDateTime::currentDateTime();
    emit lastUpdatedChanged(m_lastUpdated);
    emit serversUpdated(m_found);
    setScanning(false);
}

void AACServerDiscovery::stopLooking()
{
    m_longest.stop();
    m_waiting.clear();
    const auto sockets = findChildren<QSslSocket*>(Qt::FindDirectChildrenOnly);
    for (QSslSocket* socket : sockets) {
        const auto timers = socket->findChildren<QTimer*>(Qt::FindDirectChildrenOnly);
        for (QTimer* timer : timers)
            timer->disconnect(this);
        socket->disconnect(this);
        socket->abort();
        socket->deleteLater();
    }
    m_looking = 0;
}

void AACServerDiscovery::setScanning(bool scanning)
{
    if (m_isScanning == scanning)
        return;
    m_isScanning = scanning;
    emit isScanningChanged(m_isScanning);
}
