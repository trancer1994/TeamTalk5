#pragma once

#include <QObject>
#include <QList>
#include <QByteArray>
#include <QNetworkAccessManager>
#include <QDomElement>
#include "aac/models/serverinfo.h"
#include "aac/storage/aacstorage.h"

class ServerService : public QObject
{
    Q_OBJECT
public:
    explicit ServerService(QObject* parent = nullptr);

    // Public server list
    void fetchPublicServers(bool useCache = true);

    // Join codes
    void resolveJoinCode(const QString& code);

    // Links. tt://address?tcpport=... is what the other TeamTalk apps make, and
    // teamtalk://join?host=... works too.
    ServerInfo parseDeepLink(const QString& url) const;
    // A tt:// link, which every TeamTalk app can open. The login goes in it if there is one.
    // A channel password never does.
    static QString toDeepLink(const ServerInfo& info);

    // QR payloads (we treat them as either join code or deep link)
    ServerInfo resolveQRPayload(const QString& payload);
    // Join codes are looked up on the TeamTalk website, so nothing else that is in a QR code
    // may be taken for one: no web address, no Wi-Fi password and no text.
    static bool looksLikeJoinCode(const QString& payload);

    // .tt import/export
    // Empty if there is no server in it, and then problem says why
    QList<ServerInfo> importTTFile(const QString& path, QString& problem);
    bool exportTTFileSingle(const QString& path, const QList<ServerInfo>& servers);
    bool exportTTFileMultiple(const QString& dir, const QList<ServerInfo>& servers);

    // Personal servers
    QList<ServerInfo> loadPersonalServers() const;
    void savePersonalServers(const QList<ServerInfo>& servers);

    // Latest hosts
    QList<ServerInfo> loadLatestHosts() const;
    void saveLatestHosts(const QList<ServerInfo>& hosts);
    // Puts a server that has just let the person in at the top of the latest ones. Each username
    // has a place of its own, so a login from a link never takes the place of theirs.
    void rememberServer(ServerInfo server);
    // Every login that is saved for a server, the last one used first
    QList<ServerInfo> loginsFor(const QString& host, int tcpPort) const;
    // Takes a server and its login out of the latest ones
    void forgetServer(const QString& host, int tcpPort, const QString& username);
    // Puts back the last one that was taken out, where it was
    void restoreServer();

signals:
    void publicServersUpdated(const QList<ServerInfo>& servers);
    void joinCodeResolved(const ServerInfo& server);
    void joinCodeFailed(const QString& reason);

private slots:
    void onPublicServersReply(QNetworkReply* reply);
    void onJoinCodeReply(QNetworkReply* reply);

private:
    AACStorage m_storage;
    QNetworkAccessManager* m_publicManager = nullptr;
    QNetworkAccessManager* m_joinManager   = nullptr;

    QList<ServerInfo> m_publicServers;
    ServerInfo m_forgotten; // only until the app closes
    int m_forgottenAt = 0;

    bool parseServerElement(const QDomElement& host, ServerInfo& out) const;
    QList<ServerInfo> parsePublicXML(const QByteArray& data) const;

    QList<ServerInfo> mergeServerLists(const QList<ServerInfo>& a,
                                       const QList<ServerInfo>& b) const;
};
