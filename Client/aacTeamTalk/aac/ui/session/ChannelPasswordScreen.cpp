#include "ChannelPasswordScreen.h"
#include "AACKeyButton.h"
#include "AACTextField.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>

ChannelPasswordScreen::ChannelPasswordScreen(AACAccessibilityManager* aac, QWidget* parent)
    : AACScreenBase(aac, parent)
{
    auto* main = new QVBoxLayout(this);
    auto* label = new QLabel(tr("Channel password"), this);
    main->addWidget(label);

    m_edit = new AACTextField(aac, this);
    m_edit->setAccessibleName(label->text());
    m_edit->setHidesText(true);
    main->addWidget(m_edit);

    auto* row = new QHBoxLayout();
    m_joinBtn = new AACKeyButton(tr("Join"), aac, this);
    m_cancelBtn = new AACKeyButton(tr("Cancel"), aac, this);
    row->addWidget(m_joinBtn);
    row->addWidget(m_cancelBtn);
    main->addLayout(row);

    auto finish = [this]() {
        // Empty for the next try, because a wrong password can't be read back
        const QString password = m_edit->text();
        m_edit->setText(QString());
        emit passwordEntered(m_channelId, password);
    };
    connect(m_joinBtn, &AACKeyButton::keyActivated, this, finish);
    connect(m_edit, &AACTextField::enterPressed, this, finish);
    connect(m_cancelBtn, &AACKeyButton::keyActivated, this, &ChannelPasswordScreen::goBack);

    setLayout(main);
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
    return tr("ChannelPassword. "
               "Type the password and press Enter. "
               "Press Escape to go back.");
}