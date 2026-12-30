#include "QRScannerScreen.h"
#include "AACCodeCamera.h"
#include "AACFocusManager.h"
#include "AACFramework.h"
#include "AACKeyButton.h"
#include "AACPagedArea.h"

#include <QLabel>
#include <QTimer>
#include <QVBoxLayout>

static constexpr int kKeyHeight = 140;       // as big as the connection hub's
static constexpr int kSpacing = 16;
static constexpr int kSmallestPicture = 120;
static constexpr int kSameCodeMs = 10000;

QRScannerScreen::QRScannerScreen(AACAccessibilityManager* aac, QWidget* parent)
    : AACScreenBase(aac, parent)
{
    setScreenTitle(tr("Scan QR Code"));

    // What does not fit is on the next screenful, so the keys stay big on every display
    QVBoxLayout* column = AACPagedArea::fill(this, aac);
    column->setSpacing(kSpacing);

    m_camera = new AACCodeCamera(this);
    m_camera->setAccessibleName(tr("Camera picture"));
    column->addWidget(m_camera);

    m_status = new QLabel(this);
    m_status->setProperty("aacBlockTitle", true);
    m_status->setAlignment(Qt::AlignCenter);
    m_status->setWordWrap(true);
    column->addWidget(m_status);

    m_scanBtn = new AACKeyButton(tr("Scan again"), aac, this);
    m_scanBtn->setAccessibleDescription(tr("Codes are read by themselves. This starts the camera again."));
    connect(m_scanBtn, &AACKeyButton::keyActivated, this, &QRScannerScreen::scanAgain);

    m_otherBtn = new AACKeyButton(tr("Other camera"), aac, this);
    m_otherBtn->setAccessibleDescription(tr("Uses the next camera on this device."));
    connect(m_otherBtn, &AACKeyButton::keyActivated, this, &QRScannerScreen::useOtherCamera);

    // Back is last, as on every screen
    m_backBtn = new AACKeyButton(tr("Back"), aac, this);
    connect(m_backBtn, &AACKeyButton::keyActivated, this, &QRScannerScreen::goBack);

    for (AACKeyButton* key : {m_scanBtn, m_otherBtn, m_backBtn}) {
        key->setMinimumHeight(kKeyHeight);
        key->setDeepWell(true);
        column->addWidget(key);
    }
    m_otherBtn->hide();
    column->addStretch();

    connect(m_camera, &AACCodeCamera::started, this, [this]() {
        tell(QStringLiteral("●"), tr("Camera on. Hold a TeamTalk QR code in front of it."));
    });
    connect(m_camera, &AACCodeCamera::camerasChanged, this, &QRScannerScreen::showOtherCamera);
    connect(m_camera, &AACCodeCamera::read, this, [this](const QString& text) {
        if (text == m_wrongCode && m_sinceWrong.elapsed() < kSameCodeMs) {
            m_sinceWrong.start(); // still the same one
            return;
        }
        m_lastCode = text;
        emit qrPayloadDetected(text); // opens ConnectScreen, or calls notForTeamTalk()
    });
    connect(m_camera, &AACCodeCamera::hinted, this, [this](AACCodeCamera::Hint hint) {
        switch (hint) {
        case AACCodeCamera::Hint::MoveCloser:
            tell(QStringLiteral("●"), tr("There is a code. Move it closer to the camera."));
            break;
        case AACCodeCamera::Hint::HoldStill:
            tell(QStringLiteral("●"), tr("There is a code. Hold it still."));
            break;
        case AACCodeCamera::Hint::Dark:
            tell(QStringLiteral("!"), tr("The picture is very dark. The camera may be covered, or it needs more light."));
            break;
        }
    });
    connect(m_camera, &AACCodeCamera::failed, this, [this](AACCodeCamera::Problem problem) {
        switch (problem) {
        case AACCodeCamera::Problem::NoCamera:
            tell(QStringLiteral("!"), tr("No camera was found. Connect one, then press Scan again."));
            break;
        case AACCodeCamera::Problem::NotAllowed:
            tell(QStringLiteral("!"), tr("TeamTalk is not allowed to use the camera. "
                                         "Allow it in the settings of this device, then press Scan again."));
            break;
        case AACCodeCamera::Problem::NoPicture:
            tell(QStringLiteral("!"), tr("The camera gives no picture. Another program may be using it, or "
                                         "TeamTalk may not be allowed to. Then press Scan again."));
            break;
        }
    });
}

void QRScannerScreen::showEvent(QShowEvent* event)
{
    AACScreenBase::showEvent(event);
    m_wrongCode.clear();
    QTimer::singleShot(0, this, [this]() { // after AACFocus has arrived
        if (isVisible() && !m_camera->isOn())
            startCamera();
    });
}

void QRScannerScreen::hideEvent(QHideEvent* event)
{
    m_camera->stop(); // also when the window is minimized
    AACScreenBase::hideEvent(event);
}

void QRScannerScreen::resizeEvent(QResizeEvent* event)
{
    AACScreenBase::resizeEvent(event);
    placePicture();
}

void QRScannerScreen::startCamera()
{
    m_status->setText(tr("Starting the camera"));
    m_camera->start();
    showOtherCamera();
}

void QRScannerScreen::scanAgain()
{
    if (!isVisible())
        return;
    m_wrongCode.clear();
    m_camera->stop();
    startCamera();
}

void QRScannerScreen::useOtherCamera()
{
    m_wrongCode.clear();
    m_status->setText(tr("Starting the camera"));
    m_camera->useNext();
    const QString name = m_camera->cameraName();
    if (!name.isEmpty() && m_aac && m_aac->speechEngine())
        m_aac->speechEngine()->speakNotification(name);
}

void QRScannerScreen::showOtherCamera()
{
    const bool more = m_camera->cameras() > 1;
    if (more != m_otherBtn->isHidden())
        return;
    AACFocusManager* focus = m_aac ? m_aac->focusManager() : nullptr;
    const bool wasThere = focus && focus->current() == m_otherBtn;
    m_otherBtn->setVisible(more);
    placePicture();
    if (!focus || !isVisible())
        return;
    focus->controlsChanged();
    if (!more && wasThere)
        focus->focusOn(m_scanBtn);
}

void QRScannerScreen::notForTeamTalk()
{
    m_wrongCode = m_lastCode;
    m_sinceWrong.start();
    tell(QStringLiteral("!"), tr("That code is not for TeamTalk. Still looking."));
}

void QRScannerScreen::tell(const QString& symbol, const QString& words)
{
    m_status->setText(symbol + QLatin1Char(' ') + words);
    m_status->setAccessibleName(words);
    placePicture();
    if (m_aac && m_aac->speechEngine())
        m_aac->speechEngine()->speakNotification(words);
}

// The keys never get smaller for the picture. It gets the room they leave, up to a third of the screen.
void QRScannerScreen::placePicture()
{
    int used = kSpacing * 5 + qMax(m_status->heightForWidth(qMax(1, width() - 2 * kSpacing)),
                                   m_status->sizeHint().height());
    for (const AACKeyButton* key : {m_scanBtn, m_otherBtn, m_backBtn})
        if (!key->isHidden())
            used += kKeyHeight;
    const int tall = qMax(kSmallestPicture, qMin(height() - used, height() / 3));
    if (m_camera->minimumHeight() != tall || m_camera->maximumHeight() != tall)
        m_camera->setFixedHeight(tall);
}

QString QRScannerScreen::contextualHelp() const
{
    return tr("QR Scanner. "
              "Hold a TeamTalk QR code in front of the camera. It is read by itself, and then you can connect. "
              "The camera is only on while this screen is open, and no pictures are kept. "
              "Press F5 to start the camera again. "
              "Press Escape to go back. "
              "Press F1 for AAC Settings. "
              "Press F2 for Speech Settings. "
              "Press F3 for App Settings. "
              "Press Shift F12 for help.");
}
