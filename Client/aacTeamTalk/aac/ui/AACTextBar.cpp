#include "AACTextBar.h"
#include "AACKeyboardLanguages.h"
#include "AACKeyButton.h"
#include "AACPredictionEngine.h"
#include "AACTextField.h"
#include "AACToggle.h"
#include "AACFramework.h" // for AACAccessibilityManager, AACSpeechEngine, AACMessageHistory
#include <QHBoxLayout>
#include <QLabel>
#include <QRegularExpression>
#include <algorithm>

AACTextBar::AACTextBar(AACAccessibilityManager* mgr, QWidget* parent)
    : QWidget(parent),
      m_mgr(mgr),
      m_speech(mgr ? mgr->speechEngine() : nullptr),
      m_history(mgr ? mgr->history() : nullptr)
{
setFocusPolicy(Qt::NoFocus);

    buildUi();
    connectSignals();

m_cursorBreadcrumb = new QLabel(this);
m_cursorBreadcrumb->setVisible(false);
m_cursorBreadcrumb->setStyleSheet(
    "font-size: 14px; background: transparent;"
);
m_cursorBreadcrumb->setFocusPolicy(Qt::NoFocus);
m_cursorBreadcrumb->setAttribute(Qt::WA_TransparentForMouseEvents);
m_cursorBreadcrumb->raise();  // ensure it floats above the text
}

QString AACTextBar::text() const
{
    return m_edit->text();
}
void AACTextBar::setText(const QString& t)
{
    m_endWasTyped = false;
    m_edit->setText(t);
}

void AACTextBar::buildUi()
{
    m_edit = new AACTextField(m_mgr, this);
    m_edit->setSeveralLines(true);
    m_edit->setEnterSends(true);
    m_edit->setDoubleSpaceFullStop(true);
    m_edit->setCursorAlwaysShown(true); // the AAC keyboard and symbols write here too

m_speakBtn = new AACKeyButton(tr("Speak"), m_mgr, this);
m_stopBtn  = new AACKeyButton(tr("Stop"), m_mgr, this);

m_sayAsTypeToggle = new AACToggle(m_mgr, this);
    m_sayAsTypeToggle->setText("🔊");
    m_sayAsTypeToggle->setAccessibleName(tr("Speak as you type"));
    m_sayAsTypeToggle->setSpeechDescription(tr("Speak as you type"));
    showSpeakAsYouType();

    // The box has the whole width, with its keys below it
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);
    layout->addWidget(m_edit);
    m_keyRow = new QBoxLayout(QBoxLayout::LeftToRight);
    m_keyRow->setSpacing(8);
    m_keyRow->addWidget(m_speakBtn, 1);
    m_keyRow->addWidget(m_stopBtn, 1);
    m_keyRow->addWidget(m_sayAsTypeToggle, 1);
    layout->addLayout(m_keyRow);
}

void AACTextBar::connectSignals()
{
connect(m_edit, &AACTextField::cursorMoved, this, &AACTextBar::cursorMoved);
connect(m_edit, &AACTextField::textChanged, this, &AACTextBar::textChanged);
connect(m_speakBtn, &AACKeyButton::keyActivated, this, &AACTextBar::onSpeak);
connect(m_stopBtn, &AACKeyButton::keyActivated, this, &AACTextBar::onStop);
connect(m_edit, &AACTextField::textEdited, this, &AACTextBar::textEdited);
connect(m_edit, &AACTextField::enterPressed, this, &AACTextBar::enterPressed);
connect(m_edit, &AACTextField::typed, this, &AACTextBar::onTyped);
connect(m_edit, &AACTextField::textChanged, this, [this](const QString& text) {
    if (text.size() < m_saidEnd)
        m_saidEnd = -1; // the word has been changed, so it can be said again
});

    if (m_mgr) {
        connect(m_sayAsTypeToggle, &AACToggle::activated, m_mgr, &AACAccessibilityManager::turnSpeakAsYouType);
        connect(m_mgr, &AACAccessibilityManager::speakAsYouTypeChanged, this, &AACTextBar::showSpeakAsYouType);
    }
}

void AACTextBar::onSpeak()
{
    const QString t = m_edit->text();
    emit speakRequested(t);
    if (m_speech)
        m_speech->speak(t);
}

void AACTextBar::onStop()
{
    emit stopRequested();
    if (m_speech)
        m_speech->stop();
}

void AACTextBar::showSpeakAsYouType()
{
    m_sayAsTypeToggle->setChecked(m_mgr && m_mgr->speakAsYouType() != AACSpeechConfig::SpeakNone);
}

// The point in 3.5 and the colon in 10:30 do not end anything
static bool insideNumber(const QString& text, int i)
{
    return i > 0 && text.at(i - 1).isDigit() && (i + 1 >= text.size() || text.at(i + 1).isDigit());
}

static bool endsWord(const QString& text, int i)
{
    return text.at(i).isSpace()
        || ((AACKeyboardLanguages::isPunctuation(text.at(i)) || QStringLiteral("\u2026\u3002\uFF01\uFF1F").contains(text.at(i)))
            && !insideNumber(text, i));
}

static bool endsSentence(const QString& text, int i)
{
    const QChar c = text.at(i);
    // "I am 3." is only certain to be a sentence once the space comes
    if (c.isSpace())
        return c == QLatin1Char('\n') || (i > 1 && text.at(i - 1) == QLatin1Char('.') && text.at(i - 2).isDigit());
    return (AACKeyboardLanguages::endsSentence(c) || QStringLiteral("\u2026\u3002\uFF01\uFF1F").contains(c)) && !insideNumber(text, i);
}

static bool hasWords(const QString& text)
{
    return std::any_of(text.begin(), text.end(), [](QChar c) { return !c.isSpace() && !c.isPunct(); });
}

// Says each letter, word or sentence once, when it is finished
void AACTextBar::onTyped(const QString& text)
{
    if (!m_speech || !m_mgr)
        return;

    const auto mode = m_mgr->speakAsYouType();
    if (mode == AACSpeechConfig::SpeakLetters) {
        m_speech->speakLetter(text);
        return;
    }
    if (mode == AACSpeechConfig::SpeakNone)
        return;

    const bool words = mode == AACSpeechConfig::SpeakWords;
    const auto ends = words ? endsWord : endsSentence;
    const bool oneLetter = text.size() == 1;
    const QString before = m_edit->text().left(m_edit->cursorPosition());
    int from = int(before.size() - text.size());
    if (!before.endsWith(text))
        --from; // two spaces put in a full stop and a space, but only the full stop is typed
    from = qMax(from, 0);
    if (before.size() == m_edit->text().size())
        m_endWasTyped = true;

    // The end of what is now finished. Whole words, such as dictation, are finished already.
    int end = int(before.size());
    if (!words || oneLetter) {
        while (end > from && !ends(before, end - 1))
            --end;
        if (end == from)
            return;
    }

    int start = from;
    if (words) {
        while (end > 0 && endsWord(before, end - 1))
            --end;
        start = qMin(from, end);
    } else if (oneLetter) {
        // The second mark in "What?!", or a new line after a full stop
        if (from > 0 && endsSentence(before.left(from), from - 1))
            return;
        if (before.at(from).isSpace() && before.at(from) != QLatin1Char('\n'))
            --start; // the space after "I am 3."
    }
    if (!oneLetter)
        while (start < end && before.at(start).isSpace())
            ++start;
    while (start > 0 && !ends(before, start - 1))
        --start;

    const QString piece = before.mid(start, end - start).trimmed();
    while (end > start && before.at(end - 1).isSpace())
        --end;
    if (!hasWords(piece) || (end == m_saidEnd && piece == m_saidWord))
        return;
    m_saidEnd = end;
    m_saidWord = piece;
    if (words)
        m_speech->speakWord(piece);
    else
        m_speech->speakPhrase(piece);
}

QString AACTextBar::unsaidEnding() const
{
    const auto mode = m_mgr ? m_mgr->speakAsYouType() : AACSpeechConfig::SpeakNone;
    if (!m_endWasTyped || (mode != AACSpeechConfig::SpeakWords && mode != AACSpeechConfig::SpeakPhrases))
        return QString();

    const auto ends = mode == AACSpeechConfig::SpeakWords ? endsWord : endsSentence;
    const QString text = m_edit->text();
    int end = int(text.size());
    if (mode == AACSpeechConfig::SpeakPhrases)
        while (end > 0 && text.at(end - 1).isSpace())
            --end;
    int start = end;
    while (start > 0 && !ends(text, start - 1))
        --start;

    const QString piece = text.mid(start, end - start).trimmed();
    return !hasWords(piece) || (end == m_saidEnd && piece == m_saidWord) ? QString() : piece;
}

void AACTextBar::sayChosen(const QString& words)
{
    m_endWasTyped = true;
    if (!m_speech)
        return;
    m_speech->speakLetter(words);
    m_speech->speakWord(words);
    m_saidWord = words.trimmed();
    const QString text = m_edit->text();
    m_saidEnd = int(text.size());
    while (m_saidEnd > 0 && text.at(m_saidEnd - 1).isSpace())
        --m_saidEnd;
}

void AACTextBar::insertCharacter(QChar ch)
{
    insertText(QString(ch));
}

void AACTextBar::insertText(const QString& text)
{
    m_edit->insertText(text);
}

void AACTextBar::insertSpace()
{
    // Learn the completed word...
    if (m_mgr && m_mgr->predictionEngine()) {
        const QString w = lastWord();
        if (!w.isEmpty())
            m_mgr->predictionEngine()->learnUtterance(w);
    }

    m_edit->insertText(QStringLiteral(" "));
}

// Double space: "word " becomes "word. ", as one change
void AACTextBar::replaceSpaceWithFullStop()
{
    m_edit->fullStopForDoubleSpace();
}

void AACTextBar::backspace()
{
    m_edit->deleteLeft();
}

// The last word of the message, with the space or line break before it
void AACTextBar::deleteLastWord()
{
    static const QRegularExpression word("\\s*\\S+\\s*$");
    const auto found = word.match(m_edit->text());
    if (found.hasMatch())
        m_edit->replaceText(int(found.capturedStart()), int(found.capturedEnd()), QString());
}

bool AACTextBar::deleteSentence() { return m_edit->deleteSentence(); }

void AACTextBar::appendWord(const QString& word)
{
    const QString t = m_edit->text();
    const bool space = !t.isEmpty() && !t.back().isSpace();
    m_edit->replaceText(int(t.size()), int(t.size()), space ? QLatin1Char(' ') + word : word);
}

int AACTextBar::cursorPosition() const { return m_edit->cursorPosition(); }
void AACTextBar::setCursorPosition(int pos) { m_edit->setCursorPosition(pos); }
void AACTextBar::moveCursorLeft() { m_edit->moveCursorLeft(); }
void AACTextBar::moveCursorRight() { m_edit->moveCursorRight(); }
void AACTextBar::moveCursorWordLeft() { m_edit->moveCursorWordLeft(); }
void AACTextBar::moveCursorWordRight() { m_edit->moveCursorWordRight(); }
void AACTextBar::extendSelectionLeft() { m_edit->extendSelectionLeft(); }
void AACTextBar::extendSelectionRight() { m_edit->extendSelectionRight(); }
void AACTextBar::extendSelectionWordLeft() { m_edit->extendSelectionWordLeft(); }
void AACTextBar::extendSelectionWordRight() { m_edit->extendSelectionWordRight(); }
void AACTextBar::setSemanticTag(const QString& tag) { m_edit->setSemanticTag(tag); }

QString AACTextBar::lastWord() const
{
    if (!m_edit)
        return QString();

    QString t = m_edit->text().left(m_edit->cursorPosition()).trimmed();
    if (t.isEmpty())
        return QString();

    const QStringList parts = t.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    return parts.isEmpty() ? QString() : parts.last();
}
void AACTextBar::updateCursorBreadcrumb(const QString& token, const QString& tag)
{
    // Hide if no token or no semantic tag
    if (token.isEmpty() || tag.isEmpty()) {
        m_cursorBreadcrumb->setVisible(false);
        return;
    }

    // Set breadcrumb text
    m_cursorBreadcrumb->setText(QString("%1 (%2)").arg(token, tag));

    // Get cursor rectangle
int cursorPos = m_edit->cursorPosition();
QRect r = m_edit->cursorRect(cursorPos);

    // Position breadcrumb slightly above the cursor
    int x = r.x();
    int y = r.y() - m_cursorBreadcrumb->height() - 2;

    m_cursorBreadcrumb->move(x, y);
    m_cursorBreadcrumb->setVisible(true);
}
