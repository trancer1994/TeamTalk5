#include "AACMessageHistoryViewer.h"
#include "AACMessageHistoryItem.h"
#include "AACFocusManager.h"
#include "AACPagedArea.h"

#include <QAccessible>
#include <QClipboard>
#include <QGuiApplication>
#include <QLabel>
#include <QHideEvent>
#include <QVBoxLayout>

#include <utility>

static AACMessage messageOf(const AACMessageEvent& ev)
{
    AACMessage msg;
    msg.text = ev.text;
    msg.fromUsername = ev.fromUser;
    msg.timestamp = ev.timestamp;
    msg.semanticTag = ev.semanticGroup;
    return msg;
}

static bool isSame(const AACMessage& msg, const AACMessageEvent& ev)
{
    return msg.timestamp == ev.timestamp && msg.text == ev.text && msg.fromUsername == ev.fromUser;
}

AACMessageHistoryViewer::AACMessageHistoryViewer(AACMessageHistory* history,
                                                 QWidget* parent)
    : AACScreenBase(history ? history->manager() : nullptr, parent)
    , m_history(history)
{
    setScreenTitle(tr("Message History"));

    // What does not fit is on the next screenful, so the keys stay big on every display
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    m_area = new AACPagedArea(m_aac, this);
    outer->addWidget(m_area);
    m_area->setShortSpacing(12);

    m_empty = new QLabel(tr("No messages yet"), this);
    m_empty->setWordWrap(true);
    m_area->column()->addWidget(m_empty);

    // AACFocus keeps Up, Down, Home and End inside the messages
    auto* list = new QWidget(this);
    list->setProperty("aacList", "rows");
    m_listLayout = new QVBoxLayout(list);
    m_listLayout->setContentsMargins(0, 0, 0, 0);
    m_listLayout->setSpacing(m_area->column()->spacing());
    m_area->column()->addWidget(list);
    m_putBackKey = new AACKeyButton(tr("Put it back"), m_aac, this);
    m_putBackKey->setAccessibleDescription(tr("Brings back the message you deleted."));
    m_putBackKey->hide();
    connect(m_putBackKey, &AACKeyButton::keyActivated, this, &AACMessageHistoryViewer::putMessageBack);
    m_area->column()->addWidget(m_putBackKey);
    m_area->column()->addStretch();
    makeMoreKey();

    m_earlier = new AACKeyButton(tr("Earlier messages"), m_aac, list);
    m_earlier->setAccessibleDescription(tr("Shows more messages from before these."));
    m_earlier->hide();
    m_listLayout->addWidget(m_earlier);
    connect(m_earlier, &AACKeyButton::keyActivated, this, &AACMessageHistoryViewer::showEarlier);

    if (m_history)
        connect(m_history, &AACMessageHistory::historyChanged,
                this, &AACMessageHistoryViewer::onHistoryChanged);
}

void AACMessageHistoryViewer::setBackKey(AACKeyButton* key)
{
    m_back = key;
    QVBoxLayout* column = m_area->column();
    m_area->addRow({moreKey(), key}, column->count() - 1); // before the stretch
}

void AACMessageHistoryViewer::setHeading(QWidget* heading)
{
    m_area->column()->insertWidget(0, heading);
}

// While nobody is looking there is nothing to do. It catches up when it opens.
void AACMessageHistoryViewer::onHistoryChanged()
{
    if (isVisible())
        catchUp();
}

void AACMessageHistoryViewer::showEvent(QShowEvent* e)
{
    catchUp();
    AACScreenBase::showEvent(e);
}

// Until they leave
void AACMessageHistoryViewer::hideEvent(QHideEvent* e)
{
    if (!e->spontaneous()) {
        m_deletedFrom = -1;
        m_putBackKey->hide();
    }
    AACScreenBase::hideEvent(e);
}

// Only changes what is different, so the person stays on their message when another arrives
void AACMessageHistoryViewer::catchUp()
{
    if (!m_history || !m_aac)
        return;
    const QList<AACMessageEvent> all = m_history->history();

    int next = 0; // in the history, after the messages already shown
    int first = -1;
    for (int i = 0; i < m_items.size();) {
        int at = next;
        while (at < all.size() && !isSame(m_items.at(i)->event().msg, all.at(at)))
            ++at;
        if (at == all.size()) {
            removeItem(i);
            continue;
        }
        if (first < 0) {
            first = at;
        } else { // one that was deleted is back
            for (; next < at; ++next)
                addItem(all.at(next), i++);
        }
        next = at + 1;
        ++i;
    }

    if (first < 0 || all.size() - next > MessagesAtATime) {
        while (!m_items.isEmpty())
            removeItem(0);
        first = next = qMax(0, int(all.size()) - MessagesAtATime);
    }
    m_first = first;
    m_listLayout->setEnabled(false); // arranges them once, not after each message
    for (; next < all.size(); ++next)
        addItem(all.at(next), int(m_items.size()));
    m_listLayout->setEnabled(true);

    // The oldest ones make room, but not while somebody is going through earlier messages
    QWidget* current = m_aac->focusManager()->current();
    bool reading = false;
    for (int i = 0; isVisible() && i < m_items.size() - MessagesAtATime; ++i)
        reading = reading || m_items.at(i)->isAncestorOf(current);
    while (!reading && m_items.size() > (isVisible() ? 2 : 1) * MessagesAtATime) {
        removeItem(0);
        ++m_first;
    }

    m_empty->setVisible(m_items.isEmpty());
    m_earlier->setVisible(m_first > 0);
    if (isVisible() && m_aac->layoutEngine())
        m_aac->layoutEngine()->applyLayout(this);
    m_aac->focusManager()->controlsChanged();
}

void AACMessageHistoryViewer::addItem(const AACMessageEvent& ev, int at)
{
    auto* item = new AACMessageHistoryItem(messageOf(ev), m_aac, m_listLayout->parentWidget());
    m_listLayout->insertWidget(1 + at, item); // the key for earlier messages is first
    m_items.insert(at, item);
    item->show();
    for (QBoxLayout* row : item->keyRows())
        m_area->arrangeRow(row, AACPagedArea::LongestWord);
    m_area->arrangeRow(item->messageRow(), 290); // or else a long message gets taller
    for (QWidget* key : item->findChildren<AACKeyButton*>())
        key->installEventFilter(this); // for dwell

    connect(item, &AACMessageHistoryItem::requestReplay, this, [this](const AACMessageHistoryEvent& event) {
        m_history->replayEvent(event);
    });
    // Always on their own device. It may have been a private message.
    connect(item, &AACMessageHistoryItem::requestSpeak, this, [this](const AACMessageHistoryEvent& event) {
        if (m_aac->speechEngine())
            m_aac->speechEngine()->speak(event.msg.text);
    });
    connect(item, &AACMessageHistoryItem::requestCopy, this, [this](const AACMessageHistoryEvent& event) {
        QClipboard* clipboard = QGuiApplication::clipboard();
        clipboard->setText(event.msg.text);
        // Windows refuses while another program is using it
        tell(clipboard->text() == event.msg.text ? tr("Copied") : tr("It could not be copied. Please try again."));
    });
    connect(item, &AACMessageHistoryItem::requestDelete, this, [this, item]() { deleteMessage(item); });
}

void AACMessageHistoryViewer::removeItem(int at)
{
    AACMessageHistoryItem* item = m_items.takeAt(at);
    m_listLayout->removeWidget(item);
    item->hide();
    item->deleteLater();
}

void AACMessageHistoryViewer::showEarlier()
{
    const QList<AACMessageEvent> all = m_history->history();
    const int from = qMax(0, m_first - MessagesAtATime);
    AACMessageHistoryItem* before = m_items.value(0);
    m_listLayout->setEnabled(false);
    for (int i = m_first - 1; i >= from; --i)
        addItem(all.at(i), 0);
    m_listLayout->setEnabled(true);
    m_first = from;
    m_earlier->setVisible(m_first > 0);
    if (m_aac->layoutEngine())
        m_aac->layoutEngine()->applyLayout(this);

    // They go on from the message just before the ones they had
    const int place = int(m_items.indexOf(before));
    if (place > 0)
        m_aac->focusManager()->focusOn(m_items.at(place - 1)->messageKey());
}

// AACFocus goes to the next message itself. On its Delete key, pressing again
// would delete that one too.
void AACMessageHistoryViewer::deleteMessage(AACMessageHistoryItem* item)
{
    const int at = int(m_items.indexOf(item));
    if (at < 0)
        return;
    AACMessageHistoryItem* next = m_items.value(at + 1, m_items.value(at - 1));
    if (next)
        m_aac->focusManager()->focusOn(next->messageKey());
    const QList<AACMessageEvent> all = m_history->history();
    for (int i = 0; i < all.size(); ++i) {
        if (!isSame(item->event().msg, all.at(i)))
            continue;
        m_deleted = all.at(i);
        m_deletedFrom = i;
        break;
    }
    m_putBackKey->setVisible(m_deletedFrom >= 0);
    m_history->deleteEvent(item->event());
    if (!next)
        m_aac->focusManager()->focusOn(m_putBackKey);
    tell(m_items.isEmpty() ? tr("Deleted. No messages left. You can put it back.") : tr("Deleted. You can put it back."));
}

void AACMessageHistoryViewer::putMessageBack()
{
    if (m_deletedFrom < 0)
        return;
    const int at = m_history->putBack(m_deleted, std::exchange(m_deletedFrom, -1)); // and catches up

    // It was before the first message shown now
    const QList<AACMessageEvent> all = m_history->history();
    if (at < m_first) {
        for (int i = m_first - 1; i >= at; --i)
            addItem(all.at(i), 0);
        m_first = at;
        m_earlier->setVisible(m_first > 0);
    }
    if (m_aac->layoutEngine())
        m_aac->layoutEngine()->applyLayout(this);
    if (AACMessageHistoryItem* item = m_items.value(at - m_first))
        m_aac->focusManager()->focusOn(item->messageKey());
    m_putBackKey->hide();
    m_aac->focusManager()->controlsChanged();
    tell(tr("The message is back"));
}

void AACMessageHistoryViewer::jumpToLastEvent()
{
    if (QWidget* newest = newestMessage())
        m_aac->focusManager()->focusOn(newest);
    else
        tell(tr("No messages yet"));
}

QWidget* AACMessageHistoryViewer::newestMessage() const
{
    return m_items.isEmpty() ? nullptr : m_items.last()->messageKey();
}

void AACMessageHistoryViewer::tell(const QString& text)
{
    if (m_aac->speechEngine() && (!m_aac->modes().fatigueMode || QAccessible::isActive()))
        m_aac->speechEngine()->speakNotification(text);
}

QList<QWidget*> AACMessageHistoryViewer::interactiveWidgets() const
{
    QList<QWidget*> out{m_earlier};

    for (auto* item : m_items) {
        out << item->messageKey();
        out << item->replayButton();
        out << item->speakButton();
        out << item->copyButton();
        out << item->deleteButton();
    }
    if (!m_putBackKey->isHidden())
        out << m_putBackKey;
    out << moreKey();
    if (m_back)
        out << m_back;

    return out;
}

QList<QWidget*> AACMessageHistoryViewer::primaryWidgets() const
{
    QList<QWidget*> out{m_earlier};

    for (auto* item : m_items) {
        out << item->messageKey();
        out << item->speakButton();
        out << item->replayButton();
    }
    if (!m_putBackKey->isHidden())
        out << m_putBackKey;
    out << moreKey();
    if (m_back)
        out << m_back;

    return out;
}

QString AACMessageHistoryViewer::shortHelp() const
{
    return m_items.isEmpty() ? tr("History. No messages yet.")
                             : tr("History. Up and Down go from message to message. Press Enter to hear one.");
}

QString AACMessageHistoryViewer::contextualHelp() const
{
    return tr(
        "History:\n"
        "Up and Down go from message to message.\n"
        "Left and Right go to the keys of a message.\n"
        "Press Enter on a message, or choose Replay, to hear who wrote it and what it says.\n"
        "Speak says only the words.\n"
        "After Delete, Put it back is after the messages, until you leave.\n"
        "Press Escape to go back."
    );
}
