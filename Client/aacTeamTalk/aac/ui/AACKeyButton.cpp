#include "AACKeyButton.h"
#include "AACFramework.h"
#include "AACElementRegistry.h"
#include "AACInputController.h"

#include <QPointer>
#include <QMetaMethod>
#include <QApplication>
#include <QPainter>
#include <QElapsedTimer>
#include <QMouseEvent>
#include <QEnterEvent>

AACKeyButton::AACKeyButton(const QString& text,
                           AACAccessibilityManager* aac,
                           QWidget* parent)
    : QPushButton(text, parent)
    , m_aac(aac)
{
    setFocusPolicy(Qt::NoFocus);

    // --- Long‑press timer ---
    m_longPressTimer = new QTimer(this);
    m_longPressTimer->setSingleShot(true);
    connect(m_longPressTimer, &QTimer::timeout, this, [this]() {
        if (!m_held || !isDown())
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

    // Every kind of press ends here, once
    connect(this, &QPushButton::clicked, this, [this]() { handleChosen(); });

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

void AACKeyButton::setHighlighted(bool on)
{
    m_highlighted = on;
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
    QPushButton::enterEvent(event);

    emit hovered(this);

    // --- AAC metadata speech (new) ---
    if (m_aac && m_aac->registry()) {
        auto md = m_aac->registry()->metadata(this);

        if (!md.helpText.isEmpty() &&
            m_aac->speechEngine() &&
            !m_aac->modes().fatigueMode)
        {
            m_aac->speechEngine()->speakNotification(md.helpText);
        }
    }

    // --- Dwell activation (existing) ---
    if (m_aac &&
        m_aac->modes().dwell &&
        m_aac->modes().curatedStripDwell)
    {
        m_aac->inputController()->startDwellOn(this);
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
    // No click sound in fatigue mode
    if (m_aac && !m_aac->modes().fatigueMode && m_aac->feedbackEngine())
        m_aac->feedbackEngine()->playClick();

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
    return wasLong;
}

void AACKeyButton::choose()
{
    if (!isEnabled() || tooSoon())
        return;
    beginPress();
    finishPress();
    click();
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
    const bool wasLong = finishPress();
    setDown(false);
    if (wasLong)
        emit released();
    else
        click();
}

void AACKeyButton::cancelHold()
{
    if (!m_held)
        return;
    finishPress();
    setDown(false);
    emit released();
}

void AACKeyButton::hideEvent(QHideEvent* e)
{
    cancelHold();
    QPushButton::hideEvent(e);
}

void AACKeyButton::handleChosen()
{
    s_lastPress.start();

    if (!isSignalConnected(QMetaMethod::fromSignal(&AACKeyButton::doubleActivated))) {
        activate();
    } else if (m_doubleTimer->isActive()) {
        m_doubleTimer->stop();
        emit doubleActivated();
    } else {
        m_doubleTimer->start(QApplication::doubleClickInterval());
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
    if (e->button() == Qt::LeftButton && tooSoon()) {
        e->accept();
        return;
    }
    QPushButton::mousePressEvent(e);
    if (e->button() == Qt::LeftButton && isDown())
        beginPress();
}

void AACKeyButton::mouseReleaseEvent(QMouseEvent* e)
{
    if (e->button() == Qt::LeftButton && finishPress()) {
        // The long press has done its job, so letting go is not a press as well
        setDown(false);
        emit released();
    }
    QPushButton::mouseReleaseEvent(e);
}

void AACKeyButton::paintEvent(QPaintEvent* event)
{
    QPushButton::paintEvent(event);

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    QRect r = rect().adjusted(2, 2, -2, -2);

    // --- 1. Scanning highlight (amber) ---
    if (m_highlighted) {
        p.save();
        QPen pen(QColor(255, 193, 7)); // amber
        pen.setWidth(3);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r, 6, 6);
        p.restore();
    }

// --- 2. Semantic highlight (role‑based) ---
if (m_semanticHighlighted) {
    p.save();

    int inset = m_highlighted ? 6 : 3;

    QPen pen(m_semanticColor);   // ⭐ use stored colour
    pen.setWidth(3);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    p.drawRoundedRect(r.adjusted(inset, inset, -inset, -inset), 6, 6);
    p.restore();
}
// --- Semantic pulse (urgent items) ---
if (m_semanticPulse) {
    p.save();

    // Pulse is a thick inner ring
    int inset = m_highlighted ? 9 : 6;

    QPen pen(QColor(255, 0, 0)); // red pulse
    pen.setWidth(4);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    p.drawRoundedRect(r.adjusted(inset, inset, -inset, -inset), 6, 6);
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
        QRect arcRect = r.adjusted(3, 3, -3, -3);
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
        p.drawRoundedRect(r.adjusted(1, 1, -1, -1), 6, 6);
        p.restore();
    }
}
