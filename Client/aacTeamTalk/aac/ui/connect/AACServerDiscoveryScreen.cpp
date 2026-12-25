#include "AACServerDiscoveryScreen.h"
#include "AACFramework.h"
#include <QVBoxLayout>
#include <QLabel>

AACServerDiscoveryScreen::AACServerDiscoveryScreen(AACAccessibilityManager* aac,
                                                   QWidget* parent)
    : AACScreenBase(aac, parent)
{
    setScreenTitle(tr("Find Servers"));

    auto* main = new QVBoxLayout(this);
    main->setSpacing(12);

    //
    // LAN
    //
    m_lanBtn = new AACKeyButton(tr("LAN Servers"), aac, this);
    m_lanBtn->setDeepWell(true);
    connect(m_lanBtn, &AACKeyButton::keyActivated,
            this, [this]() { emit lanRequested(); });
    main->addWidget(m_lanBtn);

    //
    // Public
    //
    m_publicBtn = new AACKeyButton(tr("Public Servers"), aac, this);
    m_publicBtn->setDeepWell(true);
    connect(m_publicBtn, &AACKeyButton::keyActivated,
            this, [this]() { emit publicServersRequested(); });
    main->addWidget(m_publicBtn);

    //
    // Recent
    //
    m_recentBtn = new AACKeyButton(tr("Recent Servers"), aac, this);
    m_recentBtn->setDeepWell(true);
    connect(m_recentBtn, &AACKeyButton::keyActivated,
            this, [this]() { emit recentServersRequested(); });
    main->addWidget(m_recentBtn);

    //
    // Join Code
    //
    m_joinCodeBtn = new AACKeyButton(tr("Join Code"), aac, this);
    m_joinCodeBtn->setDeepWell(true);
    connect(m_joinCodeBtn, &AACKeyButton::keyActivated,
            this, [this]() { emit joinCodeRequested(); });
    main->addWidget(m_joinCodeBtn);

    //
    // QR Scan
    //
    m_qrBtn = new AACKeyButton(tr("Scan QR Code"), aac, this);
    m_qrBtn->setDeepWell(true);
    connect(m_qrBtn, &AACKeyButton::keyActivated,
            this, [this]() { emit qrScanRequested(); });
    main->addWidget(m_qrBtn);

    //
    // Deep Link (NEW)
    //
    m_deepLinkBtn = new AACKeyButton(tr("Deep Link"), aac, this);
    m_deepLinkBtn->setDeepWell(true);
    connect(m_deepLinkBtn, &AACKeyButton::keyActivated,
            this, [this]() { emit deepLinkRequested(); });
    main->addWidget(m_deepLinkBtn);

    //
    // Back
    //
    m_backBtn = new AACKeyButton(tr("Back"), aac, this);
    m_backBtn->setDeepWell(true);
    connect(m_backBtn, &AACKeyButton::keyActivated,
            this, [this]() { emit backRequested(); });
    main->addWidget(m_backBtn);

    setLayout(main);
}

QString AACServerDiscoveryScreen::contextualHelp() const
{
    return tr("Server discovery. "
              "Press LAN Servers to find servers on your network. "
              "Press Public Servers to browse public servers. "
              "Press Recent Servers to view your history. "
              "Press Join Code to enter a code. "
              "Press Scan QR Code to scan a TeamTalk QR code. "
              "Press Deep Link to enter a TeamTalk link. "
              "Press Escape to go back. "
              "Press F1 for AAC Settings. "
              "Press F2 for Speech Settings. "
              "Press F3 for App Settings. "
              "Press F12 for help.");
}

void AACServerDiscoveryScreen::keyPressEvent(QKeyEvent* e)
{
    const AACModeFlags modes = m_aac->modes();
    const bool allowShortcuts = (!modes.scanning && !modes.dwell);

    if (allowShortcuts && e->key() == Qt::Key_F5) {
        emit qrScanRequested();
        return;
    }

    AACScreenBase::keyPressEvent(e);
}
