#include "ConnectScreen.h"
#include "AACFocusManager.h"
#include "AACFramework.h"
#include "AACEarconRouter.h"
#include "AACKeyButton.h"
#include "AACPagedArea.h"
#include "AACPasswordToggle.h"
#include "AACTextField.h"
#include "AACToggle.h"

#include <QAccessible>
#include <QGridLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QVBoxLayout>

#include <algorithm>

// As big as in aac-highcontrast.qss: 20 pixels
static QFont wordsFont()
{
    QFont words;
    words.setPointSizeF(15);
    return words;
}

ConnectScreen::ConnectScreen(AACAccessibilityManager* aac, QWidget* parent)
    : AACScreenBase(aac, parent)
{
    setScreenTitle(tr("Connect to Server"));

    setFont(wordsFont()); // everything on this screen follows it

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    m_area = new AACPagedArea(aac, this);
    outer->addWidget(m_area);
    QVBoxLayout* column = m_area->column();

    const auto addLabel = [&]() {
        auto* label = new QLabel(this);
        label->setTextFormat(Qt::PlainText);
        label->setWordWrap(true);
        column->addWidget(label);
        return label;
    };
    m_heading = addLabel();
    m_channelLabel = addLabel();
    m_channelLabel->hide();
    m_leavingLabel = addLabel();
    m_leavingLabel->hide();

    m_codePart = addField(tr("Join code"), m_codeEdit);
    m_linkPart = addField(tr("TeamTalk link"), m_linkEdit);
    // Links are nearly always copied from somewhere, and are long to type
    m_pasteBtn = new AACKeyButton(tr("Paste link"), aac, this);
    m_hostPart = addField(tr("Server address"), m_hostEdit);
    //: A number that belongs to the address of a server. Not a harbour.
    m_portPart = addField(tr("Port"), m_portEdit);
    // Beside each other where there is room to write in both, so fewer screenfuls are needed
    constexpr int roomToWrite = 270;
    m_area->setShortSpacing(12);
    const auto beside = [&](QWidget* first, QWidget* second) {
        for (QWidget* part : {first, second})
            part->raise(); // AACFocus goes in the order they are stacked
        return m_area->addRow({first, second}, -1, roomToWrite);
    };
    beside(m_hostPart, m_portPart)->setStretch(0, 2); // addresses are long
    m_portEdit->setInputMethodHints(Qt::ImhDigitsOnly); // the keyboards open on numbers
    for (AACTextField* address : {m_hostEdit, m_linkEdit, m_codeEdit})
        address->setInputMethodHints(Qt::ImhUrlCharactersOnly); // and here on English letters
    m_loginLabel = addLabel();
    m_loginLabel->hide();
    m_loginChoices = new QWidget(this);
    m_loginChoices->setAccessibleName(tr("Your logins"));
    auto* choices = new QVBoxLayout(m_loginChoices);
    choices->setContentsMargins(0, 0, 0, 0);
    choices->setSpacing(column->spacing());
    column->addWidget(m_loginChoices);
    m_loginChoices->hide();
    m_changeLoginBtn = new AACKeyButton(QString(), aac, this);
    column->addWidget(m_changeLoginBtn);
    m_changeLoginBtn->hide();
    m_userPart = addField(tr("Username"), m_userEdit);
    m_passPart = addField(tr("Password"), m_passEdit);
    m_passEdit->setHidesText(true);
    // Before the password, so they find it before they type
    m_sayPassword = new AACPasswordToggle(m_passEdit, aac, this);
    beside(m_userPart, m_sayPassword);
    // Lists, links and join codes say this themselves. It is for an address that was typed.
    m_encrypted = new AACToggle(aac, this);
    m_encrypted->setObjectName("encryptedToggle");
    m_encrypted->setText(tr("Encrypted server"));
    beside(m_passPart, m_encrypted);
    m_loginBtn = new AACKeyButton(tr("Add a username and password"), aac, this);
    column->addWidget(m_loginBtn);

    // What went wrong, next to the buttons that try again
    m_tryAgainPart = new QWidget(this);
    auto* tryAgain = new QVBoxLayout(m_tryAgainPart);
    tryAgain->setContentsMargins(0, 0, 0, 0);
    tryAgain->setSpacing(column->spacing());
    column->addWidget(m_tryAgainPart);
    m_errorLabel = addLabel();
    m_errorLabel->hide();
    tryAgain->addWidget(m_errorLabel);

    // Back is last on every screen
    m_connectBtn = new AACKeyButton(tr("Connect"), aac, this);
    m_reconnectBtn = new AACKeyButton(tr("Reconnect"), aac, this);
    m_manualBtn = new AACKeyButton(tr("Connect manually"), aac, this);
    m_backBtn = new AACKeyButton(tr("Back"), aac, this);
    m_backBtn->setDeepWell(true);
    auto* tryAgainKeys = new QBoxLayout(QBoxLayout::LeftToRight);
    tryAgainKeys->setSpacing(column->spacing());
    tryAgainKeys->addWidget(m_pasteBtn, 1); // beside Open link, so a sideways phone needs fewer screenfuls
    tryAgainKeys->addWidget(m_connectBtn, 1);
    tryAgainKeys->addWidget(m_reconnectBtn, 1);
    tryAgain->addLayout(tryAgainKeys);
    m_area->arrangeKeys(tryAgainKeys);
    m_area->addKeys({m_manualBtn, makeMoreKey(), m_backBtn});
    column->addStretch();

    // Reconnect overlay
    // Each gets the size itself too. One that only follows the screen goes back to small words
    // when high contrast is turned off.
    const QList<QWidget*> followers = m_area->findChildren<QWidget*>();
    for (QWidget* follower : followers)
        follower->setFont(wordsFont());

    m_reconnectOverlay = new QWidget(this);
    m_reconnectOverlay->setStyleSheet("background: rgba(0, 0, 0, 128);");
    m_reconnectOverlay->setVisible(false);

    auto* overlayLayout = new QVBoxLayout(m_reconnectOverlay);
    overlayLayout->setAlignment(Qt::AlignCenter);

    m_reconnectLabel = new QLabel(tr("Reconnecting…"), m_reconnectOverlay);
    m_reconnectLabel->setStyleSheet("color: white; font-size: 24px; font-weight: bold;");
    overlayLayout->addWidget(m_reconnectLabel);

    m_reconnectOverlay->setGeometry(rect());
    m_reconnectOverlay->setAttribute(Qt::WA_TransparentForMouseEvents, false);
    m_reconnectOverlay->raise();
    m_backBtn->installEventFilter(this);

    connect(m_connectBtn, &AACKeyButton::keyActivated, this, &ConnectScreen::go);
    connect(m_codeEdit, &AACTextField::enterPressed, this, &ConnectScreen::go);
    connect(m_linkEdit, &AACTextField::enterPressed, this, &ConnectScreen::go);
    connect(m_passEdit, &AACTextField::enterPressed, this, &ConnectScreen::go);
    connect(m_backBtn, &AACKeyButton::keyActivated, this, [this]() {
        speak(tr("Back"));
        goBack();
    });

    connect(m_reconnectBtn, &AACKeyButton::keyActivated, this, [this]() {
        emit reconnectRequested();
    });
    connect(m_manualBtn, &AACKeyButton::keyActivated, this, [this]() {
        // From a chosen server, its address can be changed instead of typed again
        m_keepAddress = m_mode == ConnectMode::MetadataDriven;
        emit reconnectCancelled();
        emit manualConnectRequested();
        m_keepAddress = false;
    });
    connect(m_loginBtn, &AACKeyButton::keyActivated, this, [this]() {
        showLogin(true);
        focusOn(m_userEdit);
    });
    connect(m_changeLoginBtn, &AACKeyButton::keyActivated, this, &ConnectScreen::changeLogin);
    // It is no longer the login that the label names
    connect(m_userEdit, &AACTextField::textEdited, this, [this]() {
        if (m_logins.isEmpty())
            return;
        m_logins.clear();
        showLogins();
        showLeaving();
    });
    connect(m_pasteBtn, &AACKeyButton::keyActivated, this, [this]() {
        m_linkEdit->selectAll();
        m_linkEdit->paste();
        if (m_linkEdit->text().trimmed().isEmpty())
            tell(tr("There is nothing to paste."));
        else
            focusOn(m_connectBtn);
    });

    // Any manual edit cancels reconnect
    for (AACTextField* field : {m_codeEdit, m_linkEdit, m_hostEdit, m_portEdit, m_userEdit, m_passEdit})
        connect(field, &AACTextField::textEdited, this, &ConnectScreen::reconnectCancelled);
    connect(m_encrypted, &AACToggle::activated, this, &ConnectScreen::reconnectCancelled);
    // With another address it is another server, which does not have that channel
    connect(m_hostEdit, &AACTextField::textChanged, this, &ConnectScreen::showChannel);
    connect(m_portEdit, &AACTextField::textChanged, this, &ConnectScreen::showChannel);

    // Mode cycling — no reconnect cancellation, no connection earcons.
    // setMode() says which mode it is, so nothing else is said over that.
    connect(this, &ConnectScreen::cycleNextMode, this, [this]() {
        if (m_aac && m_aac->earcons())
            m_aac->earcons()->navForward();
    });

    connect(this, &ConnectScreen::cyclePrevMode, this, [this]() {
        if (m_aac && m_aac->earcons())
            m_aac->earcons()->navBack();
    });

    // Prefill from last successful connection
    fillLastServer();

    showMode(ConnectMode::Manual);
}

// The name and its box stay together when the screen is split into screenfuls
QWidget* ConnectScreen::addField(const QString& name, AACTextField*& field)
{
    auto* part = new QWidget(this);
    auto* grid = new QGridLayout(part);
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setSpacing(4);
    field = new AACTextField(m_aac, part);
    field->setAccessibleName(name);
    auto* label = new QLabel(name, part);
    label->setWordWrap(true);
    grid->addWidget(label, 0, 0);
    grid->addWidget(field, 1, 0);
    m_area->column()->addWidget(part);
    return part;
}

QString ConnectScreen::contextualHelp() const
{
    if (isReconnecting())
        return tr("Reconnecting to your last server. It tries by itself until the server answers, and then goes back to your channel. "
                  "Press F5 to try now. "
                  "Choose Back or press Escape to stop.");

    QString help;
    switch (m_mode) {
    case ConnectMode::JoinCodeEntry:
        help = tr("Type the join code, then choose Find server.");
        break;
    case ConnectMode::DeepLinkEntry:
        help = tr("Type or paste a TeamTalk link, then choose Open link. "
                  "You see the server first, and nothing connects until you choose Connect.");
        break;
    case ConnectMode::MetadataDriven:
        if (isChoosing()) {
            help = tr("You have more than one login for this server. Choose the one to use. "
                      "Nothing connects until you choose Connect afterwards.");
            break;
        }
        help = channelName().isEmpty()
            ? tr("Choose Connect to join this server. "
                 "Connect manually lets you change its address.")
            : tr("Choose Connect to join this server and go to the channel %1. "
                 "Connect manually lets you change its address.").arg(channelName());
        break;
    case ConnectMode::Manual:
        help = tr("Type the server's address and port, then choose Connect. "
                  "Turn on Encrypted server if whoever runs the server says that it is encrypted.");
        break;
    }
    return help + QLatin1Char(' ')
        + tr("Press Control Tab for another way to connect. "
             "Press F5 to try connecting again. "
             "Press Escape to go back. "
             "Press F1 for AAC Settings. "
             "Press F2 for Speech Settings. "
             "Press F3 for App Settings.");
}

void ConnectScreen::setMode(ConnectMode mode)
{
    showMode(mode);
    switch (mode) {
    case ConnectMode::MetadataDriven:
        focusOn(isChoosing() ? m_loginKeys.first() : m_connectBtn);
        //: The screen now shows the details of a server they chose, not boxes to write them in
        speak(tr("Metadata mode"));
        break;
    case ConnectMode::Manual:
        if (m_hostEdit->text().isEmpty())
            fillLastServer();
        focusOn(m_hostEdit);
        speak(tr("Manual mode"));
        break;
    case ConnectMode::JoinCodeEntry:
        focusOn(m_codeEdit);
        speak(tr("Join code mode"));
        break;
    case ConnectMode::DeepLinkEntry:
        focusOn(m_linkEdit);
        speak(tr("TeamTalk link mode"));
        break;
    }
}

void ConnectScreen::cycleMode(int step)
{
    if (isReconnecting())
        return; // only Back works while it is reconnecting

    static const QList<ConnectMode> modes = {
        ConnectMode::Manual,
        ConnectMode::MetadataDriven,
        ConnectMode::JoinCodeEntry,
        ConnectMode::DeepLinkEntry
    };
    int next = int(modes.indexOf(m_mode));
    do {
        next = (next + step + int(modes.size())) % int(modes.size());
        // There are no server details to show without a server
    } while (modes[next] == ConnectMode::MetadataDriven && m_hostEdit->text().trimmed().isEmpty());
    setMode(modes[next]);
}

// Everything a mode does not use is hidden, so AACFocus and scanning never stop on it
void ConnectScreen::showMode(ConnectMode mode)
{
    if (mode != m_mode) {
        setErrorMessage(QString()); // it was about something that is no longer here
        closeMore();
    }
    m_mode = mode;
    const bool code = mode == ConnectMode::JoinCodeEntry;
    const bool link = mode == ConnectMode::DeepLinkEntry;
    const bool details = mode == ConnectMode::MetadataDriven || mode == ConnectMode::Manual;

    if (mode != ConnectMode::MetadataDriven)
        m_serverName.clear();

    m_codePart->setVisible(code);
    m_linkPart->setVisible(link);
    m_pasteBtn->setVisible(link);
    m_hostPart->setVisible(details);
    m_portPart->setVisible(details);
    m_hostEdit->setReadOnly(mode == ConnectMode::MetadataDriven);
    m_portEdit->setReadOnly(mode == ConnectMode::MetadataDriven);
    showLoginBoxes(details);
    m_loginBtn->hide();
    m_encrypted->setVisible(mode == ConnectMode::Manual);

    // A join code finds the server first, and then shows it. A link only shows it.
    m_connectBtn->setText(code ? tr("Find server") : link ? tr("Open link") : tr("Connect"));
    m_connectBtn->show();
    m_reconnectBtn->setVisible(details);
    setWanted(m_manualBtn, mode != ConnectMode::Manual);
    if (!isRouteAddress())
        m_logins.clear(); // they were for another server
    showLogins();
    showLeaving();

    showHeading();
    showChannel();
    if (m_aac)
        m_aac->focusManager()->controlsChanged();
}

void ConnectScreen::showHeading()
{
    QString heading;
    switch (m_mode) {
    case ConnectMode::JoinCodeEntry: heading = tr("Enter a join code"); break;
    case ConnectMode::DeepLinkEntry: heading = tr("Enter TeamTalk link"); break;
    case ConnectMode::MetadataDriven:
        heading = m_serverName.isEmpty() ? tr("Server details") : m_serverName;
        break;
    case ConnectMode::Manual: heading = tr("Connect manually"); break;
    }
    m_heading->setText(heading);
}

void ConnectScreen::configureForManual()
{
    const bool keep = m_keepAddress;
    showMode(ConnectMode::Manual);
    if (!keep)
        fillLastServer();
    focusOn(m_hostEdit);
}

void ConnectScreen::fillLastServer()
{
    if (!m_aac)
        return;
    m_hostEdit->setText(m_aac->lastHost());
    m_portEdit->setText(m_aac->lastPort() ? QString::number(m_aac->lastPort()) : QString());
    m_userEdit->setText(m_aac->lastUsername());
    m_passEdit->setText(m_aac->lastPassword());
    setRoute(m_aac->lastRoute());
    m_logins.clear(); // the boxes have the last login now, and not one that was chosen
}

// Call this after filling in the address and port
void ConnectScreen::setRoute(const ServerRoute& route, const ServerChannel& channel)
{
    m_route = route;
    m_channel = channel;
    m_routeHost = m_hostEdit->text().trimmed();
    m_routePort = m_portEdit->text().trimmed();
    m_encrypted->setChecked(route.encrypted);
    showChannel();
}

bool ConnectScreen::isRouteAddress() const
{
    return m_hostEdit->text().trimmed().compare(m_routeHost, Qt::CaseInsensitive) == 0
        && m_portEdit->text().trimmed() == m_routePort;
}

ServerChannel ConnectScreen::channel() const
{
    const bool details = m_mode == ConnectMode::MetadataDriven || m_mode == ConnectMode::Manual;
    return details && isRouteAddress() ? m_channel : ServerChannel();
}

QString ConnectScreen::channelName() const
{
    const ServerChannel next = channel();
    if (next.isEmpty())
        return QString();
    const QStringList names = next.path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    return names.isEmpty() ? tr("Main channel") : names.last().simplified();
}

void ConnectScreen::showChannel()
{
    const QString name = channelName();
    m_channelLabel->setText(name.isEmpty() ? QString() : tr("Channel: %1").arg(name));
    m_channelLabel->setVisible(!name.isEmpty());
}

void ConnectScreen::forgetChannel()
{
    m_channel = ServerChannel();
    showChannel();
    m_passEdit->keepPrivate(); // nobody who comes later can hear it
}

void ConnectScreen::setCurrentChannel(const QString& name)
{
    m_currentChannel = name;
    showLeaving();
}

// Staying without a channel to go to leaves nothing
void ConnectScreen::showLeaving()
{
    const bool leaves = !m_currentChannel.isEmpty() && !(isStaying() && channel().isEmpty());
    //: %1 is the name of a channel
    m_leavingLabel->setText(leaves ? tr("You are in %1. Connecting leaves it.").arg(m_currentChannel) : QString());
    m_leavingLabel->setVisible(leaves);
}

ServerRoute ConnectScreen::route() const
{
    ServerRoute route;
    if (isRouteAddress())
        route = m_route;
    route.encrypted = m_encrypted->isChecked();
    return route;
}

void ConnectScreen::configureForDeepLinkEntry()
{
    showMode(ConnectMode::DeepLinkEntry);
    focusOn(m_linkEdit);
}

void ConnectScreen::requestJoinCode()
{
    showMode(ConnectMode::JoinCodeEntry);
    focusOn(m_codeEdit);
}

void ConnectScreen::findJoinCode(const QString& code)
{
    showMode(ConnectMode::JoinCodeEntry);
    m_codeEdit->setText(code.trimmed());
    focusOn(m_connectBtn);
    go();
}

//
// Pre-fill host/port when metadata-driven
//
void ConnectScreen::setMetadata(const QString& host, quint16 port)
{
    showServer(QString(), host, QString::number(port), false);
    tell(tr("Server details loaded"));
}

void ConnectScreen::configureForMetadata(const QString& serverName, const QString& host,
                                         const QString& port, bool accountBased,
                                         const QString& username, const QString& password,
                                         const ServerRoute& route, const ServerChannel& channel,
                                         bool withoutLogin)
{
    if (host.isEmpty()) {
        for (AACTextField* field : {m_codeEdit, m_linkEdit, m_hostEdit, m_portEdit, m_userEdit, m_passEdit})
            field->setText(QString());
        setRoute(ServerRoute());
        m_logins.clear();
        showLogins();
        return;
    }
    showServer(serverName.simplified(), host, port, accountBased, username, password, route, channel,
               withoutLogin);
    const QString name = m_serverName.isEmpty() ? host : m_serverName;
    // Together, because a second message would cut off the first
    //: %1 is a server, %2 is the name of a channel
    QString ready = channelName().isEmpty() ? name : tr("%1, channel %2").arg(name, channelName());
    //: %1 is a server
    ready = isChoosing() ? tr("%1. Choose a login").arg(ready) : /*: %1 is a server */ tr("%1, ready to connect").arg(ready);
    if (!m_logins.isEmpty() && !isChoosing())
        //: %1 is a server, %2 is the login it will use
        ready = tr("%1. %2").arg(ready, m_loginLabel->text());
    if (m_leavingLabel->isVisibleTo(this))
        //: %1 is a server, %2 is the channel they are in now
        ready = tr("%1. You are in %2. Connecting leaves it.").arg(ready, m_currentChannel);
    tell(ready);
}

bool ConnectScreen::configureForReconnect()
{
    if (!m_aac || m_aac->lastHost().isEmpty()) {
        setErrorMessage(tr("There is no last server to reconnect to."));
        return false;
    }
    setErrorMessage(QString());
    showLastServer();
    //: %1 is the address of a server
    tell(tr("Reconnecting to %1").arg(m_aac->lastHost()));
    return true;
}

// Always the login that was used last, so there is nothing to choose
void ConnectScreen::showLastServer()
{
    showServer(QString(), m_aac->lastHost(), QString::number(m_aac->lastPort()), false,
               m_aac->lastUsername(), m_aac->lastPassword(), m_aac->lastRoute(), ServerChannel(), true);
}

void ConnectScreen::showServer(const QString& name, const QString& host, const QString& port,
                               bool accountBased, const QString& username, const QString& password,
                               const ServerRoute& route, const ServerChannel& channel,
                               bool withoutLogin)
{
    showMode(ConnectMode::MetadataDriven);
    m_serverName = name;
    showHeading();
    m_hostEdit->setText(host);
    m_portEdit->setText(port);

    m_userEdit->setText(username); // the login that came with it, if there is one
    m_passEdit->setText(username.isEmpty() ? QString() : password);
    m_foundRoute = route;
    setRoute(route, channel);

    m_logins.clear();
    if (username.isEmpty() && !withoutLogin)
        findLogins(host, port.toInt());
    showLogin(accountBased || !username.isEmpty());
    showLogins();
    if (m_logins.size() == 2 && !m_logins.at(0).username.isEmpty() && m_login == 0) {
        chooseLogin(0); // the only one that is saved
        return;
    }
    showLeaving();
    if (isChoosing()) {
        focusOn(m_loginKeys.first());
        return;
    }
    focusOn(accountBased && m_userEdit->text().isEmpty() ? static_cast<QWidget*>(m_userEdit) : m_connectBtn);
}

//
// Which login
//

// The saved password is only for the server it was saved for. No other one is ever sent it.
void ConnectScreen::findLogins(const QString& host, int port)
{
    m_login = -1;
    m_usingFirst = false;
    if (!m_findLogins)
        return;
    const SavedLogins saved = m_findLogins(host, port);
    m_logins = saved.logins;
    m_usingFirst = saved.usingFirst;

    const bool onlyOne = m_logins.size() == 1;
    const bool withoutName = std::any_of(m_logins.cbegin(), m_logins.cend(),
                                         [](const ServerInfo& login) { return login.username.isEmpty(); });
    if (onlyOne && withoutName && !m_usingFirst) {
        // The boxes are empty already. Only how to reach the server is worth having.
        setRoute(m_logins.first().safeRoute(m_foundRoute), m_channel);
        m_logins.clear();
    }
    if (m_logins.isEmpty())
        return;
    if (!withoutName) {
        ServerInfo none = m_logins.first(); // the same server
        none.username.clear();
        none.password.clear();
        m_logins << none;
    }
    if (onlyOne)
        m_login = 0;
}

void ConnectScreen::showLogins()
{
    for (AACKeyButton* key : std::as_const(m_loginKeys)) {
        m_loginChoices->layout()->removeWidget(key);
        key->hide();
        key->deleteLater();
    }
    m_loginKeys.clear();

    const bool here = m_mode == ConnectMode::MetadataDriven && !m_logins.isEmpty();
    const bool choosing = here && isChoosing();
    const auto keyText = [this](int i) {
        const QString name = m_logins.at(i).username;
        if (i == 0 && m_usingFirst)
            return name.isEmpty() ? tr("Stay with no username") : /*: %1 is the username they have now */ tr("Stay as %1").arg(name);
        return name.isEmpty() ? tr("Use no username") : /*: %1 is a username */ tr("Use %1").arg(name);
    };
    if (choosing) {
        for (int i = 0; i < m_logins.size(); ++i) {
            auto* key = new AACKeyButton(keyText(i), m_aac, m_loginChoices);
            key->setFont(wordsFont());
            connect(key, &AACKeyButton::keyActivated, this, [this, i]() {
                chooseLogin(i);
                tell(m_loginLabel->text());
            });
            m_loginChoices->layout()->addWidget(key);
            key->show();
            m_loginKeys << key;
        }
        // Connect comes back when they have chosen
        showLoginBoxes(false);
        m_loginBtn->hide();
        m_connectBtn->hide();
        m_reconnectBtn->hide();
    } else if (m_mode == ConnectMode::MetadataDriven) {
        m_connectBtn->show();
        m_reconnectBtn->show();
    }
    m_loginChoices->setVisible(choosing);
    m_loginLabel->setText(!here ? QString() : choosing ? tr("Choose a login") : /*: %1 is a username */ tr("Using %1").arg(loginName()));
    m_loginLabel->setVisible(here);
    // With only one other, it is one press instead of two
    if (here && !choosing)
        m_changeLoginBtn->setText(m_logins.size() == 2 ? keyText(1 - m_login) : tr("Choose another login"));
    setWanted(m_changeLoginBtn, here && !choosing && m_logins.size() > 1);
    updateExtras();
    if (m_aac)
        m_aac->focusManager()->controlsChanged();
}

QString ConnectScreen::loginName() const
{
    const QString name = m_login >= 0 && m_login < m_logins.size() ? m_logins.at(m_login).username : QString();
    //: Goes into a sentence, so it starts with a small letter
    return name.isEmpty() ? tr("no username") : /*: Goes into a sentence. %1 is a username. */ tr("your %1 login").arg(name);
}

// Nothing connects yet. They go to Connect.
void ConnectScreen::chooseLogin(int index)
{
    if (index < 0 || index >= m_logins.size())
        return;
    emit reconnectCancelled();
    setErrorMessage(QString()); // it was about another login
    m_login = index;
    const ServerInfo login = m_logins.at(index);
    m_userEdit->setText(login.username);
    m_passEdit->setText(login.password);
    setRoute(login.safeRoute(m_foundRoute), m_channel);
    showLogin(!login.username.isEmpty());
    showLogins();
    showLeaving();
    focusOn(m_connectBtn);
}

void ConnectScreen::changeLogin()
{
    if (m_logins.size() == 2) {
        chooseLogin(1 - m_login);
        tell(m_loginLabel->text());
        return;
    }
    m_login = -1;
    m_userEdit->setText(QString());
    m_passEdit->setText(QString());
    showLogins();
    showLeaving();
    if (!m_loginKeys.isEmpty())
        focusOn(m_loginKeys.first());
    tell(m_loginLabel->text());
}

bool ConnectScreen::isStaying() const
{
    return m_mode == ConnectMode::MetadataDriven && m_usingFirst && !m_logins.isEmpty() && m_login == 0;
}

// Most servers let people in without these, so they are only there when they are wanted
void ConnectScreen::showLoginBoxes(bool show)
{
    for (QWidget* part : QList<QWidget*>{m_userPart, m_sayPassword, m_passPart})
        part->setVisible(show);
}

void ConnectScreen::showLogin(bool show)
{
    showLoginBoxes(show);
    m_loginBtn->setVisible(!show);
    if (m_aac)
        m_aac->focusManager()->controlsChanged();
}

//
// Connect and Back
//
void ConnectScreen::go()
{
    emit reconnectCancelled();

    if (m_mode == ConnectMode::JoinCodeEntry || m_mode == ConnectMode::DeepLinkEntry) {
        const bool code = m_mode == ConnectMode::JoinCodeEntry;
        AACTextField* field = code ? m_codeEdit : m_linkEdit;
        const QString text = field->text().trimmed();
        if (text.isEmpty()) {
            focusOn(field);
            setErrorMessage(code ? tr("Type the join code first.") : tr("Type or paste a link first."));
        } else if (code) {
            tell(tr("Finding the server"));
            emit joinCodeEntered(text);
        } else {
            emit deepLinkEntered(text);
        }
        return;
    }

    ConnectDetails info;
    info.host     = m_hostEdit->text().trimmed();
    info.port     = m_portEdit->text().trimmed().toUShort();
    info.username = m_userEdit->text();
    info.password = m_passEdit->text();
    info.route    = route();
    info.channel  = channel();
    info.stay     = isStaying();
    emit connectRequested(info);
}

// The hidden ones too, because another way to connect can show them
QList<QWidget*> ConnectScreen::interactiveWidgets() const
{
    return AACFocusManager::controlsIn(m_area->column()->parentWidget());
}

QList<QWidget*> ConnectScreen::primaryWidgets() const
{
    return interactiveWidgets();
}

QList<QWidget*> ConnectScreen::extraWidgets() const
{
    return {m_changeLoginBtn, m_manualBtn}; // not Paste link, because links are long to type
}

QLayout* ConnectScreen::rootLayout() const
{
    return m_area->column();
}

bool ConnectScreen::goBack()
{
    emit reconnectCancelled();

    emit backRequested();
    return true;
}

void ConnectScreen::focusOn(QWidget* control)
{
    if (m_aac)
        m_aac->focusManager()->focusOn(control);
}

void ConnectScreen::speak(const QString& text)
{
    if (!m_aac)
        return;
    if (m_aac->speechEngine())
        m_aac->speechEngine()->speakNotification(text);
}

void ConnectScreen::tell(const QString& message)
{
    if (!m_aac)
        return;
    if (m_aac->speechEngine())
        m_aac->speechEngine()->speakNotification(message, SpeechPriority::System);
}

void ConnectScreen::showReconnectSpinner()
{
    if (isReconnecting()) {
        // Still trying. Only a sound, so that nobody has to hear the same words ten times.
        if (m_aac && m_aac->earcons())
            m_aac->earcons()->reconnectAttempt();
        return;
    }

    setUiEnabled(false);
    m_reconnectOverlay->setVisible(true);
    m_reconnectOverlay->raise();
    configureForReconnect(); // says which server
    // Only Back can be used, so on a small display it must not be on another screenful
    for (QWidget* part : QList<QWidget*>{m_hostPart, m_portPart, m_userPart, m_sayPassword, m_passPart, m_loginBtn, m_encrypted,
                                         m_loginLabel, m_loginChoices, m_changeLoginBtn, m_connectBtn, m_reconnectBtn, m_manualBtn})
        setWanted(part, false);
    updateExtras();
    focusOn(m_backBtn);
    placeOverlay();
}

bool ConnectScreen::isReconnecting() const
{
    return !m_reconnectOverlay->isHidden();
}

// Covers everything except Back, so that it can be seen, touched and looked at
void ConnectScreen::placeOverlay()
{
    m_reconnectOverlay->setGeometry(rect());
    QRegion covered(rect());
    const QRect back(m_backBtn->mapTo(this, QPoint()), m_backBtn->size());
    m_reconnectOverlay->setMask(covered - back);
}

// Back moves when the screen changes size
bool ConnectScreen::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_backBtn && isReconnecting()
        && (event->type() == QEvent::Move || event->type() == QEvent::Resize || event->type() == QEvent::Show))
        QTimer::singleShot(0, this, &ConnectScreen::placeOverlay);
    return AACScreenBase::eventFilter(watched, event);
}

void ConnectScreen::hideReconnectSpinner()
{
    if (!isReconnecting())
        return; // connected without it, so the focus stays where it is

    m_reconnectOverlay->setVisible(false);
    m_connectBtn->show();
    if (m_aac->lastHost().isEmpty())
        showMode(ConnectMode::Manual); // the server was removed while it waited
    else
        showLastServer();
    setUiEnabled(true);
    if (!m_reconnectBtn->isHidden())
        focusOn(m_reconnectBtn);
}

void ConnectScreen::resizeEvent(QResizeEvent* event)
{
    AACScreenBase::resizeEvent(event);
    if (m_reconnectOverlay)
        placeOverlay();
}

void ConnectScreen::setErrorMessage(const QString& message, bool alreadySaid)
{
    m_errorLabel->setText(message);
    m_errorLabel->setVisible(!message.isEmpty());
    // The one who tries again also sees why, on every size of display
    // See AACPagedArea. With a link there are more keys, and on a phone they may not all fit with it.
    m_tryAgainPart->setProperty("aacTogether", !message.isEmpty() && m_mode != ConnectMode::DeepLinkEntry);
    if (!message.isEmpty() && !alreadySaid)
        tell(message);
}

// Back always works, so nobody is kept here
void ConnectScreen::setUiEnabled(bool enabled)
{
    for (AACTextField* field : {m_codeEdit, m_linkEdit, m_hostEdit, m_portEdit, m_userEdit, m_passEdit})
        field->setEnabled(enabled);
    for (AACKeyButton* key : {m_pasteBtn, m_loginBtn, m_changeLoginBtn, static_cast<AACKeyButton*>(m_encrypted), static_cast<AACKeyButton*>(m_sayPassword),
                              m_connectBtn, m_reconnectBtn, m_manualBtn})
        key->setEnabled(enabled);
}
