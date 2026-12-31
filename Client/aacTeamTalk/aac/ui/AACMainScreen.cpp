#include "AACMainScreen.h"
#include "AACKeyButton.h"
#include "AACMenuScreen.h"
#include "AACFocusManager.h"
#include "AACTextField.h"
#include <QAccessible>
#include <QLabel>
#include <QTabBar>

#include "AACTextBar.h"
#include "AACMessageBar.h"
#include "AACPagedArea.h"
#include "AACPredictionEngine.h"
#include "AACPredictiveStrip.h"
#include "AACMessageHistoryViewer.h"

#include <QHBoxLayout>
#include <QRegularExpression>

AACMainScreen::AACMainScreen(AACAccessibilityManager* aac,
                             QWidget* parent)
    : AACScreenBase(aac, parent)
    , m_aac(aac)
{
setScreenTitle(tr("AAC Main Screen"));

// --- Create tab widget ---
m_tabs = new QTabWidget(this);
m_tabs->setTabPosition(QTabWidget::North);
m_tabs->setFocusPolicy(Qt::NoFocus);
m_tabs->tabBar()->setFocusPolicy(Qt::NoFocus);

// --- Compose tab container ---
QWidget* composeTab = new QWidget(this);
composeTab->setFocusPolicy(Qt::NoFocus);
auto* composeLayout = new QVBoxLayout(composeTab);
composeLayout->setContentsMargins(0, 0, 0, 0);
// What does not fit is on the next screenful, so the keys stay big on every display
m_area = new AACPagedArea(m_aac, composeTab);
composeLayout->addWidget(m_area);
m_rootLayout = m_area->column();   // ← IMPORTANT: rootLayout now belongs to composeTab

// Text bar
m_textBar = new AACTextBar(m_aac, this);
m_rootLayout->addWidget(m_textBar);
m_area->setShortSpacing(12);
m_area->arrangeRow(m_textBar->keyRow(), AACPagedArea::LongestWord);
m_textBar->field()->setAccessibleName(tr("Message composer"));
m_textBar->field()->setAccessibleDescription(tr("Type or edit your AAC message here."));

m_messageBar = new AACMessageBar(m_aac, this);
m_rootLayout->addWidget(m_messageBar);
m_area->arrangeRow(m_messageBar->keyRow());
m_messageBar->setAccessibleName(tr("Symbol message bar"));
m_messageBar->setAccessibleDescription(tr("Insert symbols or pictographic AAC items into your message."));
m_messageBar->setFocusPolicy(Qt::NoFocus);

// Predictive strip directly under text bar
m_predictiveStrip = new PredictiveStrip(this);
m_predictiveStrip->setManager(m_aac);
m_predictiveStrip->setTextBar(m_textBar);
auto* predContainer = new QWidget(this);
predContainer->setAccessibleName(tr("Prediction suggestions"));
predContainer->setAccessibleDescription(tr("Word and phrase suggestions based on what you are typing."));
predContainer->setFocusPolicy(Qt::NoFocus);
auto* predLayout = new QVBoxLayout(predContainer);
predLayout->setContentsMargins(0, 0, 0, 0);
predLayout->addWidget(m_predictiveStrip);
m_rootLayout->addWidget(predContainer);

// --- Semantic context label (static, AAC‑safe) ---
m_semanticLabel = new QLabel(this);
m_semanticLabel->setVisible(false);
m_semanticLabel->setWordWrap(true);
m_semanticLabel->setStyleSheet("padding-left: 4px;");
// The size is not in the stylesheet, so that Large targets can enlarge the words
QFont semanticFont = m_semanticLabel->font();
semanticFont.setPointSizeF(12);
m_semanticLabel->setFont(semanticFont);
m_rootLayout->addWidget(m_semanticLabel);
m_semanticLabel->setAccessibleName(tr("Semantic context"));
m_semanticLabel->setAccessibleDescription(tr("Shows the meaning category of the word under the cursor."));
m_semanticLabel->setFocusPolicy(Qt::NoFocus);

// --- Cursor-aware semantic breadcrumb ---
m_cursorSemanticLabel = new QLabel(this);
m_cursorSemanticLabel->setVisible(false);
m_cursorSemanticLabel->setWordWrap(true);
m_cursorSemanticLabel->setStyleSheet("padding-left: 4px;");
QFont cursorFont = m_cursorSemanticLabel->font();
cursorFont.setPointSizeF(10.5);
m_cursorSemanticLabel->setFont(cursorFont);
m_rootLayout->addWidget(m_cursorSemanticLabel);
m_cursorSemanticLabel->setAccessibleName(tr("Editing indicator"));
m_cursorSemanticLabel->setAccessibleDescription(tr("Shows which word you are currently editing."));
m_cursorSemanticLabel->setFocusPolicy(Qt::NoFocus);

auto* actionContainer = new QWidget(this);
actionContainer->setAccessibleName(tr("Action buttons"));
actionContainer->setAccessibleDescription(symbolGridShown()
    ? tr("Keyboard, symbols, send, speak, and history controls.")
    : tr("Keyboard, send, speak, and history controls."));
actionContainer->setFocusPolicy(Qt::NoFocus);
auto* actionLayout = new QVBoxLayout(actionContainer);
actionLayout->setContentsMargins(0, 0, 0, 0);
actionLayout->setSpacing(8);
m_rootLayout->addWidget(actionContainer);
m_rootLayout->addStretch();

// Keys that belong together stay beside each other for as long as they fit
auto newRow = [](QWidget* holder) {
    auto* row = holder ? new QBoxLayout(QBoxLayout::LeftToRight, holder) : new QBoxLayout(QBoxLayout::LeftToRight);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(8);
    return row;
};
auto* writeKeys = new QWidget(actionContainer);
auto* sendKeys = new QWidget(actionContainer);
QBoxLayout* writeRow = newRow(writeKeys);
QBoxLayout* sendRow = newRow(sendKeys);
QBoxLayout* firstRow = newRow(nullptr);
firstRow->addWidget(writeKeys, 1);
firstRow->addWidget(sendKeys, 2); // two keys
QBoxLayout* secondRow = newRow(nullptr);
actionLayout->addLayout(firstRow);
actionLayout->addLayout(secondRow);
for (QBoxLayout* row : {writeRow, sendRow, firstRow, secondRow}) // the inside ones first
    m_area->arrangeRow(row, row == firstRow ? 230 : AACPagedArea::LongestWord);

m_keyboardButton = new AACKeyButton(tr("Keyboard"), m_aac, this);
writeRow->addWidget(m_keyboardButton, 1);
m_keyboardButton->setAccessibleDescription(tr("Open the AAC keyboard."));

m_symbolsButton = new AACKeyButton(tr("Symbols"), m_aac, this);
writeRow->addWidget(m_symbolsButton, 1);
m_symbolsButton->setAccessibleDescription(tr("Open the AAC symbol grid."));

// ------------------------------------------------------------
// Typing Method Visibility (KeyboardOnly / SymbolGrid / Both)
// ------------------------------------------------------------
applyTypingMethod();

m_sendChannelBtn = new AACKeyButton(tr("Send to Channel"), m_aac, this);
sendRow->addWidget(m_sendChannelBtn, 1);
m_sendChannelBtn->setAccessibleDescription(tr("Send your AAC message to the current channel."));

m_sendPrivateBtn = new AACKeyButton(tr("Send Privately"), m_aac, this);
sendRow->addWidget(m_sendPrivateBtn, 1);
m_sendPrivateBtn->setAccessibleDescription(tr("Send your AAC message privately to a selected user."));

//: A key that says the message aloud
m_speakBtn = new AACKeyButton(tr("Speak"), m_aac, this);
secondRow->addWidget(m_speakBtn, 1);
m_speakBtn->setAccessibleDescription(tr("Speak your AAC message aloud."));

m_historyButton = new AACKeyButton(tr("History"), m_aac, this);
secondRow->addWidget(m_historyButton, 1);
m_historyButton->setAccessibleDescription(tr("Switch to the AAC message history tab."));

m_recorderButton = new AACKeyButton(tr("Recorder"), m_aac, this);
secondRow->addWidget(m_recorderButton, 1);
m_recorderButton->setAccessibleDescription(tr("Open the AAC conversation recorder."));

// Back is last on every screen
QBoxLayout* lastRow = newRow(nullptr);
actionLayout->addLayout(lastRow);
m_area->arrangeRow(lastRow);
lastRow->addWidget(makeMoreKey(), 1);
m_menuButton = AACMenuScreen::menuKey(this, m_aac);
lastRow->addWidget(m_menuButton, 1);
m_backButton = new AACKeyButton(tr("Back"), m_aac, this);
lastRow->addWidget(m_backButton, 1);
m_backButton->setAccessibleDescription(tr("Goes back to the channel, and keeps your message."));
connect(m_backButton, &AACKeyButton::keyActivated, this, &AACMainScreen::backRequested);

connect(m_keyboardButton, &AACKeyButton::keyActivated,
        this, [this]() { emit keyboardRequested(); });

connect(m_symbolsButton, &AACKeyButton::keyActivated,
        this, [this]() { emit symbolGridRequested(); });

connect(m_sendChannelBtn, &AACKeyButton::keyActivated, this, [this]() {
    onEnterPressed();
});

connect(m_sendPrivateBtn, &AACKeyButton::keyActivated, this, [this]() {
    onEnterPressed();
});

connect(m_speakBtn, &AACKeyButton::keyActivated, this, [this]() {
    speakMessage();
});
connect(m_historyButton, &AACKeyButton::keyActivated, this, [this]() {
    m_tabs->setCurrentIndex(1);   // Switch to History tab
});
connect(m_recorderButton, &AACKeyButton::keyActivated,
        this, [this]() { emit recorderRequested(); });

// Prediction freeze/unfreeze wiring
{
    connect(this, &AACMainScreen::keyboardRequested, this, [this]() {
        if (m_aac && m_aac->predictionEngine())
            m_aac->predictionEngine()->freezePredictions();
    });

    connect(this, &AACMainScreen::symbolGridRequested, this, [this]() {
        if (m_aac && m_aac->predictionEngine())
            m_aac->predictionEngine()->freezePredictions();
    });

    connect(m_textBar, &AACTextBar::textEdited, this, [this]() {
        if (m_aac && m_aac->predictionEngine())
            m_aac->predictionEngine()->unfreezePredictions();
    });
}
    // Wiring: text bar → predictive strip
    connect(m_textBar, &AACTextBar::textChanged,
            this, &AACMainScreen::onTextChanged);

    // Enter in the message box and Enter on the AAC keyboard do the same
    connect(m_textBar, &AACTextBar::enterPressed,
            this, &AACMainScreen::onEnterPressed);

    // Wiring: predictive strip → text bar
    connect(m_predictiveStrip, &PredictiveStrip::suggestionChosen,
            this, &AACMainScreen::onSuggestionChosen);

    connect(m_textBar, &AACTextBar::textChanged, this, &AACMainScreen::tellCursorContext);
    connect(m_textBar, &AACTextBar::cursorMoved, this, &AACMainScreen::tellCursorContext);

connect(m_textBar, &AACTextBar::cursorMoved,
        this, &AACMainScreen::onCursorMoved);

// The message box, never a key that sends, is next when the symbol bar goes
connect(m_messageBar, &AACMessageBar::focusNeedsPlace, this, [this]() {
    if (m_aac && m_aac->focusManager())
        m_aac->focusManager()->focusOn(m_textBar->field());
});

connect(m_textBar, &AACTextBar::textChanged, this, &AACMainScreen::wholeMessageChanged);
connect(m_messageBar, &AACMessageBar::symbolsChanged, this, &AACMainScreen::wholeMessageChanged);

// Symbols that were chosen before somebody types stay in front of what they type
connect(m_textBar->field(), &AACTextField::typed, this, &AACMainScreen::putSymbolsBefore);

// Symbol message → unified AACTextBar composer
connect(m_messageBar, &AACMessageBar::symbolMessageReady,
        this, [this](const QString& text) {

    const QString current = joined(m_textBar->text(), text);
    m_textBar->setText(current);
    m_textBar->setCursorPosition(current.size());
    m_aac->focusManager()->announceTyped(text);
    m_textBar->sayChosen(text);
});
// --- Add Compose tab ---
//: The name of a tab where messages are written
m_tabs->addTab(composeTab, tr("Compose"));

// --- History tab ---
// The viewer does what the keys of a message are for. The same one is in the channel.
auto* historyTab = new QWidget(this);
historyTab->setFocusPolicy(Qt::NoFocus);
auto* historyLayout = new QVBoxLayout(historyTab);
historyLayout->setContentsMargins(0, 0, 0, 0);
m_historyViewer = new AACMessageHistoryViewer(m_aac->history(), historyTab);
historyLayout->addWidget(m_historyViewer);
auto* historyBack = new AACKeyButton(tr("Back"), m_aac, historyTab);
historyBack->setAccessibleDescription(tr("Goes back to your message."));
m_historyViewer->setBackKey(historyBack);
connect(historyBack, &AACKeyButton::keyActivated, this, [this]() { goBack(); });
m_tabs->addTab(historyTab, tr("History"));

connect(m_tabs, &QTabWidget::currentChanged,
        this, [this](int idx) {
            if (idx == 1)
                m_historyViewer->jumpToLastEvent();
            else
                m_aac->focusManager()->focusOn(m_historyButton);
        });
// --- Replace screen layout with tab widget ---
m_outerLayout = new QVBoxLayout(this);
m_outerLayout->addWidget(m_tabs);
showRecipient();
}
QString AACMainScreen::shortHelp() const
{
    return m_tabs->currentIndex() == 1 ? m_historyViewer->shortHelp() : QString();
}

QString AACMainScreen::contextualHelp() const
{
    if (m_tabs->currentIndex() == 1)
        return m_historyViewer->contextualHelp();

    const TypingMethod tm = m_aac->setup().typingMethod;

    switch (tm) {

    case TypingMethod::KeyboardOnly:
        return tr(
            "Type your message. Enter sends it, and Shift and Enter starts a new line. "
            "Press F4 to open the AAC keyboard. "
            "Use the prediction bar for word suggestions. "
            "Press F6 to speak your message. "
            "Press F7 to clear your message. "
            "Choose Menu for help and settings. "
            "Choose Back, or press Escape, to go back to the channel."
        );

    case TypingMethod::SymbolGrid:
        return tr(
            "Compose your AAC message using the symbol grid. "
            "Press F5 to open the symbol grid. "
            "Press F6 to speak your message. "
            "Press F7 to clear your message. "
            "Choose Menu for help and settings. "
            "Choose Back, or press Escape, to go back to the channel."
        );

    case TypingMethod::Both:
        return tr(
            "Compose your AAC message using the keyboard or the symbol grid. "
            "Press F4 for keyboard, F5 for symbols. "
            "Use the prediction bar for word suggestions. "
            "Press F6 to speak your message. "
            "Press F7 to clear your message. "
            "Choose Menu for help and settings. "
            "Choose Back, or press Escape, to go back to the channel."
        );
    }

    return tr("Compose your AAC message.");
}

// ------------------------------------------------------------
// AACScreenAdapter
// ------------------------------------------------------------

QList<QWidget*> AACMainScreen::interactiveWidgets() const
{
    // The history lists its messages itself, oldest first
    // The bars themselves do nothing when they are pressed, so AACFocus goes to what is in them
    return AACFocusManager::controlsIn(m_textBar) + AACFocusManager::controlsIn(m_messageBar)
        + AACFocusManager::controlsIn(m_predictiveStrip) + QList<QWidget*>{
        m_keyboardButton,
        m_symbolsButton,
        m_sendChannelBtn,
        m_sendPrivateBtn,
        m_speakBtn,
        m_historyButton,
        m_recorderButton,
        moreKey(),
        m_menuButton,
        m_backButton
    } + m_historyViewer->interactiveWidgets();
}

QList<QWidget*> AACMainScreen::primaryWidgets() const
{
    // The history and the symbols decide for themselves what is on the screen
    return AACFocusManager::controlsIn(m_predictiveStrip) + AACFocusManager::controlsIn(m_messageBar)
        + m_historyViewer->interactiveWidgets() + QList<QWidget*>{
        m_textBar->field(),
        m_keyboardButton,
        m_symbolsButton,
        m_toUsername.isEmpty() ? m_sendChannelBtn : m_sendPrivateBtn, // the one that can be used
        m_speakBtn,
        moreKey(),
        m_menuButton,
        m_backButton
    };
}

bool AACMainScreen::goBack()
{
    if (m_tabs->currentIndex() != 1)
        return false;
    m_tabs->setCurrentIndex(0);   // Back to Compose tab
    return true;
}

QLayout* AACMainScreen::rootLayout() const
{
    return m_rootLayout; // so that Large targets enlarges the labels too
}

// ------------------------------------------------------------
// Wiring
// ------------------------------------------------------------

void AACMainScreen::onEnterPressed()
{
    useWaitingSymbols();
    const QString text = m_textBar->text();
    if (text.trimmed().isEmpty()) {
        tell(tr("The message is empty"));
        return;
    }
// Unified send pipeline
    if (m_aac && m_aac->predictionEngine()) {
        const QString trimmed = text.trimmed();
        if (!trimmed.isEmpty())
            m_aac->predictionEngine()->learnUtterance(trimmed);
    }
AACMessage msg = buildAACMessageForSend();

if (msg.isPrivate)
    emit sendToUserMessage(msg);
else
    emit sendToChannelMessage(msg);
}

void AACMainScreen::speakMessage()
{
    useWaitingSymbols();
    if (m_textBar->text().trimmed().isEmpty())
        tell(tr("The message is empty"));
    else
        emit speakAACMessage(buildAACMessageForSend());
}

void AACMainScreen::writeTo(int userId, const QString& username)
{
    goBack(); // from the history, where the message box can't be seen
    const AACMessage wanted = AACMessage::privateMsg(QString(), username, userId);
    const bool changed = username.isEmpty() ? !m_toUsername.isEmpty() : !isForRecipient(wanted);
    if (changed) {
        useWaitingSymbols(); // they were chosen for the other person
        if (!m_textBar->text().isEmpty())
            m_keptMessages.append(buildAACMessageForSend());
        clearMessage();
    }
    m_toUserId = username.isEmpty() ? 0 : userId;
    m_toUsername = username;
    showRecipient();

    tell(tr("Message to %1").arg(nameFor(buildAACMessageForSend())));
    showKeptMessage();
    if (changed) // or Undo could bring back what was for somebody else
        m_textBar->field()->forgetChanges();
}

void AACMainScreen::applyTypingMethod()
{
    const TypingMethod tm = m_aac->setup().typingMethod;
    // The text bar always stays, because both of them write in it
    m_keyboardButton->setVisible(tm != TypingMethod::SymbolGrid);
    m_symbolsButton->setVisible(tm != TypingMethod::KeyboardOnly);
    m_messageBar->setInUse(tm != TypingMethod::KeyboardOnly);
}

void AACMainScreen::forgetUserIds()
{
    m_toUserId = 0;
    for (AACMessage& msg : m_keptMessages)
        msg.toUserId = 0;
}

bool AACMainScreen::isForRecipient(const AACMessage& msg) const
{
    if (msg.isPrivate == m_toUsername.isEmpty())
        return false;
    if (!msg.isPrivate)
        return true;
    // Two people can have the same name
    if (msg.toUserId != 0 && m_toUserId != 0)
        return msg.toUserId == m_toUserId;
    return msg.toUsername == m_toUsername;
}

QString AACMainScreen::nameFor(const AACMessage& msg)
{
    //: %1 is the person that a private message goes to. Goes into "Sent to %1".
    return msg.isPrivate ? tr("%1, private").arg(msg.toUsername) : /*: Everybody in the channel. Goes into "Sent to %1". */ tr("the channel");
}

void AACMainScreen::showRecipient()
{
    // Only the button for who the message is for can be used,
    // so a private message can't go to the channel by mistake
    const bool isPrivate = !m_toUsername.isEmpty();
    m_sendChannelBtn->setEnabled(!isPrivate);
    m_sendPrivateBtn->setEnabled(isPrivate);
    updateExtras();
    m_textBar->field()->setAccessibleName(tr("Message to %1").arg(nameFor(buildAACMessageForSend())));
}

void AACMainScreen::tell(const QString& text, bool problem)
{
    if (!m_aac->speechEngine())
        return;
    if (problem)
        m_aac->speechEngine()->speakEvent(text, true);
    else if (!m_aac->modes().fatigueMode || QAccessible::isActive())
        m_aac->speechEngine()->speakNotification(text);
}
QWidget* AACMainScreen::predictiveStripContainer() const
{
    return m_predictiveStrip ? m_predictiveStrip->parentWidget() : nullptr;
}

void AACMainScreen::messageSent()
{
    const QString sent = tr("Sent to %1").arg(nameFor(buildAACMessageForSend()));
    const QString unsaid = m_textBar->unsaidEnding();
    clearMessage();
    m_keptShown = AACMessage();
    if (m_aac->speechEngine())
        m_aac->speechEngine()->echoOnSend(
            unsaid, m_aac->modes().fatigueMode && !QAccessible::isActive() ? QString() : sent);
    showKeptMessage();
    m_textBar->field()->forgetChanges(); // or Undo could bring it back, and it could be sent twice
}

void AACMainScreen::messageReturned(const AACMessage& msg)
{
    if (isForRecipient(msg) && m_textBar->text().isEmpty() && m_messageBar->isEmpty()) {
        m_textBar->setText(msg.text);
        m_textBar->field()->forgetChanges();
        tell(tr("Your message to %1 was not sent. It is back in the message box.").arg(nameFor(msg)), true);
        return;
    }
    m_keptMessages.append(msg);
    tell(tr("An earlier message to %1 was not sent. It is kept for the next time you write there.")
             .arg(nameFor(msg)), true);
}

bool AACMainScreen::showKeptMessage()
{
    if (!m_textBar->text().isEmpty() || !m_messageBar->isEmpty())
        return false;

    for (int i = 0; i < m_keptMessages.size(); ++i) {
        if (!isForRecipient(m_keptMessages.at(i)))
            continue;
        const AACMessage msg = m_keptMessages.takeAt(i);
        m_textBar->setText(msg.text);
        m_keptShown = msg;
        tell(tr("Your earlier message to %1 is back in the message box.").arg(nameFor(msg)));
        return true;
    }
    return false;
}

void AACMainScreen::onDone()
{
    useWaitingSymbols();
    const QString text = m_textBar->text();
    emit doneRequested();

    if (m_aac && m_aac->predictionEngine()) {
        const QString trimmed = text.trimmed();
        if (!trimmed.isEmpty())
            m_aac->predictionEngine()->learnUtterance(trimmed);
    }
}
void AACMainScreen::onTextChanged(const QString& text)
{
    int pos = m_textBar->cursorPosition();
    m_predictiveStrip->setContext(text.left(pos));

    // The suggestions were no use if a word has been finished that was not one of them
    const bool added = text.size() == m_lengthBefore + 1;
    m_lengthBefore = int(text.size());
    if (added && pos > 1 && text.at(pos - 1).isSpace() && m_aac && m_aac->predictionEngine()) {
        m_aac->predictionEngine()->penalizeIgnored(
            std::string(),
            m_predictiveStrip->currentSuggestionList(),
            AACPredictionEngine::unfinishedWord(text.left(pos - 1)).toStdString());
    }
}
QString AACMainScreen::currentTokenAtCursor() const
{
    const QString text = m_textBar->text();
    int pos = m_textBar->cursorPosition();

    int start = pos - 1;
    while (start >= 0 && text.at(start).isLetterOrNumber())
        --start;
    ++start;

    int end = pos;
    while (end < text.size() && text.at(end).isLetterOrNumber())
        ++end;

    return text.mid(start, end - start);
}

// The strip itself tells the prediction engine about it
void AACMainScreen::onSuggestionChosen(const QString& word)
{
    const QString text = m_textBar->text();
    int start = 0;
    int end = 0;
    AACPredictionEngine::placeFor(text, m_textBar->cursorPosition(), word, &start, &end);

    QString with = word;
    if (start > 0 && start == end && !text.at(start - 1).isSpace()
        && !QStringLiteral("([{\"'").contains(text.at(start - 1)))
        with.prepend(' ');
    if (end == text.size() || !(text.at(end).isSpace() || text.at(end).isPunct()))
        with += ' ';
    m_textBar->field()->replaceText(start, end, with); // also says it
}

AACTextField* AACMainScreen::messageBox() const
{
    return m_textBar->field();
}

void AACMainScreen::tellCursorContext()
{
    emit cursorContextChanged(m_textBar->cursorPosition(), m_textBar->text());
}

void AACMainScreen::replaceMessage(const QString& text, int cursor)
{
    m_textBar->field()->changeText(text, cursor);
}

void AACMainScreen::sayPrediction(const QString& word)
{
    m_aac->focusManager()->announceTyped(word);
    m_textBar->sayChosen(word);
}

void AACMainScreen::onCharacterTyped(const QString& text)
{
    m_textBar->insertText(text);
}

void AACMainScreen::appendWord(const QString& word)
{
    m_textBar->appendWord(word);
}

void AACMainScreen::addSymbol(const QString& word)
{
    if (!m_messageBar->canCollect()) {
        appendWord(word);
        return;
    }
    m_messageBar->appendSymbol(word);
    m_aac->focusManager()->announceTyped(word);
}

QString AACMainScreen::joined(const QString& message, const QString& more)
{
    const bool space = !message.isEmpty() && !message.back().isSpace();
    return space ? message + QLatin1Char(' ') + more : message + more;
}

void AACMainScreen::deleteLastSymbol()
{
    QString last = m_messageBar->lastSymbol();
    if (!last.isEmpty()) {
        m_messageBar->backspace();
        //: %1 is the letters or words that are gone
        tell(tr("%1 deleted").arg(last));
        return;
    }
    last = m_textBar->text().simplified().section(QLatin1Char(' '), -1);
    if (last.isEmpty()) {
        tell(tr("The message is empty"));
        return;
    }
    m_textBar->deleteLastWord(); // a screen reader hears this from the message box
    if (!QAccessible::isActive())
        tell(tr("%1 deleted").arg(last));
}

QString AACMainScreen::wholeMessage() const
{
    const QString symbols = m_messageBar->symbols();
    return symbols.isEmpty() ? m_textBar->text() : joined(m_textBar->text(), symbols);
}

void AACMainScreen::useWaitingSymbols(bool writingOn)
{
    const QString symbols = m_messageBar->takeSymbols();
    if (symbols.isEmpty())
        return;
    QString text = joined(m_textBar->text(), symbols);
    if (writingOn)
        text += QLatin1Char(' ');
    m_textBar->setText(text);
    m_textBar->setCursorPosition(int(text.size()));
}

void AACMainScreen::putSymbolsBefore(const QString& typed)
{
    const QString text = m_textBar->text();
    // Changing something earlier in the message leaves the symbols waiting
    if (m_messageBar->isEmpty() || m_textBar->cursorPosition() != text.size() || !text.endsWith(typed))
        return;
    QString message = joined(text.chopped(typed.size()), m_messageBar->takeSymbols());
    message = typed.front().isPunct() || typed.front().isSpace() ? message + typed : joined(message, typed);
    m_textBar->setText(message);
    m_textBar->setCursorPosition(int(message.size()));
}

void AACMainScreen::onBackspace()
{
    m_textBar->backspace();
}

void AACMainScreen::onSpace()
{
    m_textBar->insertSpace();
}

void AACMainScreen::onDoubleSpace()
{
    m_textBar->replaceSpaceWithFullStop();
}

void AACMainScreen::onClear()
{
    const bool wasEmpty = m_textBar->text().isEmpty() && m_messageBar->isEmpty();
    clearMessage();
    tell(wasEmpty ? tr("The message is empty") : tr("Message cleared"));
    emit clearRequested();
    m_keptShown = AACMessage();
    showKeptMessage();
}

void AACMainScreen::clearMessage()
{
    m_messageBar->clearMessage();
    m_textBar->setText(QString());

    if (m_aac && m_aac->predictionEngine())
        m_aac->predictionEngine()->setSemanticContext(QString());

    if (m_predictiveStrip)
        m_predictiveStrip->clearSemanticContext();

    // Clear external breadcrumb (if kept)
    if (m_cursorSemanticLabel)
        m_cursorSemanticLabel->setVisible(false);

    // Clear internal breadcrumb
    m_textBar->updateCursorBreadcrumb(QString(), QString());
}

void AACMainScreen::onDeleteWord()
{
    const QString t = m_textBar->text().trimmed();

    // -----------------------------------------
    // Prediction rollback for deleted autocomplete
    // -----------------------------------------
    if (m_aac && m_aac->predictionEngine()) {
        QString deletedWord = t.split(QRegularExpression("\\s")).last();
        if (!deletedWord.isEmpty()) {
            m_aac->predictionEngine()->onUserDeletedAutocompleted(
                deletedWord.toStdString()
            );
        }
    }

    // Now actually delete the word
    m_textBar->deleteLastWord();
}

void AACMainScreen::onClearSentence()
{
    if (!m_textBar->deleteSentence())
        tell(tr("The message is empty"));
}

void AACMainScreen::onUndo()
{
    AACTextField* box = m_textBar->field();
    // After Clear, an earlier message may have taken the place of the one that they want back.
    // It is kept again.
    if (!m_keptShown.text.isEmpty() && box->text() == m_keptShown.text && isForRecipient(m_keptShown)
        && box->canUndo()) {
        m_keptMessages.prepend(std::exchange(m_keptShown, AACMessage()));
        box->undo();
    }
    tell(box->undoInWords());
}

void AACMainScreen::onMoveCursorLeft()
{
    m_textBar->moveCursorLeft();
}

void AACMainScreen::onMoveCursorRight()
{
    m_textBar->moveCursorRight();
}
void AACMainScreen::onMoveCursorWordLeft()
{
    m_textBar->moveCursorWordLeft();
}

void AACMainScreen::onMoveCursorWordRight()
{
    m_textBar->moveCursorWordRight();
}
void AACMainScreen::onSelectLeft()
{
    m_textBar->extendSelectionLeft();
}

void AACMainScreen::onSelectRight()
{
    m_textBar->extendSelectionRight();
}

void AACMainScreen::onSelectWordLeft()
{
    m_textBar->extendSelectionWordLeft();
}

void AACMainScreen::onSelectWordRight()
{
    m_textBar->extendSelectionWordRight();
}
void AACMainScreen::onCursorMoved(int pos)
{
    const QString text = m_textBar->text();

    // Prefix up to cursor → prediction context
    const QString prefix = text.left(pos);
    m_predictiveStrip->setContext(prefix);

    // Token under cursor
    QString token = currentTokenAtCursor();

    // If cursor is in whitespace → clear semantic context + breadcrumb
    if (token.isEmpty()) {
        if (m_aac && m_aac->predictionEngine())
            m_aac->predictionEngine()->setSemanticContext(QString());

        // Clear internal breadcrumb
        m_textBar->updateCursorBreadcrumb(QString(), QString());

        // Hide external breadcrumb (if you keep it)
        if (m_cursorSemanticLabel)
            m_cursorSemanticLabel->setVisible(false);

        return;
    }

    // Compute semantic tag
    QString tag;
    if (m_aac && m_aac->predictionEngine()) {
        m_aac->predictionEngine()->setSemanticContext(token);
        tag = m_aac->predictionEngine()->semanticTagForToken(token);
    }
    m_textBar->setSemanticTag(tag);

    // Update internal breadcrumb
    m_textBar->updateCursorBreadcrumb(token, tag);

    // Update external breadcrumb (if you keep it)
    if (m_cursorSemanticLabel) {
        m_cursorSemanticLabel->setText(tr("Editing: \"%1\"").arg(token));
        m_cursorSemanticLabel->setVisible(true);
    }
}
void AACMainScreen::onSemanticContextChanged(const QString& tag)
{
    // 1. Update predictive strip context
    if (m_predictiveStrip) {
        m_predictiveStrip->setSemanticContext(tag);
    }

    // 2. Update phrase suggestions immediately
    if (m_aac && m_aac->predictionEngine()) {
        auto* eng = m_aac->predictionEngine();
        const QString prefix = m_textBar->text().left(m_textBar->cursorPosition());
        auto preds = eng->Predict(prefix.toStdString(), 5);

        QStringList out;
        for (auto& p : preds)
            out << QString::fromStdString(p);

        if (m_predictiveStrip)
            m_predictiveStrip->setPredictions(out);
    }

    // 3. Optional: static semantic indicator in UI
    if (!tag.isEmpty()) {
        //: What a message is about. %1 is a kind of message, such as "greeting".
        m_semanticLabel->setText(tr("Context: %1").arg(AACPredictionEngine::wordsForSemanticTag(tag)));
        m_semanticLabel->setVisible(true);
    } else {
        m_semanticLabel->setVisible(false);
    }
}
AACMessage AACMainScreen::buildAACMessageForSend() const
{
    AACMessage msg;

    msg.text = m_textBar ? m_textBar->text() : QString();
    msg.isPrivate = !m_toUsername.isEmpty();
    msg.toUserId = m_toUserId;
    msg.toUsername = m_toUsername;

    if (m_aac) {
        if (m_aac->predictionEngine()) {
            QString token = currentTokenAtCursor();
            QString tag   = m_aac->predictionEngine()->semanticTagForToken(token);
            msg.semanticTag = tag;
            if (!tag.isEmpty())
                msg.tags << tag;
        }

        msg.vocabId = m_aac->activeCategory();
    }

    msg.timestamp = QDateTime::currentDateTime();

    return msg;
}
