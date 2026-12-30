#include "ConnectionHubScreen.h"
#include "AACMenuScreen.h"
#include "AACFramework.h"
#include "AACElementRegistry.h"
#include "AACPagedArea.h"
#include <QVBoxLayout>

ConnectionHubScreen::ConnectionHubScreen(AACAccessibilityManager* aac, QWidget* parent)
    : AACScreenBase(aac, parent)
{
    setScreenTitle(tr("Connection Options"));

    // What does not fit is on the next screenful, so the keys stay big on every display
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* area = new AACPagedArea(aac, this);
    outer->addWidget(area);
    area->column()->setSpacing(16);               // ⭐ breathing room

    auto add = [&](AACKeyButton* btn,
                   const QString& accessibleName,
                   const QString& accessibleDescription,
                   const QString& helpText,
                   auto signal)
    {
        btn->setAccessibleName(accessibleName);
        btn->setAccessibleDescription(accessibleDescription);
        btn->setToolTip(helpText);
        btn->setMinimumHeight(140);               // ⭐ large hit target
        btn->setDeepWell(true);

        // --- AAC metadata registry ---
        if (aac->registry()) {
            AACElementMetadata md;
            md.label      = accessibleName;
            md.helpText   = helpText;
            md.speechText = accessibleName;
            aac->registry()->setMetadata(btn, md);
        }

        connect(btn, &AACKeyButton::keyActivated, this, signal);
    };

    // 1. Reconnect (only there when there is a server to go back to)
    m_reconnectBtn = new AACKeyButton(tr("Reconnect to last server"), aac, this);
    add(m_reconnectBtn,
        tr("Reconnect to last server"),
        tr("Reconnect to the server you last connected to."),
        tr("Select this to reconnect to your previous server."),
        [this]() { emit reconnectRequested(); });

    // 2. Manual connection
    auto* manualBtn = new AACKeyButton(tr("Connect manually"), aac, this);
    add(manualBtn,
        tr("Connect manually"),
        tr("Enter a server address manually."),
        tr("Select this to type in a server address."),
        [this]() { emit connectManualRequested(); });

    // 3. LAN discovery
    auto* findBtn = new AACKeyButton(tr("Find servers on the network"), aac, this);
    add(findBtn,
        tr("Find servers on the network"),
        tr("Search for servers available on your local network."),
        tr("Select this to automatically find servers on your network."),
        [this]() { emit findServersRequested(); });

    // 4. Public servers
    auto* publicBtn = new AACKeyButton(tr("Browse public servers"), aac, this);
    add(publicBtn,
        tr("Browse public servers"),
        tr("View a list of public servers."),
        tr("Select this to browse public servers."),
        [this]() { emit publicServersRequested(); });

    // 5. Join code
    auto* joinBtn = new AACKeyButton(tr("Enter join code"), aac, this);
    add(joinBtn,
        tr("Enter join code"),
        tr("Enter a join code to connect."),
        tr("Select this to enter a join code."),
        [this]() { emit joinCodeRequested(); });

    // 6. QR scan
    auto* qrBtn = new AACKeyButton(tr("Scan QR code"), aac, this);
    add(qrBtn,
        tr("Scan QR code"),
        tr("Scan a QR code to connect."),
        tr("Select this to scan a QR code."),
        [this]() { emit qrScanRequested(); });

    // 7. Menu
    auto* menuBtn = AACMenuScreen::menuKey(this, aac);
    menuBtn->setMinimumHeight(140);               // as tall as Back
    menuBtn->setDeepWell(true);

    // 8. Back
    auto* backBtn = new AACKeyButton(tr("Back"), aac, this);
    add(backBtn,
        tr("Back"),
        tr("Go back to the previous screen."),
        tr("Select this to return to the previous screen."),
        [this]() { goBack(); });

    // Two beside each other where there is room. Back is last on every screen.
    area->addRow({m_reconnectBtn, manualBtn});
    area->addRow({findBtn, publicBtn});
    area->addRow({joinBtn, qrBtn});
    area->addRow({menuBtn, backBtn});
    area->column()->addStretch();   // ⭐ keeps layout balanced
    showReconnect();
}

bool ConnectionHubScreen::goBack()
{
    emit backRequested();
    return true;
}

void ConnectionHubScreen::showReconnect()
{
    m_reconnectBtn->setVisible(m_aac && !m_aac->lastHost().isEmpty());
}

// They may have connected to a server since this screen was made
void ConnectionHubScreen::showEvent(QShowEvent* event)
{
    showReconnect();
    AACScreenBase::showEvent(event);
}

QString ConnectionHubScreen::contextualHelp() const
{
    return tr(
        "Connection Hub. "
        "Choose how you want to connect. "
        "Reconnect to the last server, connect manually, find servers on the network, "
        "browse public servers, enter a join code, or scan a QR code. "
        "Press Escape to go back. "
        "Press F1 for AAC Settings. "
        "Press F2 for Speech Settings. "
        "Press F3 for App Settings. "
        "Press Shift F12 for help. "
        "Choose Menu for help and settings without a keyboard."
    );
}
