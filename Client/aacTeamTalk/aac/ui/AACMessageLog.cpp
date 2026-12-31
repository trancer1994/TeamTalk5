#include "AACMessageLog.h"

#include "AACFocusManager.h"
#include "AACFramework.h"

#include <QAccessible>
#include <QKeyEvent>

AACMessageLog::AACMessageLog(AACAccessibilityManager* aac, QWidget* parent)
    : QListWidget(parent)
    , m_aac(aac)
{
    setFocusPolicy(Qt::NoFocus);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setWordWrap(true);
    setSpacing(4);
    showCurrent();
}

void AACMessageLog::addMessage(const QString& shown, const QString& spoken)
{
    // Somebody who is reading an earlier message stays there
    const bool atNewest = currentRow() == count() - 1;
    const bool reading = AACFocusManager::hasFocus(this) && !atNewest;

    auto* item = new QListWidgetItem(shown);
    item->setData(Qt::AccessibleTextRole, spoken);
    addItem(item);
    while (count() > LastMessages)
        delete takeItem(0);

    if (!reading)
        setCurrentRow(count() - 1);
    // A screen reader would read the new name, as well as the message being read out
    showCurrent(!QAccessible::isActive() || !AACFocusManager::hasFocus(this));
}

void AACMessageLog::choose()
{
    goTo(currentRow() > 0 ? currentRow() - 1 : count() - 1);
}

void AACMessageLog::keyPressEvent(QKeyEvent* event)
{
    switch (event->key()) {
    case Qt::Key_Up: goTo(currentRow() - 1); break;
    case Qt::Key_Down: goTo(currentRow() + 1); break;
    case Qt::Key_Home: goTo(0); break;
    case Qt::Key_End: goTo(count() - 1); break;
    default: event->ignore(); break;
    }
}

void AACMessageLog::goTo(int row)
{
    if (count() > 0)
        setCurrentRow(qBound(0, row, count() - 1));
    showCurrent();
    say(count() > 0 ? currentItem()->data(Qt::AccessibleTextRole).toString() : tr("No messages"));
}

void AACMessageLog::showCurrent(bool changeName)
{
    if (currentItem())
        scrollToItem(currentItem());
    if (!changeName)
        return;
    setAccessibleName(currentItem()
        //: %1 is the newest message in it
        ? tr("Message log. %1").arg(currentItem()->data(Qt::AccessibleTextRole).toString())
        : tr("Message log. No messages"));
}

void AACMessageLog::say(const QString& text)
{
    if (!m_aac)
        return;
    if (m_aac->speechEngine())
        m_aac->speechEngine()->speakAsked(text);
}

void AACMessageLog::setHighlighted(bool on)
{
    if (on)
        showCurrent(); // a message may have come while they were here before
    setStyleSheet(on ? "AACMessageLog { border: 4px solid #ffcc00; }" : QString());
}
