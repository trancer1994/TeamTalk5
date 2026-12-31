#include "AACTextField.h"
#include "AACFocusManager.h"
#include "AACKeyboardLanguages.h"
#include <climits>
#include "AACFramework.h"
#include "AACInputController.h"
#include <QRegularExpression>
#include <QAccessible>
#include <QClipboard>
#include <QGuiApplication>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QStyle>
#include <QStyleOption>
#include <QTextBoundaryFinder>
#include <QTextLayout>
#include <QtMath>

static QColor semanticColor(const QString& tag) {
    const QString t = tag.toLower();

    if (t.startsWith("emotion_")) return QColor("#FFD447");   // warm yellow
    if (t.startsWith("need_"))    return QColor("#C38FFF");   // purple
    if (t.startsWith("social_"))  return QColor("#4DD0E1");   // teal
    if (t == "question")          return QColor("#FF7043");   // orange
    if (t == "yes" || t == "no")  return QColor("#81C784");   // green
    if (t == "love")              return QColor("#F06292");   // pink

    return QColor("#CCCCCC"); // fallback neutral
}

AACTextField::AACTextField(AACAccessibilityManager* mgr,
                           QWidget* parent)
    : QWidget(parent)
    , m_mgr(mgr)
{
    setFocusPolicy(Qt::NoFocus);
    // The window receives dictated text, and AACFocusManager passes it on
    setAttribute(Qt::WA_InputMethodEnabled, false);
    setAttribute(Qt::WA_TransparentForMouseEvents, false);
    setCursor(Qt::IBeamCursor);

    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    // AAC-safe blinking: slow, optional
    m_blinkTimer.setInterval(800); // ms
    m_blinkTimer.setSingleShot(false);
    connect(&m_blinkTimer, &QTimer::timeout,
            this, &AACTextField::onBlinkTimeout);
    m_blinkTimer.start();
}

QString AACTextField::text() const
{
    return m_text;
}

void AACTextField::setText(const QString& t)
{
    m_filledIn = !t.isEmpty();
    if (m_text == t)
        return;

    const QString before = m_text;
    if (!m_hidesText)
        m_undo.push({m_text, m_cursorPos});
    m_redo.clear();

    m_text = t;
    m_cursorPos = int(m_text.size());
    m_anchor = -1;
    showChange(0, before, m_text);

    emit textChanged(m_text);
    emit cursorMoved(m_cursorPos);
}

// ------------------------
// Kinds of text box
// ------------------------

void AACTextField::setHidesText(bool hide)
{
    m_hidesText = hide;
    if (hide) { // keep no copies of a password
        forgetChanges();
    }
    update();
}

bool AACTextField::hidesText() const
{
    return m_hidesText;
}

bool AACTextField::saysPassword() const
{
    return m_hidesText && !m_filledIn && m_mgr && m_mgr->passwordSaid() == this;
}

QString AACTextField::spelled(const QString& text)
{
    QStringList words;
    for (const QChar c : text)
        words << AACFocusManager::spokenCharacter(QString(c));
    return words.join(QLatin1String(", "));
}

QString AACTextField::passwordToSay() const
{
    return saysPassword() ? spelled(m_text) : QString();
}

QString AACTextField::lengthInWords() const
{
    const int count = int(m_text.size());
    return count == 1 ? tr("%n character", nullptr, count) : tr("%n characters", nullptr, count);
}

void AACTextField::sayPassword(const QString& text)
{
    if (m_mgr && m_mgr->speechEngine())
        m_mgr->speechEngine()->speakPassword(text);
}

QString AACTextField::dots(const QString& text)
{
    return QString(text.size(), QChar(0x2022));
}

QString AACTextField::shownText() const
{
    return m_hidesText ? dots(m_text) : m_text;
}

void AACTextField::setSeveralLines(bool several)
{
    m_severalLines = several;
    updateGeometry();
    update();
}

bool AACTextField::severalLines() const
{
    return m_severalLines;
}

void AACTextField::setEnterSends(bool sends)
{
    m_enterSends = sends;
}

void AACTextField::setDoubleSpaceFullStop(bool on)
{
    m_doubleSpace = on;
}

void AACTextField::setReadOnly(bool readOnly)
{
    m_readOnly = readOnly;
    setProperty("aacReadOnly", readOnly); // for aac-highcontrast.qss
    style()->unpolish(this);
    style()->polish(this);
    update();
}

bool AACTextField::isReadOnly() const
{
    return m_readOnly;
}

void AACTextField::setHint(const QString& hint)
{
    m_hint = hint;
    update();
}

QString AACTextField::hint() const
{
    return m_hint;
}

void AACTextField::setCursorAlwaysShown(bool always)
{
    m_cursorAlwaysShown = always;
    update();
}

int AACTextField::cursorPosition() const
{
    return m_cursorPos;
}

void AACTextField::setCursorPosition(int pos)
{
    goTo(pos, false);
}

int AACTextField::borderRoom() const
{
    return m_mgr && m_mgr->highContrastEnabled() ? 3 : 0;
}

QRect AACTextField::textRect() const
{
    const int more = borderRoom();
    return QRect(m_leftPadding, m_topPadding,
                 width() - m_leftPadding - m_rightPadding,
                 height() - m_topPadding - m_bottomPadding).adjusted(more, more, -more, -more);
}

QSize AACTextField::sizeHint() const
{
    const int lines = m_severalLines ? 3 : 1;
    const int wanted = fontMetrics().lineSpacing() * lines + m_topPadding + m_bottomPadding + 2 * borderRoom() + 2;
    return QSize(200, qMax(32, wanted));
}

QSize AACTextField::minimumSizeHint() const
{
    return QSize(80, sizeHint().height());
}

// ------------------------
// Grapheme / layout helpers
// ------------------------

// Never lands inside an emoji or other letter made of two parts
int AACTextField::clampPos(int pos) const
{
    const int p = qBound(0, pos, int(m_text.size()));
    if (p > 0 && p < m_text.size() && m_text.at(p).isLowSurrogate() && m_text.at(p - 1).isHighSurrogate())
        return p - 1;
    return p;
}

int AACTextField::graphemeLeft(int pos) const
{
    QTextBoundaryFinder bf(QTextBoundaryFinder::Grapheme, m_text);
    bf.setPosition(clampPos(pos));
    return qMax(0, int(bf.toPreviousBoundary()));
}

int AACTextField::graphemeRight(int pos) const
{
    QTextBoundaryFinder bf(QTextBoundaryFinder::Grapheme, m_text);
    bf.setPosition(clampPos(pos));
    const int p = int(bf.toNextBoundary());
    return p < 0 ? int(m_text.size()) : p;
}

// The start of this word, or of the one before
int AACTextField::wordBoundaryLeft(int pos) const
{
    QTextBoundaryFinder bf(QTextBoundaryFinder::Word, m_text);
    bf.setPosition(clampPos(pos));
    int p = int(bf.toPreviousBoundary());
    while (p > 0 && m_text.at(p).isSpace())
        p = int(bf.toPreviousBoundary());
    return qMax(0, p);
}

// The start of the next word
int AACTextField::wordBoundaryRight(int pos) const
{
    QTextBoundaryFinder bf(QTextBoundaryFinder::Word, m_text);
    bf.setPosition(clampPos(pos));
    int p = int(bf.toNextBoundary());
    while (p >= 0 && p < m_text.size() && m_text.at(p).isSpace())
        p = int(bf.toNextBoundary());
    return p < 0 ? int(m_text.size()) : p;
}

bool AACTextField::writesFromRight() const
{
    if (m_hidesText)
        return false; // dots
    for (const QString& part : {m_text, m_building}) {
        for (const QChar c : part) {
            if (c.direction() == QChar::DirR || c.direction() == QChar::DirAL)
                return true;
            if (c.direction() == QChar::DirL)
                return false;
        }
    }
    return (AACKeyboardLanguages::letters().fromRight || QGuiApplication::isRightToLeft())
        && !(inputMethodHints() & (Qt::ImhUrlCharactersOnly | Qt::ImhDigitsOnly));
}

void AACTextField::layOut(QTextLayout& layout) const
{
    QString t = shownText();
    t.insert(m_cursorPos, m_hidesText ? dots(m_building) : m_building);
    t.replace(QLatin1Char('\n'), m_severalLines ? QChar(QChar::LineSeparator) : QChar(QChar::Space));
    layout.setText(t);
    layout.setFont(font());

    QTextOption option;
    option.setWrapMode(m_severalLines ? QTextOption::WrapAtWordBoundaryOrAnywhere : QTextOption::NoWrap);
    const bool fromRight = writesFromRight();
    option.setTextDirection(fromRight ? Qt::RightToLeft : Qt::LeftToRight);
    if (fromRight && m_severalLines)
        option.setAlignment(Qt::AlignRight);
    if (fromRight && !m_severalLines)
        option.setFlags(QTextOption::IncludeTrailingSpaces); // or the cursor would be outside after one
    layout.setTextOption(option);
    const int room = qMax(1, textRect().width() - (fromRight ? 3 : 0)); // for the cursor at the start

    qreal y = 0;
    layout.beginLayout();
    for (QTextLine line = layout.createLine(); line.isValid(); line = layout.createLine()) {
        if (m_severalLines)
            line.setLineWidth(room);
        else if (fromRight)
            line.setNumColumns(INT_MAX); // so that its width is known below
        // A short text is against the right side. A long one goes on past the left side.
        line.setPosition(QPointF(fromRight && !m_severalLines ? qMax(0.0, room - line.naturalTextWidth()) : 0.0, y));
        y += line.height();
    }
    layout.endLayout();
}

// Where the start of the text is drawn
QPointF AACTextField::origin(const QTextLayout& layout) const
{
    const QRect r = textRect();
    qreal y = r.top() - m_scroll.y();
    if (!m_severalLines && layout.lineCount() > 0)
        y = r.top() + (r.height() - layout.lineAt(0).height()) / 2.0;
    return QPointF(r.left() - m_scroll.x(), y);
}

int AACTextField::drawnPos(int pos) const
{
    if (pos < m_cursorPos)
        return pos;
    return pos + (pos == m_cursorPos ? m_buildingCursor : int(m_building.size()));
}

QRect AACTextField::cursorRect(int pos) const
{
    QTextLayout layout;
    layOut(layout);
    const int p = drawnPos(clampPos(pos));
    const QTextLine line = layout.lineForTextPosition(p);
    if (!line.isValid())
        return QRect(textRect().topLeft(), QSize(1, fontMetrics().height()));
    const QPointF at = origin(layout) + QPointF(line.cursorToX(p), line.y());
    return QRect(int(at.x()), int(at.y()), 1, int(line.height()));
}

int AACTextField::positionAt(const QPoint& point) const
{
    QTextLayout layout;
    layOut(layout);
    const QPointF p = point - origin(layout);
    for (int i = 0; i < layout.lineCount(); ++i) {
        const QTextLine line = layout.lineAt(i);
        if (i < layout.lineCount() - 1 && p.y() >= line.y() + line.height())
            continue;
        const int drawn = line.xToCursor(p.x());
        if (drawn <= m_cursorPos)
            return clampPos(drawn);
        return clampPos(qMax(m_cursorPos, drawn - int(m_building.size())));
    }
    return 0;
}

void AACTextField::lineAt(int pos, int* start, int* end) const
{
    QTextLayout layout;
    layOut(layout);
    const QTextLine line = layout.lineForTextPosition(drawnPos(clampPos(pos)));
    const int size = int(m_text.size());
    *start = line.isValid() ? qBound(0, line.textStart(), size) : 0;
    *end = line.isValid() ? qBound(*start, line.textStart() + line.textLength(), size) : size;
}

void AACTextField::keepCursorInView()
{
    const QRect r = textRect();
    const QRect c = cursorRect(m_cursorPos);
    if (m_severalLines) {
        m_scroll.setX(0);
        if (c.top() < r.top())
            m_scroll.ry() -= r.top() - c.top();
        else if (c.bottom() > r.bottom())
            m_scroll.ry() += c.bottom() - r.bottom();
    } else {
        m_scroll.setY(0);
        if (c.left() < r.left())
            m_scroll.rx() -= r.left() - c.left();
        else if (c.right() > r.right())
            m_scroll.rx() += c.right() - r.right();
        // After the box has become wider, everything that fits is shown again
        QTextLayout layout;
        layOut(layout);
        const int text = layout.lineCount()
            ? qCeil(layout.lineAt(0).naturalTextWidth()) + (writesFromRight() ? 3 : c.width()) : 0;
        m_scroll.setX(qBound(0, m_scroll.x(), qMax(0, text - r.width())));
    }
    if (m_text.isEmpty() && m_building.isEmpty())
        m_scroll = QPoint();
}

// ------------------------
// Selection
// ------------------------

int AACTextField::selectionStart() const
{
    return m_anchor < 0 || m_anchor == m_cursorPos ? -1 : qMin(m_anchor, m_cursorPos);
}

int AACTextField::selectionEnd() const
{
    return m_anchor < 0 || m_anchor == m_cursorPos ? -1 : qMax(m_anchor, m_cursorPos);
}

QString AACTextField::selectedText() const
{
    return selectionStart() < 0 ? QString() : m_text.mid(selectionStart(), selectionEnd() - selectionStart());
}

void AACTextField::setSelection(int start, int end)
{
    place(end, start);
}

void AACTextField::clearSelection()
{
    m_anchor = -1;
    update();            // so selection highlight disappears immediately
}

// ------------------------
// Semantic highlighting
// ------------------------

void AACTextField::setSemanticTag(const QString& tag)
{
    if (m_semanticTag == tag)
        return;

    m_semanticTag = tag;
    update();
}

QString AACTextField::semanticTag() const
{
    return m_semanticTag;
}

// ------------------------
// Editing
// ------------------------

// Screen readers and the screen are both told here
void AACTextField::showChange(int start, const QString& before, const QString& after)
{
    m_aimX = -1;
    m_cursorVisible = true;
    keepCursorInView();
    update();
    if (!QAccessible::isActive())
        return;
    QAccessibleTextUpdateEvent changed(this, start, m_hidesText ? dots(before) : before,
                                       m_hidesText ? dots(after) : after);
    QAccessible::updateAccessibility(&changed);
    QAccessibleTextCursorEvent moved(this, m_cursorPos);
    QAccessible::updateAccessibility(&moved);
}

// Every change the person makes goes through here
void AACTextField::change(int start, int end, const QString& with, Said said)
{
    start = clampPos(start);
    end = qMax(start, clampPos(end));
    const QString before = m_text.mid(start, end - start);
    if (m_readOnly || (before.isEmpty() && with.isEmpty()))
        return;

    if (!m_hidesText)
        m_undo.push({m_text, m_cursorPos});
    m_redo.clear();

    // Once none of it is left, what comes next is their own
    const bool says = saysPassword();
    if (start == 0 && end == m_text.size())
        m_filledIn = false;
    m_text.replace(start, end - start, with);
    m_cursorPos = start + int(with.size());
    m_anchor = -1;
    showChange(start, before, with);

    emit textChanged(m_text);
    emit textEdited(m_text);
    emit cursorMoved(m_cursorPos);

    if (said == Said::Nothing)
        return;
    if (m_hidesText) { // what went in or out, and how long it is now
        const QString what = with.isEmpty()
            ? (says ? tr("%1 deleted").arg(spelled(before)) : tr("Deleted"))
            : (saysPassword() ? spelled(with) : QString());
        //: A letter that was typed in a password, and how long the password is now
        sayPassword(what.isEmpty() ? lengthInWords() : tr("%1, %2").arg(what, lengthInWords()));
        return;
    }
    auto* focus = m_mgr ? m_mgr->focusManager() : nullptr;
    if (with.isEmpty()) {
        if (focus)
            focus->announceDeleted(before);
    } else {
        if (focus)
            focus->announceTyped(with);
        emit typed(with);
    }
}

void AACTextField::insertText(const QString& text)
{
    QString t = text;
    t.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    t.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    t.replace(QChar(QChar::LineSeparator), QLatin1Char('\n'));
    t.replace(QChar(QChar::ParagraphSeparator), QLatin1Char('\n'));
    if (!m_severalLines) {
        // Copied names and passwords often come with a line break at the end
        while (t.endsWith(QLatin1Char('\n')))
            t.chop(1);
        t.replace(QLatin1Char('\n'), QLatin1Char(' '));
    }
    if (t.isEmpty())
        return;
    if (selectionStart() >= 0)
        change(selectionStart(), selectionEnd(), t, Said::Everything);
    else
        change(m_cursorPos, m_cursorPos, t, Said::Everything);
}

void AACTextField::replaceText(int start, int end, const QString& with)
{
    change(start, end, with, Said::Everything);
}

void AACTextField::changeText(const QString& text, int cursor)
{
    change(0, int(m_text.size()), text, Said::Nothing);
    setCursorPosition(cursor);
}

void AACTextField::deleteLeft()
{
    if (selectionStart() >= 0)
        change(selectionStart(), selectionEnd(), QString(), Said::Everything);
    else if (m_cursorPos > 0)
        change(graphemeLeft(m_cursorPos), m_cursorPos, QString(), Said::Everything);
    else if (!m_readOnly && m_hidesText)
        sayPassword(tr("Nothing to delete"));
    else if (!m_readOnly && m_mgr && m_mgr->focusManager())
        m_mgr->focusManager()->announceDeleted(QString()); // "nothing to delete"
}

bool AACTextField::deleteSentence()
{
    // A sentence ends at a full stop, question mark or exclamation mark before a space, or at a
    // new line. The space after it belongs to it. "3.5" does not end one, and the next
    // sentence can start with a small letter.
    const QRegularExpression ending(QStringLiteral(
        "[%1\\x{2026}]+[\"'\\x{201D}\\x{2019})\\]]*(?:\\s+|$)|[\\x{3002}\\x{FF01}\\x{FF1F}]+\\s*|\\n\\s*")
        .arg(AACKeyboardLanguages::sentenceEnds()));

    int start = 0;
    int end = int(m_text.size());
    for (auto it = ending.globalMatch(m_text); it.hasNext();) {
        const int next = int(it.next().capturedEnd());
        // Blank lines go with the sentence after them
        if (QStringView(m_text).mid(start, next - start).trimmed().isEmpty())
            continue;
        // At the very end, the last sentence is the one just written
        if (m_cursorPos < next || QStringView(m_text).mid(next).trimmed().isEmpty()) {
            end = next;
            break;
        }
        start = next;
    }
    if (QStringView(m_text).mid(start, end - start).trimmed().isEmpty())
        return false;
    replaceText(start, end, QString());
    return true;
}

void AACTextField::deleteRight()
{
    if (selectionStart() >= 0)
        change(selectionStart(), selectionEnd(), QString(), Said::Everything);
    else
        change(m_cursorPos, graphemeRight(m_cursorPos), QString(), Said::Everything);
}

void AACTextField::deleteWordLeft()
{
    if (selectionStart() >= 0)
        deleteLeft();
    else
        change(m_hidesText ? 0 : wordBoundaryLeft(m_cursorPos), m_cursorPos, QString(), Said::Everything);
}

void AACTextField::deleteWordRight()
{
    if (selectionStart() >= 0)
        deleteRight();
    else
        change(m_cursorPos, m_hidesText ? int(m_text.size()) : wordBoundaryRight(m_cursorPos), QString(), Said::Everything);
}

bool AACTextField::fullStopForDoubleSpace()
{
    const int p = m_cursorPos;
    if (m_readOnly || selectionStart() >= 0 || p < 2 || m_text.at(p - 1) != QLatin1Char(' ')
        || !m_text.at(p - 2).isLetterOrNumber())
        return false;
    change(p - 1, p, QStringLiteral(". "), Said::Nothing);
    if (!m_hidesText) {
        if (m_mgr && m_mgr->focusManager())
            m_mgr->focusManager()->announceTyped(QStringLiteral("."));
        emit typed(QStringLiteral("."));
    }
    return true;
}

void AACTextField::copy()
{
    if (!m_hidesText && selectionStart() >= 0)
        QGuiApplication::clipboard()->setText(selectedText());
}

void AACTextField::cut()
{
    if (m_hidesText || m_readOnly || selectionStart() < 0)
        return;
    copy();
    deleteLeft();
}

void AACTextField::paste()
{
    insertText(QGuiApplication::clipboard()->text());
}

void AACTextField::undo()
{
    restore(m_undo, m_redo);
}

QString AACTextField::undoInWords()
{
    if (m_undo.isEmpty() || m_readOnly)
        return tr("Nothing to undo");

    const QString before = m_text;
    undo();

    // Only the part that is different, and never half of an emoji
    const qsizetype shorter = qMin(before.size(), m_text.size());
    qsizetype start = 0;
    while (start < shorter && before.at(start) == m_text.at(start))
        ++start;
    if (start > 0 && before.at(start - 1).isHighSurrogate())
        --start;
    qsizetype end = 0;
    while (end < shorter - start && before.at(before.size() - 1 - end) == m_text.at(m_text.size() - 1 - end))
        ++end;
    if (end > 0 && before.at(before.size() - end).isLowSurrogate())
        --end;
    const QString gone = before.mid(start, before.size() - end - start);
    const QString back = m_text.mid(start, m_text.size() - end - start);
    if (back.isEmpty())
        //: The last change was taken back
        return gone.isEmpty() ? tr("Undone") : tr("%1 deleted").arg(AACFocusManager::spokenText(gone));
    //: %1 is the letters or words that were deleted
    return tr("%1 is back").arg(AACFocusManager::spokenText(back));
}

void AACTextField::forgetChanges()
{
    m_undo.clear();
    m_redo.clear();
}

void AACTextField::redo()
{
    restore(m_redo, m_undo);
}

void AACTextField::restore(QStack<Version>& from, QStack<Version>& to)
{
    if (from.isEmpty() || m_readOnly)
        return;

    const QString before = m_text;
    to.push({m_text, m_cursorPos});
    const Version version = from.pop();
    m_text = version.text;
    m_cursorPos = clampPos(version.cursor);
    m_anchor = -1;
    showChange(0, before, m_text);

    emit textChanged(m_text);
    emit textEdited(m_text);
    emit cursorMoved(m_cursorPos);
}

// ------------------------
// Moving and selecting (grapheme / word / line)
// ------------------------

void AACTextField::goTo(int pos, bool select)
{
    place(pos, !select ? -1 : m_anchor < 0 ? m_cursorPos : m_anchor);
}

void AACTextField::place(int cursor, int anchor)
{
    cursor = clampPos(cursor);
    if (anchor >= 0)
        anchor = clampPos(anchor);
    if (cursor == m_cursorPos && anchor == m_anchor)
        return;

    const bool moved = cursor != m_cursorPos;
    m_cursorPos = cursor;
    m_anchor = anchor;
    m_cursorVisible = true; // reset blink
    m_aimX = -1;
    keepCursorInView();
    update();

    if (QAccessible::isActive()) {
        if (selectionStart() >= 0) {
            QAccessibleTextSelectionEvent event(this, selectionStart(), selectionEnd());
            event.setCursorPosition(m_cursorPos);
            QAccessible::updateAccessibility(&event);
        } else {
            QAccessibleTextCursorEvent event(this, m_cursorPos);
            QAccessible::updateAccessibility(&event);
        }
    }
    if (moved)
        emit cursorMoved(m_cursorPos);
}

void AACTextField::announce(const QString& message)
{
    if (m_mgr && m_mgr->focusManager())
        m_mgr->focusManager()->announce(message);
}

// With AAC focus here, a screen reader reads the text at the cursor by itself.
// From a key on the AAC keyboard it can't, so the app says where the cursor went.
void AACTextField::moveAndSay(int pos, bool select, bool word)
{
    const int from = m_cursorPos;
    const int selectedBefore = int(selectedText().size());
    goTo(pos, select);
    if (saysPassword()) { // a screen reader only has the dots
        const QString next = m_text.mid(m_cursorPos, graphemeRight(m_cursorPos) - m_cursorPos);
        sayPassword(next.isEmpty() ? tr("end of text") : spelled(next));
        return;
    }
    if (m_hidesText || AACFocusManager::hasFocus(this))
        return;
    if (select) {
        const QString part = m_text.mid(qMin(from, m_cursorPos), qAbs(m_cursorPos - from));
        if (!part.isEmpty())
            //: %1 is the letters or words that are marked now
            announce((selectedText().size() > selectedBefore ? tr("%1 selected") : /*: %1 is the letters or words that are no longer marked */ tr("%1 not selected"))
                         .arg(AACFocusManager::spokenText(part)));
        return;
    }
    const int end = word ? wordBoundaryRight(m_cursorPos) : graphemeRight(m_cursorPos);
    const QString part = m_text.mid(m_cursorPos, end - m_cursorPos);
    announce(part.isEmpty() ? tr("end of text") : AACFocusManager::spokenText(word ? part.trimmed() : part));
}

void AACTextField::moveBy(bool left, bool word, bool select)
{
    const bool back = left != writesFromRight();
    int to = 0;
    // Where the words are would say something about a password, so there these go to its ends
    if (word && m_hidesText)
        to = back ? 0 : int(m_text.size());
    else if (word)
        to = back ? wordBoundaryLeft(m_cursorPos) : wordBoundaryRight(m_cursorPos);
    else
        to = back ? graphemeLeft(m_cursorPos) : graphemeRight(m_cursorPos);
    moveAndSay(to, select, word && !select);
}

void AACTextField::moveCursorLeft() { moveBy(true, false, false); }
void AACTextField::moveCursorRight() { moveBy(false, false, false); }
void AACTextField::extendSelectionLeft() { moveBy(true, false, true); }
void AACTextField::extendSelectionRight() { moveBy(false, false, true); }
void AACTextField::moveCursorWordLeft() { moveBy(true, true, false); }
void AACTextField::moveCursorWordRight() { moveBy(false, true, false); }
void AACTextField::extendSelectionWordLeft() { moveBy(true, true, true); }
void AACTextField::extendSelectionWordRight() { moveBy(false, true, true); }

void AACTextField::selectAll()
{
    setSelection(0, int(m_text.size()));
}

// The same place on the line above or below. Past the first or last line, that end of the text.
int AACTextField::positionOnLine(int step) const
{
    QTextLayout layout;
    layOut(layout);
    const int p = drawnPos(m_cursorPos);
    const QTextLine line = layout.lineForTextPosition(p);
    if (!line.isValid())
        return m_cursorPos;
    const int target = line.lineNumber() + step;
    if (target < 0)
        return 0;
    if (target >= layout.lineCount())
        return int(m_text.size());
    const qreal x = m_aimX >= 0 ? m_aimX : line.cursorToX(p);
    return clampPos(layout.lineAt(target).xToCursor(x));
}

// ------------------------
// Keys and dictation, from AACFocusManager
// ------------------------

bool AACTextField::takeKey(QKeyEvent* event)
{
    const int key = event->key();
    const Qt::KeyboardModifiers held = event->modifiers()
        & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
    const bool select = held & Qt::ShiftModifier;
    const bool control = held & Qt::ControlModifier;

    // Some keyboards type letters with AltGr, which arrives as Control and Alt together
    const QString t = event->text();
    const bool letter = !t.isEmpty()
        && (t.at(0).isPrint() || t.at(0).isSurrogate() || t.at(0).category() == QChar::Other_Format);
    const bool altGr = control && (held & Qt::AltModifier);
    if (letter && (altGr || !(held & ~Qt::ShiftModifier))) {
        if (m_doubleSpace && t == QLatin1String(" ") && !event->isAutoRepeat() && fullStopForDoubleSpace())
            return true;
        insertText(t);
        return true;
    }

    if (event->matches(QKeySequence::Copy)) { copy(); return true; }
    if (event->matches(QKeySequence::Cut)) { cut(); return true; }
    if (event->matches(QKeySequence::Paste)) { paste(); return true; }
    if (event->matches(QKeySequence::SelectAll)) { selectAll(); return true; }
    if (event->matches(QKeySequence::Undo)) { undo(); return true; }
    if (event->matches(QKeySequence::Redo)) { redo(); return true; }
    if (held & (Qt::AltModifier | Qt::MetaModifier))
        return false;

    int start = 0, end = 0;
    switch (key) {
    case Qt::Key_Left:
        control ? (select ? extendSelectionWordLeft() : moveCursorWordLeft())
                : (select ? extendSelectionLeft() : moveCursorLeft());
        return true;
    case Qt::Key_Right:
        control ? (select ? extendSelectionWordRight() : moveCursorWordRight())
                : (select ? extendSelectionRight() : moveCursorRight());
        return true;
    case Qt::Key_Up:
    case Qt::Key_Down: {
        if (!m_severalLines || control)
            return false;
        qreal x = m_aimX;
        if (x < 0)
            x = cursorRect(m_cursorPos).left() - textRect().left() + m_scroll.x();
        goTo(positionOnLine(key == Qt::Key_Up ? -1 : 1), select);
        m_aimX = x;
        return true;
    }
    case Qt::Key_Home:
        lineAt(m_cursorPos, &start, &end);
        goTo(control ? 0 : start, select);
        return true;
    case Qt::Key_End:
        lineAt(m_cursorPos, &start, &end);
        // The very end of a full line is already the start of the next one
        if (end < m_text.size() && end > start)
            end = graphemeLeft(end);
        goTo(control ? int(m_text.size()) : end, select);
        return true;
    case Qt::Key_Backspace:
        control ? deleteWordLeft() : deleteLeft();
        return true;
    case Qt::Key_Delete:
        control ? deleteWordRight() : deleteRight();
        return true;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (control)
            return false;
        if (m_severalLines && (!m_enterSends || select))
            insertText(QStringLiteral("\n"));
        else if (!event->isAutoRepeat())
            emit enterPressed();
        return true;
    default:
        return false;
    }
}

void AACTextField::takeWriting(QInputMethodEvent* event)
{
    event->accept();
    if (m_readOnly)
        return;

    m_building.clear();
    m_buildingCursor = 0;
    if (event->replacementLength() > 0) {
        const int start = clampPos(m_cursorPos + event->replacementStart());
        const int end = clampPos(start + event->replacementLength());
        if (event->commitString().isEmpty())
            change(start, end, QString(), Said::Nothing);
        else
            setSelection(start, end);
    }
    if (!event->commitString().isEmpty())
        insertText(event->commitString());

    if (!event->preeditString().isEmpty()) {
        if (selectionStart() >= 0)
            change(selectionStart(), selectionEnd(), QString(), Said::Nothing);
        m_building = event->preeditString();
        m_buildingCursor = int(m_building.size());
    }
    for (const QInputMethodEvent::Attribute& a : event->attributes()) {
        if (a.type == QInputMethodEvent::Cursor)
            m_buildingCursor = qBound(0, a.start, int(m_building.size()));
        else if (a.type == QInputMethodEvent::Selection && m_building.isEmpty())
            setSelection(a.start, a.start + a.length);
    }
    keepCursorInView();
    update();
}

QVariant AACTextField::answerWriting(Qt::InputMethodQuery question) const
{
    const QString readable = m_hidesText ? QString() : m_text;
    switch (question) {
    case Qt::ImEnabled:
        return isEnabled() && !m_readOnly;
    case Qt::ImReadOnly:
        return m_readOnly;
    case Qt::ImHints: {
        Qt::InputMethodHints hints = inputMethodHints();
        if (m_hidesText)
            hints |= Qt::ImhHiddenText | Qt::ImhSensitiveData | Qt::ImhNoAutoUppercase | Qt::ImhNoPredictiveText;
        if (m_severalLines)
            hints |= Qt::ImhMultiLine;
        return int(hints);
    }
    case Qt::ImCursorRectangle:
    case Qt::ImAnchorRectangle: {
        const bool cursor = question == Qt::ImCursorRectangle || m_anchor < 0;
        const QRect r = cursorRect(cursor ? m_cursorPos : m_anchor);
        return QRect(mapTo(window(), r.topLeft()), r.size()); // the window is the one being asked
    }
    case Qt::ImFont:
        return font();
    case Qt::ImCursorPosition:
    case Qt::ImAbsolutePosition:
        return m_hidesText ? 0 : m_cursorPos;
    case Qt::ImAnchorPosition:
        return m_hidesText ? 0 : (m_anchor < 0 ? m_cursorPos : m_anchor);
    case Qt::ImSurroundingText:
        return readable;
    case Qt::ImTextBeforeCursor:
        return readable.left(m_cursorPos);
    case Qt::ImTextAfterCursor:
        return readable.mid(m_cursorPos);
    case Qt::ImCurrentSelection:
        return m_hidesText ? QString() : selectedText();
    default:
        return QVariant();
    }
}

// AAC focus has arrived or left. Letters still being built when it leaves are kept.
void AACTextField::setHighlighted(bool on)
{
    if (!on && !m_building.isEmpty()) {
        const QString t = m_building;
        m_building.clear();
        m_buildingCursor = 0;
        insertText(t);
    }
    m_cursorVisible = true;
    update();
}

// ------------------------
// Mouse and touch
// ------------------------

void AACTextField::enterEvent(QEnterEvent* event)
{
    QWidget::enterEvent(event);
    if (m_mgr && m_mgr->modes().dwell && m_mgr->modes().curatedStripDwell)
        m_mgr->inputController()->startDwellOn(this);
}

void AACTextField::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton)
        goTo(positionAt(event->position().toPoint()), event->modifiers() & Qt::ShiftModifier);
}

void AACTextField::mouseMoveEvent(QMouseEvent* event)
{
    if (event->buttons() & Qt::LeftButton)
        goTo(positionAt(event->position().toPoint()), true);
}

void AACTextField::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton)
        return;
    if (m_hidesText) {
        selectAll();
        return;
    }
    const int p = positionAt(event->position().toPoint());
    const int start = wordBoundaryLeft(graphemeRight(p));
    int end = wordBoundaryRight(start);
    while (end > start && m_text.at(end - 1).isSpace())
        --end;
    setSelection(start, end);
}

// ------------------------
// Blinking
// ------------------------

bool AACTextField::showsCursor() const
{
    return m_cursorAlwaysShown || AACFocusManager::hasFocus(this);
}

void AACTextField::onBlinkTimeout()
{
    m_cursorVisible = !m_cursorVisible;
    if (showsCursor())
        update();
}

// ------------------------
// Painting
// ------------------------

void AACTextField::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    QStyleOption opt;
    opt.initFrom(this);
    style()->drawPrimitive(QStyle::PE_Widget, &opt, &p, this);

    const QRect r = textRect();

    // In high contrast, aac-highcontrast.qss has just drawn the box, and says which colours to use
    const bool highContrast = m_mgr && m_mgr->highContrastEnabled();
    const bool tinted = !m_semanticTag.isEmpty() && !highContrast;
    // The tint is light in both themes
    const bool dark = !highContrast && !tinted && opt.palette.color(QPalette::Window).lightness() < 128;
    const QColor blue(dark ? "#4cc2ff" : "#0078d7");
    const QColor quiet(dark ? "#b0b0b0" : "#595959");

    // Background, with a strong border when AAC focus is here
    if (!highContrast) {
        const bool focused = AACFocusManager::hasFocus(this);
        p.setBrush(isEnabled() && !m_readOnly ? QColor(dark ? "#1b1b1b" : "#ffffff")
                                                : QColor(dark ? "#2d2d2d" : "#eeeeee"));
        p.setPen(QPen(focused ? blue : QColor(dark ? "#9a9a9a" : "#767676"), focused ? 3 : 1));
        p.drawRoundedRect(r.adjusted(-3, -2, 3, 2), 4, 4);
    }

    // Semantic background highlight (optional)
    if (tinted)
        p.fillRect(r.adjusted(1, 1, -1, -1), semanticColor(m_semanticTag).lighter(150));

    p.setClipRect(r);

    // Layout for text, selection, cursor (RTL/LTR aware)
    QTextLayout layout;
    layOut(layout);
    const QPointF at = origin(layout);

    QColor textColor = !isEnabled() ? quiet : QColor(dark ? "#ffffff" : "#000000");
    if (highContrast)
        textColor = opt.palette.color(QPalette::Text);
    else if (tinted)
        textColor = semanticColor(m_semanticTag).darker(120);

    if (m_text.isEmpty() && m_building.isEmpty()) {
        p.setPen(highContrast ? opt.palette.color(QPalette::PlaceholderText) : quiet);
        p.drawText(r, (m_severalLines ? Qt::AlignTop : Qt::AlignVCenter) | Qt::AlignLeft, m_hint);
    }

    QList<QTextLayout::FormatRange> marks;
    if (selectionStart() >= 0) {
        QTextLayout::FormatRange selected;
        selected.start = drawnPos(selectionStart());
        selected.length = drawnPos(selectionEnd()) - selected.start;
        if (highContrast) {
            selected.format.setBackground(opt.palette.color(QPalette::Highlight));
            selected.format.setForeground(opt.palette.color(QPalette::HighlightedText));
        } else {
            selected.format.setBackground(QColor(0, 120, 215, dark ? 140 : 60)); // soft blue
        }
        marks << selected;
    }
    if (!m_building.isEmpty()) {
        QTextLayout::FormatRange building;
        building.start = m_cursorPos;
        building.length = int(m_building.size());
        building.format.setFontUnderline(true);
        marks << building;
    }

    // Text
    p.setPen(textColor);
    layout.draw(&p, at, marks);

    // Cursor
    if (showsCursor() && m_cursorVisible) {
        const QRect c = cursorRect(m_cursorPos);
        p.setPen(QPen(highContrast ? textColor : blue, highContrast ? 3 : 2));
        p.drawLine(c.left(), c.top(), c.left(), c.bottom());
    }
}

void AACTextField::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    keepCursorInView();
    update();
}

void AACTextField::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange)
        updateGeometry();
    update();
}
