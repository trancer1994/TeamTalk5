#include "AACSlider.h"
#include "AACElementRegistry.h"
#include "AACFocusManager.h"
#include "AACFramework.h"
#include "AACInputController.h"
#include "AACKeyButton.h"
#include "AACFramework.h"

#include <QEnterEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QStyle>
#include <QStyleOptionSlider>
#include <QTimer>

static const int LARGE_HANDLE = 44;

AACSlider::AACSlider(Qt::Orientation ori,
                     AACAccessibilityManager* aac,
                     QWidget* parent)
    : QSlider(ori, parent)
    , m_aac(aac)
{
    setFocusPolicy(Qt::NoFocus);
    keepValue();
    connect(this, &QSlider::valueChanged, this, [this]() {
        keepValue();
        // Afterwards, so that a slider for the voice is heard in the voice it has just made
        if (AACFocusManager::hasFocus(this))
            QTimer::singleShot(0, this, &AACSlider::sayValue);
    });
}

void AACSlider::choose()
{
    if (m_aac)
        emit m_aac->changeValueRequested(this);
}

// In words, because some voices leave out a minus sign
void AACSlider::keepValue()
{
    //: A number below zero, such as "minus 5"
    setProperty("aacValue", value() < 0 ? tr("minus %1").arg(-value()) : QString::number(value()));
}

// Only when the person changes it here, not when a preset or another screen does
void AACSlider::sayValue()
{
    if (m_aac && m_aac->speechEngine() && m_aac->registry() && AACFocusManager::hasFocus(this))
        m_aac->speechEngine()->speakValue(property("aacValue").toString(), m_aac->registry()->nameOf(this));
}

void AACSlider::enterEvent(QEnterEvent* event)
{
    QSlider::enterEvent(event);

    emit hovered(this);

    if (!m_aac)
        return;

    // --- Dwell activation ---
    // This comes first, because it moves AACFocus here and that gives the name to say
    const bool wasHere = AACFocusManager::hasFocus(this);
    if (m_aac->modes().dwell &&
        m_aac->modes().curatedStripDwell)
    {
        m_aac->inputController()->startDwellOn(this);
    }
    const bool arrived = !wasHere && AACFocusManager::hasFocus(this);

    // --- AAC metadata speech ---
    // In help mode, moving AACFocus here has already said the help
    if (m_aac->registry() && !(arrived && m_aac->modes().helpMode)) {
        auto md = m_aac->registry()->metadata(this);
        if (!md.helpText.isEmpty() &&
            m_aac->speechEngine() &&
            !m_aac->modes().fatigueMode)
        {
            m_aac->speechEngine()->speakHelp(md.helpText, arrived);
        }
    }
}

void AACSlider::slideTo(int x)
{
    setValue(QStyle::sliderValueFromPosition(minimum(), maximum(), x - LARGE_HANDLE / 2, width() - LARGE_HANDLE,
                                             layoutDirection() == Qt::RightToLeft));
}

void AACSlider::mousePressEvent(QMouseEvent* event)
{
    if (!drawsItself()) {
        QSlider::mousePressEvent(event);
        return;
    }
    if (event->button() != Qt::LeftButton)
        return;
    setSliderDown(true);
    slideTo(event->position().toPoint().x());
}

void AACSlider::mouseMoveEvent(QMouseEvent* event)
{
    if (!drawsItself())
        QSlider::mouseMoveEvent(event);
    else if (isSliderDown())
        slideTo(event->position().toPoint().x());
}

void AACSlider::mouseReleaseEvent(QMouseEvent* event)
{
    if (!drawsItself())
        QSlider::mouseReleaseEvent(event);
    else if (event->button() == Qt::LeftButton)
        setSliderDown(false);
}

// Some systems put the handle at the top of a tall slider, on top of the highlight.
// This puts it in the middle, and the mouse and touch find it there too.
void AACSlider::initStyleOption(QStyleOptionSlider* option) const
{
    QSlider::initStyleOption(option);
    if (orientation() != Qt::Horizontal || tickPosition() != NoTicks || (m_aac && m_aac->highContrastEnabled()))
        return; // aac-highcontrast.qss places it in high contrast
    const int thick = style()->pixelMetric(QStyle::PM_SliderThickness, option, this);
    if (thick > 0 && height() > thick)
        option->rect = QRect(0, (height() - thick) / 2, width(), thick);
}

void AACSlider::paintEvent(QPaintEvent* event)
{
    // Under the handle, so that it is never hidden at either end
    const bool highContrast = m_aac && m_aac->highContrastEnabled();
    if (m_highlighted && !highContrast) {
        QPainter p(this);
        AACKeyButton::drawHighlight(p, rect());
    }

    if (drawsItself()) {
        // The text colour always stands out, in high contrast too
        const QColor colour = palette().color(isEnabled() ? QPalette::Active : QPalette::Disabled, QPalette::WindowText);
        QColor track = colour;
        track.setAlpha(110);
        const int left = QStyle::sliderPositionFromValue(minimum(), maximum(), value(), width() - LARGE_HANDLE,
                                                         layoutDirection() == Qt::RightToLeft);
        const int middle = height() / 2;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(Qt::NoPen);
        p.setBrush(track);
        p.drawRoundedRect(LARGE_HANDLE / 2, middle - 6, width() - LARGE_HANDLE, 12, 6, 6);
        p.setBrush(colour);
        p.drawEllipse(left, middle - LARGE_HANDLE / 2, LARGE_HANDLE, LARGE_HANDLE);
    } else {
        QSlider::paintEvent(event);
    }

    if (!m_highlighted || !highContrast)
        return;

    // --- Scanning highlight ring ---
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    QRect r = rect().adjusted(2, 2, -2, -2);

    p.save();
    QPen pen(QColor(255, 193, 7)); // amber
    pen.setWidth(3);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(r, 6, 6);
    p.restore();
}
