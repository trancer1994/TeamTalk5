#include "aacstorage.h"

#include <QDir>
#include <QStandardPaths>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include "AACFramework.h"

AACStorage::AACStorage() = default;

QString AACStorage::storagePath() const
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return dir + "/aac_state.json";
}

QJsonObject AACStorage::loadJson() const
{
    QFile f(storagePath());
    if (!f.exists())
        return QJsonObject();

    if (!f.open(QIODevice::ReadOnly))
        return QJsonObject();

    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject())
        return QJsonObject();

    return doc.object();
}

void AACStorage::saveJson(const QJsonObject& obj) const
{
    QFile f(storagePath());
    if (!f.open(QIODevice::WriteOnly))
        return;

    f.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
}

int AACStorage::loadUserVolume(const QString& userId) const
{
    auto it = m_userVolumes.constFind(userId);
    if (it == m_userVolumes.constEnd())
        return -1;
    return it.value();
}

void AACStorage::saveUserVolume(const QString& userId, int volume)
{
    m_userVolumes[userId] = volume;
}

// =====================================================
//  Servers
// =====================================================

static const QString PublicFile   = QStringLiteral("public_servers.json");
static const QString PersonalFile = QStringLiteral("personal_servers.json");
static const QString LatestFile   = QStringLiteral("latest_servers.json");

static QJsonObject readServerFile(const QString& name)
{
    QFile f(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + '/' + name);
    if (!f.open(QIODevice::ReadOnly))
        return QJsonObject();
    return QJsonDocument::fromJson(f.readAll()).object();
}

// The old file stays until the new one is complete, so a list is never half saved
static void writeServerFile(const QString& name, const QJsonObject& root)
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    QSaveFile f(dir + '/' + name);
    if (!f.open(QIODevice::WriteOnly)) {
        qWarning("Could not save %s", qPrintable(name));
        return;
    }
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner); // it can hold passwords
    f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!f.commit())
        qWarning("Could not save %s", qPrintable(name));
}

static void writeServers(const QString& name, const QList<ServerInfo>& servers)
{
    QJsonArray list;
    for (const ServerInfo& s : servers) {
        if (!s.isValid())
            continue;
        QJsonObject o;
        o["name"]          = s.name;
        o["host"]          = s.host;
        o["tcpPort"]       = s.tcpPort;
        o["udpPort"]       = s.udpPort;
        o["encrypted"]     = s.encrypted;
        if (!s.certificates.isEmpty()) {
            o["certificates"] = QJsonObject{
                {"authority", s.certificates.authority},
                {"client", s.certificates.client},
                {"clientKey", s.certificates.clientKey},
                {"checkServer", s.certificates.checkServer}
            };
        }
        o["username"]      = s.username;
        o["password"]      = s.password;
        o["nickname"]      = s.nickname;
        o["statusMessage"] = s.statusMessage;
        o["channel"]       = s.channel; // without its password
        o["joinCode"]      = s.joinCode;
        o["country"]       = s.country;
        o["motd"]          = s.motd;
        o["serverName"]    = s.serverName;
        o["lastSeen"]      = s.lastSeen.toUTC().toString(Qt::ISODateWithMs);
        list.append(o);
    }
    writeServerFile(name, QJsonObject{{"servers", list}});
}

static QList<ServerInfo> readServers(const QString& name, ServerSource source)
{
    QList<ServerInfo> servers;
    const QJsonArray list = readServerFile(name)["servers"].toArray();
    for (const QJsonValue& value : list) {
        const QJsonObject o = value.toObject();
        ServerInfo s;
        s.name          = o["name"].toString();
        s.host          = o["host"].toString();
        s.tcpPort       = o["tcpPort"].toInt(s.tcpPort);
        s.udpPort       = o["udpPort"].toInt(s.udpPort);
        s.encrypted     = o["encrypted"].toBool();
        const QJsonObject certificates = o["certificates"].toObject();
        s.certificates = {certificates["authority"].toString(), certificates["client"].toString(),
                          certificates["clientKey"].toString(), certificates["checkServer"].toBool()};
        s.username      = o["username"].toString();
        s.password      = o["password"].toString();
        s.nickname      = o["nickname"].toString();
        s.statusMessage = o["statusMessage"].toString();
        s.channel       = o["channel"].toString();
        s.joinCode      = o["joinCode"].toString();
        s.country       = o["country"].toString();
        s.motd          = o["motd"].toString();
        s.serverName    = o["serverName"].toString();
        s.lastSeen      = QDateTime::fromString(o["lastSeen"].toString(), Qt::ISODateWithMs);
        s.source        = source;
        s.updateId();
        if (s.isValid())
            servers.append(s);
    }
    return servers;
}

bool AACStorage::loadPublicCache(QByteArray& xml, QDateTime& saved) const
{
    const QJsonObject o = readServerFile(PublicFile);
    const QByteArray data = QByteArray::fromBase64(o["xml"].toString().toLatin1());
    const QDateTime when = QDateTime::fromString(o["saved"].toString(), Qt::ISODateWithMs);
    // If the clock has been put back, the list would look new for far too long
    if (data.isEmpty() || !when.isValid() || when > QDateTime::currentDateTimeUtc())
        return false;
    xml = data;
    saved = when;
    return true;
}

void AACStorage::savePublicCache(const QByteArray& xml, const QDateTime& saved) const
{
    writeServerFile(PublicFile, QJsonObject{
        {"saved", saved.toUTC().toString(Qt::ISODateWithMs)},
        {"xml", QString::fromLatin1(xml.toBase64())} // exactly as it came
    });
}

QList<ServerInfo> AACStorage::loadPersonalServers() const
{
    return readServers(PersonalFile, ServerSource::Local);
}

void AACStorage::savePersonalServers(const QList<ServerInfo>& servers) const
{
    writeServers(PersonalFile, servers);
}

QList<ServerInfo> AACStorage::loadLatestHosts() const
{
    return readServers(LatestFile, ServerSource::Latest);
}

void AACStorage::saveLatestHosts(const QList<ServerInfo>& hosts) const
{
    writeServers(LatestFile, hosts);
}

void AACStorage::hydrate(AACAccessibilityManager& mgr)
{
    const QJsonObject root = loadJson();
    if (root.isEmpty())
        return;

    if (root.contains("activeCategory"))
        mgr.setActiveCategory(root["activeCategory"].toString());

    if (root.contains("profile"))
        mgr.setProfile(static_cast<AACProfile>(root["profile"].toInt()));

    if (root.contains("predictionEnabled"))
        mgr.setPredictionEnabled(root["predictionEnabled"].toBool());

    if (root.contains("modes")) {
        AACModeFlags m = mgr.modes(); // keep the modes that are not in this file
        const QJsonObject o = root["modes"].toObject();
        m.largeTargets    = o["largeTargets"].toBool();
        m.dwell           = o["dwell"].toBool();
        m.scanning        = o["scanning"].toBool();
        m.auditoryFeedback= o["auditoryFeedback"].toBool(m.auditoryFeedback);
        m.hapticFeedback  = o["hapticFeedback"].toBool();
        m.vibrateOnScanStep = o["vibrateOnScanStep"].toBool(m.vibrateOnScanStep);
        m.earconVolume    = o["earconVolume"].toInt(m.earconVolume);
        m.earconPitch     = o["earconPitch"].toInt(m.earconPitch);
        m.deepWells       = o["deepWells"].toBool();
        m.oneHandLayout   = o["oneHandLayout"].toBool();
        m.oneHandSide     = qBound(0, o["oneHandSide"].toInt(m.oneHandSide), AACModeFlags::OneHandRight);
        m.ultraMinimal    = o["ultraMinimal"].toBool();
        m.predictiveStrip = o["predictiveStrip"].toBool();
        m.keyboardLanguage = o["keyboardLanguage"].toString(m.keyboardLanguage);
        mgr.setModes(m);
    }

    if (root.contains("speechConfig")) {
        AACSpeechConfig c = mgr.speechConfig(); // speak as you type is kept with the profile
        const QJsonObject o = root["speechConfig"].toObject();
        c.voiceName          = o["voiceName"].toString();
        c.outputDevice       = o["outputDevice"].toString();
        // What is missing stays as it is, so that nobody is left without a voice
        c.rate               = o["rate"].toDouble(c.rate);
        c.pitch              = o["pitch"].toDouble(c.pitch);
        c.volume             = o["volume"].toDouble(c.volume);
        c.echoOnSend         = o["echoOnSend"].toBool(c.echoOnSend);
        c.highIntelligible   = o["highIntelligible"].toBool();
        c.lowIntensity       = o["lowIntensity"].toBool();
        mgr.setSpeechConfig(c);
    }

if (root.contains("userVolumes")) {
    const QJsonObject o = root["userVolumes"].toObject();
    m_userVolumes.clear();
    for (auto it = o.begin(); it != o.end(); ++it) {
        m_userVolumes.insert(it.key(), it.value().toInt());
    }

    // Push into AACAccessibilityManager
    for (auto it = m_userVolumes.begin(); it != m_userVolumes.end(); ++it) {
        mgr.setUserVolume(it.key(), it.value());
    }
}
}

void AACStorage::persist(const AACAccessibilityManager& mgr)
{
    QJsonObject root;

    root["activeCategory"]    = mgr.activeCategory();
    root["profile"]           = static_cast<int>(mgr.profile());
    root["predictionEnabled"] = mgr.predictionEnabled();

{
    QJsonObject o;
    const QMap<QString,int> vols = mgr.allUserVolumes();
    for (auto it = vols.begin(); it != vols.end(); ++it) {
        o[it.key()] = it.value();
    }
    root["userVolumes"] = o;
}
    {
        const AACModeFlags m = mgr.modes();
        QJsonObject o;
        o["largeTargets"]     = m.largeTargets;
        o["dwell"]            = m.dwell;
        o["scanning"]         = m.scanning;
        o["auditoryFeedback"] = m.auditoryFeedback;
        o["earconVolume"] = m.earconVolume;
        o["earconPitch"] = m.earconPitch;
        o["hapticFeedback"]   = m.hapticFeedback;
        o["vibrateOnScanStep"] = m.vibrateOnScanStep;
        o["deepWells"]        = m.deepWells;
        o["oneHandLayout"]    = m.oneHandLayout;
        o["oneHandSide"]      = m.oneHandSide;
        o["ultraMinimal"]     = m.ultraMinimal;
        o["predictiveStrip"]  = m.predictiveStrip;
        o["keyboardLanguage"] = m.keyboardLanguage;
        root["modes"] = o;
    }

    {
        const AACSpeechConfig c = mgr.speechConfig();
        QJsonObject o;
        o["voiceName"]          = c.voiceName;
        o["outputDevice"]       = c.outputDevice;
        o["rate"]               = c.rate;
        o["pitch"]              = c.pitch;
        o["volume"]             = c.volume;
        o["echoOnSend"]         = c.echoOnSend;
        o["highIntelligible"]   = c.highIntelligible;
        o["lowIntensity"]       = c.lowIntensity;
        root["speechConfig"] = o;
    }

    saveJson(root);
}
