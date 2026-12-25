#include "AACMainScreen.h"
#include "AACKeyButton.h"
#include <QLabel>

#include "AACTextBar.h"
#include "AACPredictiveStrip.h"
#include "AACMessageHistoryViewerQtAdapter.h"

#include <QHBoxLayout>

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
m_tabs->tabBar()->setAttribute(Qt::WA_NoFocus);

// --- Compose tab container ---
QWidget* composeTab = new QWidget(this);
composeTab->setFocusPolicy(Qt::NoFocus);
m_rootLayout = new QVBoxLayout(composeTab);   // ← IMPORTANT: rootLayout now belongs to composeTab
m_rootLayout->setContentsMargins(8, 8, 8, 8);
m_rootLayout->setSpacing(8);

// Text bar
m_textBar = new AACTextBar(m_aac, this);
m_rootLayout->addWidget(m_textBar);
m_textBar->setAccessibleName("Message composer");
m_textBar->setAccessibleDescription("Type or edit your AAC message here.");

m_messageBar = new AACMessageBar(...)(m_aac, this);
m_rootLayout->addWidget(m_messageBar);
m_messageBar->setAccessibleName("Symbol message bar");
m_messageBar->setAccessibleDescription("Insert symbols or pictographic AAC items into your message.");
m_messageBar->setFocusPolicy(Qt::NoFocus);

// Predictive strip directly under text bar
m_predictiveStrip = new PredictiveStrip(this);
m_predictiveStrip->setManager(m_aac);
m_predictiveStrip->setTextBar(m_textBar);
m_rootLayout->addWidget(m_predictiveStrip);
auto* predContainer = new QWidget(this);
predContainer->setAccessibleName("Prediction suggestions");
predContainer->setAccessibleDescription("Word and phrase suggestions based on what you are typing.");
predContainer->setFocusPolicy(Qt::NoFocus);
auto* predLayout = new QVBoxLayout(predContainer);
predLayout->addWidget(m_predictiveStrip);
m_rootLayout->addWidget(predContainer);

// --- Semantic context label (static, AAC‑safe) ---
m_semanticLabel = new QLabel(this);
m_semanticLabel->setVisible(false);
m_semanticLabel->setStyleSheet(
    "font-size: 16px; color: #555; padding-left: 4px;"
);
m_rootLayout->addWidget(m_semanticLabel);
m_semanticLabel->setAccessibleName("Semantic context");
m_semanticLabel->setAccessibleDescription("Shows the meaning category of the word under the cursor.");
m_semanticLabel->setFocusPolicy(Qt::NoFocus);

// --- Cursor-aware semantic breadcrumb ---
m_cursorSemanticLabel = new QLabel(this);
m_cursorSemanticLabel->setVisible(false);
m_cursorSemanticLabel->setStyleSheet(
    "font-size: 14px; color: #666; padding-left: 4px;"
);
m_rootLayout->addWidget(m_cursorSemanticLabel);
m_cursorSemanticLabel->setAccessibleName("Editing indicator");
m_cursorSemanticLabel->setAccessibleDescription("Shows which word you are currently editing.");
m_cursorSemanticLabel->setFocusPolicy(Qt::NoFocus);

auto* buttonRow = new QHBoxLayout();
buttonRow->setContentsMargins(0, 0, 0, 0);
buttonRow->setSpacing(8);

auto* actionContainer = new QWidget(this);
actionContainer->setAccessibleName("Action buttons");
actionContainer->setAccessibleDescription("Keyboard, symbols, send, speak, and history controls.");
actionContainer->setFocusPolicy(Qt::NoFocus);
auto* actionLayout = new QHBoxLayout(actionContainer);
actionLayout->addLayout(buttonRow);
m_rootLayout->addWidget(actionContainer);

m_keyboardButton = new AACKeyButton(tr("Keyboard"), m_aac, this);
buttonRow->addWidget(m_keyboardButton);
buttonRow->addStretch(1);
m_keyboardButton->setAccessibleDescription("Open the AAC keyboard.");

m_symbolsButton = new AACKeyButton(tr("Symbols"), m_aac, this);
buttonRow->addWidget(m_symbolsButton);
buttonRow->addStretch(1);
m_symbolsButton->setAccessibleDescription("Open the AAC symbol grid.");

// ------------------------------------------------------------
// Typing Method Visibility (KeyboardOnly / SymbolGrid / Both)
// ------------------------------------------------------------
const TypingMethod tm = m_aac->profile().typingMethod;

switch (tm) {

case TypingMethod::KeyboardOnly:
    // Hide symbol grid entry points
    if (m_symbolsButton)
        m_symbolsButton->setVisible(false);

    if (m_messageBar)
        m_messageBar->setVisible(false);

    break;

case TypingMethod::SymbolGrid:
    // Hide keyboard entry points
    if (m_keyboardButton)
        m_keyboardButton->setVisible(false);

    // Text bar stays visible because symbols insert text
    // Message bar stays visible because symbols feed into text bar
    break;

case TypingMethod::Both:
    // Both visible — no changes needed
    break;
}

m_sendChannelBtn = new AACKeyButton(tr("Send to Channel"), m_aac, this);
buttonRow->addWidget(m_sendChannelBtn);
m_sendChannelBtn->setAccessibleDescription("Send your AAC message to the current channel.");

m_sendPrivateBtn = new AACKeyButton(tr("Send Privately"), m_aac, this);
buttonRow->addWidget(m_sendPrivateBtn);
m_sendPrivateBtn->setAccessibleDescription("Send your AAC message privately to a selected user.");

m_speakBtn = new AACKeyButton(tr("Speak"), m_aac, this);
buttonRow->addWidget(m_speakBtn);
m_speakBtn->setAccessibleDescription("Speak your AAC message aloud.");

m_historyButton = new AACKeyButton(tr("History"), m_aac, this);
buttonRow->addWidget(m_historyButton);
m_historyButton->setAccessibleDescription("Switch to the AAC message history tab.");

m_recorderButton = new AACKeyButton(tr("Recorder"), m_aac, this);
buttonRow->addWidget(m_recorderButton);
m_recorderButton->setAccessibleDescription("Open the AAC converwsation recorder.");

connect(m_keyboardButton, &AACKeyButton::keyActivated,
        this, [this]() { emit keyboardRequested(); });

connect(m_symbolsButton, &AACKeyButton::keyActivated,
        this, [this]() { emit symbolGridRequested(); });

connect(m_sendChannelBtn, &AACKeyButton::keyActivated, this, [this]() {
    m_sendMode = SendMode::Channel;
});

connect(m_sendPrivateBtn, &AACKeyButton::keyActivated, this, [this]() {
    m_sendMode = SendMode::Private;
});

connect(m_speakBtn, &AACKeyButton::keyActivated, this, [this]() {
    m_sendMode = SendMode::Speak;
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
// ------------------------------------------------------------
// Scanning highlight reset when switching surfaces
// ------------------------------------------------------------
connect(this, &AACMainScreen::keyboardRequested, this, [this]() {
    if (m_aac)
        m_aac->clearScanningHighlight();
});

connect(this, &AACMainScreen::symbolGridRequested, this, [this]() {
    if (m_aac)
        m_aac->clearScanningHighlight();
});
// ------------------------------------------------------------
// Typing Method Switching Logic
// ------------------------------------------------------------
const TypingMethod tm = m_aac->profile().typingMethod;

// --- Keyboard switching ---
connect(this, &AACMainScreen::keyboardRequested, this, [this, tm]() {

    // If keyboard is disabled, ignore the request
    if (tm == TypingMethod::SymbolGrid)
        return;

    // Freeze predictions when switching surfaces
    if (m_aac && m_aac->predictionEngine())
        m_aac->predictionEngine()->freezePredictions();

    // Show keyboard screen
    emit keyboardRequested();   // your existing navigation signal
});

// --- Symbol grid switching ---
connect(this, &AACMainScreen::symbolGridRequested, this, [this, tm]() {

    // If symbol grid is disabled, ignore the request
    if (tm == TypingMethod::KeyboardOnly)
        return;

    // Freeze predictions when switching surfaces
    if (m_aac && m_aac->predictionEngine())
        m_aac->predictionEngine()->freezePredictions();

    // Show symbol grid screen
    emit symbolGridRequested();
});
    // Wiring: text bar → predictive strip
    connect(m_textBar, &AACTextBar::textChanged,
            this, &AACMainScreen::onTextChanged);

    // Wiring: predictive strip → text bar
    connect(m_predictiveStrip, &PredictiveStrip::suggestionChosen,
            this, &AACMainScreen::onSuggestionChosen);

connect(m_textBar, &AACTextBar::cursorMoved,
        this, &AACMainScreen::onCursorMoved);

// Symbol message → unified AACTextBar composer
connect(m_messageBar, &AACMessageBar::symbolMessageReady,
        this, [this](const QString& text) {

    QString current = m_textBar->text();
    if (!current.isEmpty())
        current += QLatin1Char(' ');

    current += text;

    m_textBar->setText(current);
    m_textBar->setCursorPosition(current.size());
});
// --- Add Compose tab ---
m_tabs->addTab(composeTab, tr("Compose"));

// --- History tab ---
m_historyViewer = new AACMessageHistoryViewerQtAdapter(m_aac->history(), this);
m_tabs->addTab(m_historyViewer, tr("History"));

// --- History item actions ---
connect(m_historyViewer, &AACMessageHistoryViewerQtAdapter::requestReplay,
        this, [this](const AACMessageHistoryEvent& ev) {
            m_aac->history()->replayEvent(ev);
        });

connect(m_historyViewer, &AACMessageHistoryViewerQtAdapter::requestSpeak,
        this, [this](const AACMessageHistoryEvent& ev) {
            if (auto* s = m_aac->accessibility()->speechEngine())
                s->speak(ev.text);
        });

connect(m_historyViewer, &AACMessageHistoryViewerQtAdapter::requestCopy,
        this, [](const AACMessageHistoryEvent& ev) {
            QApplication::clipboard()->setText(ev.text);
        });

connect(m_historyViewer, &AACMessageHistoryViewerQtAdapter::requestDelete,
        this, [this](const AACMessageHistoryEvent& ev) {
            m_aac->history()->deleteEvent(ev);
        });
connect(m_historyViewer, &AACScreenBase::escapePressed,
        this, [this]() {
            m_tabs->setCurrentIndex(0);   // Back to Compose tab
        });
connect(m_tabs, &QTabWidget::currentChanged,
        this, [this](int idx) {
            if (idx == 1)
                m_historyViewer->refreshScanning();
            else
                refreshScanning();
        });
// --- Replace screen layout with tab widget ---
m_outerLayout = new QVBoxLayout(this);
m_outerLayout->addWidget(m_tabs);
}
QString AACMainScreen::contextualHelp() const
{
    const TypingMethod tm = m_aac->profile().typingMethod;

    switch (tm) {

    case TypingMethod::KeyboardOnly:
        return tr(
            "Compose your AAC message using the keyboard. "
            "Press F4 to open the keyboard. "
            "Use the prediction bar for word suggestions. "
            "Press F6 to speak your message. "
            "Press Escape to go back."
        );

    case TypingMethod::SymbolGrid:
        return tr(
            "Compose your AAC message using the symbol grid. "
            "Press F5 to open the symbol grid. "
            "Use the curated symbols for quick expressions. "
            "Press F6 to speak your message. "
            "Press Escape to go back."
        );

    case TypingMethod::Both:
        return tr(
            "Compose your AAC message using the keyboard or the symbol grid. "
            "Press F4 for keyboard, F5 for symbols. "
            "Use the prediction bar for word suggestions. "
            "Press F6 to speak your message. "
            "Press Escape to go back."
        );
    }

    return tr("Compose your AAC message.");
}

// ------------------------------------------------------------
// AACScreenAdapter
// ------------------------------------------------------------

QList<QWidget*> AACMainScreen::interactiveWidgets() const
{
    return {
        m_textBar,
        m_messageBar,
        m_predictiveStrip,
        m_keyboardButton,
        m_symbolsButton,
        m_sendChannelBtn,
        m_sendPrivateBtn,
        m_speakBtn,
        m_historyButton
    };
}

QList<QWidget*> AACMainScreen::primaryWidgets() const
{
    return {
        m_textBar,
        m_predictiveStrip,
        m_keyboardButton,
        m_symbolsButton,
        m_speakBtn
    };
}

QLayout* AACMainScreen::rootLayout() const
{
    return m_outerLayout;
}

// ------------------------------------------------------------
// Wiring
// ------------------------------------------------------------

void AACMainScreen::onEnterPressed()
{
    const QString text = m_textBar->text();
// Unified send pipeline
    if (m_aac && m_aac->predictionEngine()) {
        const QString trimmed = text.trimmed();
        if (!trimmed.isEmpty())
            m_aac->predictionEngine()->learnUtterance(trimmed.toStdString());
    }
AACMessage msg = buildAACMessageForSend();

switch (m_sendMode) {
case SendMode::Channel:
    emit sendToChannelMessage(msg);
    break;
case SendMode::Private:
    emit sendToUserMessage(msg);
    break;
case SendMode::Speak:
    emit speakAACMessage(msg);
    break;
}
}
void AACMainScreen::onDone()
{
    const QString text = m_textBar->text();
    emit doneRequested();

    if (m_aac && m_aac->predictionEngine()) {
        const QString trimmed = text.trimmed();
        if (!trimmed.isEmpty())
            m_aac->predictionEngine()->learnUtterance(trimmed.toStdString());
    }
}
void AACMainScreen::onTextChanged(const QString& text)
{
    int pos = m_textBar->cursorPosition();
    m_predictiveStrip->setContext(text.left(pos));

if (m_aac && m_aac->predictionEngine()) {
    auto* engine = m_aac->predictionEngine();

QString prefix = text.left(pos);
    QString lastWord = prefix.split(' ').last();

engine->penalizeIgnored(
    std::string(),
        m_predictiveStrip->currentSuggestionList(),
        lastWord.toStdString()
    );
}
}
static QString replaceCurrentWord(const QString &text, int cursorPos, const QString &replacement)
{
    if (cursorPos < 0 || cursorPos > text.size())
        return text;

    int start = cursorPos - 1;
    while (start >= 0 && text.at(start).isLetterOrNumber())
        --start;
    ++start;

    int end = cursorPos;
    while (end < text.size() && text.at(end).isLetterOrNumber())
        ++end;

    QString out = text;
    out.replace(start, end - start, replacement + " ");
    return out;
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

void AACMainScreen::onSuggestionChosen(const QString& word)
{
    const QString text = m_textBar->text();
    const int cursorPos = m_textBar->cursorPosition();

    QString updated = replaceCurrentWord(text, cursorPos, word);

    m_textBar->setText(updated);
    m_textBar->setCursorPosition(updated.size());

if (m_aac && m_aac->predictionEngine()) {
    auto* engine = m_aac->predictionEngine();

    // Previous word before replacement
    QString prev = text.left(cursorPos).split(' ').last();

    engine->reinforceChoice(prev.toStdString(),
                            word.toStdString());

    // Also tell the engine this was a chosen suggestion
    engine->onUserSelected(prev.toStdString(),
                           word.toStdString(),
                           m_predictiveStrip->currentSuggestionList());
}
}
void AACMainScreen::onCharacterTyped(QChar ch)
{
    m_textBar->insertCharacter(ch);
}

void AACMainScreen::onBackspace()
{
    m_textBar->backspace();
}

void AACMainScreen::onSpace()
{
    m_textBar->insertSpace();
}

void AACMainScreen::onClear()
{
    m_textBar->setText(QString());

    if (m_accessibility && m_accessibility->predictionEngine())
        m_accessibility->predictionEngine()->setSemanticContext(QString());

    if (m_predictiveStrip)
        m_predictiveStrip->clearSemanticContext();

    // Clear external breadcrumb (if kept)
    if (m_cursorSemanticLabel)
        m_cursorSemanticLabel->setVisible(false);

    // Clear internal breadcrumb
    m_textBar->updateCursorBreadcrumb(QString(), QString());

    emit clearRequested();
}

void AACMainScreen::onDeleteWord()
{
    QString t = m_textBar->text().trimmed();

    // -----------------------------------------
    // Prediction rollback for deleted autocomplete
    // -----------------------------------------
    if (m_aac && m_aac->predictionEngine()) {
        QString deletedWord = t.split(' ').last();
        if (!deletedWord.isEmpty()) {
            m_aac->predictionEngine()->onUserDeletedAutocompleted(
                deletedWord.toStdString()
            );
        }
    }

    // Now actually delete the word
    int last = t.lastIndexOf(' ');
    if (last >= 0)
        t = t.left(last);
    else
        t.clear();

    m_textBar->setText(t);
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
    if (m_accessibility && m_accessibility->predictionEngine()) {
        auto* eng = m_accessibility->predictionEngine();
        QString prefix = currentTokenAtCursor();
        auto preds = eng->Predict(prefix.toStdString(), 5);

        QStringList out;
        for (auto& p : preds)
            out << QString::fromStdString(p);

        if (m_predictiveStrip)
            m_predictiveStrip->setPredictions(out);
    }

    // 3. Optional: static semantic indicator in UI
    if (!tag.isEmpty()) {
        m_semanticLabel->setText(tr("Context: %1").arg(tag));
        m_semanticLabel->setVisible(true);
    } else {
        m_semanticLabel->setVisible(false);
    }
}
AACMessage AACMainScreen::buildAACMessageForSend() const
{
    AACMessage msg;

    msg.text = m_textBar ? m_textBar->text() : QString();
    msg.isPrivate = (m_sendMode == SendMode::Private);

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
