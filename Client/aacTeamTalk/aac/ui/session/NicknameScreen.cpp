#include "NicknameScreen.h"
#include "AACKeyButton.h"
#include "AACTextField.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>

NicknameScreen::NicknameScreen(AACAccessibilityManager* aac, QWidget* parent)
    : AACScreenBase(aac, parent)
{
    auto* main = new QVBoxLayout(this);
    auto* label = new QLabel(tr("Nickname"), this);
    main->addWidget(label);

    m_edit = new AACTextField(aac, this);
    m_edit->setAccessibleName(label->text());
    main->addWidget(m_edit);

    auto* row = new QHBoxLayout();
    m_okBtn = new AACKeyButton(tr("Continue"), aac, this);
    m_cancelBtn = new AACKeyButton(tr("Cancel"), aac, this);
    row->addWidget(m_okBtn);
    row->addWidget(m_cancelBtn);
    main->addLayout(row);

    auto finish = [this]() {
        emit nicknameChosen(m_edit->text());
    };
    connect(m_okBtn, &AACKeyButton::keyActivated, this, finish);
    connect(m_edit, &AACTextField::enterPressed, this, finish);
    connect(m_cancelBtn, &AACKeyButton::keyActivated, this, [this]() {
        emit cancelled();
    });

    setLayout(main);
}
QString NicknameScreen::contextualHelp() const
{
    return tr("Nickname. "
               "Type your nickname and press Enter. "
               "Press Escape to go back.");
}

