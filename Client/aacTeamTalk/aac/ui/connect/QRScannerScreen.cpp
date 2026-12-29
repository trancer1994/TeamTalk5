#include "QRScannerScreen.h"
#include "AACFramework.h"
#include "AACKeyButton.h"
#include "AACPagedArea.h"

#include <QVBoxLayout>
#include <QLabel>

QRScannerScreen::QRScannerScreen(AACAccessibilityManager* aac, QWidget* parent)
    : AACScreenBase(aac, parent)
{
    setScreenTitle(tr("Scan QR Code"));

    // What does not fit is on the next screenful, so the keys stay big on every display
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* area = new AACPagedArea(aac, this);
    outer->addWidget(area);
    area->column()->setSpacing(16);

    // Camera preview placeholder
    m_previewLabel = new QLabel(tr("Camera preview would appear here"), this);
    m_previewLabel->setAlignment(Qt::AlignCenter);
    m_previewLabel->setWordWrap(true);
    m_previewLabel->setStyleSheet("background: #222; color: #ccc; padding: 16px;");
    area->column()->addWidget(m_previewLabel);

    // Scan (placeholder)
    m_scanBtn = new AACKeyButton(tr("Scan now"), aac, this);
    connect(m_scanBtn, &AACKeyButton::keyActivated,
            this, &QRScannerScreen::onFakeScan);

    // Back is last, as on every screen
    m_backBtn = new AACKeyButton(tr("Back"), aac, this);
    connect(m_backBtn, &AACKeyButton::keyActivated,
            this, &QRScannerScreen::goBack);

    for (AACKeyButton* key : {m_scanBtn, m_backBtn}) {
        key->setMinimumHeight(140); // as big as the connection hub's
        key->setDeepWell(true);
        area->column()->addWidget(key);
    }
    area->column()->addStretch();
}

void QRScannerScreen::onFakeScan()
{
    // Placeholder: simulate a QR payload
    QString payload = tr("teamtalk://join?host=example.com&tcp=10333&udp=10333");

    if (m_aac && m_aac->speechEngine())
        m_aac->speechEngine()->speakNotification(tr("QR code detected"));

    emit qrPayloadDetected(payload);
}

QString QRScannerScreen::contextualHelp() const
{
    return tr("QR Scanner. "
              "Point the camera at a TeamTalk QR code. "
              "Press Scan Now to capture it. "
              "Press F5 to scan the QR code. "
              "Press Escape to go back. "
              "Press F1 for AAC Settings. "
              "Press F2 for Speech Settings. "
              "Press F3 for App Settings. "
              "Press Shift F12 for help.");
}
