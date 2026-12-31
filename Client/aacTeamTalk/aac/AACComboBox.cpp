#include "AACComboBox.h"
#include "AACFocusManager.h"
#include "AACElementRegistry.h"
#include "AACFramework.h"
#include "AACInputController.h"
#include "AACKeyButton.h"
#include "AACFramework.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QEnterEvent>
#include <QListView>
#include <QStyleOptionComboBox>
#include <QStylePainter>
#include <QStyledItemDelegate>
#include <QTimer>

AACComboBox::AACComboBox(AACAccessibilityManager* aac,
                         QWidget* parent)
    : QComboBox(parent)
    , m_aac(aac)
{
    setFocusPolicy(Qt::NoFocus);
    connect(this, &QComboBox::currentTextChanged, this, [this](const QString& text) {
        setProperty("aacValue", text);
        // Afterwards, so that a list of voices is heard in the voice just chosen
        if (AACFocusManager::hasFocus(this))
            QTimer::singleShot(0, this, [this]() { sayValue(currentText()); });
    });
    // Going through the open list, before anything is chosen
    connect(this, &QComboBox::textHighlighted, this, [this](const QString& text) {
        if (view()->isVisible())
            sayValue(text);
    });
}

void AACComboBox::choose()
{
    if (m_aac && count() > 0)
        emit m_aac->changeValueRequested(this);
}

// Only when the person changes it here, not when a preset or another screen does
void AACComboBox::sayValue(const QString& value)
{
    if (m_aac && m_aac->speechEngine() && m_aac->registry() && AACFocusManager::hasFocus(this))
        m_aac->speechEngine()->speakValue(value, m_aac->registry()->nameOf(this));
}

bool AACComboBox::event(QEvent* e)
{
    if (e->type() == QEvent::Polish && !qApp->styleSheet().isEmpty())
        AACLayoutEngine::keepOwnSize(this);
    return QComboBox::event(e);
}

void AACComboBox::enterEvent(QEnterEvent* event)
{
    QComboBox::enterEvent(event);

    emit hovered(this);

    if (!m_aac)
        return;

    // --- Dwell activation ---
    // This comes first, because it moves AACFocus here and that gives the name to say
    const bool wasHere = AACFocusManager::hasFocus(this);
    if (m_aac->modes().dwell &&
        m_aac->modes().curatedStripDwell)
    {
        m_aac->inputController()->startDwellOn(this);
    }
    const bool arrived = !wasHere && AACFocusManager::hasFocus(this);

    // --- AAC metadata speech ---
    // In help mode, moving AACFocus here has already said the help
    if (m_aac->registry() && !(arrived && m_aac->modes().helpMode)) {
        auto md = m_aac->registry()->metadata(this);
        if (!md.helpText.isEmpty() &&
            m_aac->speechEngine() &&
            !m_aac->modes().fatigueMode)
        {
            m_aac->speechEngine()->speakHelp(md.helpText, arrived);
        }
    }
}

void AACComboBox::setWordWrap(bool on)
{
    m_wordWrap = on;
    QSizePolicy policy = sizePolicy();
    policy.setHeightForWidth(on);
    policy.setVerticalPolicy(on ? QSizePolicy::Minimum : QSizePolicy::Fixed);
    setSizePolicy(policy);
    updateGeometry();
}

// What is left for the words after the borders, padding and arrow
int AACComboBox::roomForWords(int width) const
{
    int longest = 0;
    for (int i = 0; i < count(); ++i)
        longest = qMax(longest, fontMetrics().horizontalAdvance(itemText(i)));
    return width - (sizeHint().width() - longest);
}

// Goes by the longest choice, so the list keeps its size whichever one is chosen
int AACComboBox::linesFor(int width) const
{
    int lines = 1;
    for (int i = 0; i < count(); ++i)
        lines = qMax(lines, 1 + int(AACKeyButton::wrapWords(itemText(i), fontMetrics(), roomForWords(width)).count('\n')));
    return lines;
}

int AACComboBox::heightForWidth(int width) const
{
    return m_wordWrap ? sizeHint().height() + (linesFor(width) - 1) * fontMetrics().lineSpacing() : -1;
}

QSize AACComboBox::minimumSizeHint() const
{
    if (!m_wordWrap)
        return QComboBox::minimumSizeHint();
    int longestWord = 0;
    for (int i = 0; i < count(); ++i) {
        const QStringList words = itemText(i).split(' ');
        for (const QString& word : words)
            longestWord = qMax(longestWord, fontMetrics().horizontalAdvance(word));
    }
    return QSize(longestWord + sizeHint().width() - roomForWords(sizeHint().width()), sizeHint().height());
}

void AACComboBox::showPopup()
{
    // The open list is as wide as this control, so long choices need the same extra lines
    const int lines = m_wordWrap ? linesFor(width()) : 1;
    auto* choices = qobject_cast<QListView*>(view());
    if (choices)
        choices->setWordWrap(lines > 1);
    // Some systems draw the list like a menu, which ignores the bigger size
    if ((m_largeTarget || lines > 1) && !m_bigChoices) {
        m_bigChoices = new QStyledItemDelegate(this);
        setItemDelegate(m_bigChoices);
    }
    for (int i = 0; i < count(); ++i) {
        const int words = lines * fontMetrics().lineSpacing() + 12;
        const int tall = m_largeTarget ? qMax(words, minimumHeight()) : words;
        setItemData(i, m_largeTarget || lines > 1 ? QVariant(QSize(0, tall)) : QVariant(), Qt::SizeHintRole);
    }
    QComboBox::showPopup();
}

void AACComboBox::paintEvent(QPaintEvent* event)
{
    if (!m_wordWrap || linesFor(width()) == 1) {
        QComboBox::paintEvent(event);
    } else {
        QStylePainter p(this);
        QStyleOptionComboBox look;
        initStyleOption(&look);
        p.drawComplexControl(QStyle::CC_ComboBox, look);
        look.currentText = AACKeyButton::wrapWords(look.currentText, fontMetrics(), roomForWords(width()));
        p.drawControl(QStyle::CE_ComboBoxLabel, look);
    }

    // aac-highcontrast.qss draws it in high contrast
    if (property("aacFocus").toBool() && !(m_aac && m_aac->highContrastEnabled())) {
        QPainter p(this);
        AACKeyButton::drawHighlight(p, rect());
    }
}
