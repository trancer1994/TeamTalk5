#include "AACSymbolGridScreen.h"
#include <QStyle>
#include "AACFocusManager.h"
#include "AACKeyButton.h"
#include "AACSymbolButton.h"
#include "AACFramework.h"
#include "AACInputController.h"
#include "AACPagedArea.h"
#include "AACPredictionEngine.h"
#include "AACVocabularyManager.h"

#include <QGridLayout>
#include <QLayoutItem>
#include <QTextBoundaryFinder>
#include <QVBoxLayout>

AACSymbolGridScreen::AACSymbolGridScreen(AACAccessibilityManager* aac,
                                         QWidget* parent)
    : AACScreenBase(aac, parent)
    , m_aac(aac)
{
    setScreenTitle(tr("Symbols"));

// What does not fit is on the next screenful, so the symbols stay big on every display
auto* outer = new QVBoxLayout(this);
outer->setContentsMargins(0, 0, 0, 0);
outer->setSpacing(0);

// Always there, whichever screenful of symbols is showing. Pressing it speaks the message.
m_writingKey = new AACKeyButton(QString(), m_aac, this);
m_writingKey->setWordWrap(true);
m_writingKey->setBreaksLongWords(true);
m_writingKey->setAccessibleDescription(tr("Speaks what you have written."));
connect(m_writingKey, &AACKeyButton::keyActivated, this, &AACSymbolGridScreen::speakRequested);
m_writingRow = new QHBoxLayout();
m_writingRow->setContentsMargins(8, 8, 8, 0);
m_writingRow->setSpacing(8);
m_writingRow->addWidget(m_writingKey, 1);

// Also always there, so a mistake can be put right without leaving the symbols
m_deleteKey = new AACKeyButton(tr("Delete"), m_aac, this);
m_deleteKey->setAccessibleName(tr("Delete last symbol"));
connect(m_deleteKey, &AACKeyButton::keyActivated, this, &AACSymbolGridScreen::deleteRequested);
m_writingRow->addWidget(m_deleteKey);
outer->addLayout(m_writingRow);
m_pinnedRow = new QHBoxLayout();
m_pinnedRow->setContentsMargins(8, 8, 8, 0);
m_pinnedRow->setSpacing(8);
outer->addLayout(m_pinnedRow);

m_area = new AACPagedArea(m_aac, this);
m_area->keepMoversBelow(); // the symbols are placed across the whole width
outer->addWidget(m_area, 1);
auto* root = m_area->column();

// Top row with Keyboard toggle
m_topRow = new QHBoxLayout();
m_keyboardButton = new AACKeyButton(tr("Keyboard"), m_aac, this);
m_topRow->setSpacing(8);
m_topRow->addWidget(m_keyboardButton);
m_topRow->addStretch(1);
m_backKey = new AACKeyButton(tr("Back"), m_aac, this);
m_backKey->setAccessibleDescription(tr("Goes back to the topics."));
m_backKey->hide();
m_topRow->insertWidget(1, m_backKey);
connect(m_backKey, &AACKeyButton::keyActivated, this, [this]() { goBack(); });
root->addLayout(m_topRow);
m_area->arrangeRow(m_topRow);

connect(m_keyboardButton, &AACKeyButton::keyActivated,
        this, [this]() { emit keyboardRequested(); });

// Grid layout
// AACFocus keeps the arrow keys, Home and End inside it
auto* grid = new QWidget(this);
grid->setProperty("aacList", true);
m_layout = new QGridLayout(grid);
    m_layout->setSpacing(12);
    m_layout->setContentsMargins(0, 0, 0, 0);
root->addWidget(grid);
m_area->fillWith(grid);

m_placeTimer.setSingleShot(true);
m_placeTimer.setInterval(0);
connect(&m_placeTimer, &QTimer::timeout, this, [this]() {
    placeSymbols();
    showWriting();
});

if (m_aac) {
    connect(m_aac, &AACAccessibilityManager::highContrastChanged,
            this, &AACSymbolGridScreen::onHighContrastChanged);
    // Words can be bigger or smaller afterwards
    connect(m_aac, &AACAccessibilityManager::modesChanged,
            this, [this]() { m_placeTimer.start(); });
}

rebuildGrid();

// The symbols follow the vocabulary, without starting the app again
m_rebuildTimer.setSingleShot(true);
m_rebuildTimer.setInterval(0);
connect(&m_rebuildTimer, &QTimer::timeout, this, &AACSymbolGridScreen::rebuildGrid);

if (m_aac) {
    connect(m_aac, &AACAccessibilityManager::activeCategoryChanged,
            this, [this]() {
        m_topic.clear();
        m_rebuildTimer.start();
    });
    if (m_aac->vocabularyManager())
        connect(m_aac->vocabularyManager(), &AACVocabularyManager::vocabularyChanged,
                this, [this]() { m_rebuildTimer.start(); });

    // AACInputController scans, slows down for fatigue and presses after a dwell.
    // The symbols only show how far the dwell is.
    if (m_aac->inputController())
        connect(m_aac->inputController(), &AACInputController::dwellProgressChanged,
                this, &AACSymbolGridScreen::showDwell);
}
}

QString AACSymbolGridScreen::contextualHelp() const
{
    return tr("Symbols. Choose a symbol to add it to your message. "
               "Press F4 for Keyboard. "
               "Your message is above the symbols. Press it, or F6, to speak it. "
               "Press F7 to clear your message. "
               "Press Delete to take away the last symbol. "
               "In a topic, Back or Escape goes to the topics. "
               "Press Escape to go back.");
}

// ------------------------------------------------------------
// AACScreenAdapter overrides
// ------------------------------------------------------------

QList<QWidget*> AACSymbolGridScreen::interactiveWidgets() const
{
    QList<QWidget*> widgets;
    for (auto* b : m_buttons)
        widgets.append(b);
    widgets.append(m_keyboardButton);
    widgets.append(m_writingKey);
    widgets.append(m_deleteKey);
    widgets.append(m_backKey); // last, as on every screen
    return widgets;
}

QList<QWidget*> AACSymbolGridScreen::primaryWidgets() const
{
    // For symbol grids, all buttons are primary AAC targets, and so is the way to the keyboard.
    QList<QWidget*> widgets;
    for (auto* b : m_buttons)
        widgets.append(b);
    widgets.append(m_keyboardButton);
    widgets.append(m_writingKey);
    widgets.append(m_deleteKey);
    widgets.append(m_backKey); // last, as on every screen
    return widgets;
}

QLayout* AACSymbolGridScreen::rootLayout() const
{
    return m_area->column();
}

// ------------------------------------------------------------
// Grid rebuild
// ------------------------------------------------------------

void AACSymbolGridScreen::rebuildGrid()
{
    // Clear old widgets
    QLayoutItem* item = nullptr;
    while ((item = m_layout->takeAt(0)) != nullptr) {
        if (QWidget* w = item->widget()) {
            w->hide();
            w->deleteLater();
        }
        delete item;
    }
    m_buttons.clear();

    if (!m_aac)
        return;

    // The Topic vocabulary starts with its topics. The words of one are behind its key.
    const bool topics = m_aac->activeCategory() == QLatin1String("topic") && m_topic.isEmpty();
    QVector<AACVocabItem> words;
    if (topics && m_aac->vocabularyManager())
        words = m_aac->vocabularyManager()->topics();
    const int topicCount = int(words.size());
    words += m_aac->words(m_topic.isEmpty() ? m_aac->activeCategory() : m_topic);
    setScreenTitle(m_topic.isEmpty() ? tr("Symbols")
                                     : tr("Symbols: %1").arg(m_topic.section(QLatin1Char('/'), 1)));
    m_backKey->setVisible(!m_topic.isEmpty());

    QWidget* landOn = nullptr;
    for (const AACVocabItem& itemData : std::as_const(words)) {
        AACSymbolButton* btn = new AACSymbolButton(
            itemData.label,
            itemData.iconPath,
            m_aac,
            m_layout->parentWidget()
        );

        btn->setWordWrap(true); // some are several words
        if (m_buttons.size() < topicCount) {
            //: %1 is a group of words, such as "Food"
            btn->setAccessibleName(tr("%1, topic").arg(itemData.label));
            btn->setAccessibleDescription(tr("Opens the symbols of this topic."));
            const QString category = itemData.category;
            connect(btn, &AACSymbolButton::symbolActivated,
                    this, [this, category]() { openTopic(category); });
            if (category == m_landOn)
                landOn = btn;
        } else {
            connect(btn, &AACSymbolButton::symbolActivated,
                    this, &AACSymbolGridScreen::onSymbolClicked);
        }

        btn->show();
        btn->installEventFilter(this); // for dwell
        m_buttons.append(btn);
    }
    setSemanticHighlight(m_semanticTag);
    m_columns = 0; // the new ones need places
    placeSymbols();
    onHighContrastChanged(m_aac->highContrastEnabled());
    publishScanningLayout();
    if (isVisible() && m_aac->layoutEngine())
        m_aac->layoutEngine()->applyLayout(this);
    m_placeTimer.start(); // when the words have their final size
    if (m_moveFocus && !m_buttons.isEmpty())
        m_aac->focusManager()->focusOn(landOn ? landOn : m_buttons.first());
    m_moveFocus = false;
    m_aac->focusManager()->controlsChanged();
}

// Eight across, as in core48.json, for as long as each symbol has plenty of room.
// Narrow displays get four or fewer, but never a symbol that is too small for its word.
int AACSymbolGridScreen::columnsThatFit() const
{
    int smallest = 100;
    for (const AACSymbolButton* symbol : m_buttons)
        smallest = qMax(smallest, qMax(symbol->minimumWidth(), symbol->minimumSizeHint().width()));

    const QMargins margins = m_area->column()->contentsMargins();
    const int gap = m_layout->spacing();
    const int room = width() - margins.left() - margins.right() + gap;
    const int roomy = room / (qMax(150, smallest) + gap);
    return roomy >= 4 ? qMin(roomy, 8) : qBound(1, room / (smallest + gap), 4);
}

void AACSymbolGridScreen::openTopic(const QString& category)
{
    m_topic = category;
    m_landOn.clear();
    m_moveFocus = true;
    // A second tap, or a pointer that is still there, must not press a symbol of the topic
    QWidget* symbols = m_layout->parentWidget();
    symbols->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    QTimer::singleShot(1000, symbols, [symbols]() {
        symbols->setAttribute(Qt::WA_TransparentForMouseEvents, false);
    });
    m_rebuildTimer.start(); // after the key that was pressed has finished
}

bool AACSymbolGridScreen::goBack()
{
    if (m_topic.isEmpty())
        return false;
    const QString from = m_topic;
    openTopic(QString());
    m_landOn = from;
    return true;
}

// Keyboard, and Back in a topic, are beside the message when there is room, so there is
// more room for symbols. On an upright phone they stay in reach in a topic, which can be long.
void AACSymbolGridScreen::placeKeys()
{
    QHBoxLayout* row = width() >= 600 ? m_writingRow
        : !m_topic.isEmpty() && height() >= 600 ? m_pinnedRow : m_topRow;
    if (row->indexOf(m_keyboardButton) >= 0)
        return;
    for (QHBoxLayout* old : {m_writingRow, m_pinnedRow, m_topRow}) {
        old->removeWidget(m_keyboardButton);
        old->removeWidget(m_backKey);
    }
    const int at = row == m_writingRow ? row->count() : 0;
    row->insertWidget(at, m_keyboardButton);
    row->insertWidget(at + 1, m_backKey);
    m_keyboardButton->show();
    m_backKey->setVisible(!m_topic.isEmpty());
}

// A symbol with a long word, or with so many words that it would be taller than the display,
// takes more than one column. The others stay beside each other. Gives back the whole height.
int AACSymbolGridScreen::arrangeSymbols(int columns, QVector<Place>& places, QVector<int>& heights) const
{
    const QMargins margins = m_area->column()->contentsMargins();
    const int gap = m_layout->spacing();
    const int one = (width() - margins.left() - margins.right() + gap) / columns - gap;
    const int room = qMax(100, m_area->roomForOne() - 4);

    places.clear();
    heights.clear();
    int row = 0;
    int column = 0;
    for (const AACSymbolButton* symbol : m_buttons) {
        // On a very short display even one line of words can be a little too tall
        const int allowed = qMax(room, 88 + symbol->fontMetrics().height());
        const int widest = qMax(symbol->minimumWidth(), symbol->minimumSizeHint().width());
        int wide = 1;
        int height = 0;
        for (;; ++wide) {
            const int width = wide * (one + gap) - gap;
            // Bigger or longer words must not make the picture above them smaller
            height = qMax(100, 88 + symbol->fontMetrics().boundingRect(QRect(0, 0, width - 20, 10000),
                                        Qt::AlignCenter | Qt::TextWordWrap, symbol->text()).height());
            if (wide == columns || (width >= widest && height <= allowed))
                break;
        }
        if (column + wide > columns) {
            ++row;
            column = 0;
        }
        if (row == heights.size())
            heights << 0;
        heights[row] = qMax(heights.at(row), height);
        places << Place{row, column, wide};
        column += wide;
    }
    int all = 0;
    for (int height : std::as_const(heights))
        all += height + gap;
    return all;
}

void AACSymbolGridScreen::placeSymbols()
{
    placeKeys();

    int columns = columnsThatFit();
    QVector<Place> places;
    QVector<int> heights;
    const int all = arrangeSymbols(columns, places, heights);
    // A few long words must not make everything else a long way down
    for (int more = columns + 1, best = all * 9 / 10; more <= 8; ++more) {
        QVector<Place> otherPlaces;
        QVector<int> otherHeights;
        const int margin = 2 * m_layout->spacing();
        if ((width() - margin) / more - m_layout->spacing() < (more > 4 ? 150 : 100))
            break;
        const int other = arrangeSymbols(more, otherPlaces, otherHeights);
        if (other < best) {
            best = other;
            columns = more;
            places = otherPlaces;
            heights = otherHeights;
        }
    }
    if (columns == m_columns && heights == m_rowHeights && places == m_places)
        return;
    m_places = places;
    m_columns = columns;
    m_rowHeights = heights;

    while (QLayoutItem* item = m_layout->takeAt(0))
        delete item; // the symbols themselves stay
    for (int i = 0; i < m_buttons.size(); ++i)
        m_layout->addWidget(m_buttons.at(i), places.at(i).row, places.at(i).column, 1, places.at(i).columns);
    for (int column = 0; column < qMax(8, m_layout->columnCount()); ++column)
        m_layout->setColumnStretch(column, column < columns ? 1 : 0);
    const int rows = int(heights.size());
    for (int row = 0; row < qMax(rows, m_layout->rowCount()); ++row)
        m_layout->setRowMinimumHeight(row, row < rows ? heights.at(row) : 0);
    if (m_aac && m_aac->focusManager())
        m_aac->focusManager()->controlsChanged(); // Up and Down have other neighbours now
}

void AACSymbolGridScreen::setWriting(const QString& text, const QString& title)
{
    m_writing = text;
    m_writingTitle = title;
    m_placeTimer.start(); // several changes in a row are shown, and read, once
}

// A long message shows its end, where the next symbol goes. Pressing the key speaks all of it.
void AACSymbolGridScreen::showWriting()
{
    const QString words = m_writing.simplified();
    const QString title = m_writingTitle.isEmpty() ? tr("Your message") : m_writingTitle;
    m_writingKey->setAccessibleName(words.isEmpty() ? tr("%1, empty").arg(title)
                                                    : tr("%1: %2").arg(title, words));
    m_writingKey->setText(words.isEmpty() ? tr("%1 is empty").arg(title) : words.right(1));

    // One line on a display that is not tall, so the symbols keep their room
    const int lines = height() >= 600 ? 2 : 1;
    const int line = m_writingKey->fontMetrics().lineSpacing();
    const int tall = qMax(qMax(60, lines * line + 32), m_writingKey->sizeHint().height());
    m_writingKey->setFixedHeight(tall); // Large targets sets heights too
    for (AACKeyButton* key : {m_deleteKey, m_keyboardButton, m_backKey}) {
        key->setWordWrap(true); // as tall as the message beside it
        key->setMinimumHeight(qMax(key->minimumHeight(), AACPagedArea::KeyHeight));
    }
    m_writingRow->activate(); // the keys beside it take some of the width
    if (words.isEmpty())
        return;

    const int wide = m_writingKey->width();
    const auto fits = [&](const QString& shown) {
        m_writingKey->setText(shown);
        return m_writingKey->heightForWidth(wide) <= tall;
    };
    QString end = words;
    if (fits(end))
        return;
    end = end.right(400); // more than any display has room for
    const QString more = QStringLiteral("\u2026 ");
    for (int space = int(end.indexOf(QLatin1Char(' '))); space >= 0; space = int(end.indexOf(QLatin1Char(' ')))) {
        end = end.mid(space + 1);
        if (fits(more + end))
            return;
    }
    if (fits(end))
        return; // the whole last word matters more than the dots
    // One very long word
    QTextBoundaryFinder letters(QTextBoundaryFinder::Grapheme, end);
    for (qsizetype from = letters.toNextBoundary(); from > 0 && from < end.size(); from = letters.toNextBoundary())
        if (fits(more + end.mid(from)))
            return;
}

void AACSymbolGridScreen::resizeEvent(QResizeEvent* event)
{
    AACScreenBase::resizeEvent(event);
    placeSymbols();
    m_placeTimer.start();
}

void AACSymbolGridScreen::showEvent(QShowEvent* event)
{
    AACScreenBase::showEvent(event);
    m_placeTimer.start();
}

void AACSymbolGridScreen::publishScanningLayout()
{
    if (!m_aac)
        return;

    QVector<QVector<QWidget*>> layout;

    QVector<QWidget*> row;
    for (auto* b : m_buttons)
        row.append(b);

    if (!row.isEmpty())
        layout.append(row);

    m_aac->setKeyboardScanningLayout(layout);
}

// ------------------------------------------------------------
// Symbol activation
// ------------------------------------------------------------

void AACSymbolGridScreen::onHighContrastChanged(bool enabled)
{
    for (auto* b : m_buttons) {
        if (!b) continue;
        b->setProperty("aacHighContrast", enabled);
        b->setHighlighted(AACFocusManager::hasFocus(b));
    }
}
// Marks the symbols that mean the same as what is being written. Nothing changes in
// fatigue mode, where there should be less to look at.
void AACSymbolGridScreen::setSemanticHighlight(const QString& tag)
{
    m_semanticTag = tag;
    const auto* engine = m_aac ? m_aac->predictionEngine() : nullptr;
    const bool on = engine && !tag.isEmpty() && !m_aac->modes().fatigueMode;
    // The same colours as AACLayoutEngine
    const QColor color(tag.startsWith("emotion_") ? "#ff4080" : tag.startsWith("need_") ? "#ffb000" : "#ff8800");
    for (AACSymbolButton* symbol : std::as_const(m_buttons))
        symbol->setSemanticHighlighted(on && engine->semanticTagForToken(symbol->text()) == tag, color);
}

void AACSymbolGridScreen::onSymbolClicked(const QString& label)
{
    emit symbolActivated(label);

    if (m_aac && m_aac->predictionEngine()) {
        const QString trimmed = label.trimmed();
        if (!trimmed.isEmpty())
            m_aac->predictionEngine()->learnUtterance(trimmed);
    }
}
// The ring around a symbol while somebody rests on it
void AACSymbolGridScreen::showDwell(QWidget* target, float progress)
{
    auto* symbol = qobject_cast<AACSymbolButton*>(target);
    if (!symbol || !m_buttons.contains(symbol) || m_aac->modes().curatedStripDwell)
        return; // with curated strip dwell, every AACKeyButton draws its own
    if (progress <= 0.0f) {
        symbol->cancelDwell();
        return;
    }
    if (!symbol->property("aacDwellActive").toBool())
        symbol->startDwell();
    symbol->updateDwellProgress(progress);
}
