#include "AACMessageBar.h"
#include "AACKeyButton.h"

#include <QHBoxLayout>
#include <QLabel>

AACMessageBar::AACMessageBar(AACAccessibilityManager* aac, QWidget* parent)
    : QWidget(parent)
{
setFocusPolicy(Qt::NoFocus);

    auto* layout = new QHBoxLayout(this);

    m_label = new QLabel(this);
    m_label->setWordWrap(false);
    m_label->setMinimumHeight(40);
    layout->addWidget(m_label, 1);

    auto* backspaceBtn = new AACKeyButton(tr("⌫"), aac, this);
    auto* speakBtn     = new AACKeyButton(tr("Speak"), aac, this);
    auto* clearBtn     = new AACKeyButton(tr("Clear"), aac, this);

    layout->addWidget(backspaceBtn);
    layout->addWidget(speakBtn);
    layout->addWidget(clearBtn);

    connect(backspaceBtn, &AACKeyButton::keyActivated,
            this, &AACMessageBar::backspace);

    connect(clearBtn, &AACKeyButton::keyActivated,
            this, &AACMessageBar::clearMessage);

    connect(speakBtn, &AACKeyButton::keyActivated, this, [this]() {
        const QString text = m_tokens.join(" ");
        if (!text.isEmpty())
            emit symbolMessageReady(text);
    });

    setLayout(layout);
}

void AACMessageBar::appendSymbol(const QString& label)
{
    m_tokens.append(label);
    m_label->setText(m_tokens.join(" "));
}

void AACMessageBar::clearMessage()
{
    m_tokens.clear();
    m_label->clear();
}

void AACMessageBar::backspace()
{
    if (!m_tokens.isEmpty()) {
        m_tokens.removeLast();
        m_label->setText(m_tokens.join(" "));
    }
}
