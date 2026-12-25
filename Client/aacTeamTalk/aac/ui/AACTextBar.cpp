#include "AACTextBar.h"
#include "AACKeyButton.h"
#include "AACTextField.h"
#include "AACFramework.h" // for AACAccessibilityManager, AACSpeechEngine, AACMessageHistory
#include <QHBoxLayout>
#include <QLabel>

AACTextBar::AACTextBar(AACAccessibilityManager* mgr, QWidget* parent)
    : QWidget(parent),
      m_mgr(mgr),
      m_speech(mgr ? mgr->speechEngine() : nullptr),
      m_history(mgr ? mgr->history() : nullptr)
{
setFocusPolicy(Qt::NoFocus);
setAttribute(Qt::WA_NoFocus);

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
    emit textChanged(t);
}

void AACTextBar::buildUi()
{
    m_edit = new AACTextField(m_mgr, this);

m_speakBtn = new AACKeyButton(tr("Speak"), m_mgr, this);
m_stopBtn  = new AACKeyButton(tr("Stop"), m_mgr, this);

m_sayAsTypeToggle = new AACToggle(tr("Speak as you type"), m_mgr, this);
    m_sayAsTypeToggle->setText("🔊");
    m_sayAsTypeToggle->setCheckable(true);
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
connect(m_speakBtn, &AACKeyButton::clicked, this, &AACTextBar::onSpeak);
connect(m_stopBtn, &AACKeyButton::clicked, this, &AACTextBar::onStop);
connect(m_edit, &AACTextField::textEdited, this, &AACTextBar::onSpeakAsYouTypeChanged);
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

void AACTextBar::onSpeakAsYouTypeChanged(const QString& text)
{
    if (!m_speech)
        return;

    if (m_sayAsTypeToggle->isChecked())
        m_speech->speakLetter(text.right(1));
}

void AACTextBar::insertCharacter(QChar ch)
{
    int pos = m_edit->cursorPosition();
    QString t = m_edit->text();
    t.insert(pos, ch);
    m_edit->setText(t);
    m_edit->setCursorPosition(pos + 1);
    emit textChanged(t);
}

void AACTextBar::insertSpace()
{
    // Learn the completed word...
    if (m_mgr && m_mgr->predictionEngine()) {
        const QString w = lastWord();
        if (!w.isEmpty())
            m_mgr->predictionEngine()->learnUtterance(w);
    }

    // Insert the space...
    if (m_edit) {
        int pos = m_edit->cursorPosition();
        QString t = m_edit->text();
        t.insert(pos, QLatin1Char(' '));
        m_edit->setText(t);
        m_edit->setCursorPosition(pos + 1);

        emit textChanged(t);
    }
}

void AACTextBar::backspace()
{
    int pos = m_edit->cursorPosition();
    if (pos == 0)
        return;

    QString t = m_edit->text();
    t.remove(pos - 1, 1);
    m_edit->setText(t);
    m_edit->setCursorPosition(pos - 1);
    emit textChanged(t);
}


void AACTextBar::appendWord(const QString& word)
{
    QString t = m_edit->text();
    if (!t.isEmpty())
        t += " ";
    t += word;

    m_edit->setText(t);
    m_edit->setCursorPosition(t.length());
    emit textChanged(t);
}
QString AACTextBar::lastWord() const
{
    if (!m_edit)
        return QString();

    QString t = m_edit->text().left(m_edit->cursorPosition()).trimmed();
    if (t.isEmpty())
        return QString();

    const QStringList parts = t.split(' ', Qt::SkipEmptyParts);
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
