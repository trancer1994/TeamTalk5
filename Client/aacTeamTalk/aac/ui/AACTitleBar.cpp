#include "AACTitleBar.h"
#include <QEvent>
#include <QHBoxLayout>

static constexpr int kReadingMs = 30000; // time enough to notice it, and to read it slowly

AACTitleBar::AACTitleBar(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(12, 5, 12, 5);
    layout->setSpacing(12);

    m_label = new QLabel("-", this);
    m_label->setStyleSheet("font-size: 20px; font-weight: 600;");

    m_label->setTextFormat(Qt::PlainText); // it can be what somebody is typing
    m_label->setMinimumWidth(1); // a long title is shortened, and never makes the window wider
    layout->addWidget(m_label, 1);

    // The other way round from the title: light on dark, or dark on light.
    // In high contrast, aac-highcontrast.qss does this.
    m_notice = new QLabel(this);
    m_notice->setProperty("aacNotice", true);
    m_notice->setAutoFillBackground(true);
    colourNotice();
    QFont font = m_notice->font();
    font.setPixelSize(20);
    font.setWeight(QFont::DemiBold);
    m_notice->setFont(font);
    m_notice->setContentsMargins(8, 2, 8, 2);
    m_notice->setMinimumWidth(1); // it must never make the window wider
    m_notice->hide();
    layout->addWidget(m_notice);

    m_noticeTimer.setSingleShot(true);
    m_noticeTimer.setInterval(kReadingMs);
    connect(&m_noticeTimer, &QTimer::timeout, this, [this] {
        m_covering = false;
        if (m_passing)
            m_words.clear();
        makeRoom();
    });
    keepHeight();
}

void AACTitleBar::setTitle(const QString &title)
{
    // A title that changes is needed now. It is also where people see what they are typing.
    if (title != m_title && m_label->isHidden())
        m_covering = false;
    m_title = title;
    m_label->setAccessibleName(title);
    makeRoom();
}

void AACTitleBar::showNotice(const QString &symbol, const QString &words, const QString &fewWords, bool passing)
{
    m_symbol = symbol;
    m_words = words;
    m_fewWords = fewWords;
    m_passing = passing;
    m_covering = !words.isEmpty();
    m_notice->setAccessibleName(words);
    if (words.isEmpty())
        m_noticeTimer.stop();
    else
        m_noticeTimer.start();
    makeRoom();
}

void AACTitleBar::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    makeRoom();
}

void AACTitleBar::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::StyleChange || event->type() == QEvent::FontChange)
        keepHeight();
    // Once the change is complete. High contrast puts old colours back when it is turned off.
    if (event->type() == QEvent::StyleChange || event->type() == QEvent::PaletteChange)
        QMetaObject::invokeMethod(this, &AACTitleBar::colourNotice, Qt::QueuedConnection);
}

void AACTitleBar::colourNotice()
{
    QPalette colours = palette();
    colours.setColor(QPalette::Window, palette().color(QPalette::WindowText));
    colours.setColor(QPalette::WindowText, palette().color(QPalette::Window));
    m_notice->setPalette(colours);
}

// As tall without a notice as with one
void AACTitleBar::keepHeight()
{
    m_label->ensurePolished();
    m_notice->ensurePolished();
    const QMargins margins = layout()->contentsMargins();
    // The symbols can be taller than the words
    const QString notice = m_notice->text();
    m_notice->setText(QStringLiteral("⚠ ✓"));
    const int noticeHeight = m_notice->sizeHint().height();
    m_notice->setText(notice);
    setMinimumHeight(qMax(m_label->sizeHint().height(), noticeHeight)
                     + margins.top() + margins.bottom());
    makeRoom();
}

int AACTitleBar::widthOf(QLabel *label, const QString &text) const
{
    label->setText(text);
    return label->sizeHint().width();
}

void AACTitleBar::makeRoom()
{
    const QMargins margins = layout()->contentsMargins();
    int room = width() - margins.left() - margins.right();
    const int title = widthOf(m_label, m_title);

    if (!m_words.isEmpty()) {
        room -= layout()->spacing();
        // Every widthOf leaves the notice as it was measured
        const int whole = widthOf(m_notice, m_symbol + QLatin1Char(' ') + m_words);
        bool both = title + whole <= room;
        // Few words are better than many with the end cut off
        if (m_covering && whole > room + layout()->spacing())
            widthOf(m_notice, m_symbol + QLatin1Char(' ') + m_fewWords);
        if (!both && !m_covering) {
            if (title + widthOf(m_notice, m_symbol + QLatin1Char(' ') + m_fewWords) > room)
                widthOf(m_notice, m_symbol);
            both = true;
        }
        m_label->setVisible(both);
        room -= m_notice->sizeHint().width();
    } else {
        m_notice->clear();
        m_label->setVisible(true);
    }
    m_notice->setVisible(!m_words.isEmpty());

    // From the middle, so that the start and the newest letters are both there
    if (title > room) {
        const QFontMetrics metrics = m_label->fontMetrics();
        const int edges = title - metrics.horizontalAdvance(m_title);
        m_label->setText(metrics.elidedText(m_title, Qt::ElideMiddle, qMax(0, room - edges)));
    }
}
