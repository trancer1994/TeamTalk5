#include "AACTextField.h"
#include <QStyle>
#include "AACFramework.h"
#include <QPainter>
#include <QFontMetrics>
#include <QStyleOption>
#include <QTextBoundaryFinder>
#include <QTextLayout>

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
    setAttribute(Qt::WA_NoFocus);
    setAttribute(Qt::WA_InputMethodEnabled, false);
    setAttribute(Qt::WA_TransparentForMouseEvents, false);

    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setMinimumHeight(32);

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
    if (m_text == t)
        return;

    undoStack.push(m_text);   // <-- checkpoint
    redoStack.clear();        // <-- clear redo history

    m_text = t;
    m_cursorPos = clampPos(m_cursorPos);
    clearSelection();

    update();

    emit textChanged(m_text);
    emit textEdited(m_text);
}

int AACTextField::cursorPosition() const
{
    return m_cursorPos;
}

void AACTextField::setCursorPosition(int pos)
{
    int clamped = clampPos(pos);
    if (clamped == m_cursorPos)
        return;

    m_cursorPos = clamped;
    clearSelection();
    m_cursorVisible = true; // reset blink
    update();

    emit cursorMoved(m_cursorPos);
}

QRect AACTextField::textRect() const
{
    return QRect(m_leftPadding,
                 m_topPadding,
                 width() - m_leftPadding - m_rightPadding,
                 height() - m_topPadding - m_bottomPadding);
}

// ------------------------
// Grapheme / layout helpers
// ------------------------

int AACTextField::clampPos(int pos) const
{
    return qBound(0, pos, m_text.size());
}

int AACTextField::graphemeLeft(int pos) const
{
    if (m_text.isEmpty())
        return 0;

    QTextBoundaryFinder bf(QTextBoundaryFinder::Grapheme, m_text);
    bf.setPosition(clampPos(pos));
    bf.toPreviousBoundary();
    int p = bf.position();
    return qMax(0, p);
}

int AACTextField::graphemeRight(int pos) const
{
    if (m_text.isEmpty())
        return 0;

    QTextBoundaryFinder bf(QTextBoundaryFinder::Grapheme, m_text);
    bf.setPosition(clampPos(pos));
    bf.toNextBoundary();
    int p = bf.position();
    return qMin(m_text.size(), p);
}

int AACTextField::wordBoundaryLeft(int pos) const
{
    if (m_text.isEmpty())
        return 0;

    QTextBoundaryFinder bf(QTextBoundaryFinder::Word, m_text);
    bf.setPosition(clampPos(pos));
    bf.toPreviousBoundary();
    int p = bf.position();
    return qMax(0, p);
}

int AACTextField::wordBoundaryRight(int pos) const
{
    if (m_text.isEmpty())
        return 0;

    QTextBoundaryFinder bf(QTextBoundaryFinder::Word, m_text);
    bf.setPosition(clampPos(pos));
    bf.toNextBoundary();
    int p = bf.position();
    return qMin(m_text.size(), p);
}

QTextLayout AACTextField::makeLayout() const
{
    QTextLayout layout(m_text, font());
    layout.beginLayout();
    QTextLine line = layout.createLine();
    layout.endLayout();

    QRect r = textRect();
    line.setPosition(QPointF(r.left(), r.top() + (r.height() - line.height()) / 2.0));
    return layout;
}

QRect AACTextField::cursorRect(int pos) const
{
    int clamped = clampPos(pos);

    QRect r = textRect();
    if (m_text.isEmpty()) {
        return QRect(r.left(), r.top(), 1, r.height());
    }

    QTextLayout layout = makeLayout();
    const QList<QTextLine> lines = layout.lines();
    if (lines.isEmpty())
        return QRect(r.left(), r.top(), 1, r.height());

    const QTextLine &line = lines.first();
    qreal x = line.cursorToX(clamped);
    qreal y = line.y();
    qreal h = line.height();

    return QRect(int(x), int(y), 1, int(h));
}

// ------------------------
// Selection
// ------------------------

int AACTextField::selectionStart() const
{
    return m_selStart;
}

int AACTextField::selectionEnd() const
{
    return m_selEnd;
}

void AACTextField::setSelection(int start, int end)
{
    int s = clampPos(start);
    int e = clampPos(end);
    if (s > e)
        std::swap(s, e);

    m_selStart = s;
    m_selEnd   = e;

    update();
}

void AACTextField::clearSelection()
{
    m_selStart = -1;
    m_selEnd   = -1;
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
// Selection extension (grapheme / word)
// ------------------------

void AACTextField::extendSelectionLeft()
{
    if (m_cursorPos == 0)
        return;

    int newPos = graphemeLeft(m_cursorPos);

    if (m_selStart < 0) {
        // Start selection including the current grapheme
        m_selStart = newPos;
        m_selEnd   = m_cursorPos;
    } else {
        m_selStart = newPos;
    }

    m_cursorPos = newPos;
    update();
    emit cursorMoved(m_cursorPos);
}

void AACTextField::extendSelectionRight()
{
    if (m_cursorPos >= m_text.size())
        return;

    int newPos = graphemeRight(m_cursorPos);

    if (m_selStart < 0) {
        m_selStart = m_cursorPos;
        m_selEnd   = newPos;
    } else {
        m_selEnd = newPos;
    }

    m_cursorPos = newPos;
    update();
    emit cursorMoved(m_cursorPos);
}

void AACTextField::extendSelectionWordLeft()
{
    int newPos = wordBoundaryLeft(m_cursorPos);

    if (m_selStart < 0) {
        m_selStart = newPos;
        m_selEnd   = m_cursorPos;
    } else {
        m_selStart = newPos;
    }

    m_cursorPos = newPos;
    update();
    emit cursorMoved(m_cursorPos);
}

void AACTextField::extendSelectionWordRight()
{
    int newPos = wordBoundaryRight(m_cursorPos);

    if (m_selStart < 0) {
        m_selStart = m_cursorPos;
        m_selEnd   = newPos;
    } else {
        m_selEnd = newPos;
    }

    m_cursorPos = newPos;
    update();
    emit cursorMoved(m_cursorPos);
}

// ------------------------
// Cursor movement (grapheme / word)
// ------------------------

void AACTextField::moveCursorLeft()
{
    if (m_cursorPos > 0) {
        m_cursorPos = graphemeLeft(m_cursorPos);
        clearSelection();
        m_cursorVisible = true;
        update();
        emit cursorMoved(m_cursorPos);
    }
}

void AACTextField::moveCursorRight()
{
    if (m_cursorPos < m_text.size()) {
        m_cursorPos = graphemeRight(m_cursorPos);
        clearSelection();
        m_cursorVisible = true;
        update();
        emit cursorMoved(m_cursorPos);
    }
}

void AACTextField::moveCursorWordLeft()
{
    int newPos = wordBoundaryLeft(m_cursorPos);
    setCursorPosition(newPos);
}

void AACTextField::moveCursorWordRight()
{
    int newPos = wordBoundaryRight(m_cursorPos);
    setCursorPosition(newPos);
}

// ------------------------
// Blinking
// ------------------------

void AACTextField::onBlinkTimeout()
{
    m_cursorVisible = !m_cursorVisible;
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

    QRect r = textRect();

    // Background
    p.setBrush(QColor("#ffffff"));
    p.setPen(QColor("#cccccc"));
    p.drawRoundedRect(r.adjusted(-1, -1, 1, 1), 4, 4);

// Semantic background highlight (optional)
if (!m_semanticTag.isEmpty()) {
    QColor bg = semanticColor(m_semanticTag).lighter(150);
    p.fillRect(r.adjusted(1,1,-1,-1), bg);
}

    // Layout for text, selection, cursor (RTL/LTR aware)
    QTextLayout layout = makeLayout();
    const QList<QTextLine> lines = layout.lines();
    if (lines.isEmpty())
        return;

    const QTextLine &line = lines.first();

    // Selection highlight
    if (m_selStart >= 0 && m_selEnd > m_selStart) {
        int s = clampPos(m_selStart);
        int e = clampPos(m_selEnd);

        qreal x1 = line.cursorToX(s);
        qreal x2 = line.cursorToX(e);
        qreal left = qMin(x1, x2);
        qreal width = qAbs(x2 - x1);

        QRect selRect(int(left),
                      int(line.y()),
                      int(width),
                      int(line.height()));

        p.setBrush(QColor(0, 120, 215, 60)); // soft blue
        p.setPen(Qt::NoPen);
        p.drawRect(selRect);
    }

QColor textColor("#000000");

if (!m_semanticTag.isEmpty()) {
    textColor = semanticColor(m_semanticTag).darker(120);
}

    // Text
    p.setPen(textColor);
    layout.draw(&p, QPointF(0, 0));

    // Cursor
    if (m_cursorVisible) {
        QRect c = cursorRect(m_cursorPos);
        p.setPen(QColor("#0078d7"));
        p.drawLine(c.left(), c.top(), c.left(), c.bottom());
    }
}

void AACTextField::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    update();
}
void AACTextField::undo()
{
    if (undoStack.isEmpty())
        return;

    redoStack.push(m_text);
    m_text = undoStack.pop();
    m_cursorPos = clampPos(m_text.size());
    clearSelection();
    update();
    emit textChanged(m_text);
}

void AACTextField::redo()
{
    if (redoStack.isEmpty())
        return;

    undoStack.push(m_text);
    m_text = redoStack.pop();
    m_cursorPos = clampPos(m_text.size());
    clearSelection();
    update();
    emit textChanged(m_text);
}
