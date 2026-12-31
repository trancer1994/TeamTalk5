#include "AACShareServerScreen.h"
#include "AACEarconRouter.h"
#include "AACFramework.h"
#include "AACKeyButton.h"
#include "AACPagedArea.h"
#include "AACToggle.h"
#include "services/serverservice.h"

#include <QAccessible>
#include <QClipboard>
#include <QGuiApplication>
#include <QHostAddress>
#include <QLabel>
#include <QMimeData>
#include <QTimer>
#include <QVBoxLayout>

// Can only people on the same network, or the same computer, reach it?
static bool isNearby(const QString& host)
{
    const QHostAddress address(host);
    if (!address.isNull())
        return address.isPrivateUse() || address.isLoopback() || address.isLinkLocal();
    return !host.contains(QLatin1Char('.')) || host.endsWith(QLatin1String(".local"), Qt::CaseInsensitive);
}

AACShareServerScreen::AACShareServerScreen(const ServerInfo& server, const QString& channelName,
                                           bool channelNeedsPassword, AACAccessibilityManager* aac,
                                           QWidget* parent)
    : AACScreenBase(aac, parent)
    , m_server(server)
{
    setScreenTitle(tr("Share server"));

    const QString name = server.name.simplified();
    m_about << tr("Server: %1").arg(name.isEmpty() ? server.host : name);
    if (!server.channel.isEmpty())
        m_about << tr("Channel: %1").arg(channelName.simplified());
    if (!server.channel.isEmpty() && channelNeedsPassword)
        m_about << tr("This channel needs a password. It is not in the link, so tell people what it is.");
    if (isNearby(server.host))
        m_about << tr("This server is on your own network. The link only works for people on that network.");
    if (!server.certificates.isEmpty())
        m_about << tr("This server uses its own certificate. A link cannot carry it, so the server may refuse people.");

    QVBoxLayout* column = AACPagedArea::fill(this, aac);
    const auto addLabel = [this, column](const QString& text) {
        auto* label = new QLabel(this);
        label->setTextFormat(Qt::PlainText); // servers and channels choose their own names
        label->setWordWrap(true);
        label->setText(text);
        column->addWidget(label);
        return label;
    };
    for (const QString& line : std::as_const(m_about))
        addLabel(line);

    if (!server.username.isEmpty()) {
        m_login = new AACToggle(aac, this);
        m_login->setText(tr("Include my login"));
        const QString help = tr("Puts your username and password in the link. "
                                "Anyone with the link can then use your account.");
        m_login->setHelpText(help);
        m_login->setAccessibleDescription(help);
        // After the toggle has said that it changed
        connect(m_login, &AACToggle::activated, this, &AACShareServerScreen::onLoginChanged);
        column->addWidget(m_login);
    }

    auto* copyKey = new AACKeyButton(tr("Copy link"), aac, this);
    copyKey->setAccessibleDescription(tr("Copies the link, so that you can paste it in a message or an email."));
    connect(copyKey, &AACKeyButton::keyActivated, this, &AACShareServerScreen::copy);
    column->addWidget(copyKey);

    m_status = addLabel(QString());
    m_status->hide();

    auto* back = new AACKeyButton(tr("Back"), aac, this);
    connect(back, &AACKeyButton::keyActivated, this, &QWidget::close);
    column->addWidget(back);
    column->addStretch();
}

QString AACShareServerScreen::contextualHelp() const
{
    QString help = m_about.join(QLatin1Char(' ')) + QLatin1Char(' ')
        + tr("Choose Copy link, and then paste it where you want to share it. "
             "It opens in TeamTalk.") + QLatin1Char(' ');
    if (m_login)
        help += tr("Your login is only in the link if you turn on Include my login.") + QLatin1Char(' ');
    return help + tr("Press Escape to go back.");
}

QString AACShareServerScreen::shortHelp() const
{
    return tr("Choose Copy link, and paste it where you want to share it.");
}

void AACShareServerScreen::showEvent(QShowEvent* event)
{
    AACScreenBase::showEvent(event);
    if (std::exchange(m_opened, true))
        return;
    QTimer::singleShot(0, this, [this]() { say(m_about.join(QLatin1Char(' '))); }); // after AACFocus has arrived
}

// Together with the state, because a second message would cut off the first
void AACShareServerScreen::onLoginChanged(bool included)
{
    const bool old = std::exchange(m_copied, false); // that one is not what they chose now
    const QString words = included ? tr("Your login will be in the link. Anyone with the link can use your account.")
                                   : tr("Your login will not be in the link.");
    //: %1 is a sentence about what changed in the link
    showStatus(old ? tr("%1 Copy the link again.").arg(words) : words);
    // A screen reader says the state itself
    say(QAccessible::isActive() ? m_status->text()
                                //: %1 is On or Off, %2 is a sentence about the link
                                : tr("%1. %2").arg(included ? /*: Their login goes into the link */ tr("On") : /*: Their login does not go into the link */ tr("Off"), m_status->text()));
}

void AACShareServerScreen::copy()
{
    ServerInfo shared = m_server;
    const bool withLogin = m_login && m_login->isChecked();
    if (!withLogin) {
        shared.username.clear();
        shared.password.clear();
    }
    const QString link = ServerService::toDeepLink(shared);

    auto* data = new QMimeData;
    data->setText(link);
#ifdef Q_OS_WIN
    // Keeps a password out of the clipboard history, which can be sent to other computers
    if (withLogin)
        data->setData(QStringLiteral("application/x-qt-windows-mime;value=\"ExcludeClipboardContentFromMonitorProcessing\""),
                      QByteArray(4, '\0'));
#endif
    QClipboard* clipboard = QGuiApplication::clipboard();
    clipboard->setMimeData(data);

    // Windows refuses while another program is using it
    m_copied = clipboard->text() == link;
    if (m_aac->earcons())
        m_copied ? m_aac->earcons()->confirm() : m_aac->earcons()->error();
    showStatus(!m_copied ? tr("The link could not be copied. Please try again.")
               : withLogin ? tr("Link copied, with your login") : tr("Link copied"));
    say(m_status->text());
}

void AACShareServerScreen::showStatus(const QString& text)
{
    m_status->setText(text);
    m_status->show();
}

void AACShareServerScreen::say(const QString& text)
{
    if (m_aac->speechEngine())
        m_aac->speechEngine()->speakNotification(text, SpeechPriority::System);
}
