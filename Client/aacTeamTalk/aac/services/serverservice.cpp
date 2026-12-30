#include "serverservice.h"

#include "aac/backend/AACTeamTalk.h"

#include <QNetworkReply>
#include <QUrl>
#include <QFile>
#include <QDomDocument>
#include <QDir>
#include <QUrlQuery>
#include <QRegularExpression>

#include <utility>

static const QString TTFileRoot    = QStringLiteral("teamtalk");
static const QString TTFileVersion = QStringLiteral("5.0");

// Where the TeamTalk website answers questions about servers. It wants to know which
// app and version is asking, and nothing about the person. The systems have the names that the
// other TeamTalk apps give it.
static QUrl websiteAddress(const QString& question)
{
#if defined(Q_OS_WIN32)
    const QString system = QStringLiteral("Windows");
#elif defined(Q_OS_IOS) // iPads too
    const QString system = QStringLiteral("iOS");
#elif defined(Q_OS_DARWIN)
    const QString system = QStringLiteral("Mac");
#elif defined(Q_OS_ANDROID) // Qt also calls it Linux
    const QString system = QStringLiteral("Android");
#else
    const QString system = QStringLiteral("Linux");
#endif
    const QString version = QStringLiteral(TEAMTALK_VERSION);
    return QUrl(QStringLiteral("https://www.bearware.dk/teamtalk/tt5servers.php?client=")
                + AACTeamTalk::AppName
                + "&version=" + version.section('.', 0, 2)
                + "&dllversion=" + version
                + "&os=" + system
                + question);
}

// Numbers are compared one by one, because 5.10 is newer than 5.9.
// Where one version has fewer of them, only those are compared.
static bool versionIsAtLeast(const QString& version, const QString& wanted)
{
    const QStringList have = version.split('.');
    const QStringList want = wanted.split('.');
    for (int i = 0; i < have.size() && i < want.size(); ++i) {
        const int a = have.at(i).toInt();
        const int b = want.at(i).toInt();
        if (a != b)
            return a > b;
    }
    return true;
}

// A .tt file, which every TeamTalk app can open. parseServerElement() reads it.
static QByteArray ttFile(const QList<ServerInfo>& servers)
{
    QDomDocument doc(TTFileRoot);
    doc.appendChild(doc.createProcessingInstruction("xml", "version=\"1.0\" encoding=\"UTF-8\" "));

    const auto part = [&doc](QDomNode in, const QString& name) {
        return in.appendChild(doc.createElement(name)).toElement();
    };
    const auto write = [&](const QDomNode& in, const char* name, const QString& text) {
        part(in, name).appendChild(doc.createTextNode(text));
    };
    const auto yesNo = [](bool yes) {
        return yes ? QStringLiteral("true") : QStringLiteral("false");
    };

    QDomElement root = part(doc, TTFileRoot);
    root.setAttribute("version", TTFileVersion);

    for (const ServerInfo& s : servers) {
        const QDomElement host = part(root, "host");
        write(host, "name", s.name);
        write(host, "address", s.host);
        write(host, "tcpport", QString::number(s.tcpPort));
        write(host, "udpport", QString::number(s.udpPort));
        write(host, "encrypted", yesNo(s.encrypted));

        if (s.encrypted) {
            const QDomElement trusted = part(host, "trusted-certificate");
            write(trusted, "certificate-authority-pem", s.certificates.authority);
            write(trusted, "client-certificate-pem", s.certificates.client);
            write(trusted, "client-private-key-pem", s.certificates.clientKey);
            write(trusted, "verify-peer", yesNo(s.certificates.checkServer));
        }
        if (!s.username.isEmpty()) {
            const QDomElement auth = part(host, "auth");
            write(auth, "username", s.username);
            write(auth, "password", s.password);
            write(auth, "nickname", s.nickname);
            write(auth, "statusmsg", s.statusMessage);
        }
        if (!s.channel.isEmpty()) {
            const QDomElement join = part(host, "join");
            write(join, "channel", s.channel);
            write(join, "password", s.channelPassword);
            write(join, "join-last-channel", yesNo(false));
        }
        if (!s.nickname.isEmpty())
            write(part(host, "clientsetup"), "nickname", s.nickname);
    }
    return doc.toByteArray();
}

ServerService::ServerService(QObject* parent)
    : QObject(parent)
{
}

void ServerService::fetchPublicServers(bool useCache)
{
    // Try cache first
    if (useCache) {
        QByteArray xml;
        QDateTime ts;
        if (m_storage.loadPublicCache(xml, ts)) {
            // 5-minute cache window
            if (ts.secsTo(QDateTime::currentDateTimeUtc()) < 300) {
                auto parsed = parsePublicXML(xml);
                m_publicServers = parsed;
                emit publicServersUpdated(parsed);
                // still fall through to refresh if you want; here we don't
                return;
            }
        }
    }

    // Connected once, or every request after the first would be answered more than once
    if (!m_publicManager) {
        m_publicManager = new QNetworkAccessManager(this);
        connect(m_publicManager, &QNetworkAccessManager::finished,
                this, &ServerService::onPublicServersReply);
    }

    // The official servers, and those that other people have listed
    QNetworkRequest request(websiteAddress("&official=1&unofficial=1"));
    m_publicManager->get(request);
}

void ServerService::onPublicServersReply(QNetworkReply* reply)
{
    if (reply->error() != QNetworkReply::NoError) {
        reply->deleteLater();
        return;
    }

    QByteArray data = reply->readAll();
    reply->deleteLater();

    // Cache it
    m_storage.savePublicCache(data, QDateTime::currentDateTimeUtc());

    auto parsed = parsePublicXML(data);
    m_publicServers = parsed;
    emit publicServersUpdated(parsed);
}

QList<ServerInfo> ServerService::parsePublicXML(const QByteArray& data) const
{
    QList<ServerInfo> result;

    QDomDocument doc("servers");
    if (!doc.setContent(data))
        return result;

    QDomElement root(doc.documentElement());
    QDomElement element = root.firstChildElement();
    while (!element.isNull()) {
        ServerInfo info;
        if (parseServerElement(element, info)) {
            info.source = ServerSource::Public;
            info.lastSeen = QDateTime::currentDateTimeUtc();
            info.updateId();
            result.append(info);
        }
        element = element.nextSiblingElement();
    }
    return result;
}

bool ServerService::parseServerElement(const QDomElement& host, ServerInfo& out) const
{
    const auto text = [](const QDomElement& in, const char* name) {
        return in.firstChildElement(QLatin1String(name)).text();
    };

    out.name    = text(host, "name");
    out.host    = text(host, "address").trimmed();
    out.tcpPort = text(host, "tcpport").toInt();
    out.udpPort = text(host, "udpport").toInt();
    const QString encrypted = text(host, "encrypted").toLower();
    out.encrypted = encrypted == QLatin1String("true") || encrypted == QLatin1String("1");
    out.joinCode  = text(host, "joincode");

    const QDomElement trusted = host.firstChildElement("trusted-certificate");
    out.certificates = {text(trusted, "certificate-authority-pem"), text(trusted, "client-certificate-pem"),
                        text(trusted, "client-private-key-pem"),
                        text(trusted, "verify-peer") == QLatin1String("true")};

    const QDomElement auth = host.firstChildElement("auth");
    out.username      = text(auth, "username");
    out.password      = text(auth, "password");
    out.nickname      = text(auth, "nickname");
    out.statusMessage = text(auth, "statusmsg");

    const QDomElement join = host.firstChildElement("join");
    out.channel         = text(join, "channel");
    out.channelPassword = text(join, "password");

    // Files from other TeamTalk apps have the nickname here
    const QString nickname = text(host.firstChildElement("clientsetup"), "nickname");
    if (!nickname.isEmpty())
        out.nickname = nickname;

    // Only in the lists from the TeamTalk website
    const QDomElement stats = host.firstChildElement("stats");
    out.userCount  = text(stats, "user-count").toInt();
    out.country    = text(stats, "country");
    out.motd       = text(stats, "motd");
    out.serverName = text(stats, "servername");

    out.updateId();
    return out.isValid();
}

void ServerService::resolveJoinCode(const QString& code)
{
    if (!m_joinManager) {
        m_joinManager = new QNetworkAccessManager(this);
        connect(m_joinManager, &QNetworkAccessManager::finished,
                this, &ServerService::onJoinCodeReply);
    }

    QString trimmed = code.trimmed();
    if (trimmed.isEmpty()) {
        emit joinCodeFailed(tr("Join code is empty"));
        return;
    }

    QNetworkRequest request(websiteAddress(
        "&action=joincode&joincode=" + QString::fromUtf8(QUrl::toPercentEncoding(trimmed))));
    m_joinManager->get(request);
}

void ServerService::onJoinCodeReply(QNetworkReply* reply)
{
    if (reply->error() != QNetworkReply::NoError) {
        emit joinCodeFailed(tr("Failed to get server information."));
        reply->deleteLater();
        return;
    }

    QByteArray data = reply->readAll();
    reply->deleteLater();

    QDomDocument doc("joincode");
    if (!doc.setContent(data)) {
        emit joinCodeFailed(tr("Invalid server response."));
        return;
    }

    QDomElement root(doc.documentElement());
    QDomElement element = root.firstChildElement();
    if (!element.isNull()) {
        ServerInfo info;
        if (parseServerElement(element, info)) {
            info.source = ServerSource::JoinCode;
            info.lastSeen = QDateTime::currentDateTimeUtc();
            info.updateId();
            emit joinCodeResolved(info);
            return;
        }
    }

    emit joinCodeFailed(tr("Join code incorrect"));
}

ServerInfo ServerService::parseDeepLink(const QString& urlStr) const
{
    ServerInfo info;
    // Some systems take slashes out, or put one in
    static const QRegularExpression start(QStringLiteral("\\Att:/+"), QRegularExpression::CaseInsensitiveOption);
    const QString link = urlStr.trimmed().replace(start, QStringLiteral("tt://"));

    if (link.startsWith(QLatin1String("tt://"))) {
        // Not as a QUrl, because the address can be a name that is not allowed in one
        const QString rest = link.mid(5);
        const qsizetype end = rest.indexOf(QRegularExpression(QStringLiteral("[/?]")));
        const qsizetype question = rest.indexOf(QLatin1Char('?'));
        info.host = rest.left(end).trimmed();
        const QUrlQuery query(question < 0 ? QString() : rest.mid(question + 1));
        const auto value = [&query](const char* name) {
            return query.queryItemValue(QLatin1String(name), QUrl::FullyDecoded);
        };
        const auto port = [&value](const char* name, int usual) {
            const QString text = value(name);
            const int number = text.toInt();
            return text.isEmpty() ? usual : number > 0 && number <= 65535 ? number : 0;
        };
        info.tcpPort         = port("tcpport", 10333);
        info.udpPort         = port("udpport", 10333);
        info.username        = value("username");
        info.password        = value("password");
        info.nickname        = value("nickname");
        info.channel         = value("channel");
        info.channelPassword = value("chanpasswd");
        const QString encrypted = value("encrypted");
        info.encrypted = encrypted == QLatin1String("1")
            || encrypted.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0;

        info.source   = ServerSource::DeepLink;
        info.lastSeen = QDateTime::currentDateTimeUtc();
        info.updateId();
        return info;
    }

    QUrl url(link);
    if (!url.isValid())
        return info;

    if (url.scheme().toLower() != QLatin1String("teamtalk"))
        return info;

    if (url.host().toLower() != QLatin1String("join"))
        return info;

    // Fully decoded, or a password with a percent sign in it would be wrong
    const QUrlQuery query(url);
    const auto value = [&query](const char* name) {
        return query.queryItemValue(QLatin1String(name), QUrl::FullyDecoded);
    };
    info.host          = value("host");
    info.tcpPort       = value("tcp").toInt();
    info.udpPort       = value("udp").toInt();
    info.username      = value("user");
    info.password      = value("pass");
    info.nickname      = value("nick");
    info.statusMessage = value("status");
    info.channel       = value("chan");
    info.channelPassword = value("chanpass");
    info.encrypted     = (value("enc") == QLatin1String("1"));

    info.source  = ServerSource::DeepLink;
    info.lastSeen = QDateTime::currentDateTimeUtc();
    info.updateId();
    return info;
}

QString ServerService::toDeepLink(const ServerInfo& info)
{
    // Not with QUrl, because the address can be a name that is not allowed in one
    QString link = QStringLiteral("tt://%1?tcpport=%2&udpport=%3")
        .arg(info.host).arg(info.tcpPort).arg(info.udpPort);
    const auto add = [&link](const char* name, const QString& value) {
        if (!value.isEmpty())
            link += QLatin1Char('&') + QLatin1String(name) + QLatin1Char('=')
                + QString::fromLatin1(QUrl::toPercentEncoding(value));
    };
    if (info.encrypted)
        add("encrypted", QStringLiteral("true"));
    add("username", info.username);
    if (!info.username.isEmpty())
        add("password", info.password);
    add("channel", info.channel);
    return link;
}

ServerInfo ServerService::resolveQRPayload(const QString& payload)
{
    // Strategy:
    // 1) Try deep link
    // 2) Otherwise treat as join code (caller can call resolveJoinCode)
    ServerInfo info = parseDeepLink(payload);
    if (info.isValid())
        return info;

    // Not a link. The app asks looksLikeJoinCode() before it looks it up.
    return ServerInfo{};
}

bool ServerService::looksLikeJoinCode(const QString& payload)
{
    static const QRegularExpression pattern(QStringLiteral("\\A[A-Za-z0-9_-]{4,64}\\z"));
    return pattern.match(payload.trimmed()).hasMatch();
}

QList<ServerInfo> ServerService::importTTFile(const QString& path, QString& problem)
{
    QList<ServerInfo> result;

    QFile ttfile(QDir::fromNativeSeparators(path));
    if (!ttfile.open(QFile::ReadOnly)) {
        problem = tr("That file could not be read.");
        return result;
    }

    // Far bigger than any of these files, so that a wrong one cannot fill the memory
    static constexpr qint64 BiggestFile = 1024 * 1024;
    const QByteArray data = ttfile.read(BiggestFile + 1);
    QDomDocument doc;
    if (data.size() > BiggestFile || !doc.setContent(data) || doc.documentElement().tagName() != TTFileRoot) {
        problem = tr("That is not a TeamTalk server file.");
        return result;
    }

    const QDomElement rootElement = doc.documentElement();
    if (!versionIsAtLeast(rootElement.attribute("version"), TTFileVersion)) {
        problem = tr("That file is for an older version of TeamTalk, and cannot be used.");
        return result;
    }

    QDomElement hostElement = rootElement.firstChildElement("host");
    while (!hostElement.isNull()) {
        ServerInfo info;
        if (parseServerElement(hostElement, info)) {
            info.source = ServerSource::ImportedTT;
            info.lastSeen = QDateTime::currentDateTimeUtc();
            info.updateId();
            result.append(info);
        }
        hostElement = hostElement.nextSiblingElement("host");
    }

    if (result.isEmpty())
        problem = tr("There is no complete server in that file.");
    return result;
}

bool ServerService::exportTTFileSingle(const QString& path, const QList<ServerInfo>& servers)
{
    if (servers.isEmpty())
        return false;

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;

    file.write(ttFile(servers));
    file.close();
    return true;
}

bool ServerService::exportTTFileMultiple(const QString& dir, const QList<ServerInfo>& servers)
{
    if (servers.isEmpty())
        return false;

    QDir d(dir);
    if (!d.exists())
        return false;

    for (const auto& info : servers) {
        QString safeName = info.name;
        if (safeName.isEmpty())
            safeName = QStringLiteral("Server");
        safeName.replace(QRegularExpression("[^A-Za-z0-9_-]"), "_");

        QString filePath = d.filePath(safeName + QStringLiteral(".tt"));
        QFile file(filePath);
        if (!file.open(QIODevice::WriteOnly))
            continue;
        file.write(ttFile({info}));
        file.close();
    }
    return true;
}

QList<ServerInfo> ServerService::mergeServerLists(const QList<ServerInfo>& a,
                                                  const QList<ServerInfo>& b) const
{
    QMap<QString, ServerInfo> map;
    for (const auto& s : a)
        map.insert(s.id, s);
    for (const auto& s : b)
        map.insert(s.id, s); // b overwrites a on conflict
    return map.values();
}

QList<ServerInfo> ServerService::loadPersonalServers() const
{
    return m_storage.loadPersonalServers();
}

void ServerService::savePersonalServers(const QList<ServerInfo>& servers)
{
    m_storage.savePersonalServers(servers);
}

QList<ServerInfo> ServerService::loadLatestHosts() const
{
    return m_storage.loadLatestHosts();
}

void ServerService::saveLatestHosts(const QList<ServerInfo>& hosts)
{
    m_storage.saveLatestHosts(hosts);
}

static bool isSameServer(const ServerInfo& server, const QString& host, int tcpPort)
{
    return server.tcpPort == tcpPort && server.host.compare(host, Qt::CaseInsensitive) == 0;
}

void ServerService::rememberServer(ServerInfo server)
{
    if (!server.isValid())
        return;
    server.source = ServerSource::Latest;
    server.lastSeen = QDateTime::currentDateTimeUtc();
    server.updateId();

    QList<ServerInfo> latest = loadLatestHosts();
    for (int i = int(latest.size()) - 1; i >= 0; --i) {
        const ServerInfo& old = latest.at(i);
        if (!isSameServer(old, server.host, server.tcpPort))
            continue;
        if (server.name.isEmpty())
            server.name = old.name;
        if (old.username == server.username)
            latest.removeAt(i);
    }
    latest.prepend(server);
    saveLatestHosts(latest);
}

QList<ServerInfo> ServerService::loginsFor(const QString& host, int tcpPort) const
{
    QList<ServerInfo> logins;
    for (const ServerInfo& saved : loadLatestHosts())
        if (isSameServer(saved, host, tcpPort))
            logins << saved;
    return logins;
}

void ServerService::forgetServer(const QString& host, int tcpPort, const QString& username)
{
    QList<ServerInfo> latest = loadLatestHosts();
    for (int i = 0; i < latest.size(); ++i) {
        if (!isSameServer(latest.at(i), host, tcpPort) || latest.at(i).username != username)
            continue;
        m_forgotten = latest.takeAt(i);
        m_forgottenAt = i;
        saveLatestHosts(latest);
        return;
    }
}

void ServerService::restoreServer()
{
    const ServerInfo server = std::exchange(m_forgotten, ServerInfo());
    if (!server.isValid())
        return;
    QList<ServerInfo> latest = loadLatestHosts();
    for (const ServerInfo& other : std::as_const(latest)) {
        if (isSameServer(other, server.host, server.tcpPort) && other.username == server.username)
            return; // they have logged in to it again since
    }
    latest.insert(qMin(m_forgottenAt, int(latest.size())), server);
    saveLatestHosts(latest);
}
