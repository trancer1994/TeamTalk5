#include "ChannelListScreen.h"
#include "AACFocusManager.h"
#include "AACFramework.h"
#include "AACKeyButton.h"
#include "AACMenuScreen.h"
#include "AACPagedArea.h"
#include <QVBoxLayout>
#include <QLabel>

ChannelListScreen::ChannelListScreen(AACAccessibilityManager* aac, QWidget* parent)
    : AACScreenBase(aac, parent)
{
    // What does not fit is on the next screenful, so the keys stay big on every display
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* area = new AACPagedArea(aac, this);
    outer->addWidget(area);
    QVBoxLayout* column = area->column();
    area->setShortSpacing(12);

    auto* title = new QLabel(tr("Channels"), this);
    title->setWordWrap(true);
    column->addWidget(title);

    // AACFocus keeps the arrow keys, Home and End inside this list
    auto* list = new QWidget(this);
    list->setProperty("aacList", true);
    m_list = new QVBoxLayout(list);
    m_list->setContentsMargins(0, 0, 0, 0);
    m_list->setSpacing(column->spacing());
    column->addWidget(list);

    m_refreshBtn = new AACKeyButton(tr("Refresh"), m_aac, this);
    m_accountBtn = new AACKeyButton(tr("Switch account"), m_aac, this);
    m_accountBtn->setAccessibleDescription(tr("Uses another of your logins on this server."));
    connect(m_accountBtn, &AACKeyButton::keyActivated, this, &ChannelListScreen::switchAccountRequested);
    area->addRow({m_refreshBtn, m_accountBtn}, -1, 130);
    // Back is last on every screen
    auto* moreBtn = makeMoreKey();
    auto* menuBtn = AACMenuScreen::menuKey(this, m_aac);
    auto* backBtn = new AACKeyButton(tr("Back"), m_aac, this);
    area->addRow({moreBtn, menuBtn, backBtn}, -1, AACPagedArea::LongestWord);
    column->addStretch();

    connect(backBtn, &AACKeyButton::keyActivated, this, [this]() {
        if (m_aac->speechEngine())
            m_aac->speechEngine()->speakNotification(tr("Back"));
        emit backRequested();
    });

    connect(m_refreshBtn, &AACKeyButton::keyActivated, this, &ChannelListScreen::refresh);
}

QList<QWidget*> ChannelListScreen::extraWidgets() const
{
    QList<QWidget*> out{m_accountBtn};
    if (!m_channels.isEmpty()) // with none, looking again is what they need
        out.prepend(m_refreshBtn);
    return out;
}

void ChannelListScreen::refresh()
{
    if (m_aac->speechEngine())
        m_aac->speechEngine()->speakNotification(tr("Refreshing"));
    emit refreshRequested();
}

QString ChannelListScreen::contextualHelp() const
{
    return tr("Channels. "
               "Choose a channel to join it. "
               "Refresh gets a new list. "
               "Switch account uses another of your logins on this server. "
               "Menu has help and settings.");
}

QString ChannelListScreen::keyboardHelp() const
{
    return tr("The arrow keys go through the channels. "
              "Enter joins the channel you are on. "
              "F5 gets a new list. "
              "Shift+F9 switches account. "
              "Shift+F12 says all the help. "
              "Escape goes back.");
}

void ChannelListScreen::setChannels(const QList<ChannelInfo>& channels, bool sayHowMany)
{
    // Remember the channel the person is on, so refreshing does not move them
    AACFocusManager* focus = m_aac ? m_aac->focusManager() : nullptr;
    QString focusedId;
    int focusedIndex = -1;
    for (int i = 0; focus && i < m_channelButtons.size(); ++i)
        if (m_channelButtons[i] == focus->current()) {
            focusedId = m_channels[i].id;
            focusedIndex = i;
        }

    const bool wasEmpty = m_channelButtons.isEmpty();
    m_channels = channels;

    for (auto* btn : m_channelButtons) {
        m_list->removeWidget(btn);
        btn->hide();
        btn->deleteLater();
    }
    m_channelButtons.clear();

    // Build channel buttons
    AACKeyButton* stayOn = nullptr;
    for (const auto& ch : m_channels) {
        auto* btn = new AACKeyButton(ch.name, m_aac, m_list->parentWidget());
        m_list->addWidget(btn);
        btn->show();
        m_channelButtons.append(btn);
        if (!focusedId.isEmpty() && ch.id == focusedId)
            stayOn = btn;

        connect(btn, &AACKeyButton::keyActivated, this, [this, ch]() {
            emit channelChosen(ch.id);
        });
    }

    if (m_aac && m_aac->layoutEngine())
        m_aac->layoutEngine()->applyLargeTargets(this); // to the new keys
    updateExtras();

    // AAC-native spoken announcement
    if (sayHowMany)
        announceChannelCount(m_channels.size());

    // When the list first fills up, start on the first channel
    if (wasEmpty && !m_channelButtons.isEmpty())
        stayOn = m_channelButtons.first();
    // If their channel has gone, use the nearest one
    if (!stayOn && focusedIndex >= 0 && !m_channelButtons.isEmpty())
        stayOn = m_channelButtons[qMin(focusedIndex, int(m_channelButtons.size()) - 1)];

    if (focus && stayOn)
        focus->focusOn(stayOn);
    else if (focus)
        focus->controlsChanged();
}

void ChannelListScreen::announceChannelCount(int count)
{
    if (!m_aac || !m_aac->speechEngine())
        return;

    QString msg;
    if (count == 0)
        msg = tr("No channels found");
    else if (count == 1)
        msg = tr("%n channel found", nullptr, count);
    else
        msg = tr("%n channels found", nullptr, count);

    m_aac->speechEngine()->speakNotification(msg);
}
