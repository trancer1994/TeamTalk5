#include "AACTextBar.h"
#include "AACKeyButton.h"
#include "AACTextField.h"
#include "AACFramework.h" // for AACAccessibilityManager, AACSpeechEngine, AACMessageHistory
#include <QHBoxLayout>
#include <QLabel>
#include <QRegularExpression>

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
    "color: #888; font-size: 14px; background: transparent;"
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

m_sayAsTypeToggle = new AACToggle(tr("Speak as you type"), m_mgr, this);
    m_sayAsTypeToggle->setText("🔊");
    m_sayAsTypeToggle->setChecked(m_speech && m_speech->speakAsYouType());

    auto* layout = new QHBoxLayout(this);
    layout->addWidget(m_edit);
    layout->addWidget(m_speakBtn);
    layout->addWidget(m_stopBtn);
    layout->addWidget(m_sayAsTypeToggle);

    setLayout(layout);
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

void AACTextBar::onTyped(const QString& text)
{
    if (!m_speech)
        return;

    if (m_sayAsTypeToggle->isChecked())
        m_speech->speakLetter(text);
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
