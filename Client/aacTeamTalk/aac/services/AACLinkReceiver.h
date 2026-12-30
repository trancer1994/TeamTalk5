#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

class QLocalServer;
class QUrl;

// Links to TeamTalk servers, tt://..., that the person opens in another program, such as a web
// browser. Older TeamTalk apps share .tt files instead, and those come the same way: a link here
// is a tt:// link, or the whole path of a file. Only one window gets them: a second copy of the
// app gives its link to the first.
class AACLinkReceiver : public QObject
{
    Q_OBJECT
public:
    explicit AACLinkReceiver(QObject* parent = nullptr);

    static bool isFile(const QString& link);
    // The link the app was started with, or nothing
    static QString linkIn(const QStringList& arguments);
    // True if the app was open already, and has the link now
    static bool giveToOpenApp(const QString& link);
    // Adds the app to the ones Windows can open these links and files with, for this person only.
    // It never replaces the one they use now. Does nothing on other systems.
    static void offerToWindows();

    // Call this once linkOpened is connected
    void start();

signals:
    void linkOpened(const QString& link);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override; // Mac

private slots:
    void openUrl(const QUrl& url); // iPhone and Android

private:
    void receive();

    QLocalServer* m_server = nullptr;
};
