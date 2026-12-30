#include "ChannelPasswordScreen.h"
#include "AACKeyButton.h"
#include "AACPagedArea.h"
#include "AACPasswordToggle.h"
#include "AACTextField.h"
#include <QVBoxLayout>
#include <QLabel>

ChannelPasswordScreen::ChannelPasswordScreen(AACAccessibilityManager* aac, QWidget* parent)
    : AACScreenBase(aac, parent)
{
    // What does not fit is on the next screenful, so the keys stay big on every display
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* area = new AACPagedArea(aac, this);
    outer->addWidget(area);

    auto* label = new QLabel(tr("Channel password"), this);
    label->setWordWrap(true);
    area->column()->addWidget(label);

    m_edit = new AACTextField(aac, this);
    m_edit->setAccessibleName(label->text());
    m_edit->setHidesText(true);
    // First, so they find it before they type
    area->column()->insertWidget(0, new AACPasswordToggle(m_edit, aac, this));
    area->column()->addWidget(m_edit);

    m_joinBtn = new AACKeyButton(tr("Join"), aac, this);
    m_cancelBtn = new AACKeyButton(tr("Cancel"), aac, this);
    for (AACKeyButton* key : {m_joinBtn, m_cancelBtn}) {
        key->setMinimumHeight(140); // as big as the connection hub's
        key->setDeepWell(true);
    }
    area->addRow({m_joinBtn, m_cancelBtn});
    area->column()->addStretch();

    auto finish = [this]() {
        // Empty for the next try, because a wrong password can't be read back
        const QString password = m_edit->text();
        m_edit->setText(QString());
        emit passwordEntered(m_channelId, password);
    };
    connect(m_joinBtn, &AACKeyButton::keyActivated, this, finish);
    connect(m_edit, &AACTextField::enterPressed, this, finish);
    connect(m_cancelBtn, &AACKeyButton::keyActivated, this, &ChannelPasswordScreen::goBack);
}

bool ChannelPasswordScreen::goBack()
{
    m_edit->setText(QString()); // never left behind for somebody else
    emit backRequested();
    return true;
}

void ChannelPasswordScreen::setChannel(const QString& id)
{
    m_channelId = id;
    m_edit->setText(QString());
}

QString ChannelPasswordScreen::contextualHelp() const
{
    return tr("Channel password. "
               "Type the password and press Enter. "
               "Press Escape to go back.");
}