#include "AACSlider.h"
#include "AACElementRegistry.h"
#include "AACFramework.h"
#include "AACInputController.h"
#include "AACFramework.h"

#include <QEnterEvent>
#include <QFocusEvent>
#include <QPainter>

AACSlider::AACSlider(Qt::Orientation ori,
                     AACAccessibilityManager* aac,
                     QWidget* parent)
    : QSlider(ori, parent)
    , m_aac(aac)
{
    setFocusPolicy(Qt::StrongFocus);
}

void AACSlider::enterEvent(QEnterEvent* event)
{
    QSlider::enterEvent(event);

    emit hovered(this);

    if (!m_aac)
        return;

    // --- AAC metadata speech ---
    if (m_aac->registry()) {
        auto md = m_aac->registry()->metadata(this);
        if (!md.helpText.isEmpty() &&
            m_aac->speechEngine() &&
            !m_aac->modes().fatigueMode)
        {
            m_aac->speechEngine()->speakNotification(md.helpText);
        }
    }

    // --- Dwell activation ---
    if (m_aac->modes().dwell &&
        m_aac->modes().curatedStripDwell)
    {
        m_aac->inputController()->startDwellOn(this);
    }
}

void AACSlider::focusInEvent(QFocusEvent* event)
{
    emit focused();
    QSlider::focusInEvent(event);
}

void AACSlider::paintEvent(QPaintEvent* event)
{
    QSlider::paintEvent(event);

    if (!m_highlighted)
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
