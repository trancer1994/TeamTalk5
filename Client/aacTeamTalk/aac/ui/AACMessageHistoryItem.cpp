#include "AACMessageHistoryItem.h"
#include "AACPredictionEngine.h"

#include <QBoxLayout>
#include <QLabel>
#include <QLocale>

// Only the time for a message from today
static QString timeOf(const QDateTime& when)
{
    if (when.date() == QDate::currentDate())
        return QLocale().toString(when.time(), QLocale::ShortFormat);
    return QLocale().toString(when, QLocale::ShortFormat);
}

AACMessageHistoryItem::AACMessageHistoryItem(const AACMessageHistoryEvent& ev,
                                             AACAccessibilityManager* aac,
                                             QWidget* parent)
    : QWidget(parent)
    , m_event(ev)
{
    setProperty("aacRow", true); // see AACFocusManager
    setFocusPolicy(Qt::NoFocus);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 8);
    root->setSpacing(4);

    auto* words = new QWidget(this);
    words->setProperty("aacTogether", true); // see AACPagedArea
    auto* wordsLayout = new QVBoxLayout(words);
    wordsLayout->setContentsMargins(0, 0, 0, 0);
    wordsLayout->setSpacing(root->spacing());
    root->addWidget(words);

    // Labels never show what somebody wrote as formatting
    const auto newLabel = [words](const QString& text) {
        auto* label = new QLabel(words);
        label->setTextFormat(Qt::PlainText);
        label->setText(text);
        label->setWordWrap(true);
        label->setFocusPolicy(Qt::NoFocus);
        return label;
    };

    // --- Who and when ---
    // Joined with +, because a name or a message can have a %1 of its own
    const QString who = ev.msg.fromUsername;
    const QString when = timeOf(ev.msg.timestamp);
    m_infoLabel = newLabel(who.isEmpty() ? when : who + QStringLiteral(", ") + when);

    // --- The message ---
    m_messageKey = new AACKeyButton(ev.msg.text, aac, words);
    m_messageKey->setBreaksLongWords(true);
    m_messageKey->setAccessibleName((who.isEmpty() ? QString() : who + QStringLiteral(": "))
                                    + ev.msg.text + QStringLiteral(". ") + when);
    m_messageKey->setAccessibleDescription(tr("Says who wrote this message, and then the message."));
    m_messageRow = new QHBoxLayout;
    m_messageRow->setSpacing(root->spacing());
    m_messageRow->addWidget(m_infoLabel, 1);
    m_messageRow->addWidget(m_messageKey, 3); // messages are long
    wordsLayout->addLayout(m_messageRow);

    // --- Semantic tag ---
    if (const QString means = AACPredictionEngine::meaningInWords(ev.msg.semanticTag); !means.isEmpty()) {
        //: %1 is a kind of message, such as "greeting"
        m_semanticLabel = newLabel(tr("Meaning: %1").arg(means));
        wordsLayout->addWidget(m_semanticLabel);
    }

    // --- Keys ---
    m_replayBtn = new AACKeyButton(tr("Replay"), aac, this);
    m_speakBtn  = new AACKeyButton(tr("Speak"), aac, this);
    m_copyBtn   = new AACKeyButton(tr("Copy"), aac, this);
    m_deleteBtn = new AACKeyButton(tr("Delete"), aac, this);

    m_replayBtn->setAccessibleDescription(tr("Says who wrote this message, and then the message. Only you hear it."));
    m_speakBtn->setAccessibleDescription(tr("Speaks only the words of this message. Only you hear it."));
    m_copyBtn->setAccessibleDescription(tr("Copies this message to the clipboard."));
    m_deleteBtn->setAccessibleDescription(tr("Deletes this message from the history."));

    // Two and two, so a narrow display has two beside each other before it has one
    const auto addKeys = [this](QWidget* first, QWidget* second, QWidget* owner) {
        auto* row = new QHBoxLayout(owner);
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(8);
        row->addWidget(first, 1);
        row->addWidget(second, 1);
        m_keyRows << row;
    };
    auto* hear = new QWidget(this);
    auto* change = new QWidget(this);
    auto* keys = new QWidget(this);
    addKeys(m_replayBtn, m_speakBtn, hear);
    addKeys(m_copyBtn, m_deleteBtn, change);
    addKeys(hear, change, keys);
    root->addWidget(keys);

    // --- Wiring ---
    connect(m_messageKey, &AACKeyButton::keyActivated, this, [this] { emit requestReplay(m_event); });
    connect(m_replayBtn, &AACKeyButton::keyActivated, this, [this] { emit requestReplay(m_event); });
    connect(m_speakBtn, &AACKeyButton::keyActivated, this, [this] { emit requestSpeak(m_event); });
    connect(m_copyBtn, &AACKeyButton::keyActivated, this, [this] { emit requestCopy(m_event); });
    connect(m_deleteBtn, &AACKeyButton::keyActivated, this, [this] { emit requestDelete(m_event); });
}
