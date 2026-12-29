#include "ChannelListScreen.h"
#include "AACFocusManager.h"
#include "AACFramework.h"
#include "AACKeyButton.h"
#include "AACPagedArea.h"
#include <QAccessible>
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

    // Refresh + Back row. Back is last on every screen.
    auto* refreshBtn = new AACKeyButton(tr("Refresh"), m_aac, this);
    auto* backBtn = new AACKeyButton(tr("Back"), m_aac, this);
    area->addRow({refreshBtn, backBtn});
    column->addStretch();

    connect(backBtn, &AACKeyButton::keyActivated, this, [this]() {
        if (m_aac->speechEngine())
            m_aac->speechEngine()->speakNotification(tr("Back"));
        emit backRequested();
    });

    connect(refreshBtn, &AACKeyButton::keyActivated, this, &ChannelListScreen::refresh);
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
               "Use the arrow keys to choose a channel. "
               "Press Enter to join. "
               "Press F5 to refresh. "
               "Press Escape to go back.");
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

        // Say the channel's name when AACFocus reaches it. A screen reader says it itself.
        connect(btn, &AACKeyButton::focused, this, [this, ch]() {
            if (!QAccessible::isActive() && m_aac && m_aac->speechEngine())
                m_aac->speechEngine()->speakFocusName(ch.name);
        });
    }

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
        msg = tr("1 channel found");
    else
        msg = tr("%1 channels found").arg(count);

    m_aac->speechEngine()->speakNotification(msg);
}
