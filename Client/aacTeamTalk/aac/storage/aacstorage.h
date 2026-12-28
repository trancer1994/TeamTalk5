#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QMap>
#include <QString>
#include <QJsonObject>

#include "aac/models/serverinfo.h"

class AACAccessibilityManager;

class AACStorage
{
public:
    AACStorage();

    // Helpers for AACAccessibilityManager
    int loadUserVolume(const QString& userId) const;
    void saveUserVolume(const QString& userId, int volume);
    void hydrate(AACAccessibilityManager& mgr);
    void persist(const AACAccessibilityManager& mgr);

    // Helpers for ServerService. Each list has a file of its own, because persist()
    // writes the whole of aac_state.json and would lose them.
    // Server passwords are kept, so only save a server that has accepted the login.
    // Channel passwords are never kept.
    bool loadPublicCache(QByteArray& xml, QDateTime& saved) const;
    void savePublicCache(const QByteArray& xml, const QDateTime& saved) const;
    QList<ServerInfo> loadPersonalServers() const;
    void savePersonalServers(const QList<ServerInfo>& servers) const;
    QList<ServerInfo> loadLatestHosts() const;
    void saveLatestHosts(const QList<ServerInfo>& hosts) const;

private:
    QMap<QString,int> m_userVolumes;
    QString storagePath() const;

    QJsonObject loadJson() const;
    void saveJson(const QJsonObject& obj) const;
};
