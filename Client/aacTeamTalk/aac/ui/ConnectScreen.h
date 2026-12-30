#pragma once
#include "AACScreenBase.h"
#include "aac/models/serverinfo.h"
#include "aac/models/serverroute.h"

#include <functional>

struct ConnectDetails {
    QString host;
    quint16 port;
    QString username;
    QString password;
    ServerRoute route;
    ServerChannel channel; // from a link or code
    bool stay = false;     // they chose to stay with the login they are using on it now
};

enum class ConnectMode {
    MetadataDriven,
    Manual,
    DeepLinkEntry,
    JoinCodeEntry
};

class AACPagedArea;
class AACTextField;
class AACKeyButton;
class AACToggle;
class QLabel;

// The one screen for connecting. Servers are found on AACServerDiscoveryScreen, and come
// here to be connected to. It never opens a dialog. It shows only what the chosen way
// of connecting needs, so there is less to look at, listen to and scan.
class ConnectScreen : public AACScreenBase
{
    Q_OBJECT
public:
    explicit ConnectScreen(AACAccessibilityManager* aac, QWidget* parent = nullptr);

    QString contextualHelp() const override;

    // Shows a way of connecting, says which, and starts at its first step
    void setMode(ConnectMode mode);
    ConnectMode mode() const { return m_mode; }
    // Another way of connecting, for Control+Tab. What was typed is kept.
    void cycleMode(int step);
    bool goBack() override;
    void setMetadata(const QString& host, quint16 port);

    // Each way of connecting. AACFocus goes to where the person starts.
    void configureForManual();
    void configureForDeepLinkEntry();
    void requestJoinCode();
    // A join code from a QR code. It is shown, so that it can be put right or tried again.
    void findJoinCode(const QString& code);
    // A server that was chosen or found, ready to connect. Without a host it clears the screen.
    // withoutLogin is for one that was chosen without a username, so none is filled in.
    void configureForMetadata(const QString& serverName, const QString& host,
                              const QString& port, bool accountBased,
                              const QString& username = QString(), const QString& password = QString(),
                              const ServerRoute& route = ServerRoute(),
                              const ServerChannel& channel = ServerChannel(),
                              bool withoutLogin = false);
    // The person's own logins for a server, the last one used first. If they are on that server,
    // the login they are using is the first, and usingFirst is true.
    struct SavedLogins {
        QList<ServerInfo> logins;
        bool usingFirst = false;
    };
    using LoginFinder = std::function<SavedLogins(const QString& host, int port)>;
    void setLoginFinder(const LoginFinder& finder) { m_findLogins = finder; }
    // The last server and its login, without saying anything
    void showLastServer();
    // The channel they are in now, which connecting takes them out of. Empty if there is none.
    void setCurrentChannel(const QString& name);
    // Once they are on the server. The password of the channel is not kept either.
    void forgetChannel();

    // Shows and says the last server that let them in. False if there has not been one yet.
    bool configureForReconnect();

    void showReconnectSpinner();
    void hideReconnectSpinner();
    bool isReconnecting() const;
    void setUiEnabled(bool enabled);
    // Shows what went wrong and says it, unless somebody has. An empty message clears it.
    void setErrorMessage(const QString& message, bool alreadySaid = false);

protected:
    // Large targets enlarges the words in all of these
    QList<QWidget*> interactiveWidgets() const override;
    QList<QWidget*> primaryWidgets() const override;
    QList<QWidget*> extraWidgets() const override;
    QLayout* rootLayout() const override; // the labels too
    void resizeEvent(QResizeEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

signals:
    void cycleNextMode();
    void cyclePrevMode();
    void connectRequested(const ConnectDetails& info);
    void backRequested();
    void reconnectRequested();
    void reconnectCancelled();
    void manualConnectRequested();
    void joinCodeEntered(const QString& code);
    void deepLinkEntered(const QString& link);

private:
    QWidget* addField(const QString& name, AACTextField*& field);
    void showMode(ConnectMode mode);
    void fillLastServer();
    void showHeading();
    void placeOverlay();
    void showServer(const QString& name, const QString& host, const QString& port, bool accountBased,
                    const QString& username = QString(), const QString& password = QString(),
                    const ServerRoute& route = ServerRoute(),
                    const ServerChannel& channel = ServerChannel(),
                    bool withoutLogin = false);
    void setRoute(const ServerRoute& route, const ServerChannel& channel = ServerChannel());
    ServerRoute route() const;
    ServerChannel channel() const;
    bool isRouteAddress() const;
    QString channelName() const; // empty if no channel is joined
    void showChannel();
    void showLogin(bool show);
    // Which login to use, when the server did not come with one. With more than one saved,
    // nothing is filled in until they choose, so nobody uses the wrong account by accident.
    void findLogins(const QString& host, int port);
    void showLogins();
    void chooseLogin(int index);
    void changeLogin();
    void showLeaving();
    bool isChoosing() const { return !m_logins.isEmpty() && m_login < 0; }
    bool isStaying() const;
    QString loginName() const; // "your admin login"
    void go();
    void focusOn(QWidget* control);
    void speak(const QString& text);
    // For news. Said in fatigue mode too, or nobody would know that something happened.
    void tell(const QString& message);

    ConnectMode m_mode = ConnectMode::Manual;

    QString m_serverName;
    bool m_keepAddress = false;

    // What came with the address and port that were filled in. If the person changes those,
    // it is another server, and only what m_encrypted shows is still used.
    ServerRoute m_route;
    ServerChannel m_channel;
    QString m_routeHost;
    QString m_routePort;

    LoginFinder m_findLogins;
    QList<ServerInfo> m_logins; // the choices. Empty if there is nothing to choose.
    int m_login = -1;           // the one that is filled in
    bool m_usingFirst = false;  // they are on the server with the first one
    ServerRoute m_foundRoute;   // what the list or link said about the server

    AACPagedArea* m_area = nullptr;
    QLabel* m_heading = nullptr;
    QLabel* m_channelLabel = nullptr; // the channel that comes after connecting
    QLabel* m_leavingLabel = nullptr; // the channel they are in
    QString m_currentChannel;

    QWidget* m_codePart = nullptr;
    QWidget* m_linkPart = nullptr;
    QWidget* m_hostPart = nullptr;
    QWidget* m_portPart = nullptr;
    QWidget* m_loginChoices = nullptr;
    QLabel* m_loginLabel = nullptr;
    QList<AACKeyButton*> m_loginKeys;
    AACKeyButton* m_changeLoginBtn = nullptr;
    QWidget* m_userPart = nullptr;
    QWidget* m_passPart = nullptr;
    void showLoginBoxes(bool show);
    AACTextField* m_codeEdit = nullptr;
    AACTextField* m_linkEdit = nullptr;
    AACTextField* m_hostEdit = nullptr;
    AACTextField* m_portEdit = nullptr;
    AACTextField* m_userEdit = nullptr;
    AACTextField* m_passEdit = nullptr;
    QLabel* m_errorLabel = nullptr;
    QWidget* m_tryAgainPart = nullptr; // m_errorLabel, Connect and Reconnect
    QWidget* m_reconnectOverlay = nullptr;
    QLabel* m_reconnectLabel = nullptr;

    AACKeyButton* m_pasteBtn = nullptr;
    AACKeyButton* m_loginBtn = nullptr;
    AACToggle* m_encrypted = nullptr;
    AACToggle* m_sayPassword = nullptr;
    AACKeyButton* m_connectBtn = nullptr;
    AACKeyButton* m_reconnectBtn = nullptr;
    AACKeyButton* m_manualBtn = nullptr;
    AACKeyButton* m_backBtn = nullptr;
};
