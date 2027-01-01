#include "InChannelScreen.h"
#include "AACMenuScreen.h"

#include <QAccessible>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QDateTime>
#include <QKeyEvent>

#include <algorithm>

#include "AACElementRegistry.h"
#include "AACFocusManager.h"
#include "AACEarconRouter.h"
#include "AACMessageHistoryViewer.h"
#include "AACMessageLog.h"
#include "AACPagedArea.h"
#include "AACToggle.h"
#include "UserListWidget.h"

// ------------------------------------------------------------
// InChannelScreen
// ------------------------------------------------------------
InChannelScreen::InChannelScreen(AACAccessibilityManager* aac,
                                 BackendAdapter* backend,
                                 QWidget* parent)
    : AACScreenBase(aac, parent)
    , m_aac(aac)
    , m_backend(backend)
{
    setScreenTitle(tr("Channel"));

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    m_area = new AACPagedArea(m_aac, this);
    m_rootLayout = m_area->column();
    m_area->setShortSpacing(12, true);

    m_channelLabel   = new QLabel(tr("Channel"), this);
m_channelLabel->setFocusPolicy(Qt::NoFocus);
m_channelLabel->setAccessibleName(tr("Channel name"));
    m_eventLabel     = new QLabel(this);
    //: Nobody is talking in the channel now
    m_speakingLabel  = new QLabel(tr("Channel quiet"), this);
m_speakingLabel->setFocusPolicy(Qt::NoFocus);
m_speakingLabel->setAccessibleName(tr("Speaking status"));
    m_presenceLabel  = new QLabel(tr("Participants: no one here"), this);
    m_transmitModeLabel = new QLabel(transmitModeText(
        static_cast<BackendAdapter::AACTransmitMode>(m_aac->modes().transmitMode)), this);
m_transmitModeLabel->setFocusPolicy(Qt::NoFocus);
m_transmitModeLabel->setAccessibleName(tr("Transmit mode"));
m_transmitModeLabel->setAccessibleDescription(
    tr("Tap to toggle, continuous, voice activation, or auto silence")
);
m_transmitModeLabel->setObjectName("transmitModeLabel");
//: Other people do not hear their microphone
m_transmitStatusLabel = new QLabel(tr("Not transmitting"), this);
m_transmitStatusLabel->setAccessibleName(tr("Transmit status"));
m_transmitStatusLabel->setFocusPolicy(Qt::NoFocus);
m_transmitStatusLabel->setVisible(true);
m_transmitStatusLabel->setObjectName("transmitStatusLabel");

m_newMessageIndicator = new QLabel(this);
m_newMessageIndicator->setObjectName("newMessageIndicator");
m_newMessageIndicator->setText(QString());
m_newMessageIndicator->setAccessibleName(tr("New message indicator"));
m_newMessageIndicator->setFocusPolicy(Qt::NoFocus);

    m_presenceLabel->setFocusPolicy(Qt::NoFocus);
    m_presenceLabel->setAccessibleName(tr("People here"));

    m_userList = new UserListWidget(m_aac, m_backend, this);
m_userList->setObjectName("userList");

connect(m_userList, &UserListWidget::personChosen, this, &InChannelScreen::writeRequested);

// Choosing the message box opens the AAC keyboard
m_messageBoxButton = new AACKeyButton(QString(), m_aac, this);
m_messageBoxButton->setObjectName("messageBoxButton");
connect(m_messageBoxButton, &AACKeyButton::keyActivated,
        this, [this]() { emit writeRequested(m_toUserId, m_currentUserRecipient); });

// ------------------------------------------------------------
// History Viewer (AAC-modal screen, visually prominent)
// ------------------------------------------------------------
m_historyContainer = new QWidget(this);
m_historyContainer->setVisible(false);
m_historyContainer->setAccessibleName(tr("Conversation history screen"));
m_historyContainer->setObjectName("historyScreen");
m_historyContainer->installEventFilter(this);

QVBoxLayout* histLay = new QVBoxLayout(m_historyContainer);
histLay->setContentsMargins(0, 0, 0, 0);

// Header
QLabel* histHeader = new QLabel(tr("Conversation history"), m_historyContainer);
histHeader->setAccessibleName(tr("Conversation history header"));
histHeader->setFocusPolicy(Qt::NoFocus);
histHeader->setStyleSheet("font-size: 22px; font-weight: bold;");
histHeader->setWordWrap(true);

// Actual viewer
m_historyViewer = new AACMessageHistoryViewer(m_aac->history(), m_historyContainer);
m_historyViewer->setAccessibleName(tr("Conversation history viewer"));
m_historyViewer->setHeading(histHeader);
histLay->addWidget(m_historyViewer);

// Close button, last as on every screen
m_closeHistoryButton = new AACKeyButton(tr("Close history"), m_aac, m_historyContainer);
m_closeHistoryButton->setAccessibleName(tr("Close history"));
m_closeHistoryButton->setDeepWell(true);
m_historyViewer->setBackKey(m_closeHistoryButton);

connect(m_closeHistoryButton, &AACKeyButton::keyActivated,
        this, [this](const QString&) { closeHistory(); });

// Instead of everything else while it is open
outer->addWidget(m_historyContainer);
outer->addWidget(m_area, 1);

m_messageLog = new AACMessageLog(m_aac, this);
m_messageLog->setObjectName("messageLog");
connect(m_messageLog, &AACMessageLog::focused, this, &InChannelScreen::messagesRead);
    m_sendToButton = new AACKeyButton(tr("Send to: Channel"), m_aac, this);
m_sendToButton->setObjectName("sendToButton");
    connect(m_sendToButton, &AACKeyButton::keyActivated,
            this, [this](const QString&) { onSendToClicked(); });
m_sendToPanel = new QWidget(this);
m_sendToPanel->setVisible(false);
m_sendToPanel->setAccessibleName(tr("Recipient choices"));
m_sendToPanel->setFocusPolicy(Qt::NoFocus);
m_sendToPanel->setAccessibleDescription(tr("Choose where to send your message"));
auto* sendToLayout = new QVBoxLayout(m_sendToPanel);
sendToLayout->setContentsMargins(0,0,0,0);
sendToLayout->setSpacing(4);

auto* header = new QLabel(tr("Recipients"), this);
header->setAccessibleName(tr("Recipient list"));
header->setFocusPolicy(Qt::NoFocus);
sendToLayout->addWidget(header);
m_sendToChannelButton = new AACKeyButton(tr("Channel"), m_aac, this);
m_sendToChannelButton->setAccessibleName(tr("Send to channel"));
m_sendToChannelButton->setDeepWell(true);
sendToLayout->addWidget(m_sendToChannelButton);
connect(m_sendToChannelButton, &AACKeyButton::keyActivated,
        this, [this](const QString&) { chooseRecipient(0, QString()); });
// The people in the channel, kept up to date by updateSendToPanel()
m_sendToUsersLayout = new QVBoxLayout();
m_sendToUsersLayout->setSpacing(4);
sendToLayout->addLayout(m_sendToUsersLayout);
m_closeSendToPanelButton = new AACKeyButton(tr("Close panel"), m_aac, this);
m_closeSendToPanelButton->setDeepWell(true);
sendToLayout->addWidget(m_closeSendToPanelButton);

connect(m_closeSendToPanelButton, &AACKeyButton::keyActivated,
        this, [this](const QString&) { closeSendToPanel(); });
    m_menuButton = AACMenuScreen::menuKey(this, m_aac);
    //: A key to go out of the channel
    m_leaveButton = new AACKeyButton(tr("Leave"), m_aac, this);
m_leaveButton->setAccessibleName(tr("Leave channel"));
m_leaveButton->setFocusPolicy(Qt::NoFocus);
m_leaveButton->setDeepWell(true);
    connect(m_leaveButton, &AACKeyButton::keyActivated,
            this, [this](const QString&) { onLeaveClicked(); });

    m_accountButton = new AACKeyButton(tr("Switch account"), m_aac, this);
    m_accountButton->setAccessibleDescription(tr("Uses another of your logins on this server."));
    connect(m_accountButton, &AACKeyButton::keyActivated, this, &InChannelScreen::switchAccountRequested);
    m_shareButton = new AACKeyButton(tr("Share server"), m_aac, this);
    m_shareButton->setAccessibleDescription(tr("Copies a link to this server and channel, for somebody else to open."));
    connect(m_shareButton, &AACKeyButton::keyActivated, this, &InChannelScreen::shareRequested);

    // The same as F8, for people who don't use a keyboard
    const auto makeSwitch = [this](const QString& name) {
        auto* made = new AACToggle(m_aac, this);
        made->setText(name);
        made->setAsksFirst(true);
        AACElementMetadata md;
        md.label = name;
        m_aac->registry()->setMetadata(made, md);
        return made;
    };
    m_microphone = makeSwitch(tr("Microphone"));
    m_microphone->setObjectName("microphoneSwitch");
    connect(m_microphone, &AACToggle::changeRequested,
            this, [this]() { toggleTransmit(); });

    //: A key that turns the whole channel down
    m_volDownButton   = new AACKeyButton(tr("Quieter"), m_aac, this);
    m_volDownButton->setAccessibleName(tr("Channel quieter"));
    connect(m_volDownButton, &AACKeyButton::keyActivated,
            this, [this]() { changeListeningVolume(-5); });

    //: A key that turns the whole channel up
    m_volUpButton     = new AACKeyButton(tr("Louder"), m_aac, this);
    m_volUpButton->setAccessibleName(tr("Channel louder"));
    connect(m_volUpButton, &AACKeyButton::keyActivated,
            this, [this]() { changeListeningVolume(+5); });

    m_setNormalButton = new AACKeyButton(tr("Set as normal"), m_aac, this);
    m_setNormalButton->setAccessibleName(tr("Set channel volume as normal"));
    connect(m_setNormalButton, &AACKeyButton::keyActivated,
            this, [this]() {
                // TeamTalk starts at this volume from now on
                const int percent = m_backend->listeningVolume();
                m_aac->setGlobalListeningVolume(percent);
                m_aac->saveProfile();
                if (m_aac->speechEngine() && m_aac->saysNotices())
                    m_aac->speechEngine()->speakNotification(
                        tr("%n percent is now your normal volume", nullptr, percent));
            });
m_historyButton = new AACKeyButton(tr("History"), m_aac, this);
m_historyButton->setAccessibleName(tr("Open conversation history"));
m_historyButton->setFocusPolicy(Qt::NoFocus);
m_historyButton->setDeepWell(true);
m_historyButton->setObjectName("historyButton");

connect(m_historyButton, &AACKeyButton::keyActivated,
        this, [this](const QString&) { openHistory(); });

    m_recording = makeSwitch(tr("Recording"));
    m_recording->setObjectName("recordingSwitch");
    connect(m_recording, &AACToggle::changeRequested,
            this, &InChannelScreen::recordingToggled);

    for (QLabel* label : {m_channelLabel, m_eventLabel, m_speakingLabel, m_presenceLabel,
                          m_transmitModeLabel, m_transmitStatusLabel, m_newMessageIndicator})
        label->setWordWrap(true);

    // Beside each other where there is room, so fewer screenfuls are needed
    constexpr int roomForWords = 250;
    constexpr int roomForKey = 130;
    m_area->addRow({m_channelLabel, m_eventLabel}, -1, roomForWords);
    m_area->addRow({m_speakingLabel, m_presenceLabel}, -1, roomForWords);
    m_rootLayout->addWidget(m_userList);
    m_area->addRow({m_transmitModeLabel, m_transmitStatusLabel}, -1, roomForWords);
m_rootLayout->addWidget(m_newMessageIndicator);
    // A long message gets the whole row, if it would not be seen whole beside Send to
    m_area->addRow({m_messageBoxButton, m_sendToButton}, -1, AACPagedArea::RoomForKey);
m_rootLayout->addWidget(m_sendToPanel);
    m_rootLayout->addWidget(m_messageLog);
    m_area->fillWith(m_messageLog);
    // In the order that AACFocus goes through them
    // These stay beside each other on the smallest phones too, so big words need the room
    for (AACKeyButton* key : {m_volDownButton, m_volUpButton, m_setNormalButton, m_accountButton, m_shareButton})
        key->setProperty("aacSharesRow", true);
    m_area->addFourKeys(m_microphone, m_volDownButton, m_volUpButton, m_setNormalButton);
    m_area->addRow({m_area->pair(m_historyButton, m_recording, roomForKey),
                    m_area->pair(m_accountButton, m_shareButton, AACPagedArea::LongestWord)});
    m_area->addRow({makeMoreKey(), m_menuButton, m_leaveButton});

    updateSendToButtonLabel();
    updatePresenceSummary();
}
// AACMainWindow gets every key press, and gives the ones with Shift to this first
bool InChannelScreen::speakStatus(int key)
{
    QString status;
    switch (key) {
    case Qt::Key_F3: // who is here
        status = m_presenceLabel->text();
        break;
    case Qt::Key_F4: { // who is speaking
        QStringList names;
        for (int id : std::as_const(m_activeSpeakers))
            names << m_backend->usernameForId(id);
        status = names.isEmpty() ? tr("No one is speaking")
                                 //: %1 is the people who are talking now, not loudspeakers
                                 : tr("Active speakers: %1").arg(names.join(", "));
        break;
    }
    case Qt::Key_F6: // messages that have not been read
        status = m_newMessageCount == 0 ? tr("No unread messages")
               : m_newMessageCount == 1 ? tr("%n unread message", nullptr, m_newMessageCount)
                                        : tr("%n unread messages", nullptr, m_newMessageCount);
        break;
    case Qt::Key_F10:
        status = m_transmitStatusLabel->text();
        break;
    case Qt::Key_F11:
        status = m_channelLabel->text();
        break;
    default:
        return false;
    }
    // They asked, so it is said in fatigue mode too. The voice is softer then.
    if (m_aac->speechEngine())
        m_aac->speechEngine()->speakNotification(status);
    return true;
}

void InChannelScreen::keyPressEvent(QKeyEvent* e)
{
// ⭐ F2: Speak current recipient
if (e->key() == Qt::Key_F2) {
    if (m_aac && m_aac->speechEngine() && m_aac->saysNotices()) {
        QString rec = m_currentUserRecipient.isEmpty()
            ? tr("Sending to channel")
            //: %1 is a person
            : tr("Sending to %1").arg(m_currentUserRecipient);
        m_aac->speechEngine()->speakNotification(rec);
    }
    return;
}
    // ⭐ F4: Speak channel status (speaking + transmit + presence)
    if (e->key() == Qt::Key_F4) {
        if (m_aac && m_aac->speechEngine() && m_aac->saysNotices()) {
            QString status = QString("%1. %2. %3.")
                .arg(m_speakingLabel->text())
                .arg(m_transmitStatusLabel->text())
                .arg(m_presenceLabel->text());
            m_aac->speechEngine()->speakNotification(status);
        }
        return;
    }

    // ⭐ F5: Speak last message without entering the log
    if (e->key() == Qt::Key_F5) {
        if (m_messageLog && m_messageLog->count() > 0 &&
            m_aac && m_aac->speechEngine() && m_aac->saysNotices()) {
            auto* item = m_messageLog->item(m_messageLog->count() - 1);
            m_aac->speechEngine()->speakAsked(item->data(Qt::AccessibleTextRole).toString());
        }
        return;
    }

    // ⭐ F6: Jump to message log (blind‑friendly, AAC‑safe)
    if (e->key() == Qt::Key_F6) {
        if (m_messageLog) {

            // Announce BEFORE resetting
            if (m_aac && m_aac->speechEngine() && m_aac->saysNotices()) {
                if (m_newMessageCount > 0) {
                    m_aac->speechEngine()->speakNotification(
                        m_newMessageCount == 1 ? tr("Message log: %n new message", nullptr, m_newMessageCount)
                                               : tr("Message log: %n new messages", nullptr, m_newMessageCount)
                    );
                } else {
                    m_aac->speechEngine()->speakNotification(tr("Message log"));
                }
            }

            // Reset AFTER announcing
            m_aac->focusManager()->focusOn(m_messageLog);
        }
        return;
    }
// ⭐ F7: Toggle AACMessageHistoryViewer (AAC‑modal screen)
if (e->key() == Qt::Key_F7) {
    if (isHistoryOpen()) {
        closeHistory();
        if (m_aac && m_aac->speechEngine() && m_aac->saysNotices())
            m_aac->speechEngine()->speakNotification(tr("Closed history"));
    } else {
        openHistory();
    }
    return;
}
    // Default handling
    QWidget::keyPressEvent(e);
}
QString InChannelScreen::shortHelp() const
{
    return isHistoryOpen() ? m_historyViewer->shortHelp() : QString();
}

QString InChannelScreen::contextualHelp() const
{
    if (isHistoryOpen())
        return m_historyViewer->contextualHelp();

    return tr(
        "Channel. "
        "Choose a person to write them a private message. "
        "Choose the message box to write to the channel. "
        "Microphone turns your microphone on or off. "
        "Recording records the conversation until you turn it off. "
        "History has earlier messages. "
        "Switch account uses another of your logins on this server. "
        "Share server copies a link to this server. "
        "Menu has help, settings and Stop speaking. "
        "Leave leaves the channel."
    );
}

// Only keys that work here. AACMainWindow gets every key press, so not keyPressEvent above.
QString InChannelScreen::keyboardHelp() const
{
    if (isHistoryOpen())
        return QString(); // its help has them
    return tr(
        "If you choose with Enter, you can type straight away. "
        "%1 "
        "F6 speaks your message. "
        "F7 clears your message. "
        "F8 turns your microphone on or off. "
        "Shift+F3 says who is here. "
        "Shift+F4 says who is talking. "
        "Shift+F6 says how many messages are unread. "
        "Shift+F9 switches account. "
        "Shift+F10 says if you are transmitting. "
        "Shift+F11 says the channel name."
    ).arg(symbolGridShown() ? tr("F4 opens the AAC keyboard, and F5 opens the symbols.")
                            : tr("F4 opens the AAC keyboard."));
}
QList<QWidget*> InChannelScreen::interactiveWidgets() const
{
    QList<QWidget*> out;
    // Who is here comes first. AACMainWindow adds any that are left out.
    out << m_userList->controls();
    out << m_messageBoxButton;
    out << m_sendToButton;
    out << m_messageLog;
    out << m_microphone;
    out << m_volDownButton << m_volUpButton << m_setNormalButton;
    out << m_historyButton;
    out << m_recording;
    out << m_accountButton;
    out << m_shareButton;
    out << moreKey();
    out << m_menuButton;
    out << m_leaveButton;
    return out;
}

QList<QWidget*> InChannelScreen::primaryWidgets() const
{
    // Who is here, reading and writing messages, talking, and a way out
    QList<QWidget*> out = m_userList->people();
    out << m_messageBoxButton;
    out << m_sendToButton;
    out << m_messageLog;
    out << m_microphone;
    if (m_recording->isChecked()) // so that they can see it, and stop it
        out << m_recording;
    out << moreKey();
    out << m_menuButton; // the way to the settings, where Ultra-Minimal Mode is turned off
    out << m_leaveButton; // nothing else leaves a channel
    return out;
}

QLayout* InChannelScreen::rootLayout() const
{
    return m_rootLayout;
}

QWidget* InChannelScreen::predictiveStripContainer() const
{
    return nullptr; // word suggestions are where the message is written
}

void InChannelScreen::setChannelName(const QString& name)
{
    const QString trimmed = name.trimmed();

    if (trimmed.isEmpty()) {
        m_channelLabel->setText(tr("Channel"));
        setScreenTitle(tr("Channel"));
        emitInitialTitle();
        return;
    }

    m_channelLabel->setText(tr("Channel: %1").arg(trimmed));
    setScreenTitle(trimmed);
    emitInitialTitle();
}

void InChannelScreen::setTransmitStatus(bool enabled)
{
    //: Other people hear their microphone
    const QString status = enabled ? tr("Transmit on") : tr("Not transmitting");

    // The backend also reports it when nothing changed
    if (status == m_transmitStatusLabel->text())
        return;

    m_transmitStatusLabel->setText(status);
    m_microphone->setChecked(enabled);
    // On the switch, a screen reader says that it has changed
    if (QAccessible::isActive() && m_aac->focusManager()->current() == m_microphone)
        return;
    if (m_aac && m_aac->speechEngine() && m_aac->saysNotices())
        m_aac->speechEngine()->speakEvent(status);
}

void InChannelScreen::setRecording(bool on)
{
    m_recording->setChecked(on);
    updateExtras();
}

void InChannelScreen::toggleTransmit()
{
    emit transmitToggled(!m_backend->transmitEnabled());
}

void InChannelScreen::updateSelfVoiceState(const SelfVoiceEvent& event)
{
    const bool speaking = (event.state == SelfVoiceState::Transmitting);

    if (m_backend)
        m_userList->setUserSpeaking(m_backend->selfUserId(), speaking);

    if (speaking)
        m_eventLabel->setText(tr("You are transmitting…"));
    else
        m_eventLabel->setText(tr("Not transmitting"));
m_eventLabel->setFocusPolicy(Qt::NoFocus);
m_eventLabel->setAccessibleName(tr("Event status"));
}
void InChannelScreen::updateOtherUserVoiceState(const OtherUserVoiceEvent& event)
{
    const bool speaking = (event.state == OtherUserVoiceState::Speaking);
    m_userList->setUserSpeaking(event.userId, speaking);

    if (speaking)
        m_activeSpeakers.insert(event.userId);
    else
        m_activeSpeakers.remove(event.userId);
    updateSpeakingLabel();
}

void InChannelScreen::updateSpeakingLabel()
{
    if (m_activeSpeakers.isEmpty()) {
        m_speakingLabel->setText(tr("Channel quiet"));
    }
    else if (m_activeSpeakers.size() == 1) {
        m_speakingLabel->setText(tr("%1 is speaking…").arg(
            m_backend->usernameForId(*m_activeSpeakers.begin())));
    }
    else {
        m_speakingLabel->setText(
            tr("%n people are speaking…", nullptr, int(m_activeSpeakers.size())));
    }
}

void InChannelScreen::onUserJoined(const QString& username)
{
    // The main window asks for the earcon

    // ⭐ Optional: speech announcement
    if (m_aac && m_aac->speechEngine() && m_aac->saysNotices()) {
        m_aac->speechEngine()->speakEvent(
            tr("%1 joined the channel").arg(username)
        );
    }
}

void InChannelScreen::onUserLeft(const QString& username)
{
    // The main window asks for the earcon

    // ⭐ Optional: speech announcement
    if (m_aac && m_aac->speechEngine() && m_aac->saysNotices()) {
        m_aac->speechEngine()->speakEvent(
            tr("%1 left the channel").arg(username)
        );
    }
}
void InChannelScreen::changeListeningVolume(int step)
{
    m_backend->setListeningVolume(m_backend->listeningVolume() + step);
    if (m_aac->speechEngine() && m_aac->saysNotices())
        m_aac->speechEngine()->speakNotification(
            tr("Channel volume %n percent", nullptr, m_backend->listeningVolume()));
}

void InChannelScreen::setEventMessage(const QString& msg)
{
    m_eventLabel->setText(msg);
}

void InChannelScreen::setUsers(const QList<ChannelUser>& users)
{
    m_usernames.clear();
    QSet<int> stillSpeaking;
    for (const ChannelUser& user : users) {
        //: %1 is the nickname of the person using the app
        m_usernames.append(user.isSelf ? tr("%1 (you)").arg(user.name) : user.name);
        if (m_activeSpeakers.contains(user.id))
            stillSpeaking.insert(user.id);
    }
    m_userList->setUsers(users);
    if (isVisible() && m_aac->layoutEngine())
        m_aac->layoutEngine()->applyLargeTargets(this); // to the keys of somebody new
    updateExtras();
    updateSendToPanel(users);
    updatePresenceSummary();

    m_activeSpeakers = stillSpeaking;
    updateSpeakingLabel();
}

QString InChannelScreen::whoIsHere() const
{
    QStringList others;
    for (const ChannelUser& user : m_backend->channelUsers())
        if (!user.isSelf)
            others << user.name;

    // The whole list is on the screen, so a busy channel only gives a few names
    constexpr int few = 5;
    if (others.isEmpty())
        return tr("Nobody else is here.");
    if (others.size() == 1)
        //: %1 is a person in the channel
        return tr("%1 is here.").arg(others.first());
    if (others.size() > few)
        //: %1 is some of their names
        return tr("%n other people are here, including %1.", nullptr, int(others.size()))
            .arg(others.mid(0, few).join(", "));
    const QString last = others.takeLast();
    //: %1 is one or more people in the channel, %2 is the last one
    return tr("%1 and %2 are here.").arg(others.join(", "), last);
}

QString InChannelScreen::transmitModeText(BackendAdapter::AACTransmitMode mode)
{
    switch (mode) {
    case BackendAdapter::AACTransmitMode::Continuous:
        return tr("Transmit mode: Continuous");
    case BackendAdapter::AACTransmitMode::VoiceActivation:
        return tr("Transmit mode: Voice activation");
    case BackendAdapter::AACTransmitMode::AutoSilence:
        return tr("Transmit mode: Auto‑silence");
    case BackendAdapter::AACTransmitMode::TapToToggle:
        break;
    }
    return tr("Transmit mode: Toggle transmit");
}

void InChannelScreen::setTransmitModeLabel(BackendAdapter::AACTransmitMode mode)
{
    m_transmitModeLabel->setText(transmitModeText(mode));
    if (m_aac && m_aac->speechEngine() && m_aac->saysNotices()) {
        // This interrupts the transmit status, so say both
        m_aac->speechEngine()->speakEvent(
            //: %1 is how their microphone is turned on, %2 is whether it is on now
            tr("%1. %2").arg(m_transmitModeLabel->text(), m_transmitStatusLabel->text()));
    }
}

void InChannelScreen::onAACMessageReceived(const AACMessage& msg)
{
    const bool mine = msg.fromUserId != 0 && msg.fromUserId == m_backend->selfUserId();

    if (!mine) {
        // Earcon
        if (m_aac->earcons()) {
            if (msg.isPrivate)
                m_aac->earcons()->privateMessageReceived();
            else
                m_aac->earcons()->messageReceived();
        }

        // Speech announcement
        if (m_aac->speechEngine() && m_aac->saysNotices() && m_aac->modes().speakIncomingMessages) {
            if (!msg.isPrivate) {
                //: %1 is who wrote it, %2 is the message
                m_aac->speechEngine()->speakMessage(tr("Message from %1: %2").arg(msg.fromUsername, msg.text));
            } else {
                // Everybody in the channel could hear it through the microphone
                const QString who = tr("Private message from %1").arg(msg.fromUsername);
                if (m_backend->transmitEnabled())
                    m_aac->speechEngine()->speakMessage(who);
                else
                    //: %1 is who wrote it, %2 is the message
                    m_aac->speechEngine()->speakMessage(tr("Private message from %1: %2").arg(msg.fromUsername, msg.text), who);
            }
        }

        // Visual indicator
        m_newMessageIndicator->setText(
            msg.isPrivate ? tr("🔒 Private message from %1").arg(msg.fromUsername)
                          : tr("📨 Message from %1").arg(msg.fromUsername));
        ++m_newMessageCount;
    }

    QString prefix;
    QString who;
    if (msg.isPrivate) {
        //: %1 is the person they wrote to. Keep the space at the end.
        prefix = mine ? tr("You → %1 (private): ").arg(msg.toUsername)
                      //: %1 is the person who wrote to them. Keep the space at the end.
                      : tr("(Private) %1 → You: ").arg(msg.fromUsername);
        who = mine ? tr("You to %1, private").arg(msg.toUsername)
                   : tr("%1, private").arg(msg.fromUsername);
    } else {
        prefix = mine ? tr("You → Channel: ") : /*: %1 is the person who wrote the message. Keep the space at the end. */ tr("%1: ").arg(msg.fromUsername);
        //: The person using the app, as the one who wrote a message
        who = mine ? tr("You") : msg.fromUsername;
    }

    const QDateTime now = QDateTime::currentDateTime();
    const QString time = now.toString("HH:mm");
    // Joined with +, because a message can have a %1 of its own
    m_messageLog->addMessage("[" + time + "] " + prefix + msg.text,
                             who + ": " + msg.text + ". " + time);
    if (!mine && AACFocusManager::hasFocus(m_messageLog))
        messagesRead();

    // The history keeps every message
    if (m_aac->history()) {
        AACMessageEvent ev;
        ev.text      = msg.text;
        ev.fromUser  = msg.fromUsername;
        ev.timestamp = now;
        m_aac->history()->addMessage(ev);
    }
}

void InChannelScreen::messagesRead()
{
    m_newMessageCount = 0;
    m_newMessageIndicator->clear();
}

void InChannelScreen::onLeaveClicked()
{
    emit leaveChannelRequested();
}

// AACFocus stays inside the history until it closes, and then goes back to where it was
void InChannelScreen::openHistory()
{
    if (isHistoryOpen())
        return;
    if (m_aac->speechEngine() && m_aac->saysNotices())
        m_aac->speechEngine()->speakNotification(tr("Conversation history"));

    m_historyContainer->setVisible(true); // the messages are there from now on
    AACFocusManager* focus = m_aac->focusManager();
    focus->openPanel(m_historyContainer, {{m_historyViewer->newestMessage()}});
    focus->setControls(m_historyContainer, [this]() {
        QList<QWidget*> controls = m_historyViewer->interactiveWidgets();
        for (QWidget* control : AACFocusManager::controlsIn(m_historyContainer))
            if (!controls.contains(control))
                controls << control;
        return AACFocusManager::rowsFor(controls);
    });
    if (!m_historyViewer->newestMessage())
        m_historyViewer->jumpToLastEvent(); // says that there are none
}

void InChannelScreen::closeHistory()
{
    if (isHistoryOpen())
        m_aac->focusManager()->closePanel();
}

// The history has the whole screen to itself, however it was opened or closed
bool InChannelScreen::eventFilter(QObject* obj, QEvent* event)
{
    if (obj == m_historyContainer
        && (event->type() == QEvent::ShowToParent || event->type() == QEvent::HideToParent))
        m_area->setVisible(event->type() == QEvent::HideToParent);
    return AACScreenBase::eventFilter(obj, event);
}

void InChannelScreen::onSendToClicked()
{
    if (isSendToPanelOpen()) {
        closeSendToPanel();
        return;
    }
    if (m_aac->speechEngine() && m_aac->saysNotices())
        m_aac->speechEngine()->speakNotification(tr("Choose message recipient"));
    m_aac->focusManager()->openPanel(m_sendToPanel, sendToRows());
}

void InChannelScreen::closeSendToPanel()
{
    if (isSendToPanelOpen())
        m_aac->focusManager()->closePanel();
}

void InChannelScreen::chooseRecipient(int userId, const QString& username)
{
    m_toUserId = userId;
    m_currentUserRecipient = username;
    updateSendToButtonLabel();
    closeSendToPanel();
}

void InChannelScreen::sendToChannel()
{
    chooseRecipient(0, QString());
}

void InChannelScreen::updateSendToPanel(const QList<ChannelUser>& users)
{
    for (int i = int(m_sendToUsers.size()) - 1; i >= 0; --i) {
        const SendToUser old = m_sendToUsers.at(i);
        const bool here = std::any_of(users.begin(), users.end(),
            [&old](const ChannelUser& user) { return user.id == old.id; });
        if (here)
            continue;
        m_sendToUsers.removeAt(i);
        old.button->hide();
        old.button->deleteLater();
    }

    for (const ChannelUser& user : users) {
        if (user.isSelf)
            continue;
        // The person chosen stays chosen if they leave. A message meant
        // for them is then refused, and never goes to the channel instead.
        if (user.id == m_toUserId && user.name != m_currentUserRecipient) {
            m_currentUserRecipient = user.name;
            updateSendToButtonLabel();
        }
        const auto found = std::find_if(m_sendToUsers.begin(), m_sendToUsers.end(),
            [&user](const SendToUser& known) { return known.id == user.id; });
        if (found != m_sendToUsers.end()) {
            found->button->setText(user.name);
            continue;
        }
        auto* button = new AACKeyButton(user.name, m_aac, m_sendToPanel);
        const int id = user.id;
        connect(button, &AACKeyButton::keyActivated,
                this, [this, id, button]() { chooseRecipient(id, button->text()); });
        m_sendToUsersLayout->addWidget(button);
        button->show();
        m_sendToUsers.append({id, button});
    }

    if (isSendToPanelOpen())
        m_aac->focusManager()->setControls(m_sendToPanel, sendToRows());
}

QVector<QVector<QWidget*>> InChannelScreen::sendToRows() const
{
    QVector<QVector<QWidget*>> rows{{m_sendToChannelButton}};
    for (const SendToUser& user : m_sendToUsers)
        rows.append(QVector<QWidget*>{user.button});
    rows.append(QVector<QWidget*>{m_closeSendToPanelButton});
    return rows;
}

void InChannelScreen::updatePresenceSummary()
{
    if (m_usernames.isEmpty()) {
        m_presenceLabel->setText(tr("People here: (none)"));
        return;
    }

    m_presenceLabel->setText(
        tr("People here: %1").arg(m_usernames.join(", ")));
}

void InChannelScreen::updateSendToButtonLabel()
{
    if (m_currentUserRecipient.isEmpty()) {
        m_messageBoxButton->setText(tr("Message to the channel"));
        m_sendToButton->setText(tr("Send to: Channel"));
    } else {
        m_messageBoxButton->setText(tr("Message to %1, private").arg(m_currentUserRecipient));
        //: %1 is a person, or the channel
        m_sendToButton->setText(tr("Send to: %1").arg(m_currentUserRecipient));
    }
}
