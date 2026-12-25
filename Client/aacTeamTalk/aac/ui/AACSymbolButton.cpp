#include "AACSymbolButton.h"
#include <QStyle>
#include "AACInputController.h"
#include "AACFramework.h"
#include <QVBoxLayout>
#include <QLabel>
#include <QIcon>

AACSymbolButton::AACSymbolButton(const QString& label,
                                 const QString& iconPath,
                                 AACAccessibilityManager* aac,
                                 QWidget* parent)
    : QPushButton(parent)
    , m_aac(aac)
    , m_label(label)
    , m_iconPath(iconPath)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setMinimumSize(100, 100);

    setIcon(QIcon(iconPath));
    setIconSize(QSize(64, 64));
    setText(label);
    setToolButtonStyle(Qt::ToolButtonTextUnderIcon);

    connect(this, &QPushButton::clicked,
            this, &AACSymbolButton::handleClick);
}

void AACSymbolButton::handleClick()
{
    emit symbolActivated(m_label);

    if (m_aac) {
        m_aac->inputController()->insertText(m_label + " ");
        m_aac->speechEngine()->speak(m_label);
    }
}
void AACSymbolButton::setHighlighted(bool on)
{
    const bool hc = property("aacHighContrast").toBool();

    // ⭐ 1. Dwell state overrides everything
    if (property("aacDwellActive").toBool()) {
setStyleSheet(
    "AACSymbolButton { "
    "  background-color: #f0f6ff; "
    "  border-radius: 12px; "
    "} "
);
        return;
    }

    // ⭐ 2. Highlight state
    if (on) {
        if (hc) {
            // High contrast highlight
            setStyleSheet(
                "AACSymbolButton { "
                "  border: 3px solid yellow; "
                "  background-color: black; "
                "  color: yellow; "
                "  border-radius: 12px; "
                "} "
            );
        } else {
            // Normal highlight
            setStyleSheet(
                "AACSymbolButton { "
                "  border: 3px solid #4a90e2; "
                "  background-color: #e8f2ff; "
                "  border-radius: 12px; "
                "} "
            );
        }
    }

    // ⭐ 3. Not highlighted
    else {
        if (hc) {
            // High contrast normal state
            setStyleSheet(
                "AACSymbolButton { "
                "  border: 1px solid yellow; "
                "  background-color: black; "
                "  color: yellow; "
                "  border-radius: 12px; "
                "} "
            );
        } else {
            // Normal state
            setStyleSheet(
                "AACSymbolButton { "
                "  border: 1px solid #ccc; "
                "  background-color: white; "
                "  border-radius: 12px; "
                "} "
            );
        }
    }
}
void AACSymbolButton::startDwell()
{
    // Visual dwell indicator (simple version)
    setProperty("aacDwellActive", true);
    style()->unpolish(this);
    style()->polish(this);

    m_dwellProgress = 0.0f;
    update();
}

void AACSymbolButton::cancelDwell()
{
    setProperty("aacDwellActive", false);
    style()->unpolish(this);
    style()->polish(this);

    m_dwellProgress = 0.0f;
    update();
}

void AACSymbolButton::completeDwell()
{
    cancelDwell();
    handleClick();   // same as keyboard dwell → triggers activation
}
void AACSymbolButton::updateDwellProgress(float p)
{
    m_dwellProgress = p;
    update();   // triggers paintEvent()
}
void AACSymbolButton::paintEvent(QPaintEvent* e)
{
    QPushButton::paintEvent(e);

if (!property("aacDwellActive").toBool())
    return;

    if (m_dwellProgress <= 0.0f || m_dwellProgress >= 1.0f)
        return;

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    QRectF rect = QRectF(4, 4, width() - 8, height() - 8);

    QPen pen(QColor("#4a90e2"));
    pen.setWidth(4);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);

    int startAngle = 90 * 16; // Qt uses 1/16 degree units
    int spanAngle = -int(360 * 16 * m_dwellProgress);

    painter.drawArc(rect, startAngle, spanAngle);
}
