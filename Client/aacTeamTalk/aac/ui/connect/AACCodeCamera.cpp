#include "AACCodeCamera.h"

#include <QCamera>
#include <QCameraDevice>
#include <QCoreApplication>
#include <QMediaCaptureSession>
#include <QMediaDevices>
#include <QPainter>
#include <QVideoFrame>
#include <QVideoSink>
#if QT_CONFIG(permissions)
#include <QPermissions>
#endif

#include <ZXing/ReadBarcode.h>

#include <algorithm>
#include <exception>

static constexpr int kLookMs = 150;        // about 6 times a second is enough
static constexpr int kNoPictureMs = 10000; // some cameras take a few seconds
static constexpr int kHintMs = 6000;
static constexpr int kUnreadable = 5;
static constexpr int kDark = 20;

AACCodeCamera::AACCodeCamera(QWidget* parent)
    : QWidget(parent)
{
    m_reader.setMaxThreadCount(1);
    m_noPicture.setSingleShot(true);
    m_noPicture.setInterval(kNoPictureMs);
    connect(&m_noPicture, &QTimer::timeout, this, [this]() { fail(Problem::NoPicture); });
}

AACCodeCamera::~AACCodeCamera()
{
    closeCamera();
    m_reader.waitForDone();
}

void AACCodeCamera::start()
{
    if (m_on)
        return;
    m_on = true;
    const int run = ++m_run;

    // Not before it is needed, because looking for cameras takes time
    if (!m_devices) {
        m_devices = new QMediaDevices(this);
        connect(m_devices, &QMediaDevices::videoInputsChanged, this, [this]() {
            const auto inputs = QMediaDevices::videoInputs();
            if (m_camera && std::none_of(inputs.cbegin(), inputs.cend(), [this](const QCameraDevice& device) {
                    return device.id() == m_camera->cameraDevice().id();
                }))
                fail(Problem::NoCamera); // it was unplugged
            emit camerasChanged();
        });
    }

#if QT_CONFIG(permissions)
    const QCameraPermission permission;
    switch (qApp->checkPermission(permission)) {
    case Qt::PermissionStatus::Undetermined:
        qApp->requestPermission(permission, this, [this, run](const QPermission& answer) {
            if (!m_on || run != m_run)
                return; // they left while the system was asking
            if (answer.status() == Qt::PermissionStatus::Granted)
                openCamera();
            else
                fail(Problem::NotAllowed);
        });
        return;
    case Qt::PermissionStatus::Denied:
        fail(Problem::NotAllowed);
        return;
    case Qt::PermissionStatus::Granted:
        break;
    }
#else
    Q_UNUSED(run);
#endif
    openCamera();
}

void AACCodeCamera::stop()
{
    m_on = false;
    ++m_run;
    closeCamera();
}

void AACCodeCamera::openCamera()
{
    const auto inputs = QMediaDevices::videoInputs();
    if (inputs.isEmpty()) {
        fail(Problem::NoCamera);
        return;
    }

    // The one they chose, or else the one on the back of a phone, or else the usual one
    QCameraDevice device;
    for (const QCameraDevice& input : inputs)
        if (!m_cameraId.isEmpty() && input.id() == m_cameraId)
            device = input;
    for (const QCameraDevice& input : inputs)
        if (device.isNull() && input.position() == QCameraDevice::BackFace)
            device = input;
    if (device.isNull())
        device = QMediaDevices::defaultVideoInput();
    if (device.isNull())
        device = inputs.first();
    m_cameraId = device.id();
    // As in a mirror, or it is hard to move a code to the right place
    m_mirrored = device.position() != QCameraDevice::BackFace;

    m_gotPicture = false;
    m_unreadable = 0;
    m_dark = 0;
    m_sinceLook.invalidate();
    m_sinceHint.start();

    m_session = new QMediaCaptureSession(this);
    m_sink = new QVideoSink(this);
    m_camera = new QCamera(device, this);
    connect(m_sink, &QVideoSink::videoFrameChanged, this, &AACCodeCamera::take);
    // Queued, because it can say so while it is still being started
    connect(m_camera, &QCamera::errorOccurred, this, [this, run = m_run](QCamera::Error error) {
        if (m_on && run == m_run && error != QCamera::NoError)
            fail(Problem::NoPicture);
    }, Qt::QueuedConnection);
    m_session->setVideoSink(m_sink);
    m_session->setCamera(m_camera);
    m_noPicture.start();
    m_camera->start();
}

void AACCodeCamera::closeCamera()
{
    m_noPicture.stop();
    if (m_camera) {
        m_sink->disconnect(this);
        m_camera->disconnect(this);
        m_camera->stop();
        m_session->setCamera(nullptr);
        m_session->setVideoSink(nullptr);
        m_camera->deleteLater();
        m_sink->deleteLater();
        m_session->deleteLater();
        m_camera = nullptr;
        m_sink = nullptr;
        m_session = nullptr;
    }
    m_picture = QImage();
    update();
}

void AACCodeCamera::fail(Problem problem)
{
    if (!m_on)
        return;
    stop();
    emit failed(problem);
}

int AACCodeCamera::cameras() const
{
    return m_devices ? int(QMediaDevices::videoInputs().size()) : 0;
}

void AACCodeCamera::useNext()
{
    const auto inputs = QMediaDevices::videoInputs();
    if (inputs.isEmpty())
        return;
    qsizetype next = 0;
    for (qsizetype i = 0; i < inputs.size(); ++i)
        if (inputs.at(i).id() == m_cameraId)
            next = (i + 1) % inputs.size();
    m_cameraId = inputs.at(next).id();
    stop();
    start();
}

QString AACCodeCamera::cameraName() const
{
    const auto inputs = QMediaDevices::videoInputs();
    for (const QCameraDevice& input : inputs)
        if (input.id() == m_cameraId)
            return input.description();
    return QString();
}

void AACCodeCamera::take(const QVideoFrame& frame)
{
    if (!m_on || !frame.isValid())
        return;
    if (!m_gotPicture) {
        m_gotPicture = true;
        m_noPicture.stop();
        emit started();
        if (!m_on)
            return;
    }
    if (m_looking || (m_sinceLook.isValid() && m_sinceLook.elapsed() < kLookMs))
        return;
    m_looking = true;
    m_sinceLook.start();
    m_reader.start([this, frame, run = m_run, size = this->size() * devicePixelRatio(), mirrored = m_mirrored]() {
        const Look look = lookAt(frame, size, mirrored);
        // ~AACCodeCamera waits for this, so it is still here
        QMetaObject::invokeMethod(this, [this, look, run]() {
            m_looking = false;
            if (m_on && run == m_run)
                use(look);
        }, Qt::QueuedConnection);
    });
}

// Not on the main thread
AACCodeCamera::Look AACCodeCamera::lookAt(const QVideoFrame& frame, const QSize& size, bool mirrored)
{
    Look look;
    const QImage image = frame.toImage();
    if (image.isNull())
        return look;
    if (!size.isEmpty()) {
        look.picture = image.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        if (mirrored)
            look.picture = look.picture.flipped(Qt::Horizontal);
    }

    const QImage grey = image.convertToFormat(QImage::Format_Grayscale8);
    if (grey.isNull())
        return look;
    qint64 light = 0;
    int points = 0;
    for (int y = 0; y < grey.height(); y += 16) {
        const uchar* line = grey.constScanLine(y);
        for (int x = 0; x < grey.width(); x += 16, ++points)
            light += line[x];
    }
    look.dark = points > 0 && light / points < 12;

    try {
        const ZXing::ImageView view(grey.constBits(), int(grey.sizeInBytes()), grey.width(), grey.height(),
                                    ZXing::ImageFormat::Lum, int(grey.bytesPerLine()));
        const auto options = ZXing::ReaderOptions()
                                 .setFormats(ZXing::BarcodeFormat::QRCode)
                                 .setTextMode(ZXing::TextMode::Plain)
                                 .setMaxNumberOfSymbols(4)
                                 .setReturnErrors(true);
        const auto codes = ZXing::ReadBarcodes(view, options);
        for (const auto& code : codes) {
            if (code.isValid()) {
                look.text = QString::fromStdString(code.text());
                if (!look.text.isEmpty())
                    return look;
                continue;
            }
            look.unreadable = true;
            const auto& corners = code.position();
            const auto [left, right] = std::minmax({corners[0].x, corners[1].x, corners[2].x, corners[3].x});
            const auto [top, bottom] = std::minmax({corners[0].y, corners[1].y, corners[2].y, corners[3].y});
            look.tiny = std::max(right - left, bottom - top) < std::min(grey.width(), grey.height()) / 4;
        }
    } catch (const std::exception&) {
        // Nothing was read. The next picture is only a moment away.
    }
    return look;
}

void AACCodeCamera::use(const Look& look)
{
    m_picture = look.picture;
    update();
    if (!look.text.isEmpty()) {
        m_unreadable = 0;
        emit read(look.text);
        return;
    }

    // Only when it lasts, because one bad picture says nothing
    m_unreadable = look.unreadable ? m_unreadable + 1 : 0;
    m_dark = look.dark ? m_dark + 1 : 0;
    if (m_unreadable >= kUnreadable)
        hint(look.tiny ? Hint::MoveCloser : Hint::HoldStill);
    else if (m_dark >= kDark)
        hint(Hint::Dark);
}

void AACCodeCamera::hint(Hint hint)
{
    if (m_sinceHint.elapsed() < kHintMs)
        return;
    m_sinceHint.start();
    m_unreadable = 0;
    m_dark = 0;
    emit hinted(hint);
}

void AACCodeCamera::paintEvent(QPaintEvent*)
{
    if (m_picture.isNull())
        return;
    QPainter painter(this);
    const QSize shown = m_picture.size().scaled(size(), Qt::KeepAspectRatio);
    painter.drawImage(QRect(QPoint((width() - shown.width()) / 2, (height() - shown.height()) / 2), shown), m_picture);
}
