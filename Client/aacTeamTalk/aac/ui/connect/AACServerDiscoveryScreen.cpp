#include "AACServerDiscoveryScreen.h"
#include "AACMenuScreen.h"
#include "AACFocusManager.h"
#include "AACFramework.h"
#include "AACPagedArea.h"

#include <QAccessible>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QVBoxLayout>

#include <utility>

// The public list comes over the internet, and nothing tells us when it can't be reached
static constexpr int kAnswerMs = 20000;

static QString placeOf(const UnifiedServerEntry& server)
{
    return server.host.toLower() + QLatin1Char(':') + server.port;
}

// One server can be there once for each username, and in a file for each channel too
static QString keyOf(const UnifiedServerEntry& server)
{
    return placeOf(server) + QLatin1Char(' ') + server.username + QLatin1Char('\n') + server.channel.path;
}

static QString nameOf(const UnifiedServerEntry& server)
{
    const QString name = server.name.simplified(); // servers choose their own names
    return name.isEmpty() ? server.host : name;
}

AACServerDiscoveryScreen::AACServerDiscoveryScreen(AACAccessibilityManager* aac,
                                                   QWidget* parent)
    : AACScreenBase(aac, parent)
{
    setScreenTitle(tr("Find Servers"));

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    m_area = new AACPagedArea(aac, this);
    outer->addWidget(m_area);
    QVBoxLayout* column = m_area->column();

    // The ways of finding a server
    m_area->setShortSpacing(12);
    constexpr int roomForKey = 130;
    const auto addMethod = [&](const QString& name) {
        auto* key = new AACKeyButton(name, aac, this);
        key->setDeepWell(true);
        return key;
    };
    m_reconnectBtn = addMethod(tr("Reconnect to last server"));
    column->addWidget(m_reconnectBtn);
    //: Servers on the same home or office network
    m_lanBtn = addMethod(tr("LAN Servers"));
    m_publicBtn = addMethod(tr("Public Servers"));
    m_recentBtn = addMethod(tr("Recent Servers"));
    //: A short code that somebody gives you so that you can join their server
    m_joinCodeBtn = addMethod(tr("Join Code"));
    m_qrBtn = addMethod(tr("Scan QR Code"));
    m_deepLinkBtn = addMethod(tr("Deep Link"));
    // Two beside each other, so fewer screenfuls are needed
    m_area->addRow({m_lanBtn, m_publicBtn}, -1, roomForKey);
    m_area->addRow({m_recentBtn, m_joinCodeBtn}, -1, roomForKey);
    m_area->addRow({m_qrBtn, m_deepLinkBtn}, -1, roomForKey);

    // A list
    const auto addLabel = [&]() {
        auto* label = new QLabel(this);
        label->setTextFormat(Qt::PlainText);
        label->setWordWrap(true);
        column->addWidget(label);
        return label;
    };
    m_heading = addLabel();
    m_status = addLabel();

    // AACFocus keeps the arrow keys, Home and End inside this list
    m_serverList = new QWidget(this);
    m_serverList->setProperty("aacList", true);
    m_serverList->setAccessibleName(tr("Servers"));
    auto* servers = new QVBoxLayout(m_serverList);
    servers->setContentsMargins(0, 0, 0, 0);
    servers->setSpacing(column->spacing());
    column->addWidget(m_serverList);

    m_removeBtn = new AACKeyButton(tr("Remove a server"), aac, this);
    m_putBackBtn = new AACKeyButton(tr("Put it back"), aac, this);
    m_shareBtn = new AACKeyButton(tr("Share a server"), aac, this);
    m_area->addRow({m_removeBtn, m_shareBtn, m_putBackBtn}, -1, roomForKey);

    m_againBtn = new AACKeyButton(tr("Look again"), aac, this);
    m_manualBtn = new AACKeyButton(tr("Connect manually"), aac, this);
    m_area->addRow({m_againBtn, m_manualBtn}, -1, roomForKey);

    // Back is last on every screen
    auto* moreBtn = makeMoreKey();
    auto* menuBtn = AACMenuScreen::menuKey(this, aac);
    menuBtn->setDeepWell(true);
    moreBtn->setDeepWell(true);
    m_backBtn = new AACKeyButton(tr("Back"), aac, this);
    m_backBtn->setDeepWell(true);
    m_area->addRow({moreBtn, menuBtn, m_backBtn});
    column->addStretch();

    connect(m_reconnectBtn, &AACKeyButton::keyActivated,
            this, &AACServerDiscoveryScreen::reconnectRequested);
    connect(m_lanBtn, &AACKeyButton::keyActivated,
            this, [this]() { requestServers(ServerListKind::Lan); });
    connect(m_publicBtn, &AACKeyButton::keyActivated,
            this, [this]() { requestServers(ServerListKind::Public); });
    connect(m_recentBtn, &AACKeyButton::keyActivated,
            this, [this]() { requestServers(ServerListKind::Recent); });
    connect(m_joinCodeBtn, &AACKeyButton::keyActivated,
            this, [this]() { emit joinCodeRequested(); });
    connect(m_qrBtn, &AACKeyButton::keyActivated,
            this, [this]() { emit qrScanRequested(); });
    connect(m_deepLinkBtn, &AACKeyButton::keyActivated,
            this, [this]() { emit deepLinkRequested(); });
    connect(m_removeBtn, &AACKeyButton::keyActivated,
            this, [this]() { setRemoving(true); });
    connect(m_shareBtn, &AACKeyButton::keyActivated,
            this, [this]() { setSharing(true); });
    connect(m_putBackBtn, &AACKeyButton::keyActivated,
            this, &AACServerDiscoveryScreen::putServerBack);
    connect(m_againBtn, &AACKeyButton::keyActivated, this, [this]() {
        if (m_waiting)
            tell(statusText());
        else
            requestServers(m_list);
    });
    connect(m_manualBtn, &AACKeyButton::keyActivated, this, [this]() {
        m_lastChosen.clear(); // coming back is to here, and not to a server
        emit manualConnectRequested();
    });
    connect(m_backBtn, &AACKeyButton::keyActivated,
            this, &AACServerDiscoveryScreen::goBack);

    m_answerTimer.setSingleShot(true);
    m_answerTimer.setInterval(kAnswerMs);
    connect(&m_answerTimer, &QTimer::timeout, this, [this]() {
        m_waiting = false;
        m_noAnswer = true;
        showStatus();
        updateExtras();
        if (m_showingList && isVisible())
            tell(statusText());
    });

    showList(false);
}

QString AACServerDiscoveryScreen::shortHelp() const
{
    if (!m_showingList)
        return QString();
    return m_removing || m_sharing ? contextualHelp()
                      : tr("Choose a server. Use Up and Down to move through the list.");
}

QString AACServerDiscoveryScreen::contextualHelp() const
{
    if (m_showingList && m_removing)
        return tr("Choose the server to remove. You can put it back afterwards. "
                  "Press Escape to keep them all.");

    if (m_showingList && m_sharing)
        return tr("Choose the server to share. You can then copy a link to it. "
                  "Press Escape to go back to the list.");

    const QString share = m_shareBtn->isVisibleTo(this)
        ? tr("Share a server lets you choose one to copy a link to. ") : QString();
    if (m_showingList && m_list == ServerListKind::File)
        return tr("These are the servers in the file you opened. Choose one to connect to. "
                  "Use Up and Down to move through the list. "
                  "%1"
                  "Press Escape to go back.").arg(share);

    if (m_showingList && m_removeBtn->isVisibleTo(this))
        return tr("Choose a server. "
                  "Use Up and Down to move through the list. "
                  "Remove a server lets you choose one to take out of the list. "
                  "%1"
                  "Look again gets a new list. "
                  "Press Escape to go back. "
                  "Press F1 for AAC Settings. "
                  "Press F2 for Speech Settings. "
                  "Press F3 for App Settings. "
                  "Choose Menu for help and settings without a keyboard.").arg(share);

    if (m_showingList)
        return tr("Choose a server. "
                  "Use Up and Down to move through the list. "
                  "%1"
                  "Look again gets a new list. "
                  "Press Escape to go back. "
                  "Press F1 for AAC Settings. "
                  "Press F2 for Speech Settings. "
                  "Press F3 for App Settings. "
                  "Choose Menu for help and settings without a keyboard.").arg(share);

    return tr("Server discovery. ")
        + (m_reconnectBtn->isVisibleTo(this)
               ? tr("Press Reconnect to last server to go back to the server you were on. ") : QString())
        + tr("Press LAN Servers to find servers on your network. "
              "Press Public Servers to browse public servers. "
              "Press Recent Servers to view your history. "
              "Press Join Code to enter a code. "
              "Press Scan QR Code to scan a TeamTalk QR code. "
              "Press Deep Link to enter a TeamTalk link. "
              "Press Connect manually to type in a server address. "
              "Press Escape to go back. "
              "Press F1 for AAC Settings. "
              "Press F2 for Speech Settings. "
              "Press F3 for App Settings. "
              "Press Shift F12 for help. "
              "Choose Menu for help and settings without a keyboard.");
}

// What is not in use is hidden, so AACFocus and scanning never stop on it
void AACServerDiscoveryScreen::showList(bool list)
{
    if (list != m_showingList)
        closeMore(); // it is as good as another screen
    m_showingList = list;
    if (!list) {
        const bool names = m_removing || m_sharing;
        m_removing = m_sharing = false;
        m_removed = UnifiedServerEntry();
        if (names)
            showServers();
    }
    for (AACKeyButton* key : {m_lanBtn, m_publicBtn, m_recentBtn, m_joinCodeBtn, m_qrBtn, m_deepLinkBtn})
        setWanted(key, !list);
    showReconnect();
    m_heading->setVisible(list);
    m_status->setVisible(list);
    m_serverList->setVisible(list && !m_servers.isEmpty());
    showListKeys();
}

QList<QWidget*> AACServerDiscoveryScreen::extraWidgets() const
{
    QList<QWidget*> out{m_joinCodeBtn, m_qrBtn, m_deepLinkBtn, m_removeBtn, m_shareBtn};
    if (!m_servers.isEmpty() && !m_noAnswer) // or else looking again is what they need
        out << m_againBtn;
    out << m_manualBtn;
    return out;
}

void AACServerDiscoveryScreen::showReconnect()
{
    m_reconnectBtn->setVisible(!m_showingList && m_aac && !m_aac->lastHost().isEmpty());
}

// They may have connected to a server since it was last open
void AACServerDiscoveryScreen::showEvent(QShowEvent* event)
{
    showReconnect();
    AACScreenBase::showEvent(event);
}

void AACServerDiscoveryScreen::showListKeys()
{
    const bool choosing = m_removing || m_sharing;
    setWanted(m_shareBtn, m_showingList && !choosing && !m_servers.isEmpty());
    setWanted(m_removeBtn, m_showingList && !choosing && m_list == ServerListKind::Recent
                               && !m_servers.isEmpty());
    m_putBackBtn->setVisible(m_showingList && !choosing && !m_removed.host.isEmpty());
    if (!m_removed.host.isEmpty())
        //: A key that brings back a server that was removed. %1 is the server.
        m_putBackBtn->setText(tr("Put %1 back").arg(labelOf(m_removed)));
    setWanted(m_againBtn, m_showingList && !choosing && m_list != ServerListKind::File);
    setWanted(m_manualBtn, !choosing);
    updateExtras();
    m_heading->setText(m_removing ? tr("Choose a server to remove")
                     : m_sharing ? tr("Choose a server to share")
                     : m_list == ServerListKind::File ? tr("Servers in this file")
                     : m_list == ServerListKind::Lan ? tr("Servers on your network")
                     : m_list == ServerListKind::Public ? tr("Public servers")
                     : tr("Recent servers"));
}

void AACServerDiscoveryScreen::openList(ServerListKind kind)
{
    showList(false); // so that it opens at its start, even if an old list was here
    requestServers(kind);
    m_openedDirectly = true;
}

void AACServerDiscoveryScreen::showFile(const QVector<UnifiedServerEntry>& servers)
{
    showList(false); // nothing is left of an old list
    m_openedDirectly = false;
    m_list = ServerListKind::File;
    m_servers = servers;
    m_lastChosen.clear();
    m_lastUpdated = QDateTime();
    m_answerTimer.stop();
    m_waiting = false;
    m_noAnswer = false;
    showServers();
    showStatus();
    showList(true);
    if (m_aac)
        m_aac->focusManager()->controlsChanged();
    if (!m_serverKeys.isEmpty())
        focusOn(m_serverKeys.first());
    //: %1 says how many, such as "3 servers found"
    tell(tr("%1 in this file. Choose one to connect to.").arg(statusText()));
}

void AACServerDiscoveryScreen::showMethods()
{
    m_openedDirectly = false;
    if (!m_showingList)
        return;
    const bool here = isVisible();
    showList(false);
    if (here)
        focusOn(m_list == ServerListKind::Lan || m_list == ServerListKind::File ? m_lanBtn
              : m_list == ServerListKind::Public ? m_publicBtn : m_recentBtn);
    else if (m_aac)
        m_aac->focusManager()->forgetScreen(this);
}

void AACServerDiscoveryScreen::returnToServer()
{
    const int chosen = m_showingList ? lastChosen() : -1;
    // They are normally there already, unless a new list came while they were away
    if (chosen >= 0 && m_aac && m_aac->focusManager()->current() != m_serverKeys.at(chosen))
        focusOn(m_serverKeys.at(chosen));
}

//
// The lists
//
void AACServerDiscoveryScreen::requestServers(ServerListKind kind)
{
    const bool opening = !m_showingList;
    if (m_list != kind) {
        m_list = kind;
        m_servers.clear();
        m_lastChosen.clear();
        m_lastUpdated = QDateTime();
        showServers();
    }
    m_waiting = true;
    m_noAnswer = false;
    m_answerTimer.start();
    showStatus();
    if (opening) {
        showList(true);
        focusOn(m_serverKeys.isEmpty() ? m_againBtn : m_serverKeys.first());
    }

    switch (kind) {
    case ServerListKind::Lan:    emit lanRequested(); break;
    case ServerListKind::Public: emit publicServersRequested(); break;
    case ServerListKind::Recent: emit recentServersRequested(); break;
    case ServerListKind::File:   break; // showFile() has them all
    }
    if (m_waiting) // some answers are here at once
        tell(statusText());
}

void AACServerDiscoveryScreen::setServerList(const QVector<UnifiedServerEntry>& servers,
                                             ServerListKind from)
{
    if (from != m_list)
        return;

    m_waiting = false;
    m_noAnswer = false;
    m_answerTimer.stop();
    m_lastUpdated = QDateTime::currentDateTime();

    // Keep the person where they are
    AACFocusManager* focus = m_aac ? m_aac->focusManager() : nullptr;
    QWidget* now = focus ? focus->current() : nullptr;
    const int at = int(m_serverKeys.indexOf(qobject_cast<AACKeyButton*>(now)));
    const QString onServer = at >= 0 ? keyOf(m_servers.at(at)) : QString();
    const bool firstOnes = m_servers.isEmpty() && now == m_againBtn;

    m_servers = servers;
    if (m_servers.isEmpty())
        m_sharing = false; // there is nothing left to choose
    showServers();
    showStatus();
    m_serverList->setVisible(m_showingList && !m_servers.isEmpty());
    showListKeys();
    if (!m_showingList || !isVisible())
        return;

    if (focus)
        focus->controlsChanged();
    if ((at >= 0 || firstOnes) && !m_serverKeys.isEmpty()) {
        int to = at >= 0 ? qMin(at, int(m_serverKeys.size()) - 1) : qMax(0, lastChosen());
        for (int i = 0; at >= 0 && i < m_servers.size(); ++i)
            if (keyOf(m_servers.at(i)) == onServer) {
                to = i;
                break;
            }
        focusOn(m_serverKeys.at(to));
    }
    tell(statusText());
}

int AACServerDiscoveryScreen::lastChosen() const
{
    for (int i = 0; i < m_servers.size(); ++i)
        if (keyOf(m_servers.at(i)) == m_lastChosen)
            return i;
    return -1;
}

// The address is only needed to tell two with the same name apart, and the username to tell two
// logins on the same server apart. One that can be put back counts too, so nothing changes its
// name when it is removed.
QString AACServerDiscoveryScreen::labelOf(const UnifiedServerEntry& server) const
{
    bool sameName = false;
    bool sameServer = false;
    bool sameLogin = false;
    const auto compare = [&](const UnifiedServerEntry& other) {
        if (placeOf(other) != placeOf(server))
            sameName = sameName || nameOf(other) == nameOf(server);
        else if (other.username != server.username)
            sameServer = true;
        else
            sameLogin = sameLogin || other.channel.path != server.channel.path;
    };
    for (const UnifiedServerEntry& other : m_servers)
        compare(other);
    if (!m_removed.host.isEmpty())
        compare(m_removed);

    QString label = nameOf(server);
    if (sameName)
        //: %1 is the name of a server, %2 is its address and %3 is a number
        label = tr("%1, %2, port %3").arg(label, server.host, server.port);
    if (sameServer)
        //: %1 is a server
        label = server.username.isEmpty() ? tr("%1, no username").arg(label)
                                          //: %1 is a server
                                          : tr("%1, username %2").arg(label, server.username);
    if (sameLogin)
        //: %1 is a server
        label = server.channel.isEmpty() ? tr("%1, no channel").arg(label)
                                         //: %1 is a server, %2 is the name of a channel
                                         : tr("%1, channel %2").arg(label, server.channel.path);
    return label;
}

void AACServerDiscoveryScreen::showServers()
{
    QLayout* list = m_serverList->layout();
    for (AACKeyButton* key : std::as_const(m_serverKeys)) {
        list->removeWidget(key);
        key->hide();
        key->deleteLater();
    }
    m_serverKeys.clear();

    for (const UnifiedServerEntry& server : std::as_const(m_servers)) {
        QString name = labelOf(server);
        if (m_removing)
            //: %1 is a server
            name = tr("Remove %1").arg(name);
        else if (m_sharing)
            //: %1 is a server
            name = tr("Share %1").arg(name);
        auto* key = new AACKeyButton(name, m_aac, m_serverList);
        connect(key, &AACKeyButton::keyActivated, this, [this, server]() {
            if (m_removing) {
                removeServer(server);
                return;
            }
            if (m_sharing) {
                shareServer(server);
                return;
            }
            m_lastChosen = keyOf(server);
            UnifiedServerEntry chosen = server;
            chosen.name = nameOf(server);
            emit serverChosen(chosen);
        });
        list->addWidget(key);
        key->show();
        m_serverKeys << key;
    }
    if (m_aac && m_aac->layoutEngine())
        m_aac->layoutEngine()->applyLargeTargets(this); // to the new keys
}

//
// Removing a recent server
//
void AACServerDiscoveryScreen::setRemoving(bool removing)
{
    m_removing = removing;
    showServers();
    showListKeys();
    if (m_aac)
        m_aac->focusManager()->controlsChanged();
    if (!removing) {
        focusOn(m_removeBtn);
        tell(tr("Nothing removed"));
    } else if (!m_serverKeys.isEmpty()) {
        focusOn(m_serverKeys.first());
        tell(tr("Choose a server to remove. Back keeps them all."));
    }
}

//
// Sharing a server
//
void AACServerDiscoveryScreen::setSharing(bool sharing)
{
    m_sharing = sharing;
    showServers();
    showListKeys();
    if (m_aac)
        m_aac->focusManager()->controlsChanged();
    if (!sharing) {
        focusOn(m_shareBtn);
        tell(tr("Nothing shared"));
    } else if (!m_serverKeys.isEmpty()) {
        focusOn(m_serverKeys.first());
        tell(tr("Choose a server to share. Back goes back to the list."));
    }
}

// They come back to the list when they have finished on the next screen
void AACServerDiscoveryScreen::shareServer(const UnifiedServerEntry& server)
{
    UnifiedServerEntry chosen = server;
    chosen.name = nameOf(server);
    m_sharing = false;
    showServers();
    showListKeys();
    if (m_aac)
        m_aac->focusManager()->controlsChanged();
    focusOn(m_shareBtn);
    emit shareRequested(chosen);
}

// Nobody is asked if they are sure, because it can be put back
void AACServerDiscoveryScreen::removeServer(const UnifiedServerEntry& server)
{
    for (int i = 0; i < m_servers.size(); ++i) {
        if (keyOf(m_servers.at(i)) != keyOf(server))
            continue;
        m_removed = m_servers.takeAt(i);
        m_removedFrom = i;
        break;
    }
    if (m_lastChosen == keyOf(server))
        m_lastChosen.clear();
    m_removing = false;
    showServers();
    showStatus();
    m_serverList->setVisible(!m_servers.isEmpty());
    showListKeys();
    emit serverRemoved(server);

    if (m_aac)
        m_aac->focusManager()->controlsChanged();
    focusOn(m_servers.isEmpty() ? m_putBackBtn : m_removeBtn);
    //: %1 is a server. %2 says how many are left, such as "3 servers found".
    tell(tr("%1 removed. %2.").arg(labelOf(server), statusText()));
}

void AACServerDiscoveryScreen::putServerBack()
{
    const UnifiedServerEntry server = std::exchange(m_removed, UnifiedServerEntry());
    if (server.host.isEmpty())
        return;
    const int at = qMin(m_removedFrom, int(m_servers.size()));
    m_servers.insert(at, server);
    showServers();
    showStatus();
    m_serverList->setVisible(true);
    showListKeys();
    emit serverPutBack();

    if (m_aac)
        m_aac->focusManager()->controlsChanged();
    focusOn(m_serverKeys.at(at));
    //: %1 is a server that was removed by mistake
    tell(tr("%1 is back").arg(labelOf(server)));
}

QString AACServerDiscoveryScreen::statusText() const
{
    if (m_waiting) {
        switch (m_list) {
        case ServerListKind::Lan:    return tr("Looking for servers");
        case ServerListKind::Public: return tr("Getting the public servers");
        case ServerListKind::Recent: return tr("Getting your recent servers");
        case ServerListKind::File:   break;
        }
    }
    if (m_noAnswer)
        return tr("The list did not arrive. Choose Look again to try once more.");
    if (m_servers.isEmpty())
        return !m_removed.host.isEmpty() ? tr("No recent servers left")
             : m_list == ServerListKind::Recent ? tr("No recent servers yet") : tr("No servers found");
    const int count = int(m_servers.size());
    return count == 1 ? tr("%n server found", nullptr, count) : tr("%n servers found", nullptr, count);
}

void AACServerDiscoveryScreen::showStatus()
{
    QString text = statusText();
    if (!m_waiting && !m_noAnswer && m_lastUpdated.isValid())
        //: %1 is a time
        text += QStringLiteral(". ") + tr("Last updated %1")
            .arg(QLocale().toString(m_lastUpdated.time(), QLocale::ShortFormat));
    m_status->setText(text);
}

void AACServerDiscoveryScreen::onScanningChanged(bool scanning)
{
    if (m_list != ServerListKind::Lan)
        return;
    m_waiting = scanning;
    if (!scanning)
        m_answerTimer.stop();
    showStatus();
}

void AACServerDiscoveryScreen::onLastUpdatedChanged(const QDateTime& when)
{
    if (m_list != ServerListKind::Lan)
        return;
    m_lastUpdated = when;
    showStatus();
}

bool AACServerDiscoveryScreen::goBack()
{
    if (m_removing) {
        setRemoving(false);
        return true;
    }
    if (m_sharing) {
        setSharing(false);
        return true;
    }
    // Also if the hub opened the list, once it is not there to go back to
    if (m_showingList && (!m_openedDirectly || m_aac->hasConnected())) {
        showMethods(); // to choose another way
        return true;
    }
    emit backRequested();
    showMethods(); // for the next visit
    return true;
}

void AACServerDiscoveryScreen::keyPressEvent(QKeyEvent* e)
{
    const AACModeFlags modes = m_aac->modes();
    const bool allowShortcuts = (!modes.scanning && !modes.dwell);

    if (allowShortcuts && !m_showingList && e->key() == Qt::Key_F5) {
        emit qrScanRequested();
        return;
    }

    AACScreenBase::keyPressEvent(e);
}

void AACServerDiscoveryScreen::focusOn(QWidget* control)
{
    if (m_aac)
        m_aac->focusManager()->focusOn(control);
}

void AACServerDiscoveryScreen::tell(const QString& message)
{
    if (!m_aac)
        return;
    if (m_aac->speechEngine())
        m_aac->speechEngine()->speakNotification(message, SpeechPriority::System);
}
