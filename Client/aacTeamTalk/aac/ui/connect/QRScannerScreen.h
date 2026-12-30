#pragma once
#include "AACScreenBase.h"

#include <QElapsedTimer>

class AACCodeCamera;
class AACKeyButton;
class QLabel;

// Reads a TeamTalk QR code by itself, so that nobody has to press at the right moment.
// The camera is only on while this screen is open.
class QRScannerScreen : public AACScreenBase
{
    Q_OBJECT
public:
    explicit QRScannerScreen(AACAccessibilityManager* aac, QWidget* parent = nullptr);
    bool goBack() override { emit backRequested(); return true; }

    // The code was read, but it has nothing to do with TeamTalk. Goes on looking.
    void notForTeamTalk();

signals:
    void qrPayloadDetected(const QString& payload);
    void backRequested();

public slots:
    // Starts the camera again. Also F5, from the main window.
    void scanAgain();

protected:
    QString contextualHelp() const override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    void startCamera();
    void useOtherCamera();
    void showOtherCamera();
    // Shows it and says it. The symbol is only shown.
    void tell(const QString& symbol, const QString& words);
    void placePicture();

    AACCodeCamera* m_camera = nullptr;
    QLabel* m_status = nullptr;
    AACKeyButton* m_scanBtn = nullptr;
    AACKeyButton* m_otherBtn = nullptr;
    AACKeyButton* m_backBtn = nullptr;

    QString m_wrongCode; // so that it is not said again while it is still in the picture
    QString m_lastCode;
    QElapsedTimer m_sinceWrong;
};
