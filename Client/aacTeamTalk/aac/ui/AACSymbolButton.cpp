#include "AACSymbolButton.h"
#include <QStyle>
#include "AACEarconRouter.h"
#include "AACInputController.h"
#include "AACFramework.h"
#include <QPainter>
#include <QStyleOptionButton>

AACSymbolButton::AACSymbolButton(const QString& label,
                                 const QString& iconPath,
                                 AACAccessibilityManager* aac,
                                 QWidget* parent)
    : AACKeyButton(label, aac, parent)
    , m_aac(aac)
    , m_label(label)
    , m_iconPath(iconPath)
    , m_icon(iconPath)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setMinimumSize(100, 100);
    setPressEarcon(AACEvent::Action); // the same as the symbols on the keyboard
}

// Every kind of press ends here, once
void AACSymbolButton::onActivated()
{
    emit symbolActivated(m_label); // the main window adds it to the message

    if (m_aac && m_aac->speechEngine())
        m_aac->speechEngine()->speak(m_label);
}
void AACSymbolButton::setHighlighted(bool on)
{
    // aac-highcontrast.qss sets every colour in high contrast
    if (m_aac && m_aac->highContrastEnabled()) {
        setStyleSheet(QString());
        return;
    }

    // The buttons are light, so the word is black in Windows dark mode too
    // ⭐ 1. Dwell state overrides everything
    if (property("aacDwellActive").toBool()) {
setStyleSheet(
    "AACSymbolButton { "
    "  background-color: #f0f6ff; "
    "  color: black; "
    "  border-radius: 12px; "
    "} "
);
        return;
    }

    // ⭐ 2. Highlight state
    if (on) {
        // Normal highlight
        setStyleSheet(
            "AACSymbolButton { "
            "  border: 3px solid #4a90e2; "
            "  background-color: #e8f2ff; "
            "  color: black; "
            "  border-radius: 12px; "
            "} "
        );
    }

    // ⭐ 3. Not highlighted
    else {
        // Normal state
        setStyleSheet(
            "AACSymbolButton { "
            "  border: 1px solid #ccc; "
            "  background-color: white; "
            "  color: black; "
            "  border-radius: 12px; "
            "} "
        );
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
    choose();   // the same press as every other key
}
void AACSymbolButton::updateDwellProgress(float p)
{
    m_dwellProgress = p;
    update();   // triggers paintEvent()
}
// The picture, with the word underneath. Without a picture the word has all the room, so it is
// bigger, up to twice the size, as long as all of it fits.
void AACSymbolButton::paintWords(QPainter& p, const QStyleOptionButton&)
{
    QRect space = rect().adjusted(8, 8, -8, -8);
    if (!m_icon.isNull()) {
        const int wordHeight = qMin(space.height() - 40,
            fontMetrics().boundingRect(space, Qt::AlignCenter | Qt::TextWordWrap, text()).height());
        const QRect above = space.adjusted(0, 0, 0, -wordHeight);
        const int side = qMin(above.width(), above.height());
        QRect picture(0, 0, side, side);
        picture.moveCenter(above.center());
        // The pictures have black lines and no background of their own
        if (m_aac && m_aac->highContrastEnabled()) {
            p.setPen(Qt::NoPen);
            p.setBrush(Qt::white);
            p.drawRoundedRect(picture, 6, 6);
            picture.adjust(3, 3, -3, -3);
        }
        m_icon.paint(&p, picture, Qt::AlignCenter,
                     isEnabled() ? QIcon::Normal : QIcon::Disabled);
        space.setTop(space.bottom() - wordHeight);
    } else {
        const int normal = QFontInfo(font()).pixelSize();
        QFont bigger = font();
        for (int size = qMin(normal * 2, 28); size > normal; --size) {
            bigger.setPixelSize(size);
            const QRect words = QFontMetrics(bigger).boundingRect(
                space, Qt::AlignCenter | Qt::TextWordWrap, text());
            if (words.width() <= space.width() && words.height() <= space.height()) {
                p.setFont(bigger);
                break;
            }
        }
    }
    p.setPen(palette().color(QPalette::ButtonText));
    p.drawText(space, Qt::AlignCenter | Qt::TextWordWrap, text());
}

void AACSymbolButton::paintEvent(QPaintEvent* e)
{
    AACKeyButton::paintEvent(e);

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
