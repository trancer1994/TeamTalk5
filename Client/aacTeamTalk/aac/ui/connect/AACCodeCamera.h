#pragma once

#include <QElapsedTimer>
#include <QImage>
#include <QThreadPool>
#include <QTimer>
#include <QWidget>

class QCamera;
class QMediaCaptureSession;
class QMediaDevices;
class QVideoFrame;
class QVideoSink;

// Shows what the camera sees, and reads QR codes in it by itself.
// The camera is only on between start() and stop(). No picture is kept, saved or sent.
class AACCodeCamera : public QWidget
{
    Q_OBJECT
public:
    enum class Problem {
        NoCamera,
        NotAllowed,
        NoPicture // another program may be using it, or the system does not let this one
    };
    // For people who cannot see the picture
    enum class Hint {
        MoveCloser, // a code is there, but it is small
        HoldStill,  // a code is there, but it cannot be read yet
        Dark        // the camera may be covered
    };

    explicit AACCodeCamera(QWidget* parent = nullptr);
    ~AACCodeCamera() override;

    void start();
    void stop();
    bool isOn() const { return m_on; }

    int cameras() const;
    void useNext();
    QString cameraName() const;

signals:
    void started();
    void read(const QString& text);
    void hinted(AACCodeCamera::Hint hint);
    void failed(AACCodeCamera::Problem problem);
    void camerasChanged();

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    struct Look {
        QString text;
        bool unreadable = false; // there is a code, but it could not be read
        bool tiny = false; // not "small", which windows.h uses
        bool dark = false;
        QImage picture;
    };
    static Look lookAt(const QVideoFrame& frame, const QSize& size, bool mirrored);

    void openCamera();
    void closeCamera();
    void fail(Problem problem);
    void take(const QVideoFrame& frame);
    void use(const Look& look);
    void hint(Hint hint);

    QMediaDevices* m_devices = nullptr;
    QMediaCaptureSession* m_session = nullptr;
    QVideoSink* m_sink = nullptr;
    QCamera* m_camera = nullptr;
    QByteArray m_cameraId; // the one that is used. Empty: the best one
    bool m_mirrored = false;

    bool m_on = false;
    int m_run = 0;         // so that a picture from before stop() is not used after it
    bool m_looking = false;
    bool m_gotPicture = false;
    QTimer m_noPicture;
    QElapsedTimer m_sinceLook;
    QElapsedTimer m_sinceHint;
    int m_unreadable = 0;  // how many times in a row
    int m_dark = 0;
    QImage m_picture;
    QThreadPool m_reader;  // one at a time, and never in the way of the person
};
