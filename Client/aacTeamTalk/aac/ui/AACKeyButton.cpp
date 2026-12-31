#include "AACKeyButton.h"
#include "AACFocusManager.h"
#include "AACFramework.h"
#include "AACEarconRouter.h"
#include "AACElementRegistry.h"
#include "AACInputController.h"

#include <QTextBoundaryFinder>
#include <QPointer>
#include <QMetaMethod>
#include <QApplication>
#include <QAccessible>
#include <QPainter>
#include <QStyle>
#include <QStyleOptionButton>
#include <QElapsedTimer>
#include <QMouseEvent>
#include <QEnterEvent>

AACKeyButton::AACKeyButton(const QString& text,
                           AACAccessibilityManager* aac,
                           QWidget* parent)
    : QWidget(parent)
    , m_aac(aac)
    , m_text(text)
    , m_pressEarcon(AACEvent::Click)
{
    setFocusPolicy(Qt::NoFocus);
    setAttribute(Qt::WA_Hover); // for ":hover" in stylesheets
    setSizePolicy(QSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed, QSizePolicy::PushButton));

    // --- Long‑press timer ---
    m_longPressTimer = new QTimer(this);
    m_longPressTimer->setSingleShot(true);
    connect(m_longPressTimer, &QTimer::timeout, this, [this]() {
        if (!m_held || !m_down)
            return;
        QPointer<AACKeyButton> self(this);
        m_isLongPressActive = true;
        if (m_deepWell)
            onDeepWellTriggered();
        emit longPressed();
        // A pop-up has taken over, so this button won't see the release
        if (self && QApplication::activePopupWidget())
            cancelHold();
    });

    // --- Double press timer ---
    m_doubleTimer = new QTimer(this);
    m_doubleTimer->setSingleShot(true);
    connect(m_doubleTimer, &QTimer::timeout, this, [this]() { activate(); });

    // --- Dwell progress subscription ---
    if (m_aac) {
        connect(m_aac->inputController(),
                &AACInputController::dwellProgressChanged,
                this,
                [this](QWidget* target, float p) {
                    if (target == this)
                        setDwellProgress(p);
                });
    }
}

void AACKeyButton::setText(const QString& text)
{
    if (m_text == text)
        return;
    m_text = text;
    updateGeometry();
    update();

    QAccessibleEvent event(this, QAccessible::NameChanged);
    QAccessible::updateAccessibility(&event);
}

// What the style and aac-highcontrast.qss need to know to draw this
void AACKeyButton::fillLook(QStyleOptionButton* look) const
{
    look->initFrom(this);
    look->state |= m_down ? QStyle::State_Sunken : QStyle::State_Raised;
    if (property("aacOn").toBool())
        look->state |= QStyle::State_On;
    look->text = shownWords();
    look->text.replace('&', "&&"); // Qt would hide a single one, and a key can be "&"
}

QSize AACKeyButton::sizeFor(const QString& text) const
{
    ensurePolished();
    QStyleOptionButton look;
    fillLook(&look);
    look.text = text;
    look.text.replace('&', "&&");
    const QSize words = fontMetrics().size(Qt::TextShowMnemonic, text.isEmpty() ? QString("XXXX") : look.text);
    return style()->sizeFromContents(QStyle::CT_PushButton, &look, words, this);
}

QSize AACKeyButton::sizeHint() const
{
    return sizeFor(longestWords());
}

QSize AACKeyButton::minimumSizeHint() const
{
    if (m_wordWrap && m_breakLongWords)
        return QSize(sizeFor(QStringLiteral("MMMM")).width(), sizeHint().height());
    // With no room at all, every word gets a line of its own
    return m_wordWrap ? QSize(sizeFor(wrapWords(longestWords(), fontMetrics(), 0)).width(), sizeHint().height()) : sizeHint();
}

void AACKeyButton::setWordWrap(bool on)
{
    if (on == m_wordWrap)
        return;
    m_wordWrap = on;
    QSizePolicy policy = sizePolicy();
    policy.setHorizontalPolicy(on ? QSizePolicy::Preferred : QSizePolicy::Minimum);
    policy.setVerticalPolicy(on ? QSizePolicy::Minimum : QSizePolicy::Fixed);
    policy.setHeightForWidth(on);
    setSizePolicy(policy);
    updateGeometry();
}

int AACKeyButton::roomForWords(int width) const
{
    // What the borders and padding take up, measured on something wide
    const QString wide(40, 'M');
    return width - (sizeFor(wide).width() - fontMetrics().horizontalAdvance(wide));
}

int AACKeyButton::heightForWidth(int width) const
{
    return m_wordWrap ? sizeFor(wrapped(longestWords(), roomForWords(width))).height() : -1;
}

QString AACKeyButton::wrapWords(const QString& text, const QFontMetrics& font, int width)
{
    QString out, line;
    const QStringList words = text.split(' ');
    for (const QString& word : words) {
        const QString longer = line.isEmpty() ? word : line + ' ' + word;
        if (line.isEmpty() || font.horizontalAdvance(longer) <= width) {
            line = longer;
        } else {
            out += line + '\n';
            line = word;
        }
    }
    return out + line;
}

QString AACKeyButton::wrapped(const QString& text, int room) const
{
    const QFontMetrics font = fontMetrics();
    if (!m_breakLongWords)
        return wrapWords(text, font, room);

    QStringList out;
    const QStringList lines = text.split('\n');
    for (const QString& line : lines) {
        QStringList words = line.split(' ');
        for (int i = 0; i < words.size(); ++i) {
            const QString word = words.at(i);
            if (font.horizontalAdvance(word) <= room)
                continue;
            // As much as fits, never cutting a letter or emoji made of several characters
            QTextBoundaryFinder ends(QTextBoundaryFinder::Grapheme, word);
            qsizetype fits = 0;
            for (qsizetype end = ends.toNextBoundary(); end > 0; end = ends.toNextBoundary()) {
                if (fits > 0 && font.horizontalAdvance(word.left(end)) > room)
                    break;
                fits = end;
            }
            if (fits > 0 && fits < word.size()) {
                words[i] = word.left(fits);
                words.insert(i + 1, word.mid(fits));
            }
        }
        out << wrapWords(words.join(' '), font, room);
    }
    return out.join('\n');
}

void AACKeyButton::setDown(bool down)
{
    if (m_down == down)
        return;
    m_down = down;
    update();
    if (!down)
        emit released();
}

void AACKeyButton::setHighlighted(bool on)
{
    m_highlighted = on;
    update();
}

void AACKeyButton::setHighContrast(bool on)
{
    setProperty("aacHighContrast", on); // the prediction strip sets this too
    update();
}

void AACKeyButton::setDeepWell(bool enabled)
{
    m_deepWell = enabled;
    setProperty("aacDeepWell", enabled);
}
void AACKeyButton::setDwellProgress(float p)
{
    m_dwellProgress = qBound(0.0f, p, 1.0f);
    update();
}
void AACKeyButton::enterEvent(QEnterEvent* event)
{
    QWidget::enterEvent(event);

    emit hovered(this);

    // --- Dwell activation (existing) ---
    // This comes first, because it moves AACFocus here and that gives the name to say
    const bool wasHere = AACFocusManager::hasFocus(this);
    if (m_aac &&
        m_aac->modes().dwell &&
        m_aac->modes().curatedStripDwell)
    {
        m_aac->inputController()->startDwellOn(this);
    }
    const bool arrived = !wasHere && AACFocusManager::hasFocus(this);

    // --- AAC metadata speech (new) ---
    // In help mode, moving AACFocus here has already said the help
    if (m_aac && m_aac->registry() && !(arrived && m_aac->modes().helpMode)) {
        auto md = m_aac->registry()->metadata(this);

        if (!md.helpText.isEmpty() &&
            m_aac->speechEngine() &&
            !m_aac->modes().fatigueMode)
        {
            m_aac->speechEngine()->speakHelp(md.helpText, arrived);
        }
    }
}
// Time since any button was last pressed, for fatigue mode
static QElapsedTimer s_lastPress;

bool AACKeyButton::tooSoon() const
{
    // Buttons with a double press merge quick presses themselves
    if (isSignalConnected(QMetaMethod::fromSignal(&AACKeyButton::doubleActivated)))
        return false;
    return m_aac && m_aac->modes().fatigueMode && s_lastPress.isValid() && s_lastPress.elapsed() < 600;
}

bool AACKeyButton::hasLongPress() const
{
    return isSignalConnected(QMetaMethod::fromSignal(&AACKeyButton::longPressed));
}

void AACKeyButton::beginPress()
{
    if (m_aac && m_aac->earcons())
        m_aac->earcons()->click(m_pressEarcon); // silent in fatigue mode

    m_isLongPressActive = false;
    m_held = true;
    if (hasLongPress())
        m_longPressTimer->start(m_deepWell ? 650 : 500);
}

bool AACKeyButton::finishPress()
{
    const bool wasLong = m_isLongPressActive;
    m_longPressTimer->stop();
    m_isLongPressActive = false;
    m_held = false;
    m_byPointer = false;
    return wasLong;
}

void AACKeyButton::choose()
{
    if (!isEnabled() || tooSoon())
        return;
    cancelHold();
    beginPress();
    finishPress();
    handleChosen();
}

void AACKeyButton::startHold()
{
    if (!isEnabled() || m_held || tooSoon())
        return;
    setDown(true);
    beginPress();
}

void AACKeyButton::endHold()
{
    if (!m_held)
        return;
    // The long press has done its job, so letting go is not a press as well
    const bool wasLong = finishPress();
    QPointer<AACKeyButton> self(this);
    setDown(false);
    if (self && !wasLong && isEnabled())
        handleChosen();
}

void AACKeyButton::cancelHold()
{
    if (!m_held)
        return;
    finishPress();
    setDown(false);
}

void AACKeyButton::hideEvent(QHideEvent* e)
{
    cancelHold();
    QWidget::hideEvent(e);
}

void AACKeyButton::changeEvent(QEvent* e)
{
    if (e->type() == QEvent::EnabledChange && !isEnabled())
        cancelHold();
    else if (e->type() == QEvent::FontChange || e->type() == QEvent::StyleChange)
        updateGeometry();
    QWidget::changeEvent(e);
}

bool AACKeyButton::event(QEvent* e)
{
    if (e->type() == QEvent::Polish && !qApp->styleSheet().isEmpty())
        AACLayoutEngine::keepOwnSize(this);

    // A button that is turned off keeps its presses, so nothing behind it gets them
    if (!isEnabled()) {
        switch (e->type()) {
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonRelease:
        case QEvent::MouseButtonDblClick:
        case QEvent::MouseMove:
            return true;
        default:
            break;
        }
    }
    return QWidget::event(e);
}

// Every kind of press ends here, once
void AACKeyButton::handleChosen()
{
    s_lastPress.start();

    if (!isSignalConnected(QMetaMethod::fromSignal(&AACKeyButton::doubleActivated))) {
        activate();
    } else if (m_doubleTimer->isActive()) {
        m_doubleTimer->stop();
        emit doubleActivated();
    } else {
        // With Touch hold delay, a finger needs that much longer for the second press
        const bool touched = m_aac && m_aac->inputController() && m_aac->inputController()->touchedJustNow();
        m_doubleTimer->start(QApplication::doubleClickInterval() + (touched ? m_aac->modes().touchHoldDelayMs : 0));
    }
}

void AACKeyButton::activate()
{
    const QString keyText = text();
    if (m_deepWell) {
        if (m_aac && m_aac->feedbackEngine())
            m_aac->feedbackEngine()->playDeepWellHaptic(m_aac->modes().fatigueMode);
        emit deepWellActivated(keyText);
    }
    onActivated();
    emit keyActivated(keyText);
}

void AACKeyButton::mousePressEvent(QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton) {
        e->ignore();
        return;
    }
    e->accept();
    if (m_held || tooSoon())
        return;
    setDown(true);
    beginPress();
    m_byPointer = true;
}

// Sliding off lets go, and sliding back on carries on
void AACKeyButton::mouseMoveEvent(QMouseEvent* e)
{
    if (!m_byPointer) {
        e->ignore();
        return;
    }
    setDown(rect().contains(e->position().toPoint()));
}

void AACKeyButton::mouseReleaseEvent(QMouseEvent* e)
{
    if (e->button() != Qt::LeftButton) {
        e->ignore();
        return;
    }
    e->accept();
    if (!m_byPointer)
        return;
    if (rect().contains(e->position().toPoint()))
        endHold();
    else
        cancelHold();
}

// Too little room above and below the words for the usual highlight
static bool isShort(const QRect& control)
{
    return control.height() < 40;
}

void AACKeyButton::paintWords(QPainter& p, const QStyleOptionButton& look)
{
    QStyleOptionButton words = look;
    words.rect = style()->subElementRect(QStyle::SE_PushButtonContents, &look, this);

    // A word that is still too wide on a line of its own is drawn a little smaller, never cut off
    const int needed = fontMetrics().size(Qt::TextShowMnemonic, look.text).width();
    // Clear of the highlight on both sides, which is wider beside the red
    int room = look.rect.width() - 2 * (isShort(look.rect) ? 4 : m_deepWell ? 9 : 7);
    if (m_aac && m_aac->highContrastEnabled() && needed > words.rect.width()) {
        // The stylesheet cuts off what is in the empty space beside the words, so a long word
        // gets that space too, up to the border. That is 5 pixels wide with AACFocus.
        words.rect.setLeft(look.rect.left() + 5);
        words.rect.setRight(look.rect.right() - 5);
        room = words.rect.width();
    }
    p.save();
    if (needed > room && room > 0) {
        const QPointF middle = QRectF(words.rect).center();
        p.translate(middle);
        p.scale(qreal(room) / needed, qreal(room) / needed);
        p.translate(-middle);
    }
    // The style cuts off what is outside this, and the Windows 11 one takes 6 pixels off each side
    // of it first. So it is always wider than the words, which stay in the middle.
    const int more = (needed - words.rect.width()) / 2 + 12;
    if (more > 0)
        words.rect.adjust(-more, 0, more, 0);
    style()->drawControl(QStyle::CE_PushButtonLabel, &words, &p, this);
    p.restore();
}

void AACKeyButton::drawHighlight(QPainter& p, const QRect& control, int amber)
{
    int edge = 2; // on each side of the amber
    if (isShort(control)) { // thinner, so it never covers the words
        edge = 1;
        amber = 2;
    }
    const int in = (amber + 2 * edge + 1) / 2;
    const QRect ring = control.adjusted(in, in, -in, -in);
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(34, 34, 34), amber + 2 * edge));
    p.drawRoundedRect(ring, 6, 6);
    p.setPen(QPen(QColor(255, 193, 7), amber));
    p.drawRoundedRect(ring, 6, 6);
    p.restore();
}

void AACKeyButton::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    QStyleOptionButton look;
    fillLook(&look);
    if (m_wordWrap)
        look.text = wrapped(shownWords(), roomForWords(width())).replace('&', "&&");
    style()->drawControl(QStyle::CE_PushButtonBevel, &look, &p, this);
    paintWords(p, look);

    p.setRenderHint(QPainter::Antialiasing, true);

    // aac-highcontrast.qss leaves 4 pixels above and below a key, then draws its border.
    // The rings follow that border.
    const bool highContrast = m_aac && m_aac->highContrastEnabled();
    const QRect r = highContrast ? rect().adjusted(2, 6, -2, -6) : rect().adjusted(2, 2, -2, -2);

    // High contrast is dark already, so only the normal look needs the dark edge
    const bool darkEdge = m_highlighted && !highContrast;
    const int amber = highContrast || m_deepWell ? 5 : 3; // wider beside the red
    // Everything else drawn inside the key keeps clear of the highlight
    const int clear = !darkEdge ? 0 : isShort(rect()) ? 1 : amber + 1;
    const QRect inside = r.adjusted(clear, clear, -clear, -clear);

    // --- 1. Scanning highlight (amber) ---
    if (darkEdge) {
        drawHighlight(p, rect(), amber);
    } else if (m_highlighted) {
        p.save();
        QPen pen(QColor(255, 193, 7)); // amber
        pen.setWidth(amber);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r, 6, 6);
        p.restore();
    }

// --- 2. Semantic highlight (role‑based) ---
if (m_semanticHighlighted) {
    p.save();

    int inset = m_highlighted && !darkEdge ? 6 : 3;

    QPen pen(m_semanticColor);   // ⭐ use stored colour
    pen.setWidth(3);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    p.drawRoundedRect(inside.adjusted(inset, inset, -inset, -inset), 6, 6);
    p.restore();
}
// --- Semantic pulse (urgent items) ---
if (m_semanticPulse) {
    p.save();

    // Pulse is a thick inner ring
    int inset = m_highlighted && !darkEdge ? 9 : 6;

    QPen pen(QColor(255, 0, 0)); // red pulse
    pen.setWidth(4);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    p.drawRoundedRect(inside.adjusted(inset, inset, -inset, -inset), 6, 6);
    p.restore();
}
    // --- 3. Dwell progress arc ---
    if (m_dwellProgress > 0.0f &&
        m_aac &&
        m_aac->modes().dwell &&
        m_aac->modes().curatedStripDwell)
    {
        p.save();
        QPen pen(QColor(0, 120, 215)); // blue
        pen.setWidth(3);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);

        const int startAngle = 90 * 16;
        const int spanAngle  = -static_cast<int>(360 * 16 * m_dwellProgress);
        QRect arcRect = inside.adjusted(3, 3, -3, -3);
        p.drawArc(arcRect, startAngle, spanAngle);
        p.restore();
    }

    // --- 4. Deep‑well accent (red) ---
    if (m_deepWell) {
        p.save();
        QPen pen(QColor(200, 50, 50)); // subtle red accent
        pen.setWidth(4);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        const int inset = highContrast ? 5 : darkEdge ? 4 : 1; // never over the AACFocus ring
        p.drawRoundedRect(inside.adjusted(inset, inset, -inset, -inset), 6, 6);
        p.restore();
    }
}
