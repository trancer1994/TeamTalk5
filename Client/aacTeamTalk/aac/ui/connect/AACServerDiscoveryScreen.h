#pragma once

#include "AACScreenBase.h"
#include "aac/ui/AACKeyButton.h"
#include "aac/models/serverroute.h"

#include <QDateTime>
#include <QTimer>
#include <QVector>

class AACPagedArea;
class QLabel;

// One server in a list
struct UnifiedServerEntry {
    QString name;
    QString host;
    QString port;
    bool accountBased = false; // it needs a username and password
    // The login it accepted before, or the one that was published with it. The username is only
    // shown to tell two logins on one server apart. The password is never shown or said.
    QString username;
    QString password;
    ServerRoute route;
    bool withoutLogin = false; // it let them in without a username
    ServerChannel channel;     // only from a file that names one
};

// Which list is asked for, and which one an answer belongs to
enum class ServerListKind {
    Lan,
    Public,
    Recent,
    File // a .tt file with more than one server in it
};

// The home of every way of finding a server. First the ways are here to choose from. The
// network, public and recent servers are then listed here too, and never in a dialog.
// A chosen server goes to ConnectScreen, which is where people connect.
class AACServerDiscoveryScreen : public AACScreenBase
{
    Q_OBJECT

public:
    explicit AACServerDiscoveryScreen(AACAccessibilityManager* aac,
                                      QWidget* parent = nullptr);

    QString contextualHelp() const override;
    QString keyboardHelp() const override;
    QString shortHelp() const override;

    // From a list, back to the ways of finding a server. Then back to the screen before.
    bool goBack() override;
    // Opens a list for somebody who has already chosen it on another screen. Back returns there.
    void openList(ServerListKind kind);
    // The servers in a file that has been opened
    void showFile(const QVector<UnifiedServerEntry>& servers);
    // The ways of finding a server, instead of a list
    void showMethods();
    // Call this after coming back from ConnectScreen. AACFocus goes to the server they chose.
    void returnToServer();

    // An answer that comes after the person has gone to another list is ignored
    void setServerList(const QVector<UnifiedServerEntry>& servers, ServerListKind from);

public slots:
    // From looking for servers on the network
    void onScanningChanged(bool scanning);
    void onLastUpdatedChanged(const QDateTime& when);

signals:
    // Somebody wants this list. Answer with setServerList().
    void lanRequested();
    void reconnectRequested();
    void publicServersRequested();
    void recentServersRequested();
    void serverChosen(const UnifiedServerEntry& server);
    // A recent server is no longer wanted, or the last one removed is wanted after all.
    // This screen has already changed its own list.
    void serverRemoved(const UnifiedServerEntry& server);
    void serverPutBack();
    void shareRequested(const UnifiedServerEntry& server);
    void manualConnectRequested();
    void joinCodeRequested();
    void qrScanRequested();
    void deepLinkRequested();
    void backRequested();

protected:
    void keyPressEvent(QKeyEvent* e) override;
    void showEvent(QShowEvent* event) override;
    QList<QWidget*> extraWidgets() const override;

private:
    void showList(bool list);
    void requestServers(ServerListKind kind);
    void showServers();
    void showStatus();
    void showListKeys();
    void showReconnect();
    // Recent servers only. Choosing one then removes it, and Back keeps them all.
    void setRemoving(bool removing);
    void removeServer(const UnifiedServerEntry& server);
    // Choosing one then shares it, and Back goes back to the list
    void setSharing(bool sharing);
    void shareServer(const UnifiedServerEntry& server);
    QString labelOf(const UnifiedServerEntry& server) const;
    void putServerBack();
    QString statusText() const;
    int lastChosen() const;
    void focusOn(QWidget* control);
    // For news. Said in fatigue mode too, or nobody would know that something happened.
    void tell(const QString& message);

    bool m_showingList = false;
    bool m_openedDirectly = false;
    ServerListKind m_list = ServerListKind::Lan;
    QVector<UnifiedServerEntry> m_servers;
    QVector<AACKeyButton*> m_serverKeys;
    QString m_lastChosen;       // so that going back, or a new list, does not lose their place
    QDateTime m_lastUpdated;
    bool m_waiting = false;
    bool m_noAnswer = false;
    QTimer m_answerTimer;
    bool m_removing = false;
    bool m_sharing = false;
    UnifiedServerEntry m_removed; // the last one, until they leave the list
    int m_removedFrom = 0;

    AACPagedArea* m_area = nullptr;

    // The ways of finding a server
    AACKeyButton* m_reconnectBtn = nullptr; // only when there is a server to go back to
    AACKeyButton* m_lanBtn = nullptr;
    AACKeyButton* m_publicBtn = nullptr;
    AACKeyButton* m_recentBtn = nullptr;
    AACKeyButton* m_joinCodeBtn = nullptr;
    AACKeyButton* m_qrBtn = nullptr;
    AACKeyButton* m_deepLinkBtn = nullptr;

    // A list
    QLabel* m_heading = nullptr;
    QLabel* m_status = nullptr;
    QWidget* m_serverList = nullptr;
    AACKeyButton* m_removeBtn = nullptr;
    AACKeyButton* m_putBackBtn = nullptr;
    AACKeyButton* m_shareBtn = nullptr;
    AACKeyButton* m_againBtn = nullptr;

    AACKeyButton* m_manualBtn = nullptr; // with the ways, and with a list

    AACKeyButton* m_backBtn = nullptr;
};
