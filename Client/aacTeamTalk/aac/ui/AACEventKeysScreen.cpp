#include "AACEventKeysScreen.h"
#include "AACFocusManager.h"
#include "AACPagedArea.h"
#include <QAccessible>
#include <QGridLayout>
#include <QLabel>
#include <QVBoxLayout>

#include <algorithm>

AACEventKeysScreen::AACEventKeysScreen(const QString& title, AACAccessibilityManager* aac, QWidget* parent)
    : AACScreenBase(aac, parent)
{
    setScreenTitle(title);

    QVBoxLayout* column = AACPagedArea::fill(this, m_aac);
    column->setSpacing(8);
    column->setContentsMargins(12, 12, 12, 12);
    m_area = findChild<AACPagedArea*>();
    m_list = new QGridLayout;
    column->addLayout(m_list);
}

void AACEventKeysScreen::addEvent(int index, const AACConversationRecorder::Event& ev, const QString& means)
{
    const QString when = ev.timestamp.toString("hh:mm:ss");
    const QString what = AACConversationRecorder::describe(ev);

    auto* row = new AACKeyButton(QString(), m_aac, this);
    //: %1 is a time, such as 14:05:09. %2 is what happened then.
    row->setText(means.isEmpty() ? tr("%1 — %2").arg(when, what) : /*: %1 is a kind of message, such as "greeting". %2 is a time. %3 is what happened then. */ tr("%1, %2 — %3").arg(means, when, what));
    //: %1 is what happened. %2 is the time.
    row->setAccessibleName(means.isEmpty() ? tr("%1, %2").arg(what, when) : /*: %1 is what happened. %2 is a kind of message, such as "greeting". %3 is the time. */ tr("%1, %2, %3").arg(what, means, when));
    connect(row, &AACKeyButton::keyActivated, this, [this, index]() {
        emit requestJumpToIndex(index);
    });
    m_rows << row;
}

void AACEventKeysScreen::addClearKey(const QString& text, const QString& name, const QString& putBackHelp)
{
    m_clear = new AACKeyButton(text, m_aac, this);
    m_clear->setAccessibleName(name);
    connect(m_clear, &AACKeyButton::keyActivated, this, [this]() {
        clearAll();
        setCleared(true);
    });

    m_putBackKey = new AACKeyButton(tr("Put them back"), m_aac, this);
    m_putBackKey->setAccessibleDescription(putBackHelp);
    connect(m_putBackKey, &AACKeyButton::keyActivated, this, [this]() {
        putBack();
        setCleared(false);
    });
    m_putBackKey->hide();
}

void AACEventKeysScreen::finish(const QString& nothing, const QString& closeName)
{
    m_empty = new QLabel(nothing, this);
    m_empty->setWordWrap(true);
    m_empty->setVisible(m_rows.isEmpty());

    QList<AACKeyButton*> keys;
    if (m_clear) {
        m_clear->setVisible(!m_rows.isEmpty());
        keys << m_clear << m_putBackKey;
    }
    // Close is last
    auto* closeKey = new AACKeyButton(tr("Close"), m_aac, this);
    closeKey->setAccessibleName(closeName);
    connect(closeKey, &AACKeyButton::keyActivated, this, [this]() {
        close();
    });
    keys << closeKey;

    putBeside(1);
    m_area->addWordsAndKeys({m_empty}, keys);
    m_area->column()->addStretch(1);
}

void AACEventKeysScreen::showEvent(QShowEvent* event)
{
    AACScreenBase::showEvent(event);
    arrangeRows(); // now that Large targets has made them as big as they will be
}

void AACEventKeysScreen::changeEvent(QEvent* event)
{
    AACScreenBase::changeEvent(event);
    // High contrast was turned on or off here. Waits until every key has its new size.
    if (event->type() == QEvent::StyleChange && isVisible())
        QMetaObject::invokeMethod(this, &AACEventKeysScreen::arrangeRows, Qt::QueuedConnection);
}

void AACEventKeysScreen::resizeEvent(QResizeEvent* event)
{
    AACScreenBase::resizeEvent(event);
    arrangeRows();
}

void AACEventKeysScreen::setCleared(bool cleared)
{
    for (AACKeyButton* row : std::as_const(m_rows))
        row->setVisible(!cleared);
    m_empty->setVisible(cleared);
    m_clear->setVisible(!cleared);
    m_putBackKey->setVisible(cleared);
    arrangeRows();
    m_aac->focusManager()->focusOn(cleared ? m_putBackKey : m_rows.value(0));
    m_aac->focusManager()->controlsChanged();
    if (m_aac->speechEngine() && (!m_aac->modes().fatigueMode || QAccessible::isActive()))
        m_aac->speechEngine()->speakNotification(cleared ? clearedWords() : backWords());
}

void AACEventKeysScreen::putBeside(int howMany)
{
    m_list->setSpacing(m_area->column()->spacing());
    for (AACKeyButton* row : std::as_const(m_rows))
        m_list->removeWidget(row);
    for (int i = 0; i < m_rows.size(); ++i)
        m_list->addWidget(m_rows.at(i), i / howMany, i % howMany);
    m_list->setColumnStretch(0, 1);
    m_list->setColumnStretch(1, howMany - 1);
    m_area->arrange();
}

void AACEventKeysScreen::arrangeRows()
{
    if (!isVisible())
        return;
    putBeside(1);
    const int below = m_area->parts();
    if (below > 1 && width() > height()) {
        putBeside(2);
        const bool wordsFit = std::all_of(m_rows.cbegin(), m_rows.cend(), [](const AACKeyButton* row) {
            return row->width() >= row->minimumSizeHint().width();
        });
        if (!wordsFit || m_area->parts() >= below)
            putBeside(1);
    }
    m_aac->focusManager()->controlsChanged(); // they stay on the same key
}
