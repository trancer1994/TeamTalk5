#include "AACPagedArea.h"
#include "AACFocusManager.h"
#include "AACFramework.h"
#include "AACKeyButton.h"
#include "AACScreenBase.h"
#include "AACTextField.h"

#include <QCoreApplication>
#include <QEvent>
#include <QFormLayout>
#include <QGridLayout>
#include <QLabel>
#include <QMap>
#include <QScopedValueRollback>
#include <QStyle>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <utility>

AACPagedArea::AACPagedArea(AACAccessibilityManager* aac, QWidget* parent)
    : QWidget(parent)
    , m_aac(aac)
{
    setFocusPolicy(Qt::NoFocus);
    m_view = new QWidget(this);
    m_page = new QWidget(m_view);
    m_column = new QVBoxLayout(m_page);
    m_column->setContentsMargins(8, 8, 8, 8);
    m_column->setSpacing(8);
    m_page->installEventFilter(this);

    //: A key that shows what is above on the screen
    m_up = new AACKeyButton(tr("Up"), m_aac, this);
    //: A key that shows what is below on the screen
    m_down = new AACKeyButton(tr("Down"), m_aac, this);
    m_up->setAccessibleDescription(tr("Shows what is above."));
    m_down->setAccessibleDescription(tr("Shows what is below."));
    m_up->hide();
    m_down->hide();
    connect(m_up, &AACKeyButton::keyActivated, this, [this]() { step(-1); });
    connect(m_down, &AACKeyButton::keyActivated, this, [this]() { step(1); });

    if (m_aac && m_aac->focusManager())
        connect(m_aac->focusManager(), &AACFocusManager::focusChanged,
                this, &AACPagedArea::showControl);
    if (m_aac) {
        connect(m_aac, &AACAccessibilityManager::modesChanged, this, [this]() {
            if (m_beside) // the other hand may be used now
                arrange();
        });
    }
}

QVBoxLayout* AACPagedArea::fill(AACScreenBase* screen, AACAccessibilityManager* aac)
{
    auto* outer = new QVBoxLayout(screen);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* area = new AACPagedArea(aac, screen);
    outer->addWidget(area);
    return area->column();
}

QBoxLayout* AACPagedArea::addRow(const QList<QWidget*>& controls, int at, int roomEach)
{
    auto* row = new QBoxLayout(QBoxLayout::LeftToRight);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(m_column->spacing());
    for (QWidget* control : controls)
        row->addWidget(control, 1);
    m_column->insertLayout(at, row);
    arrangeRow(row, roomEach);
    return row;
}

void AACPagedArea::arrangeRow(QBoxLayout* row, int roomEach)
{
    row->setProperty("aacRoomEach", roomEach);
    m_rows.removeIf([](const QPointer<QBoxLayout>& old) { return old.isNull(); });
    m_rows << row;
}

QWidget* AACPagedArea::pair(QWidget* first, QWidget* second, int roomEach)
{
    auto* holder = new QWidget(m_page);
    holder->setProperty("aacPair", true);
    auto* row = new QBoxLayout(QBoxLayout::LeftToRight, holder);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(m_column->spacing());
    row->addWidget(first, 1);
    row->addWidget(second, 1);
    arrangeRow(row, roomEach);
    return holder;
}

void AACPagedArea::addFourKeys(AACKeyButton* first, AACKeyButton* second, AACKeyButton* third, AACKeyButton* fourth)
{
    // They all have the same parent, so AACFocus goes through them in the same order in both layouts
    m_fourKeys = {first, second, third, fourth};
    m_fourTop = addRow({first});
    m_fourBelow = new QBoxLayout(QBoxLayout::LeftToRight);
    m_fourBelow->setSpacing(m_column->spacing());
    m_fourPair = new QBoxLayout(QBoxLayout::LeftToRight);
    m_fourPair->setProperty("aacTwoKeys", true);
    m_fourPair->setSpacing(m_column->spacing());
    m_fourBelow->addLayout(m_fourPair, 2);
    m_column->addLayout(m_fourBelow);
    m_fourPair->addWidget(second, 1);
    m_fourPair->addWidget(third, 1);
    m_fourBelow->addWidget(fourth, 1);
    arrangeRow(m_fourPair, LongestWord);
    arrangeRow(m_fourBelow, 120);
}

QBoxLayout* AACPagedArea::addKeys(const QList<QWidget*>& keys, int at)
{
    QBoxLayout* row = addRow(keys, at, RoomForKey);
    row->setProperty("aacOneLineIsEnough", true);
    return row;
}

void AACPagedArea::arrangeKeys(QBoxLayout* row)
{
    arrangeRow(row, RoomForKey);
    row->setProperty("aacOneLineIsEnough", true);
}

void AACPagedArea::putTwoAndTwo(int room)
{
    if (m_fourKeys.isEmpty())
        return;
    // Only on a phone on its side
    bool twoAndTwo = width() > height() && height() < KeyHeight * 6
        && m_fourKeys.last()->sizeHint().width() > (room - 2 * m_column->spacing()) / 3;
    for (const AACKeyButton* key : std::as_const(m_fourKeys)) // Ultra-Minimal Mode hides some
        twoAndTwo = twoAndTwo && !key->isHidden() && key->sizeHint().width() <= (room - m_column->spacing()) / 2;

    AACKeyButton* second = m_fourKeys.at(1);
    if (twoAndTwo == (m_fourTop->indexOf(second) >= 0))
        return;
    (twoAndTwo ? m_fourPair : m_fourTop)->removeWidget(second);
    if (twoAndTwo)
        m_fourTop->addWidget(second, 1);
    else
        m_fourPair->insertWidget(0, second, 1);
    m_fourBelow->setStretch(0, twoAndTwo ? 1 : 2);
}

void AACPagedArea::addWordsAndKeys(const QList<QWidget*>& words, const QList<AACKeyButton*>& keys)
{
    const auto add = [this](QBoxLayout* box, const auto& widgets) {
        for (QWidget* widget : widgets)
            box->addWidget(widget);
        box->addStretch();
        m_wordsAndKeys->addLayout(box);
    };
    m_wordsAndKeys = new QBoxLayout(QBoxLayout::TopToBottom);
    m_column->addLayout(m_wordsAndKeys);
    add(new QVBoxLayout, words);
    m_wordKeys = new QBoxLayout(QBoxLayout::LeftToRight);
    add(m_wordKeys, keys);
    putWordsBeside(false);
}

void AACPagedArea::putWordsBeside(bool beside)
{
    m_wordsAndKeys->setDirection(beside ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
    for (QLayout* box : {static_cast<QLayout*>(m_wordsAndKeys), m_wordsAndKeys->itemAt(0)->layout(), static_cast<QLayout*>(m_wordKeys)})
        box->setSpacing(m_column->spacing()); // more with Large targets
    m_wordsAndKeys->setStretch(0, beside ? 3 : 0);
    m_wordsAndKeys->setStretch(1, beside ? 2 : 0);

    const int keys = m_wordKeys->count() - 1; // and then room that is left over
    int needed = 0; // they don't have to be equally wide
    for (int i = 0; i < keys; ++i) {
        const QWidget* key = m_wordKeys->itemAt(i)->widget();
        if (key->isHidden())
            continue;
        needed += (needed ? m_wordKeys->spacing() : 0) + key->minimumSizeHint().width();
    }
    const QMargins margins = m_column->contentsMargins();
    const bool tooWide = needed > roomAcross() - margins.left() - margins.right();
    const bool below = beside || tooWide;
    m_wordKeys->setDirection(below ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    for (int i = 0; i < keys; ++i)
        m_wordKeys->setStretch(i, below ? 0 : 1);
    m_wordKeys->setStretch(keys, below ? 1 : 0);
}

// Large targets sets the spacing again whenever a screen opens
void AACPagedArea::useShortSpacing()
{
    if (!m_shortSpacing)
        return;
    const int now = m_column->spacing();
    if (height() < KeyHeight * 6 || (m_shortWhenNarrow && width() < 360)) {
        if (now > m_shortSpacing) {
            m_fullSpacing = now;
            m_column->setSpacing(m_shortSpacing);
        }
    } else if (m_fullSpacing && now == m_shortSpacing) {
        m_column->setSpacing(std::exchange(m_fullSpacing, 0));
    }
}

int AACPagedArea::heightOfPage() const
{
    m_column->invalidate();
    return m_column->hasHeightForWidth() ? m_column->totalHeightForWidth(roomAcross()) : m_column->totalSizeHint().height();
}

int AACPagedArea::roomForOne() const
{
    return m_beside ? height() : height() - heightOfMovers();
}

int AACPagedArea::heightOfMovers() const
{
    return qMax(KeyHeight, qMax(m_up->sizeHint().height(), m_down->sizeHint().height()));
}

void AACPagedArea::fillWith(QWidget* control)
{
    m_filler = control;
    m_column->setStretchFactor(control, 1);
}

QSize AACPagedArea::sizeHint() const
{
    return QSize(480, 360);
}

// Any size will do. What does not fit goes on the next screenful.
QSize AACPagedArea::minimumSizeHint() const
{
    return QSize(0, 0);
}

void AACPagedArea::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    arrange();
}

void AACPagedArea::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    arrange();
}

bool AACPagedArea::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_page && event->type() == QEvent::LayoutRequest)
        arrange();
    return QWidget::eventFilter(watched, event);
}

void AACPagedArea::wheelEvent(QWheelEvent* event)
{
    m_wheel += event->angleDelta().y();
    if (qAbs(m_wheel) >= 120) {
        const int part = m_part + (m_wheel > 0 ? -1 : 1);
        m_wheel = 0;
        if (part >= 0 && part < parts()) {
            m_followFocus = false;
            showPart(part);
        }
    }
    event->accept();
}

// Where each thing in a column is, also in the columns inside it, such as a list of people.
// A screenful can end between any of them.
static void findPlaces(QLayoutItem* item, const QWidget* page, int space, QVector<QRect>& places)
{
    if (item->isEmpty() || item->spacerItem())
        return;
    QWidget* widget = item->widget();
    QLayout* inside = widget ? widget->layout() : item->layout();
    auto* column = qobject_cast<QBoxLayout*>(inside);
    const QObject* holder = widget ? static_cast<const QObject*>(widget) : inside;
    const bool together = holder && holder->property("aacTogether").toBool() && item->geometry().height() <= space;
    if (!together && column && column->direction() == QBoxLayout::TopToBottom && !column->isEmpty()) {
        for (int i = 0; i < column->count(); ++i)
            findPlaces(column->itemAt(i), page, space, places);
        return;
    }
    // Or between the rows of a form with its labels above
    if (auto* form = together ? nullptr : qobject_cast<QFormLayout*>(inside);
        form && form->rowCount() > 1 && form->rowWrapPolicy() == QFormLayout::WrapAllRows) {
        for (int i = 0; i < form->rowCount(); ++i) {
            QRect row;
            for (auto role : {QFormLayout::LabelRole, QFormLayout::SpanningRole, QFormLayout::FieldRole}) {
                const QLayoutItem* part = form->itemAt(i, role);
                if (part && !part->isEmpty())
                    row |= part->geometry();
            }
            if (row.isValid())
                places << row.translated(form->parentWidget()->mapTo(page, QPoint()));
        }
        return;
    }
    // A screenful can end between the rows of a grid too
    if (auto* grid = together ? nullptr : qobject_cast<QGridLayout*>(inside); grid && !grid->isEmpty()) {
        const QWidget* owner = grid->parentWidget();
        QMap<int, QRect> rows;
        for (int i = 0; i < grid->count(); ++i) {
            int row, column, rowSpan, columnSpan;
            grid->getItemPosition(i, &row, &column, &rowSpan, &columnSpan);
            if (!grid->itemAt(i)->isEmpty())
                rows[row] |= grid->itemAt(i)->geometry();
        }
        for (const QRect& row : std::as_const(rows))
            places << row.translated(owner->mapTo(page, QPoint()));
        return;
    }
    if (widget)
        places << QRect(widget->mapTo(page, QPoint()), widget->size());
    else if (const QWidget* owner = item->layout()->parentWidget())
        places << item->geometry().translated(owner->mapTo(page, QPoint()));
}

// A name goes beside its control where the control still gets plenty of room, and above it elsewhere
void AACPagedArea::putNamesBeside(int room)
{
    constexpr int spacing = 12;
    constexpr int roomForControl = 320;
    QList<QBoxLayout*> named;
    int names = 0;
    for (QBoxLayout* both : m_page->findChildren<QBoxLayout*>()) {
        if (!both->property("aacBesideWhenWide").toBool() || both->count() != 2)
            continue;
        const auto* name = qobject_cast<QLabel*>(both->itemAt(0)->widget());
        if (!name || name->isHidden())
            continue;
        named << both;
        names = qMax(names, name->fontMetrics().horizontalAdvance(name->text()) + 8);
    }
    const bool beside = names + spacing + roomForControl <= room;
    for (QBoxLayout* both : std::as_const(named)) {
        both->setDirection(beside ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
        both->setSpacing(beside ? spacing : 4);
        QWidget* name = both->itemAt(0)->widget();
        const int least = beside ? names : 0; // all as wide, so the controls start at the same place
        const int most = beside ? names : QWIDGETSIZE_MAX;
        if (name->minimumWidth() != least)
            name->setMinimumWidth(least);
        if (name->maximumWidth() != most)
            name->setMaximumWidth(most);
    }
}

// How wide Up and Down would be beside the controls, or 0 where they go below them. A phone
// on its side is short, and they would take a third of its height.
int AACPagedArea::widthBeside() const
{
    if (m_moversBelow || width() <= height() || height() >= KeyHeight * 7)
        return 0;
    return qMax(110, qMax(m_up->minimumSizeHint().width(), m_down->minimumSizeHint().width()));
}

// On the side of the hand that is used, or where a line of words ends
bool AACPagedArea::isMoversOnLeft() const
{
    const AACModeFlags modes = m_aac ? m_aac->modes() : AACModeFlags();
    return modes.oneHandLayout ? modes.oneHandSide != AACModeFlags::OneHandRight : isRightToLeft();
}

void AACPagedArea::arrange()
{
    if (m_arranging || width() <= 0 || height() <= 0)
        return;
    QScopedValueRollback<bool> arranging(m_arranging, true);
    const int part = m_part;

    // Everything can only fit without Up and Down if the page is shorter than it has been here.
    // Trying that every time would never stop, as each try asks for all this to be done again.
    int lowest = QWIDGETSIZE_MAX;
    if (m_beside && m_beside == widthBeside() && m_besideSize == size()) {
        arrangeOnce();
        if (m_page->height() >= m_besideHeight)
            return;
        lowest = m_page->height();
    }

    m_beside = 0;
    arrangeOnce();
    const int beside = m_down->isHidden() ? 0 : widthBeside();
    if (!beside)
        return;
    m_beside = beside;
    m_part = part; // there can be fewer parts for a moment
    arrangeOnce();
    m_besideSize = size();
    m_besideHeight = qMin(lowest, m_page->height());
}

void AACPagedArea::arrangeOnce()
{
    useShortSpacing();

    // Long words go onto more lines, never off the side of the display
    const QMargins margins = m_column->contentsMargins();
    const int room = roomAcross() - margins.left() - margins.right();
    for (AACKeyButton* key : m_page->findChildren<AACKeyButton*>()) {
        key->setWordWrap(true);
        key->setMinimumHeight(qMax(key->minimumHeight(), KeyHeight));
        // One word can need more than the whole display. Without this, the heights are worked out
        // for something wider than the display, and other keys lose a line.
        const bool tooWide = key->minimumSizeHint().width() > room;
        if (key->minimumWidth() <= 1 && tooWide != (key->minimumWidth() == 1))
            key->setMinimumWidth(tooWide ? 1 : 0);
    }
    for (QLabel* title : m_page->findChildren<QLabel*>()) {
        if (!title->wordWrap() || !title->property("aacBlockTitle").toBool())
            continue;
        const bool tooWide = title->minimumSizeHint().width() > room;
        if (tooWide != (title->minimumWidth() == 1)) // or everything else in the column would be too wide as well
            title->setMinimumWidth(tooWide ? 1 : 0);
        const bool smaller = title->property("aacSmallerTitle").toBool();
        int longest = smaller ? title->property("aacLongestWord").toInt() : 0; // at its full size
        if (!smaller) {
            for (const QString& word : title->text().split(u' '))
                longest = qMax(longest, title->fontMetrics().horizontalAdvance(word));
        }
        if (smaller == (longest > room))
            continue;
        title->setProperty("aacLongestWord", longest);
        title->setProperty("aacSmallerTitle", !smaller); // for aac-highcontrast.qss
        title->style()->unpolish(title);
        title->style()->polish(title);
    }
    // Labels go above what they are about when there is no room for both beside each other
    for (QFormLayout* form : m_page->findChildren<QFormLayout*>()) {
        if (!form->property("aacAboveWhenNarrow").toBool())
            continue;
        int labels = 0;
        int fields = 0;
        for (int i = 0; i < form->rowCount(); ++i) {
            const QLayoutItem* labelItem = form->itemAt(i, QFormLayout::LabelRole);
            const QLayoutItem* field = form->itemAt(i, QFormLayout::FieldRole);
            auto* label = labelItem ? qobject_cast<QLabel*>(labelItem->widget()) : nullptr;
            if (!label || !field || !field->widget())
                continue;
            // On one line if the display is wide enough. Qt would use three for a few short words.
            const bool wraps = label->fontMetrics().horizontalAdvance(label->text()) + 24 > room;
            label->setWordWrap(wraps);
            if (label->minimumWidth() != (wraps ? room : 0))
                label->setMinimumWidth(wraps ? room : 0);
            // Without this the form makes a label too short when it needs a second line
            const int most = label->sizeHint().width() > room ? room : QWIDGETSIZE_MAX;
            if (label->maximumWidth() != most)
                label->setMaximumWidth(most);
            labels = qMax(labels, qMin(room, label->sizeHint().width()));
            fields = qMax(fields, field->widget()->minimumSizeHint().width());
        }
        const auto policy = labels + form->spacing() + fields > room ? QFormLayout::WrapAllRows : QFormLayout::DontWrapRows;
        if (form->rowWrapPolicy() != policy)
            form->setRowWrapPolicy(policy);
    }
    putNamesBeside(room);
    putTwoAndTwo(room);
    for (AACTextField* field : m_page->findChildren<AACTextField*>())
        field->setMinimumHeight(qMax(field->minimumHeight(), KeyHeight));
    for (const auto& row : std::as_const(m_rows)) {
        if (!row)
            continue;
        const int roomEach = row->property("aacRoomEach").toInt();
        int widest = 0;
        int together = 0;
        int shown = 0;
        int shares = 0;
        int keys = 0;
        int widestKey = 0;
        bool twoAsOne = false;
        for (int i = 0; i < row->count(); ++i) {
            const QWidget* control = row->itemAt(i)->widget();
            if (!control || !control->isHidden()) // such as More, outside Ultra-Minimal Mode
                shares += row->stretch(i);
        }
        bool tooTall = false; // a long message beside something would no longer be seen whole
        for (int i = 0; i < row->count(); ++i) {
            QLayoutItem* item = row->itemAt(i);
            if (QLayout* two = item->layout(); two && two->property("aacTwoKeys").toBool() && !two->isEmpty()) {
                twoAsOne = true;
                for (int k = 0; k < two->count(); ++k, ++keys)
                    widestKey = qMax(widestKey, two->itemAt(k)->widget()->minimumSizeHint().width());
                ++shown;
                continue;
            }
            QWidget* control = item->widget();
            if (control && control->property("aacPair").toBool()) {
                const QLayout* two = control->layout();
                control->setVisible(!two->itemAt(0)->isEmpty() || !two->itemAt(1)->isEmpty());
            }
            if (!control || control->isHidden())
                continue;
            widest = qMax(widest, control->sizeHint().width());
            together += qMax(roomEach, control->minimumSizeHint().width());
            ++keys;
            widestKey = qMax(widestKey, control->minimumSizeHint().width());
            if (roomEach && shares && control->hasHeightForWidth())
                tooTall = tooTall || control->heightForWidth((room - row->spacing()) * row->stretch(i) / shares) > roomForOne();
            ++shown;
        }
        if (twoAsOne) // all the keys are as wide as each other, so each needs room for the widest
            together = keys * qMax(roomEach, widestKey) + (keys - shown) * row->spacing();
        const int gaps = row->spacing() * (shown - 1);
        const bool oneLine = row->property("aacOneLineIsEnough").toBool() && widest * shown + gaps <= room;
        const bool narrow = !oneLine && (tooTall || (roomEach ? together : widest * shown) + gaps > room);
        row->setDirection(narrow ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    }

    // The innermost first, so that every list knows how tall the things inside it have become
    const QList<QWidget*> inside = m_page->findChildren<QWidget*>();
    for (auto it = inside.crbegin(); it != inside.crend(); ++it) {
        if (QLayout* layout = (*it)->layout())
            layout->activate();
    }
    if (m_wordsAndKeys)
        putWordsBeside(false);
    int pageHeight = heightOfPage();
    if (m_wordsAndKeys && pageHeight > height() && width() > height()) {
        const int below = pageHeight;
        putWordsBeside(true);
        pageHeight = heightOfPage();
        if (pageHeight >= below) { // it does not help
            putWordsBeside(false);
            pageHeight = heightOfPage();
        }
    }
    const bool fits = !m_beside && pageHeight <= height();
    m_page->resize(roomAcross(), fits && m_filler ? height() : pageHeight);
    m_column->invalidate();
    m_column->activate();

    // Up and Down have words as big as the other keys
    if (const auto* key = m_page->findChild<AACKeyButton*>()) {
        const QVariant large = key->property("aacLargeTarget"); // for aac-highcontrast.qss
        for (AACKeyButton* mover : {m_up, m_down}) {
            if (mover->property("aacLargeTarget") != large) {
                mover->setProperty("aacLargeTarget", large);
                mover->style()->unpolish(mover);
                mover->style()->polish(mover);
            }
            if (!m_aac->highContrastEnabled() && mover->font() != key->font())
                mover->setFont(key->font());
        }
    }

    // Up and Down take room too, so they are only there when something does not fit
    const int keys = fits || m_beside ? 0 : qMax(KeyHeight, qMax(m_up->sizeHint().height(), m_down->sizeHint().height()));
    const int space = qMax(1, height() - keys);
    m_up->setVisible(!fits);
    m_down->setVisible(!fits);
    if (m_beside) {
        const int left = isMoversOnLeft() ? 0 : width() - m_beside;
        m_up->setGeometry(left, 0, m_beside, height() / 2);
        m_down->setGeometry(left, height() / 2, m_beside, height() - height() / 2);
    } else {
        const QRect up(0, height() - keys, width() / 2, keys);
        const QRect down(width() / 2, height() - keys, width() - width() / 2, keys);
        m_up->setGeometry(QStyle::visualRect(layoutDirection(), rect(), up));
        m_down->setGeometry(QStyle::visualRect(layoutDirection(), rect(), down));
    }

    m_tops = {0};
    if (!fits) {
        QVector<QRect> places;
        QVector<int> starts;
        for (int i = 0; i < m_column->count(); ++i) {
            const QWidget* part = m_column->itemAt(i)->widget();
            if (part && part->property("aacNewScreen").toBool())
                starts << int(places.size());
            findPlaces(m_column->itemAt(i), m_page, space, places);
        }
        for (int i = 0; i < places.size(); ++i) {
            const QRect& place = places.at(i);
            if (starts.contains(i) && place.top() > m_tops.last())
                m_tops << place.top();
            if (place.bottom() >= m_tops.last() + space && place.top() > m_tops.last())
                m_tops << place.top();
            while (place.bottom() >= m_tops.last() + space) // taller than the display
                m_tops << m_tops.last() + space;
        }
    }
    m_view->setProperty("space", space);
    showPart(m_part);

    QWidget* current = m_aac && m_aac->focusManager() ? m_aac->focusManager()->current() : nullptr;
    if (current && m_followFocus)
        showControl(current);

    // invalidate() above asks for all this to be done again. That can be needed a few times, but
    // once nothing moves any more it has to stop, or it would use up the battery.
    QVector<QRect> places{QRect(QPoint(), m_page->size())};
    for (const QWidget* part : inside)
        places << part->geometry();
    m_unchanged = places == m_places ? m_unchanged + 1 : 0;
    m_places = places;
    if (m_unchanged >= 3) {
        m_unchanged = 0;
        QCoreApplication::removePostedEvents(m_page, QEvent::LayoutRequest);
    }
}

// Nothing slides. The next part starts where this one ends.
void AACPagedArea::showPart(int part)
{
    m_part = qBound(0, part, parts() - 1);
    const int top = m_tops.at(m_part);
    const int bottom = m_part + 1 < parts() ? m_tops.at(m_part + 1) : m_page->height();
    m_view->setGeometry(m_beside && isMoversOnLeft() ? m_beside : 0, 0, roomAcross(), qMin(bottom - top, m_view->property("space").toInt()));
    m_page->move(0, -top);
}

void AACPagedArea::showControl(QWidget* control)
{
    if (!control || !m_page->isAncestorOf(control))
        return;
    m_followFocus = true;
    const int top = control->mapTo(m_page, QPoint()).y();
    int part = 0;
    while (part + 1 < parts() && m_tops.at(part + 1) <= top)
        ++part;
    if (part != m_part)
        showPart(part);
}

void AACPagedArea::startAtTop()
{
    if (parts() < 2)
        return;
    m_followFocus = false;
    showPart(0);
    if (m_aac && m_aac->focusManager())
        m_aac->focusManager()->focusOn(m_down);
}

// AACFocus stays on Up or Down, so it can be pressed again
void AACPagedArea::step(int by)
{
    QString message;
    if (m_part + by < 0) {
        //: Said when nothing more is above
        message = tr("Top");
    } else if (m_part + by >= parts()) {
        //: Said when nothing more is below
        message = tr("Bottom");
    } else {
        m_followFocus = false;
        showPart(m_part + by);
        //: Which part of a long screen they are at, such as "Screen 2 of 3"
        message = tr("Screen %1 of %2").arg(m_part + 1).arg(parts());
    }
    if (m_aac && m_aac->focusManager())
        m_aac->focusManager()->announce(message);
}
