#include "ConnectingScreen.h"
#include "AACKeyButton.h"

#include <QVBoxLayout>
#include <QLabel>

ConnectingScreen::ConnectingScreen(AACAccessibilityManager* aac, QWidget* parent)
    : AACScreenBase(aac, parent)
{
    setScreenTitle(tr("Connecting"));

    auto* layout = new QVBoxLayout(this);

    auto* label = new QLabel(tr("Connecting..."), this);
    layout->addWidget(label);

    m_cancelButton = new AACKeyButton(tr("Cancel"), aac, this);
    layout->addWidget(m_cancelButton);
    registerInteractive(m_cancelButton, true);

    connect(m_cancelButton, &AACKeyButton::keyActivated,
            this, &ConnectingScreen::cancelRequested);
}
