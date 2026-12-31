#include "AACMessageBar.h"
#include "AACFocusManager.h"
#include "AACFramework.h"
#include "AACKeyButton.h"

#include <QHBoxLayout>
#include <QLabel>

AACMessageBar::AACMessageBar(AACAccessibilityManager* aac, QWidget* parent)
    : QWidget(parent),
      m_aac(aac)
{
setFocusPolicy(Qt::NoFocus);

    // The symbols have the whole width, with the keys below them
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);

    m_label = new QLabel(this);
    m_label->setWordWrap(true);
    m_label->setMinimumHeight(40);
    layout->addWidget(m_label);

    auto* backspaceBtn = new AACKeyButton(tr("⌫"), aac, this);
    auto* addBtn       = new AACKeyButton(tr("Add to message"), aac, this);
    auto* clearBtn     = new AACKeyButton(tr("Clear"), aac, this);

    m_keyRow = new QBoxLayout(QBoxLayout::LeftToRight);
    m_keyRow->setSpacing(8);
    m_keyRow->addWidget(backspaceBtn, 1);
    m_keyRow->addWidget(addBtn, 1);
    m_keyRow->addWidget(clearBtn, 1);
    layout->addLayout(m_keyRow);

    m_addKey = addBtn;
    backspaceBtn->setAccessibleName(tr("Delete last symbol"));
    clearBtn->setAccessibleDescription(tr("Deletes the symbols that are waiting here."));

    connect(backspaceBtn, &AACKeyButton::keyActivated, this, [this]() {
        const QString last = m_tokens.isEmpty() ? QString() : m_tokens.last();
        backspace();
        if (m_aac && m_aac->focusManager())
            m_aac->focusManager()->announceDeleted(last);
    });

    connect(clearBtn, &AACKeyButton::keyActivated, this, [this]() {
        clearMessage();
        if (m_aac && m_aac->focusManager())
            m_aac->focusManager()->announce(tr("Symbols cleared"));
    });

    connect(addBtn, &AACKeyButton::keyActivated,
            this, &AACMessageBar::addToMessage);

    m_hideTimer.setSingleShot(true);
    m_hideTimer.setInterval(1000);
    connect(&m_hideTimer, &QTimer::timeout, this, &AACMessageBar::hideWhenSafe);
    if (m_aac)
        connect(m_aac, &AACAccessibilityManager::modesChanged, this, &AACMessageBar::showOrHide);
    setVisible(false); // until there is a symbol in it
}

void AACMessageBar::setInUse(bool inUse)
{
    m_inUse = inUse;
    showOrHide();
}

void AACMessageBar::appendSymbol(const QString& label)
{
    m_tokens.append(label);
    showSymbols();
}

void AACMessageBar::clearMessage()
{
    m_tokens.clear();
    showSymbols();
}

void AACMessageBar::backspace()
{
    if (m_tokens.isEmpty())
        return;
    m_tokens.removeLast();
    showSymbols();
}

// The symbols move into the message, so pressing again cannot add them twice
void AACMessageBar::addToMessage()
{
    const QString text = takeSymbols();
    if (!text.isEmpty())
        emit symbolMessageReady(text);
}

QString AACMessageBar::takeSymbols()
{
    const QString text = m_tokens.join(" ");
    clearMessage();
    return text;
}

bool AACMessageBar::canCollect() const
{
    return m_inUse && !(m_aac && m_aac->modes().ultraMinimal);
}

void AACMessageBar::showSymbols()
{
    const QString text = m_tokens.join(" ");
    m_label->setText(text);
    // AACFocus does not go to the symbols themselves, so the key says which ones it adds
    //: %1 is the words that a key puts into the message
    m_addKey->setAccessibleDescription(text.isEmpty() ? QString() : tr("Adds: %1").arg(text));
    showOrHide();
    emit symbolsChanged();
}

void AACMessageBar::showOrHide()
{
    const bool wanted = canCollect();
    if (!wanted && !m_tokens.isEmpty()) {
        addToMessage(); // nothing waits where it can't be seen
        return;
    }
    if (wanted && m_tokens.isEmpty() && !isHidden()) {
        // The keys below move up when this goes, so a second press or a
        // resting pointer must not press Send by mistake
        if (!m_hideTimer.isActive())
            m_hideTimer.start();
        return;
    }
    m_hideTimer.stop();
    const bool show = wanted && !m_tokens.isEmpty();
    if (show == !isHidden())
        return;
    putOnScreen(show);
}

void AACMessageBar::hideWhenSafe()
{
    if (m_aac && m_aac->modes().dwell && underMouse()) {
        m_hideTimer.start(); // somebody is still pointing or looking here
        return;
    }
    putOnScreen(false);
}

void AACMessageBar::putOnScreen(bool show)
{
    AACFocusManager* focus = m_aac ? m_aac->focusManager() : nullptr;
    const bool hadFocus = focus && focus->current() && isAncestorOf(focus->current());
    setVisible(show);
    if (hadFocus)
        emit focusNeedsPlace();
    else if (focus)
        focus->controlsChanged();
}
