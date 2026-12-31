#include "AACSwitchAccountScreen.h"
#include "AACFramework.h"
#include "AACKeyButton.h"
#include "AACPagedArea.h"

#include <QLabel>
#include <QTimer>
#include <QVBoxLayout>

#include <utility>

AACSwitchAccountScreen::AACSwitchAccountScreen(const ServerInfo& now, const QList<ServerInfo>& others,
                                               AACAccessibilityManager* aac, QWidget* parent)
    : AACScreenBase(aac, parent)
{
    setScreenTitle(tr("Switch account"));

    m_using = now.username.isEmpty() ? tr("You are using no username.")
                                     //: %1 is a username
                                     : tr("You are using %1.").arg(now.username);
    if (others.isEmpty())
        m_using += QLatin1Char(' ') + tr("No other login is saved for this server.");

    QVBoxLayout* column = AACPagedArea::fill(this, aac);
    const auto addLabel = [this, column](const QString& text) {
        auto* label = new QLabel(this);
        label->setTextFormat(Qt::PlainText); // servers choose their own names
        label->setWordWrap(true);
        label->setText(text);
        column->addWidget(label);
    };
    const QString name = now.name.simplified();
    addLabel(tr("Server: %1").arg(name.isEmpty() ? now.host : name));
    addLabel(m_using);

    for (const ServerInfo& login : others) {
        auto* key = new AACKeyButton(login.username.isEmpty() ? tr("Use no username")
                                                              //: %1 is a username
                                                              : tr("Use %1").arg(login.username), aac, this);
        connect(key, &AACKeyButton::keyActivated, this, [this, login]() { emit loginChosen(login); });
        column->addWidget(key);
    }

    auto* another = new AACKeyButton(tr("Use another login"), aac, this);
    connect(another, &AACKeyButton::keyActivated, this, [this]() { emit anotherLoginRequested(); });
    column->addWidget(another);

    auto* back = new AACKeyButton(tr("Back"), aac, this);
    connect(back, &AACKeyButton::keyActivated, this, &QWidget::close);
    column->addWidget(back);
    column->addStretch();
}

QString AACSwitchAccountScreen::contextualHelp() const
{
    return m_using + QLatin1Char(' ')
        + tr("Choose a login to use it now. You leave the server for a moment, and then go back to your channel. "
             "Use another login lets you type a username and password. "
             "Press Escape to go back without changing anything.");
}

QString AACSwitchAccountScreen::shortHelp() const
{
    return tr("Choose a login to use it now.");
}

void AACSwitchAccountScreen::showEvent(QShowEvent* event)
{
    AACScreenBase::showEvent(event);
    if (std::exchange(m_opened, true))
        return;
    QTimer::singleShot(0, this, [this]() { // after AACFocus has arrived
        if (m_aac->speechEngine())
            m_aac->speechEngine()->speakNotification(m_using, SpeechPriority::System);
    });
}
