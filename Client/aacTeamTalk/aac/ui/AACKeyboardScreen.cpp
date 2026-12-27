#include "AACKeyboardScreen.h"
#include "AACFocusManager.h"
#include "AACKeyButton.h"
#include "AACFramework.h"
#include "AACInputController.h"
#include "AACEarconRouter.h"
#include <QKeyEvent>
#include <QScreen>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QTimer>
#include <QSizePolicy>

// =====================================================
//  LETTER + PUNCTUATION VARIANT TABLES (shift-aware)
// =====================================================

static const QHash<QChar, QVector<QChar>> LETTER_VARIANTS = {
    { u'a', { u'á',u'à',u'â',u'ä',u'ã',u'å',u'ā',u'æ' } },
    { u'b', { u'ƀ',u'ɓ',u'β' } },
    { u'c', { u'ç',u'ć',u'č',u'ĉ',u'ċ' } },
    { u'd', { u'ď',u'đ',u'ɗ' } },
    { u'e', { u'é',u'è',u'ê',u'ë',u'ē',u'ė',u'ę' } },
    { u'f', { u'ƒ' } },
    { u'g', { u'ğ',u'ĝ',u'ġ',u'ģ' } },
    { u'h', { u'ĥ',u'ħ' } },
    { u'i', { u'í',u'ì',u'î',u'ï',u'ī',u'į',u'ı' } },
    { u'j', { u'ĵ' } },
    { u'k', { u'ķ',u'ĸ' } },
    { u'l', { u'ĺ',u'ļ',u'ľ',u'ŀ',u'ł' } },
    { u'm', { u'ɱ' } },
    { u'n', { u'ñ',u'ń',u'ň',u'ņ',u'ŋ' } },
    { u'o', { u'ó',u'ò',u'ô',u'ö',u'õ',u'ō',u'ø',u'œ' } },
    { u'p', { u'þ',u'ƥ' } },
    { u'r', { u'ŕ',u'ř',u'ŗ' } },
    { u's', { u'ś',u'š',u'ş',u'ŝ',u'ș' } },
    { u't', { u'ť',u'ţ',u'ŧ',u'ț' } },
    { u'u', { u'ú',u'ù',u'û',u'ü',u'ū',u'ů',u'ű',u'ų' } },
    { u'w', { u'ŵ' } },
    { u'y', { u'ý',u'ÿ',u'ŷ' } },
    { u'z', { u'ź',u'ž',u'ż' } }
};

static const QHash<QChar, QVector<QChar>> PUNCT_VARIANTS = {
    { u'.', { u'…',u'•',u'·' } },
    { u',', { u'‚',u'¸' } },
    { u'!', { u'¡' } },
    { u'?', { u'¿' } },
    { u'"', { u'“',u'”',u'„',u'‟' } },
    { u'\'', { u'‘',u'’',u'‚',u'‛' } },
    { u'-', { u'–',u'—',u'‑' } },
    { u'(', { u'〔',u'【',u'『',u'（' } },
    { u')', { u'〕',u'】',u'』',u'）' } },
    { u'/', { u'⁄',u'∕' } },
    { u':', { u'ː',u'꞉' } },
    { u';', { u';' } }
};

// =====================================================
//  Variant resolver (shift-aware, base included)
// =====================================================

static QVector<QChar> resolveVariants(QChar base, bool shiftOn)
{
    QVector<QChar> out;

    // Always include the base character first
    out.append(shiftOn ? base.toUpper() : base.toLower());

    const QChar lower = base.toLower();

    if (LETTER_VARIANTS.contains(lower)) {
        const QVector<QChar> variants = LETTER_VARIANTS.value(lower);

        if (!shiftOn) {
            out += variants;
        } else {
            QVector<QChar> upper;
            upper.reserve(variants.size());
            for (QChar c : variants)
                upper.append(c.toUpper());
            out += upper;
        }
        return out;
    }

    if (PUNCT_VARIANTS.contains(base)) {
        out += PUNCT_VARIANTS.value(base);
        return out;
    }

    return out;
}

// =====================================================
//  Curated Symbol Strip (always visible)
// =====================================================

static const QStringList CURATED_SYMBOLS = {
    "🙂","😢","😡","😱",
    "👍","👎","❤️","❓",
    "💧","🍽️","🛏️","🆘",
    "👋","🙏","🙇","🤝"
};

// =====================================================
//  Symbol ↔ semantic helpers
// =====================================================

static QChar punctuationForSymbol(const QString& sym)
{
    if (sym == "❓") return '?';
    if (sym == "❤️") return '.';
    if (sym == "👋") return QChar(); // no direct punctuation, just semantic
    if (sym == "😢") return QChar();
    return QChar();
}
static QString semanticTagForSymbol(const QString& item)
{
    if (item == "🙂") return "emotion_happy";
    if (item == "😢") return "emotion_sad";
    if (item == "😡") return "emotion_angry";
    if (item == "😱") return "emotion_scared";

    if (item == "👍") return "yes";
    if (item == "👎") return "no";
    if (item == "❤️") return "love";
    if (item == "❓") return "question";

    if (item == "💧") return "need_water";
    if (item == "🍽️") return "need_food";
    if (item == "🛏️") return "need_rest";
    if (item == "🆘") return "need_help";

    if (item == "👋") return "hello";
    if (item == "🙏") return "please";
    if (item == "🙇") return "sorry";
    if (item == "🤝") return "thank_you";

    return QString();
}

static QString symbolForSemanticTag(const QString& tag)
{
    const QString t = tag.toLower();

    if (t == "emotion_happy")  return "🙂";
    if (t == "emotion_sad")    return "😢";
    if (t == "emotion_angry")  return "😡";
    if (t == "emotion_scared") return "😱";

    if (t == "yes")      return "👍";
    if (t == "no")       return "👎";
    if (t == "love")     return "❤️";
    if (t == "question") return "❓";

    if (t == "need_water") return "💧";
    if (t == "need_food")  return "🍽️";
    if (t == "need_rest")  return "🛏️";
    if (t == "need_help")  return "🆘";

    if (t == "hello")      return "👋";
    if (t == "please")     return "🙏";
    if (t == "sorry")      return "🙇";
    if (t == "thank_you")  return "🤝";

    return QString();
}
// =====================================================
//  Popup builder using AACKeyButton (with base char)
// =====================================================

QWidget* AACKeyboardScreen::buildPopupForKey(AACKeyButton* btn)
{
    QWidget* popup = new QWidget(this, Qt::Popup);
    popup->setAttribute(Qt::WA_StyledBackground, true);
    popup->setAttribute(Qt::WA_DeleteOnClose);
    popup->setAccessibleName(tr("Other versions of %1").arg(btn->text()));

    popup->setStyleSheet(
        "color: #FFFFFF;"
        "background: #000000;"
        "border: 3px solid #FFFFFF;"
        "padding: 6px;"
    );

    auto* layout = new QHBoxLayout(popup);
    layout->setSpacing(4);
    layout->setContentsMargins(6, 6, 6, 6);

    const QString text = btn->text();
    if (text.isEmpty())
        return popup;

    const bool shiftOn = m_shift;
    const QVector<QChar> variants = resolveVariants(text.at(0), shiftOn);

    for (QChar v : variants) {
        auto* opt = new AACKeyButton(QString(v), m_accessibility, popup);
        opt->setObjectName("popupKey");
        opt->setFixedSize(64, 64);

        connect(opt, &AACKeyButton::keyActivated, this, [this, v, popup]() {
            popup->close();
            emit characterTyped(QString(v));
            if (m_shift && !m_capsLock)
                toggleShift();
        });

        layout->addWidget(opt);
    }

    return popup;
}

// Holding a key opens its other versions, such as á and à for "a"
void AACKeyboardScreen::addVariants(AACKeyButton* btn)
{
    if (btn->text().size() != 1 || resolveVariants(btn->text().at(0), false).size() < 2)
        return;

    connect(btn, &AACKeyButton::longPressed, this, [this, btn]() {
        QWidget* popup = buildPopupForKey(btn);
        popup->adjustSize();

        // Above the key, or below it if there is no room, and always on the screen
        const QRect area = btn->screen()->availableGeometry();
        QPoint place = btn->mapToGlobal(QPoint(0, -popup->height()));
        if (place.y() < area.top())
            place = btn->mapToGlobal(QPoint(0, btn->height()));
        place.setX(qMax(area.left(), qMin(place.x(), area.right() - popup->width())));
        popup->move(place);
        popup->show(); // AACFocus moves into it, and back to this key when it closes
    });
}

// =====================================================
//  Constructor / basic wiring
// =====================================================

static QWidget* createSpacer(QWidget* parent)
{
    auto* w = new QWidget(parent);
    w->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    return w;
}

AACKeyboardScreen::AACKeyboardScreen(AACAccessibilityManager* accessibility,
                                     QWidget* parent)
    : QWidget(parent)
    , m_accessibility(accessibility)
{
    m_inputController = m_accessibility->inputController(); // shared by the whole app

    m_highContrast = m_accessibility->highContrastEnabled();
    connect(m_accessibility, &AACAccessibilityManager::highContrastChanged,
            this, &AACKeyboardScreen::onHighContrastChanged);
    connect(m_accessibility, &AACAccessibilityManager::modesChanged,
            this, &AACKeyboardScreen::applyLargeTargets, Qt::QueuedConnection); // after the stylesheet has changed

    populateLettersRows();
    populateNumbersRows();
    populateSymbolsRows();
    populateGridItems();

    buildUi();
    rebuildKeyboard();
    applyVisualSettings();

    QVector<QVector<QWidget*>> layoutVector = m_inputController->extractLayoutVector(m_keyboardGrid);
m_accessibility->setKeyboardScanningLayout(layoutVector);

connect(m_inputController, &AACInputController::activationRequested,
        this, [this](AACKeyButton* btn) {
            const QString text = btn->text();
            if (!handleEditingButton(text))
                handleKeyButtonActivated(text);
        });
}

QString AACKeyboardScreen::contextualHelp() const
{
    return tr("AACKeyboard. "
               "Type to enter text. "
               "Press F6 to speak your message. "
               "Press Escape to go back.");
}
AACKeyboardScreen::~AACKeyboardScreen() = default;

void AACKeyboardScreen::populateLettersRows()
{
    m_lettersRows.clear();

    // Lowercase QWERTY, three rows
    m_lettersRows << (QStringList()
                      << "q" << "w" << "e" << "r" << "t" << "y" << "u" << "i" << "o" << "p");

    m_lettersRows << (QStringList()
                      << "a" << "s" << "d" << "f" << "g" << "h" << "j" << "k" << "l");

    m_lettersRows << (QStringList()
                      << "z" << "x" << "c" << "v" << "b" << "n" << "m");
}

void AACKeyboardScreen::populateNumbersRows()
{
    m_numbersRows.clear();

    // Numbers row
    m_numbersRows << (QStringList()
                      << "1" << "2" << "3" << "4" << "5" << "6" << "7" << "8" << "9" << "0");

    // Common symbols / currency / punctuation
    m_numbersRows << (QStringList()
                      << "-" << "/" << ":" << ";" << "(" << ")" << "£" << "&" << "@");

    m_numbersRows << (QStringList()
                      << "\"" << "." << "," << "?" << "!" << "'");
}

void AACKeyboardScreen::populateSymbolsRows()
{
    m_symbolsRows.clear();

    // Brackets, math, misc
    m_symbolsRows << (QStringList()
                      << "[" << "]" << "{" << "}" << "#" << "%" << "^" << "*" << "+");

    m_symbolsRows << (QStringList()
                      << "_" << "\\" << "|" << "~" << "<" << ">" << "=");
}

void AACKeyboardScreen::populateGridItems()
{
    m_gridItems.clear();

    // Emotions
    m_gridItems << "🙂" << "😢" << "😡" << "😱";

    // Social / yes-no / question
    m_gridItems << "👍" << "👎" << "❤️" << "❓";

    // Needs
    m_gridItems << "💧" << "🍽️" << "🛏️" << "🆘";

    // Conversation
    m_gridItems << "👋" << "🙏" << "🙇" << "🤝";

    // Editing / navigation (semantic actions)
    m_gridItems << tr("Left")
                << tr("Right")
<< tr("Word Left") 
<< tr("Word Right")
                << tr("Clear")
                << tr("Delete word")
                << tr("Clear sentence");
}
// =====================================================
//  UI construction
// =====================================================

void AACKeyboardScreen::buildUi()
{
    m_mainLayout = new QVBoxLayout(this);
    m_mainLayout->setContentsMargins(0, 0, 0, 0);
    m_mainLayout->setSpacing(0);

    // Top row
    m_topRowWidget = new QWidget(this);
m_topRowWidget->setObjectName("topRowWidget");
    m_topRowLayout = new QHBoxLayout(m_topRowWidget);
    m_topRowLayout->setContentsMargins(4, 4, 4, 4);
    m_topRowLayout->setSpacing(4);

    buildTopRow();
    m_mainLayout->addWidget(m_topRowWidget);

    // Curated symbol strip (always visible)
    m_curatedStripWidget = new QWidget(this);
m_curatedStripWidget->setObjectName("curatedStripWidget");
    auto* curatedLines = new QVBoxLayout(m_curatedStripWidget);
    curatedLines->setContentsMargins(4, 0, 4, 0);
    curatedLines->setSpacing(4);
    m_curatedStripLayout = new QHBoxLayout();
    m_curatedStripLayout->setSpacing(4);
    curatedLines->addLayout(m_curatedStripLayout);
    m_curatedStripSecondLine = new QHBoxLayout(); // empty unless the symbols are too wide
    m_curatedStripSecondLine->setSpacing(4);
    curatedLines->addLayout(m_curatedStripSecondLine);

    buildCuratedSymbolStrip();
    m_mainLayout->addWidget(m_curatedStripWidget);

    // Keyboard area
    m_keyboardWidget = new QWidget(this);
m_keyboardWidget->setObjectName("keyboardWidget");
    m_keyboardLayout = new QVBoxLayout(m_keyboardWidget);
    m_keyboardLayout->setContentsMargins(4, 0, 4, 0);
    m_keyboardLayout->setSpacing(4);

    buildKeyboardArea();
    m_mainLayout->addWidget(m_keyboardWidget, 1);

    // Control row
    m_controlRowWidget = new QWidget(this);
    m_controlRowLayout = new QHBoxLayout(m_controlRowWidget);
    m_controlRowLayout->setContentsMargins(4, 4, 4, 4);
    m_controlRowLayout->setSpacing(4);

    buildControlRow();
    m_mainLayout->addWidget(m_controlRowWidget);
}
void AACKeyboardScreen::buildTopRow()
{
    m_lettersModeButton = new AACKeyButton(tr("ABC"), m_accessibility, m_topRowWidget);
m_lettersModeButton->setObjectName("lettersModeButton");
    m_numbersModeButton = new AACKeyButton(tr("123"), m_accessibility, m_topRowWidget);
m_numbersModeButton->setObjectName("numbersModeButton");
    m_symbolsModeButton = new AACKeyButton(tr("#+="), m_accessibility, m_topRowWidget);
m_symbolsModeButton->setObjectName("symbolsModeButton");
    m_gridModeButton    = new AACKeyButton(tr("Grid"), m_accessibility, m_topRowWidget);
m_gridModeButton->setObjectName("gridModeButton");

    connect(m_lettersModeButton, &AACKeyButton::keyActivated,
            this, &AACKeyboardScreen::handleModeLetters);
    connect(m_numbersModeButton, &AACKeyButton::keyActivated,
            this, &AACKeyboardScreen::handleModeNumbers);
    connect(m_symbolsModeButton, &AACKeyButton::keyActivated,
            this, &AACKeyboardScreen::handleModeSymbols);
    connect(m_gridModeButton,    &AACKeyButton::keyActivated,
            this, &AACKeyboardScreen::handleModeGrid);

    m_topRowLayout->addWidget(m_lettersModeButton);
    m_topRowLayout->addWidget(m_numbersModeButton);
    m_topRowLayout->addWidget(m_symbolsModeButton);
    m_topRowLayout->addWidget(m_gridModeButton);
    m_topRowLayout->addWidget(createSpacer(m_topRowWidget));

m_predictiveStrip = new PredictiveStrip(m_topRowWidget);
m_predictiveStrip->setObjectName("predictiveStrip");
m_predictiveStrip->setManager(m_accessibility);
m_topRowLayout->addWidget(m_predictiveStrip, 1);
m_predictiveStrip->setContentsMargins(4, 0, 4, 0);
m_predictiveStrip->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

connect(m_predictiveStrip, &PredictiveStrip::suggestionChosen,
        this, &AACKeyboardScreen::predictionChosen);

AAC::setElementHelp(m_lettersModeButton, tr("Switch to letters"));
AAC::setElementHelp(m_numbersModeButton, tr("Switch to numbers"));
AAC::setElementHelp(m_symbolsModeButton, tr("Switch to symbols"));
AAC::setElementHelp(m_gridModeButton,    tr("Switch to grid symbols"));
}
// =====================================================
//  Curated Symbol Strip
// =====================================================

void AACKeyboardScreen::buildCuratedSymbolStrip()
{
    if (!m_curatedStripLayout)
        return;

    // Clear existing
    placeCuratedSymbols(false);
    m_curatedKeys.clear();
    QLayoutItem* item = nullptr;
    while ((item = m_curatedStripLayout->takeAt(0)) != nullptr) {
        if (auto* w = item->widget())
            w->deleteLater();
        delete item;
    }

    for (const QString& sym : CURATED_SYMBOLS) {
        auto* btn = new AACKeyButton(sym, m_accessibility, m_curatedStripWidget);

        const QString tag = semanticTagForSymbol(sym);
btn->setObjectName("curatedSymbol_" + tag);
        btn->setPressEarcon(AACEvent::Action);

connect(btn, &AACKeyButton::keyActivated,
        this, [this, btn]() {
            m_inputController->handleActivation(btn);
        });

connect(btn, &AACKeyButton::hovered,
        this, [this, btn]() {
            m_inputController->handleHoverKey(btn);
        });

AAC::setSemanticTag(btn, tag);
AAC::setElementHelp(btn, tr("Symbol: %1").arg(sym));
m_curatedStripLayout->addWidget(btn);
m_curatedKeys << btn;
    }

    applyVisualSettings();
    emit curatedStripSymbolsChanged(CURATED_SYMBOLS);
}

void AACKeyboardScreen::buildKeyboardArea()
{
    auto* gridContainer = new QWidget(m_keyboardWidget);
    m_keyboardGrid = new QGridLayout(gridContainer);
    m_keyboardGrid->setContentsMargins(0, 0, 0, 0);
    m_keyboardGrid->setSpacing(4);

    m_keyboardLayout->addWidget(gridContainer);
}

void AACKeyboardScreen::buildControlRow()
{
    m_backspaceButton = new AACKeyButton(tr("⌫"), m_accessibility, m_controlRowWidget);
m_backspaceButton->setObjectName("backspaceButton");
    m_backspaceButton->setPressEarcon(AACEvent::Backspace);
    m_spaceButton     = new AACKeyButton(tr("Space"), m_accessibility, m_controlRowWidget);
m_spaceButton->setObjectName("spaceButton");
    m_enterButton     = new AACKeyButton(tr("⏎"), m_accessibility, m_controlRowWidget);
m_enterButton->setObjectName("enterButton");
    m_enterButton->setPressEarcon(AACEvent::Enter);
m_enterButton->setAccessibleName(tr("Enter"));
m_enterButton->setAccessibleDescription(tr("Send or speak your message"));
    m_newLineButton   = new AACKeyButton(tr("New line"), m_accessibility, m_controlRowWidget);
m_newLineButton->setObjectName("newLineButton");
auto* doneButton  = new AACKeyButton(tr("Done"), m_accessibility, m_controlRowWidget);
doneButton->setObjectName("doneButton");

    connect(m_backspaceButton, &AACKeyButton::keyActivated,
            this, &AACKeyboardScreen::handleBackspaceActivated);
    connect(m_spaceButton, &AACKeyButton::keyActivated,
            this, &AACKeyboardScreen::handleSpaceActivated);
    connect(m_enterButton, &AACKeyButton::keyActivated,
            this, &AACKeyboardScreen::handleEnterActivated);
    connect(m_newLineButton, &AACKeyButton::keyActivated,
            this, &AACKeyboardScreen::handleNewLineActivated);
connect(doneButton, &AACKeyButton::keyActivated,
        this, &AACKeyboardScreen::doneRequested);

    m_controlRowLayout->addWidget(m_backspaceButton);
    m_controlRowLayout->addWidget(m_spaceButton, 1);
    m_controlRowLayout->addWidget(m_enterButton);
    m_controlRowLayout->addWidget(m_newLineButton);
m_controlRowLayout->addWidget(doneButton);

    // Backspace repeat (non-animated)
    m_backspaceRepeatTimer = new QTimer(this);
    m_backspaceRepeatTimer->setInterval(60);

    connect(m_backspaceRepeatTimer, &QTimer::timeout,
            this, [this]() {
        if (m_cursorPosition <= 0)
            m_backspaceRepeatTimer->stop(); // says "nothing to delete" once
        emit backspacePressed();
    });

    // One press deletes once. Holding keeps deleting until it is let go.
    connect(m_backspaceButton, &AACKeyButton::longPressed, this, [this]() {
        emit backspacePressed();
        m_backspaceRepeatTimer->start();
    });

    connect(m_backspaceButton, &AACKeyButton::released, this, [this]() {
        m_backspaceRepeatTimer->stop();
    });
}

// =====================================================
//  Mode handling
// =====================================================

void AACKeyboardScreen::setMode(KeyboardMode mode)
{
    if (m_mode == mode)
        return;

    m_mode = mode;
    emit modeChanged(m_mode);

    switch (m_mode) {
    case LettersMode:
        m_cursorPlacement = CursorAfterSpace;          // Proloquo
        break;

    case GridMode:
        m_cursorPlacement = CursorBetweenWordAndSpace; // TD Snap
        break;

    case NumbersMode:
        m_cursorPlacement = CursorAfterWord;           // LAMP
        break;

    case SymbolsMode:
    m_cursorPlacement = CursorAfterPunctuation;
    break;
}

    rebuildKeyboard();
}
void AACKeyboardScreen::handleModeLetters() { setMode(LettersMode); }
void AACKeyboardScreen::handleModeNumbers() { setMode(NumbersMode); }
void AACKeyboardScreen::handleModeSymbols() { setMode(SymbolsMode); }
void AACKeyboardScreen::handleModeGrid()    { setMode(GridMode); }

void AACKeyboardScreen::rebuildKeyboard()
{
    clearKeyboardLayout();

    switch (m_mode) {
    case LettersMode: buildLettersLayout(); break;
    case NumbersMode: buildNumbersLayout(); break;
    case SymbolsMode: buildSymbolsLayout(); break;
    case GridMode:    buildGridLayout();    break;
    }

    for (int row = 0; row < m_keyboardGrid->rowCount(); ++row) {
        QVector<QPointer<AACKeyButton>> keys;
        for (int col = 0; col < m_keyboardGrid->columnCount(); ++col) {
            if (QLayoutItem* item = m_keyboardGrid->itemAtPosition(row, col))
                keys << qobject_cast<AACKeyButton*>(item->widget());
        }
        if (!keys.isEmpty())
            m_keyRows << keys;
    }

    applyVisualSettings(); // the keys are new
    applyLargeTargets();
    if (m_mode != GridMode && keysWidth(false) > width())
        placeKeys(true);
    m_inputController->setKeyboardLayout(m_keyboardGrid);
    m_accessibility->focusManager()->controlsChanged();
}

void AACKeyboardScreen::clearKeyboardLayout()
{
    if (!m_keyboardGrid)
        return;

    // Only the letters page has Shift keys, and they are removed below
    m_shiftButtonLeft = nullptr;
    m_shiftButtonRight = nullptr;
    m_keyRows.clear();
    m_keysSplit = false;

    while (QLayoutItem* item = m_keyboardGrid->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->hide(); // so AACFocus never moves to a key that is about to go
            w->deleteLater();
        }
        delete item;
    }
}

// =====================================================
//  Fitting the display
// =====================================================

static int widthOf(const QVector<QPointer<AACKeyButton>>& keys, int from, int to, QVector<int>* columns = nullptr)
{
    int total = 0;
    for (int i = from; i < to; ++i) {
        const int width = keys.at(i) ? keys.at(i)->sizeHint().width() : 0;
        total += width + (i > from ? 4 : 0);
        if (columns) {
            while (columns->size() <= i - from)
                columns->append(0);
            (*columns)[i - from] = qMax(columns->at(i - from), width);
        }
    }
    return total;
}

// Each column is as wide as its widest key
int AACKeyboardScreen::keysWidth(bool split) const
{
    QVector<int> columns;
    for (const auto& row : m_keyRows) {
        const int half = split ? int(row.size() + 1) / 2 : int(row.size());
        widthOf(row, 0, half, &columns);
        widthOf(row, half, int(row.size()), &columns);
    }
    int total = 8 + 4 * qMax(0, int(columns.size()) - 1);
    for (int width : columns)
        total += width;
    return total;
}

int AACKeyboardScreen::curatedWidth(bool split) const
{
    const int count = int(m_curatedKeys.size());
    const int half = split ? (count + 1) / 2 : count;
    return 8 + qMax(widthOf(m_curatedKeys, 0, half), widthOf(m_curatedKeys, half, count));
}

void AACKeyboardScreen::placeKeys(bool split)
{
    m_keysSplit = split;
    while (QLayoutItem* item = m_keyboardGrid->takeAt(0))
        delete item; // the keys themselves stay
    int line = 0;
    for (const auto& row : std::as_const(m_keyRows)) {
        const int half = split ? int(row.size() + 1) / 2 : int(row.size());
        for (int i = 0; i < row.size(); ++i) {
            if (row.at(i))
                m_keyboardGrid->addWidget(row.at(i), line + (i < half ? 0 : 1), i < half ? i : i - half);
        }
        line += split ? 2 : 1;
    }
}

void AACKeyboardScreen::placeCuratedSymbols(bool split)
{
    if (split == m_curatedSplit)
        return;
    m_curatedSplit = split;
    const int half = split ? int(m_curatedKeys.size() + 1) / 2 : int(m_curatedKeys.size());
    for (int i = 0; i < m_curatedKeys.size(); ++i) {
        AACKeyButton* key = m_curatedKeys.at(i);
        m_curatedStripLayout->removeWidget(key);
        m_curatedStripSecondLine->removeWidget(key);
        (i < half ? m_curatedStripLayout : m_curatedStripSecondLine)->addWidget(key);
    }
}

void AACKeyboardScreen::arrangeRows()
{
    const bool splitSymbols = curatedWidth(false) > width();
    // The grid page is already narrow
    const bool splitKeys = m_mode != GridMode && keysWidth(false) > width();
    const bool keysMoved = splitKeys != m_keysSplit;
    if (splitSymbols == m_curatedSplit && !keysMoved)
        return;

    placeCuratedSymbols(splitSymbols);
    if (keysMoved)
        placeKeys(splitKeys);

    // Everything moves at once, so keys never overlap on the way
    m_curatedStripWidget->layout()->activate();
    m_keyboardGrid->activate();
    m_keyboardLayout->activate();
    m_mainLayout->invalidate();
    m_mainLayout->activate();

    if (keysMoved) {
        m_inputController->setKeyboardLayout(m_keyboardGrid); // scanning goes by the lines on the screen
        m_accessibility->focusManager()->controlsChanged();
    }
}

bool AACKeyboardScreen::event(QEvent* e)
{
    if (e->type() == QEvent::LayoutRequest)
        arrangeRows();
    return QWidget::event(e);
}

void AACKeyboardScreen::resizeEvent(QResizeEvent* e)
{
    QWidget::resizeEvent(e);
    arrangeRows();
}

// How narrow the display can be, once every row that can has gone onto two lines
QSize AACKeyboardScreen::minimumSizeHint() const
{
    const int width = qMax(qMax(m_topRowWidget->minimumSizeHint().width(), m_controlRowWidget->minimumSizeHint().width()),
                           qMax(curatedWidth(true), keysWidth(m_mode != GridMode)));
    return QSize(width, m_mainLayout->minimumSize().height());
}

// =====================================================
//  Layout builders
// =====================================================

void AACKeyboardScreen::buildLettersLayout()
{
    int row = 0;
    for (const QStringList& rowKeys : m_lettersRows) {
        int col = 0;
        const bool isLastRow = (row == m_lettersRows.size() - 1);

        if (isLastRow) {
            auto* leftShift = new AACKeyButton(tr("Shift"), m_accessibility, this);
leftShift->setObjectName("shiftButtonLeft");
            m_shiftButtonLeft = leftShift;
            connect(leftShift, &AACKeyButton::keyActivated,
                    this, &AACKeyboardScreen::toggleShift);
            leftShift->setHighlighted(m_shift || m_capsLock);
            m_keyboardGrid->addWidget(leftShift, row, col++);
        }

        for (const QString& key : rowKeys) {
            auto* btn = new AACKeyButton(key, m_accessibility, this);
btn->setObjectName("key_" + key);

            connect(btn, &AACKeyButton::keyActivated,
                    this, &AACKeyboardScreen::handleKeyButtonActivated);
            addVariants(btn);
connect(btn, &AACKeyButton::hovered,
        this, [this, btn]() {
            m_inputController->handleHoverKey(btn);
        });
            m_keyboardGrid->addWidget(btn, row, col++);
        }

        if (isLastRow) {
            auto* rightShift = new AACKeyButton(tr("Shift"), m_accessibility, this);
rightShift->setObjectName("shiftButtonRight");
            m_shiftButtonRight = rightShift;
            connect(rightShift, &AACKeyButton::keyActivated,
                    this, &AACKeyboardScreen::toggleShift);
            rightShift->setHighlighted(m_shift || m_capsLock);
            m_keyboardGrid->addWidget(rightShift, row, col++);
        }

        ++row;
    }
}

void AACKeyboardScreen::buildNumbersLayout()
{
    int row = 0;
    for (const QStringList& rowKeys : m_numbersRows) {
        int col = 0;
        for (const QString& key : rowKeys) {
            auto* btn = new AACKeyButton(key, m_accessibility, this);
btn->setObjectName("key_" + key);

            connect(btn, &AACKeyButton::keyActivated,
                    this, &AACKeyboardScreen::handleKeyButtonActivated);
            addVariants(btn);
connect(btn, &AACKeyButton::hovered,
        this, [this, btn]() {
            m_inputController->handleHoverKey(btn);
        });

            m_keyboardGrid->addWidget(btn, row, col++);
        }
        ++row;
    }
}

void AACKeyboardScreen::buildSymbolsLayout()
{
    int row = 0;
    for (const QStringList& rowKeys : m_symbolsRows) {
        int col = 0;
        for (const QString& key : rowKeys) {
            auto* btn = new AACKeyButton(key, m_accessibility, this);
btn->setObjectName("key_" + key);

            connect(btn, &AACKeyButton::keyActivated,
                    this, &AACKeyboardScreen::handleKeyButtonActivated);
            addVariants(btn);
connect(btn, &AACKeyButton::hovered,
        this, [this, btn]() {
            m_inputController->handleHoverKey(btn);
        });
            m_keyboardGrid->addWidget(btn, row, col++);
        }
        ++row;
    }
}

void AACKeyboardScreen::buildGridLayout()
{
    int row = 0;
    int col = 0;
    const int columns = 4;

    for (const QString& item : m_gridItems) {
        auto* btn = new AACKeyButton(item, m_accessibility, this);
btn->setObjectName("item_" + item);
        btn->setPressEarcon(AACEvent::Action);

    if (item == tr("Clear") || item == tr("Delete word") || item == tr("Clear sentence")) {
        btn->setDeepWell(true);
    }
        const QString tag = semanticTagForSymbol(item);

connect(btn, &AACKeyButton::keyActivated,
    this, [this, btn]() {
        m_inputController->handleActivation(btn);
    });
// ⭐ AAC metadata
AAC::setSemanticTag(btn, tag);
AAC::setElementHelp(btn, tr("Symbol: %1").arg(item));
AAC::setRole(btn, "gridSymbol");

        m_keyboardGrid->addWidget(btn, row, col);

        if (++col >= columns) {
            col = 0;
            ++row;
        }
    }
}

// =====================================================
//  Predictions (word-based)
// =====================================================

void AACKeyboardScreen::setText(const QString& text)
{
    m_currentText = text;
}

void AACKeyboardScreen::updateCursorContext(int cursorPosition, const QString& text)
{
    m_cursorPosition = cursorPosition;
    m_currentText = text;

    if (m_predictiveStrip)
        m_predictiveStrip->setContext(currentTokenAtCursor());
}

void AACKeyboardScreen::applyVisualSettings()
{
    const auto buttons = findChildren<AACKeyButton*>();
    for (AACKeyButton* btn : buttons)
        btn->setHighContrast(m_highContrast);
}

void AACKeyboardScreen::applyLargeTargets()
{
    const bool largeTargets = m_accessibility->modes().largeTargets;
    const QWidget* predictions = findChild<QWidget*>("predictiveStrip"); // sizes its own words
    const auto buttons = findChildren<AACKeyButton*>();
    for (AACKeyButton* btn : buttons) {
        // Keys in a pop-up keep their own size
        if (btn->window() == window() && !(predictions && predictions->isAncestorOf(btn)))
            m_accessibility->layoutEngine()->scaleInteractiveWidget(btn, largeTargets);
    }

    // aac-highcontrast.qss leaves its own gap above and below every key
    const int gap = m_highContrast ? 0 : 4;
    m_topRowLayout->setContentsMargins(4, gap, 4, gap);
    m_curatedStripWidget->layout()->setSpacing(gap);
    m_keyboardGrid->setVerticalSpacing(gap);
    m_controlRowLayout->setContentsMargins(4, gap, 4, gap);
}

void AACKeyboardScreen::onFreezeStateChanged(bool frozen)
{
    m_frozen = frozen;
}

void AACKeyboardScreen::onHighContrastChanged(bool enabled)
{
    m_highContrast = enabled;
    applyVisualSettings();
}

void AACKeyboardScreen::setCoreSymbolsFirst(bool enabled)
{
    m_coreSymbolsFirst = enabled;
}

void AACKeyboardScreen::setCuratedStripDwellEnabled(bool enabled)
{
    m_curatedStripDwell = enabled;
}

void AACKeyboardScreen::setHighContrastEnabled(bool enabled)
{
    m_highContrast = enabled;
    applyVisualSettings();
}

void AACKeyboardScreen::setPredictions(const QStringList& words)
{
    if (!m_predictiveStrip)
        return;

    m_predictiveStrip->setPredictions(words);
}
void AACKeyboardScreen::predictionChosen(const QString& word)
{
    replaceTokenAtCursor(word);

    emit predictionInserted(word);
}

// =====================================================
//  Key handling + spacing + shift
// =====================================================

// The editing buttons on the grid page. They change the message, so their names are not typed.
bool AACKeyboardScreen::handleEditingButton(const QString& text)
{
    if (text == tr("Left"))
        emit moveCursorLeft();
    else if (text == tr("Right"))
        emit moveCursorRight();
    else if (text == tr("Word Left"))
        emit moveCursorWordLeftRequested();
    else if (text == tr("Word Right"))
        emit moveCursorWordRightRequested();
    else if (text == tr("Clear"))
        emit clearRequested();
    else if (text == tr("Delete word"))
        emit deleteWordRequested();
    else if (text == tr("Clear sentence"))
        emit clearSentenceRequested();
    else
        return false;
    return true;
}

void AACKeyboardScreen::handleKeyButtonActivated(const QString& text)
{
    QString out = applyAutoCapitalization(text);
    out = applySmartSpacing(out);

    if ((m_shift || m_capsLock) && out.size() == 1 && out.at(0).isLetter())
        out = out.toUpper();

    emit characterTyped(out);

    if (m_shift && !m_capsLock)
        toggleShift();
}

void AACKeyboardScreen::handleBackspaceActivated()
{
    // At the start there may still be a selection. The box says if there is nothing to delete.
    if (m_cursorPosition <= 0) {
        emit backspacePressed();
        return;
    }

    const int pos = m_cursorPosition;
    const QString& t = m_currentText;

    // --- 1. DELETE SPACE AFTER PUNCTUATION AS A UNIT (".␣" → ".")
    if (pos >= 2 &&
        t.at(pos - 1) == ' ' &&
        QStringLiteral(".,!?;:").contains(t.at(pos - 2))) {

        emit backspacePressed(); // delete the space only
        return;
    }

    // --- 2. UNDO DOUBLE-SPACE PERIOD INSERTION ("word.␣" → "word␣")
    if (pos >= 2 &&
        t.at(pos - 1) == ' ' &&
        t.at(pos - 2) == '.') {

        // Delete the space
        emit backspacePressed();

        // Replace the period with a space
        m_currentText[pos - 2] = ' ';
        return;
    }

    // --- 3. GRID MODE: delete whole symbol/token
    if (m_mode == GridMode) {
        QString prevToken = previousToken(pos);
        if (!prevToken.isEmpty() && !semanticTagForSymbol(prevToken).isEmpty()) {
            emit deleteWordRequested(); // your existing signal
            return;
        }
    }

    // --- 4. FALLBACK: normal backspace
    emit backspacePressed();
}

void AACKeyboardScreen::handleEnterActivated()
{
    emit enterPressed();
}

void AACKeyboardScreen::handleNewLineActivated()
{
    emit characterTyped(QStringLiteral("\n"));
}

void AACKeyboardScreen::handleSpaceActivated()
{
    // --- 1. DOUBLE-SPACE → period insertion (word␣␣ → word.␣)
    if (m_cursorPosition > 0 && m_cursorPosition <= m_currentText.size()) {

        const QChar prev = m_currentText.at(m_cursorPosition - 1);

        if (prev == ' ' && m_cursorPosition >= 2) {
            QChar beforeSpace = m_currentText.at(m_cursorPosition - 2);

            if (beforeSpace.isLetterOrNumber()) {
                // The message itself changes, and tells this keyboard its new text
                emit doubleSpacePressed();
                return;
            }
        }
    }

    // --- 2. TRIPLE-SPACE → literal spacing (word.␣␣␣ → word.␣␣)
    if (m_cursorPosition >= 2 &&
        m_currentText.at(m_cursorPosition - 1) == ' ' &&
        m_currentText.at(m_cursorPosition - 2) == '.') {

        emit characterTyped(" ");
        return;
    }

    // --- 3. AUTO-SPACING AFTER PUNCTUATION (.,!?;:)
    if (m_cursorPosition > 0) {
        const QChar prev = m_currentText.at(m_cursorPosition - 1);

        if (QStringLiteral(".,!?;:").contains(prev)) {

            // If next char is already a space, do nothing special
            if (m_cursorPosition < m_currentText.size() &&
                m_currentText.at(m_cursorPosition) == ' ') {

                emit spacePressed();
                return;
            }

            // Insert a single space after punctuation
            emit characterTyped(" ");
            return;
        }
    }

    // --- 4. FALLBACK: normal space behaviour
    emit spacePressed();
}
// =====================================================
//  Auto-capitalization + smart spacing
// =====================================================

bool AACKeyboardScreen::shouldAutoCapitalize(const QString& text, int cursorPos) const
{
    if (cursorPos <= 0)
        return true;

    // --- GRID MODE ---
    if (m_mode == GridMode) {

        QString prevToken = previousToken(cursorPos);

        if (!semanticTagForSymbol(prevToken).isEmpty())
            return false;

        QChar prev = text.at(cursorPos - 1);
        if (prev == '.' || prev == '!' || prev == '?' || prev == '\n')
            return true;

        // punctuation before spaces
        if (prev.isSpace()) {
            int i = cursorPos - 1;
            while (i > 0 && text.at(i).isSpace())
                --i;

            if (i >= 0) {
                QChar beforeSpace = text.at(i);
                if (beforeSpace == '.' || beforeSpace == '?' || beforeSpace == '!')
                    return true;
            }
        }

        return false;
    }

    // --- LETTERS MODE ---
    QChar prev = text.at(cursorPos - 1);

    if (prev == '.' || prev == '?' || prev == '!' || prev == '\n')
        return true;

    if (prev.isSpace()) {
        int i = cursorPos - 1;
        while (i > 0 && text.at(i).isSpace())
            --i;

        if (i >= 0) {
            QChar beforeSpace = text.at(i);
            if (beforeSpace == '.' || beforeSpace == '?' || beforeSpace == '!')
                return true;
        }
    }

    return false;
}
QString AACKeyboardScreen::applyAutoCapitalization(const QString& input) const
{
    if (input.size() == 1 && input.at(0).isLetter()) {
        if (shouldAutoCapitalize(m_currentText, m_cursorPosition))
            return input.toUpper();
    }
    return input;
}

QString AACKeyboardScreen::applySmartSpacing(const QString& typed) const
{
    // Remove space before punctuation
    if (typed.size() == 1 && !m_currentText.isEmpty() && m_cursorPosition > 0) {
        const QChar ch = typed.at(0);
        if (QString(".,!?;:").contains(ch)) {
            if (m_cursorPosition > 0 &&
                m_currentText.at(m_cursorPosition - 1) == QChar(' ')) {
                return QString(ch);
            }
        }
    }
    return typed;
}
QString AACKeyboardScreen::previousToken(int cursorPos) const
{
    if (cursorPos <= 0 || cursorPos > m_currentText.size())
        return QString();

    int end = cursorPos - 1;
    while (end > 0 && m_currentText.at(end).isSpace())
        --end;

    if (end < 0)
        return QString();

    int start = end;
    while (start > 0 && !m_currentText.at(start - 1).isSpace())
        --start;

    return m_currentText.mid(start, end - start + 1);
}
QString AACKeyboardScreen::currentTokenAtCursor() const
{
    if (m_cursorPosition < 0 || m_cursorPosition > m_currentText.size())
        return QString();

    int start = m_cursorPosition;
    int end   = m_cursorPosition;

    // Move start left until space or start of text
    while (start > 0 && !m_currentText.at(start - 1).isSpace())
        --start;

    // Move end right until space or end of text
    while (end < m_currentText.size() && !m_currentText.at(end).isSpace())
        ++end;

    return m_currentText.mid(start, end - start);
}

void AACKeyboardScreen::replaceTokenAtCursor(const QString& replacement)
{
    if (m_cursorPosition < 0 || m_cursorPosition > m_currentText.size())
        return;

    int start = m_cursorPosition;
    int end   = m_cursorPosition;

    // Find token boundaries
    while (start > 0 && !m_currentText.at(start - 1).isSpace())
        --start;

    while (end < m_currentText.size() && !m_currentText.at(end).isSpace())
        ++end;

    QString before = m_currentText.left(start);
    QString after  = m_currentText.mid(end);

    // --- 1. CURSOR-AWARE CAPITALIZATION ---
    QString word = replacement;
    if (shouldAutoCapitalize(m_currentText, start))
        word[0] = word[0].toUpper();

    // --- 2. CURSOR-AWARE PUNCTUATION MERGING ---
    const QChar afterFirst = after.isEmpty() ? QChar() : after.at(0);
    const bool afterIsPunct = QStringLiteral(".,!?;:").contains(afterFirst);

    // If replacement ends with punctuation and after also starts with punctuation → collapse
    if (!after.isEmpty() && afterIsPunct && !word.isEmpty()) {
        const QChar last = word.at(word.size() - 1);
        if (QStringLiteral(".,!?;:").contains(last)) {
            // Remove duplicate punctuation
            if (last == afterFirst)
                after.remove(0, 1);
        }
    }

    // --- 3. CURSOR-AWARE SPACING ---
    const bool beforeHasSpace = !before.isEmpty() && before.endsWith(' ');
    const bool afterHasSpace  = !after.isEmpty() && after.startsWith(' ');

    QString newText = before;

    // Leading space if needed
    if (!beforeHasSpace && !before.isEmpty() && !before.endsWith('\n'))
        newText += ' ';

    int wordStartPos = newText.size();
    newText += word;
    int wordEndPos = newText.size();

    // Trailing space rules
    bool needTrailingSpace = false;

    if (after.isEmpty()) {
        // End of text → always add trailing space
        needTrailingSpace = true;
    } else if (!afterHasSpace && !afterIsPunct) {
        // Next token is a word → add space
        needTrailingSpace = true;
    }

    if (needTrailingSpace)
        newText += ' ';

    int cursorPos = 0;

    // --- 4. CURSOR PLACEMENT MODES ---
    switch (m_cursorPlacement) {
    case CursorAfterSpace: // Proloquo
        cursorPos = newText.size();
        break;

    case CursorAfterWord: // LAMP
        cursorPos = wordEndPos;
        break;

    case CursorBetweenWordAndSpace: // TD Snap
        cursorPos = needTrailingSpace ? wordEndPos : newText.size();
        break;

case CursorAfterPunctuation:
{
    // If the replacement ends with punctuation, place cursor immediately after it.
    if (!word.isEmpty()) {
        QChar last = word.at(word.size() - 1);
        if (QStringLiteral(".,!?;:").contains(last)) {
            cursorPos = wordEndPos;   // right after punctuation
            break;
        }
    }

    // Otherwise behave like CursorAfterSpace
    cursorPos = newText.size();
    break;
}
    }

    newText += after;

    emit replaceText(newText, cursorPos);
}

// =====================================================
//  Shift / CapsLock
// =====================================================

void AACKeyboardScreen::toggleShift()
{
    m_shift = !m_shift;
    emit shiftStateChanged(m_shift);

    if (m_shiftButtonLeft)
        m_shiftButtonLeft->setHighlighted(m_shift || m_capsLock);
    if (m_shiftButtonRight)
        m_shiftButtonRight->setHighlighted(m_shift || m_capsLock);
}

void AACKeyboardScreen::toggleCapsLock()
{
    m_capsLock = !m_capsLock;

    if (m_capsLock && !m_shift)
        m_shift = true;
    else if (!m_capsLock && m_shift)
        m_shift = false;

    emit shiftStateChanged(m_shift);

    if (m_shiftButtonLeft)
        m_shiftButtonLeft->setHighlighted(m_shift || m_capsLock);
    if (m_shiftButtonRight)
        m_shiftButtonRight->setHighlighted(m_shift || m_capsLock);
}

void AACKeyboardScreen::keyPressEvent(QKeyEvent* e)
{
    if (!m_inputController) {
        QWidget::keyPressEvent(e);
        return;
    }

    const bool ctrl  = e->modifiers() & Qt::ControlModifier;
    const bool shift = e->modifiers() & Qt::ShiftModifier;

    // ⭐ 1. WORD‑SELECTION (Ctrl+Shift)
    if (ctrl && shift) {
        switch (e->key()) {
        case Qt::Key_Left:
            emit selectWordLeftRequested();
            return;
        case Qt::Key_Right:
            emit selectWordRightRequested();
            return;
        }
    }

    // ⭐ 2. SELECTION (Shift)
    if (shift) {
        switch (e->key()) {
        case Qt::Key_Left:
            emit selectLeftRequested();
            return;
        case Qt::Key_Right:
            emit selectRightRequested();
            return;
        }
    }

    // ⭐ 3. WORD‑LEVEL MOVEMENT (Ctrl)
    if (ctrl) {
        switch (e->key()) {
        case Qt::Key_Left:
            emit moveCursorWordLeftRequested();
            return;
        case Qt::Key_Right:
            emit moveCursorWordRightRequested();
            return;
        }
    }

    // AACFocus handles moving and Enter
    QWidget::keyPressEvent(e);
}
