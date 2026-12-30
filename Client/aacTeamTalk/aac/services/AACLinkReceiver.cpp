#include "AACLinkReceiver.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QFileOpenEvent>
#include <QLocalServer>
#include <QLocalSocket>
#include <QSettings>
#include <QUrl>

#ifdef Q_OS_WIN
#include <windows.h>
#include <shlobj.h>
#endif

namespace {

constexpr int AnswerMs = 3000;
constexpr qint64 LongestLink = 16 * 1024; // far longer than any link, so nobody can fill the memory

bool isLink(const QString& text)
{
    return text.startsWith(QLatin1String("tt:"), Qt::CaseInsensitive);
}

// Everybody who uses the computer has their own
QString meetingPlace()
{
    const QByteArray person = QCryptographicHash::hash(QDir::homePath().toUtf8(), QCryptographicHash::Sha256);
    return QStringLiteral("TeamTalkAAC-links-") + QString::fromLatin1(person.toHex().left(16));
}

} // namespace

AACLinkReceiver::AACLinkReceiver(QObject* parent)
    : QObject(parent)
{
}

bool AACLinkReceiver::isFile(const QString& link)
{
    return !isLink(link) && !link.startsWith(QLatin1Char('-')) && !link.contains(QLatin1Char('\n'))
        && link.endsWith(QLatin1String(".tt"), Qt::CaseInsensitive);
}

QString AACLinkReceiver::linkIn(const QStringList& arguments)
{
    for (const QString& argument : arguments.mid(1)) {
        if (isLink(argument))
            return argument;
        if (isFile(argument)) // the window that opens it can have another folder as its own
            return QFileInfo(argument).absoluteFilePath();
    }
    return QString();
}

bool AACLinkReceiver::giveToOpenApp(const QString& link)
{
    QLocalSocket socket;
    socket.connectToServer(meetingPlace());
    if (!socket.waitForConnected(AnswerMs))
        return false;

#ifdef Q_OS_WIN
    // Windows only lets the program that was just started bring a window to the front
    AllowSetForegroundWindow(ASFW_ANY);
#endif
    socket.write(link.toUtf8() + '\n');
    // Without an answer the other one is stuck, and this one opens instead
    return socket.waitForReadyRead(AnswerMs) && socket.read(1) == "1";
}

void AACLinkReceiver::start()
{
#if defined(Q_OS_IOS) || defined(Q_OS_ANDROID)
    // There is only ever one copy of the app here
    QDesktopServices::setUrlHandler(QStringLiteral("tt"), this, "openUrl");
#else
    qApp->installEventFilter(this);

    // If another copy is open already, that one gets the links
    QLocalSocket other;
    other.connectToServer(meetingPlace());
    if (other.waitForConnected(500))
        return;

    QLocalServer::removeServer(meetingPlace()); // left behind by a crash
    m_server = new QLocalServer(this);
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    connect(m_server, &QLocalServer::newConnection, this, &AACLinkReceiver::receive);
    m_server->listen(meetingPlace());
#endif
}

void AACLinkReceiver::receive()
{
    while (QLocalSocket* socket = m_server->nextPendingConnection()) {
        connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
        const auto read = [this, socket]() {
            if (!socket->canReadLine()) {
                if (socket->bytesAvailable() > LongestLink)
                    socket->abort();
                return;
            }
            const QString link = QString::fromUtf8(socket->readLine(LongestLink)).trimmed();
            // The other one hangs up. On Windows, doing it here could throw the answer away.
            socket->write("1");
            socket->flush();
            if (isLink(link) || isFile(link))
                emit linkOpened(link);
        };
        connect(socket, &QLocalSocket::readyRead, this, read);
        read(); // it may be here already
    }
}

bool AACLinkReceiver::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::FileOpen) {
        const QUrl url = static_cast<QFileOpenEvent*>(event)->url();
        if (isLink(url.scheme() + QLatin1Char(':'))) {
            openUrl(url);
            return true;
        }
        if (url.isLocalFile() && isFile(url.toLocalFile())) {
            emit linkOpened(url.toLocalFile());
            return true;
        }
    }
    return QObject::eventFilter(watched, event);
}

void AACLinkReceiver::openUrl(const QUrl& url)
{
    emit linkOpened(url.toString(QUrl::FullyEncoded));
}

void AACLinkReceiver::offerToWindows()
{
#ifdef Q_OS_WIN
    const QString app = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    const QString user = QStringLiteral("HKEY_CURRENT_USER\\Software\\");
    bool changed = false;
    const auto put = [&](const QString& key, const QString& name, const QString& value) {
        QSettings settings(user + key, QSettings::NativeFormat);
        if (settings.contains(name) && settings.value(name).toString() == value)
            return;
        settings.setValue(name, value);
        changed = true;
    };
    const QString usual = QStringLiteral("Default"); // the value of the key itself

    // How to open a link, and a file
    const QString linkKind = QStringLiteral("Classes\\TeamTalkAAC.Link");
    const QString fileKind = QStringLiteral("Classes\\TeamTalkAAC.File");
    put(linkKind, usual, QStringLiteral("TeamTalk link"));
    put(linkKind, QStringLiteral("URL Protocol"), QString());
    put(fileKind, usual, QStringLiteral("TeamTalk server file"));
    for (const QString& kind : {linkKind, fileKind}) {
        put(kind + QStringLiteral("\\DefaultIcon"), usual, QStringLiteral("\"%1\"").arg(app));
        put(kind + QStringLiteral("\\shell\\open\\command"), usual,
            QStringLiteral("\"%1\" \"%2\"").arg(app, QStringLiteral("%1")));
    }

    // What the list of apps in Windows Settings says. The tt and .tt keys themselves are left
    // alone, because those are the ones the other TeamTalk uses.
    const QString about = QStringLiteral("TeamTalkAAC\\Capabilities");
    put(about, QStringLiteral("ApplicationName"), QStringLiteral("TeamTalk AAC"));
    put(about, QStringLiteral("ApplicationDescription"),
        tr("TeamTalk for everybody, with or without speech"));
    put(about + QStringLiteral("\\URLAssociations"), QStringLiteral("tt"), QStringLiteral("TeamTalkAAC.Link"));
    put(about + QStringLiteral("\\FileAssociations"), QStringLiteral(".tt"), QStringLiteral("TeamTalkAAC.File"));
    put(QStringLiteral("RegisteredApplications"), QStringLiteral("TeamTalk AAC"),
        QStringLiteral("Software\\TeamTalkAAC\\Capabilities"));

    if (changed)
        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
#endif
}
