#include "AACKeyboardScreen.h"
#include "AAC.h"
#include "AACFocusManager.h"
#include "AACKeyButton.h"
#include "AACKeyboardLanguages.h"
#include "AACPagedArea.h"
#include "AACPredictionEngine.h"
#include "AACPredictiveStrip.h"
#include "AACFramework.h"
#include "AACInputController.h"
#include "AACEarconRouter.h"
#include <QAccessible>
#include <QKeyEvent>
#include <QScopedValueRollback>
#include <QScreen>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QTimer>
#include <QSizePolicy>
#include <algorithm>
#include <array>
#include <numeric>

// =====================================================
//  LETTER + PUNCTUATION VARIANT TABLES (shift-aware)
// =====================================================

static const QHash<QChar, QVector<QChar>> LETTER_VARIANTS = {
    { u'a', { u'á',u'à',u'â',u'ä',u'ã',u'å',u'ā',u'æ',u'ą',u'ă' } },
    { u'b', { u'ƀ',u'ɓ',u'β' } },
    { u'c', { u'ç',u'ć',u'č',u'ĉ',u'ċ' } },
    { u'd', { u'ď',u'đ',u'ɗ',u'ð' } },
    { u'e', { u'é',u'è',u'ê',u'ë',u'ē',u'ė',u'ę',u'ě' } },
    { u'f', { u'ƒ' } },
    { u'g', { u'ğ',u'ĝ',u'ġ',u'ģ' } },
    { u'h', { u'ĥ',u'ħ' } },
    { u'i', { u'í',u'ì',u'î',u'ï',u'ī',u'į',u'ı' } },
    { u'j', { u'ĵ' } },
    { u'k', { u'ķ',u'ĸ' } },
    { u'l', { u'ĺ',u'ļ',u'ľ',u'ŀ',u'ł' } },
    { u'm', { u'ɱ' } },
    { u'n', { u'ñ',u'ń',u'ň',u'ņ',u'ŋ' } },
    { u'o', { u'ó',u'ò',u'ô',u'ö',u'õ',u'ō',u'ø',u'œ',u'ő' } },
    { u'p', { u'þ',u'ƥ' } },
    { u'r', { u'ŕ',u'ř',u'ŗ' } },
    { u's', { u'ś',u'š',u'ş',u'ŝ',u'ș',u'ß' } },
    { u't', { u'ť',u'ţ',u'ŧ',u'ț' } },
    { u'u', { u'ú',u'ù',u'û',u'ü',u'ū',u'ů',u'ű',u'ų',u'ŭ' } },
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

// The versions that belong to the person's language come first, then all the others
static QVector<QChar> resolveVariants(QChar base, bool shiftOn)
{
    const AACKeyboardLanguage& language = AACKeyboardLanguages::letters();
    const QChar lower = base.toLower();

    // Always include the base character first
    QVector<QChar> out{shiftOn ? language.capital(base) : lower};

    QVector<QChar> variants;
    for (QChar c : language.own.value(lower))
        variants.append(c);
    variants += LETTER_VARIANTS.value(lower);
    variants += PUNCT_VARIANTS.value(base);

    for (QChar c : std::as_const(variants)) {
        if (shiftOn && c.isLetter()) {
            // The capital i with a dot is here too, for languages that do not have it
            const QChar capital = c == u'ı' && !language.dottedCapitalI ? QChar(u'İ') : language.capital(c);
            if (capital == c) // some have no capital
                continue;
            c = capital;
        }
        if (!out.contains(c))
            out.append(c);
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
    return AACPredictionEngine::semanticTagForSymbol(item);
}

// What a symbol means, in words. Voices often say nothing useful for the symbol itself.
static QString helpForSymbol(const QString& item)
{
    const QString means = AACPredictionEngine::meaningInWords(semanticTagForSymbol(item));
    //: %1 is what a picture means
    return AACKeyboardScreen::tr("Symbol: %1").arg(means.isEmpty() ? item : means);
}

// The keys of the grid page that change the message instead of adding to it. They are known by
// their names here, never by their words, because two could be the same word in another language.
struct EditingKey {
    const char* name; // the key's objectName
    const char* words;
    const char* help;
    void (AACKeyboardScreen::*press)();
    enum { Moves, Deletes, PutsBack } kind;
};

static const EditingKey EDITING_KEYS[] = {
    //: A key that moves the cursor
    {"leftButton", QT_TRANSLATE_NOOP("AACKeyboardScreen", "Left"),
     QT_TRANSLATE_NOOP("AACKeyboardScreen", "Moves the cursor one character left"),
     &AACKeyboardScreen::moveCursorLeft, EditingKey::Moves},
    //: A key that moves the cursor
    {"rightButton", QT_TRANSLATE_NOOP("AACKeyboardScreen", "Right"),
     QT_TRANSLATE_NOOP("AACKeyboardScreen", "Moves the cursor one character right"),
     &AACKeyboardScreen::moveCursorRight, EditingKey::Moves},
    //: A key that moves the cursor one word
    {"wordLeftButton", QT_TRANSLATE_NOOP("AACKeyboardScreen", "Word Left"),
     QT_TRANSLATE_NOOP("AACKeyboardScreen", "Moves the cursor one word left"),
     &AACKeyboardScreen::moveCursorWordLeftRequested, EditingKey::Moves},
    //: A key that moves the cursor one word
    {"wordRightButton", QT_TRANSLATE_NOOP("AACKeyboardScreen", "Word Right"),
     QT_TRANSLATE_NOOP("AACKeyboardScreen", "Moves the cursor one word right"),
     &AACKeyboardScreen::moveCursorWordRightRequested, EditingKey::Moves},
    //: A key that deletes the whole message
    {"clearButton", QT_TRANSLATE_NOOP("AACKeyboardScreen", "Clear"),
     QT_TRANSLATE_NOOP("AACKeyboardScreen", "Deletes everything you have written"),
     &AACKeyboardScreen::clearRequested, EditingKey::Deletes},
    {"undoButton", QT_TRANSLATE_NOOP("AACKeyboardScreen", "Undo"),
     QT_TRANSLATE_NOOP("AACKeyboardScreen", "Puts back what you changed last, such as a message you cleared"),
     &AACKeyboardScreen::undoRequested, EditingKey::PutsBack},
    {"deleteWordButton", QT_TRANSLATE_NOOP("AACKeyboardScreen", "Delete word"),
     QT_TRANSLATE_NOOP("AACKeyboardScreen", "Deletes the last word"),
     &AACKeyboardScreen::deleteWordRequested, EditingKey::Deletes},
    {"clearSentenceButton", QT_TRANSLATE_NOOP("AACKeyboardScreen", "Clear sentence"),
     QT_TRANSLATE_NOOP("AACKeyboardScreen", "Deletes the sentence at the cursor"),
     &AACKeyboardScreen::clearSentenceRequested, EditingKey::Deletes},
};

// =====================================================
//  Popup builder using AACKeyButton (with base char)
// =====================================================

// "room" is where it has to fit. The keys go onto as many lines as they need, and never get smaller.
QWidget* AACKeyboardScreen::buildPopupForKey(AACKeyButton* btn, const QRect& room)
{
    constexpr int size = 64;
    constexpr int gap = 4;
    constexpr int margin = 6;

    QWidget* popup = new QWidget(this, Qt::Popup);
    popup->setAttribute(Qt::WA_StyledBackground, true);
    popup->setAttribute(Qt::WA_DeleteOnClose);
    //: A key for letters with accents, such as é
    popup->setAccessibleName(tr("Accents"));

    popup->setStyleSheet(
        "color: #FFFFFF;"
        "background: #000000;"
        "border: 3px solid #FFFFFF;"
        "padding: 6px;"
    );

    auto* lines = new QVBoxLayout(popup);
    lines->setSpacing(gap);
    lines->setContentsMargins(margin, margin, margin, margin);

    const QString text = btn->text();
    if (text.isEmpty())
        return popup;

    const bool shiftOn = m_shift;
    const QVector<QChar> variants = resolveVariants(text.at(0), shiftOn);

    // é and ě look alike, so these are bigger than on the keyboard. The keys have room for it.
    const bool large = m_accessibility->modes().largeTargets;
    const QString letterSize = QStringLiteral("font-size: %1px;").arg(large ? 34 : 28);
    const QString wordSize = QStringLiteral("font-size: %1px;").arg(large ? 26 : 20);

    // About the same number on each line
    const int count = int(variants.size());
    const int most = qMax(1, (room.width() - 2 * margin + gap) / (size + gap));
    const int needed = (count + most - 1) / most;
    const int each = (count + needed - 1) / needed;
    QHBoxLayout* line = nullptr;

    // Pointing at a key starts dwell here, whatever is chosen for the core symbols
    const auto dwellOn = [this](AACKeyButton* key) {
        connect(key, &AACKeyButton::hovered, this, [this, key]() { m_inputController->startDwellOn(key); });
    };

    for (int i = 0; i < count; ++i) {
        const QChar v = variants.at(i);
        if (i % each == 0) {
            line = new QHBoxLayout();
            line->setSpacing(gap);
            lines->addLayout(line);
        }
        auto* opt = new AACKeyButton(QString(v), m_accessibility, popup);
        opt->setObjectName("popupKey");
        opt->setStyleSheet(letterSize);
        opt->setFixedSize(size, size);
        dwellOn(opt);
        if (m_secret) {
            AACElementRegistry::setWrites(opt); // silent, unless they asked to hear the password
        } else {
            // They look alike, so each one is said before it is chosen
            AACElementMetadata md;
            md.label = AACFocusManager::spokenText(QString(v));
            m_accessibility->registry()->setMetadata(opt, md);
        }

        connect(opt, &AACKeyButton::keyActivated, this, [this, v, popup]() {
            popup->close();
            emit characterTyped(QString(v));
            if (m_shift && !m_capsLock)
                toggleShift();
        });

        line->addWidget(opt);
    }

    // Last, and as wide as it can be. With one switch there is no other way out without writing.
    auto* back = new AACKeyButton(tr("Back"), m_accessibility, popup);
    back->setObjectName("popupKey");
    back->setStyleSheet(wordSize);
    back->setFixedHeight(size);
    back->setMinimumWidth(qMax(size, back->sizeHint().width()));
    back->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    dwellOn(back);
    connect(back, &AACKeyButton::keyActivated, popup, &QWidget::close);
    const int used = line->count() * (size + gap);
    const int lineWidth = qMax(each * (size + gap) - gap, back->minimumWidth());
    if (used + back->minimumWidth() > lineWidth && used + back->minimumWidth() + 2 * margin > room.width()) {
        line->addStretch();
        line = new QHBoxLayout();
        lines->addLayout(line);
    }
    line->addWidget(back);

    return popup;
}

// Holding a key opens its other versions, such as á and à for "a"
void AACKeyboardScreen::addVariants(AACKeyButton* btn)
{
    if (btn->text().size() != 1 || resolveVariants(btn->text().at(0), false).size() < 2)
        return;

    connect(btn, &AACKeyButton::longPressed, this, [this, btn]() { openVariants(btn); });
}

void AACKeyboardScreen::openVariants(AACKeyButton* btn)
{
    setAccents(false); // for one key only

    // Inside the app, where the person is looking, unless the window is too small for it
    const QRect screen = btn->screen()->availableGeometry();
    QRect area = screen.intersected(QRect(window()->mapToGlobal(QPoint()), window()->size()));
    QWidget* popup = buildPopupForKey(btn, area);
    popup->adjustSize();
    if (popup->width() > area.width() || popup->height() > area.height())
        area = screen;

    // Above the key, or below it if there is no room, and always whole
    QPoint place = btn->mapToGlobal(QPoint(0, -popup->height()));
    if (place.y() < area.top())
        place = btn->mapToGlobal(QPoint(0, btn->height()));
    place.setX(qMax(area.left(), qMin(place.x(), area.right() + 1 - popup->width())));
    place.setY(qMax(area.top(), qMin(place.y(), area.bottom() + 1 - popup->height())));
    popup->move(place);

    // Before AACFocus moves, so the first choice is said after it
    m_accessibility->speechEngine()->speakNotification(
        m_secret ? tr("Accents") : /*: %1 is the letter that they belong to */ tr("Accents for %1").arg(AACFocusManager::spokenText(btn->text())));
    popup->show(); // AACFocus moves into it, and back to this key when it closes
}

// Holding a key is not possible with a switch or dwell, so this key opens the other versions of
// the next one that is chosen
AACKeyButton* AACKeyboardScreen::makeAccentsKey()
{
    auto* key = new AACKeyButton(tr("Accents"), m_accessibility, this);
    key->setObjectName("accentsButton");
    key->setProperty("aacToggle", true); // says whether it is on, to everybody
    key->setProperty("aacOn", false);
    AAC::setElementHelp(key, tr("Choose this, then a letter, for its other versions, such as é. "
                                "Choose it again to turn it off."));
    connect(key, &AACKeyButton::keyActivated, this, [this]() {
        setAccents(!m_accents);
        // A screen reader says that the control it is on has changed
        if (QAccessible::isActive() && AACFocusManager::hasFocus(m_accentsButton))
            return;
        const bool brief = m_accessibility->modes().fatigueMode;
        m_accessibility->speechEngine()->speakNotification(
            !m_accents ? tr("Accents off")
            : brief    ? tr("Accents on")
                       : tr("Accents on. Choose a key."));
    });
    connect(key, &AACKeyButton::hovered, this, [this, key]() { m_inputController->handleHoverKey(key); });
    m_accentsButton = key;
    return key;
}

void AACKeyboardScreen::setAccents(bool on)
{
    if (m_accents == on)
        return;
    m_accents = on;
    if (!m_accentsButton)
        return;
    m_accentsButton->setProperty("aacOn", on);
    m_accentsButton->setHighlighted(on); // as Shift does
    QAccessible::State changed;
    changed.checked = true;
    QAccessibleStateChangeEvent event(m_accentsButton, changed);
    QAccessible::updateAccessibility(&event);
}

// True if a key was chosen after "Accents", and its other versions are open
bool AACKeyboardScreen::takeForAccents(const QString& text)
{
    if (!m_accents || text.size() != 1)
        return false;
    for (const auto& row : std::as_const(m_keyRows)) {
        for (AACKeyButton* key : row) {
            if (!key || key->text() != text)
                continue;
            if (resolveVariants(text.at(0), false).size() > 1) {
                openVariants(key);
                return true;
            }
            setAccents(false);
            m_accessibility->speechEngine()->speakNotification(
                m_secret ? tr("No accents for this key")
                         //: %1 is a letter that has no versions with accents
                         : tr("No accents for %1").arg(AACFocusManager::spokenText(text)));
            return false; // written as usual
        }
    }
    return false;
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
    // Keyboards are the same way round in every language, also Arabic, Persian and Hebrew ones
    setLayoutDirection(Qt::LeftToRight);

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
    m_language = AACKeyboardLanguages::chosen().code;
    showAlphabetKeys();
    rebuildKeyboard();
    applyVisualSettings();
    connect(m_accessibility, &AACAccessibilityManager::modesChanged, this, [this]() {
        if (m_language != AACKeyboardLanguages::chosen().code)
            useLanguage();
    });

connect(m_inputController, &AACInputController::activationRequested,
        this, [this](AACKeyButton* btn) {
            if (handleEditingButton(btn))
                return;
            const QString text = btn->text();
            handleKeyButtonActivated(text);
            // After the symbol is in the message, because moving the cursor ends the last meaning
            const QString tag = semanticTagForSymbol(text);
            if (!tag.isEmpty())
                emit symbolSemantic(tag);
        });
}

QString AACKeyboardScreen::contextualHelp() const
{
    if (m_exact)
        return tr("Keyboard. "
                  "Only what you choose or type is written. "
                  "Press F6 to hear it. "
                  "Press F7 to clear it. "
                  "Choose Done or Enter, or press Escape, to go back.");
    return messageHelp() + QLatin1Char(' ') + keyboardHelp();
}

QString AACKeyboardScreen::keyboardHelp()
{
    return tr("You can type on a real keyboard too. "
              "Just after typing, Space and Enter are for your message, and Enter sends it. "
              "After Tab or an arrow key, they press the key you are on. "
              "Control+Left and Control+Right go through your message by word. "
              "F6 speaks your message. "
              "F7 clears your message. "
              "Escape goes back.");
}

QString AACKeyboardScreen::messageHelp()
{
    return tr("Keyboard. "
              "Choose letters to write. "
              "For letters such as é, choose Accents, then the letter. "
              "Enter sends your message. "
              "New line starts another line. "
              "Done closes the keyboard.")
        + (AACKeyboardLanguages::chosen().ownAlphabet()
               ? QStringLiteral(" ") + tr("Next to Letters is a key for English letters, and for going back to yours.")
               : QString());
}
AACKeyboardScreen::~AACKeyboardScreen() = default;

void AACKeyboardScreen::populateLettersRows()
{
    m_lettersRows.clear();
    for (const QString& row : AACKeyboardLanguages::letters().rows)
        m_lettersRows << row.split(QString(), Qt::SkipEmptyParts);
}

void AACKeyboardScreen::populateNumbersRows()
{
    m_numbersRows.clear();
    const AACKeyboardLanguage& language = AACKeyboardLanguages::letters();

    // Numbers row
    m_numbersRows << (QStringList()
                      << "1" << "2" << "3" << "4" << "5" << "6" << "7" << "8" << "9" << "0");

    // Common symbols / currency / punctuation
    m_numbersRows << (QStringList()
                      << "-" << "/" << ":" << QString(language.semicolon) << "(" << ")" << "£" << "&" << "@");

    m_numbersRows << (QStringList()
                      << "\"" << "." << QString(language.comma) << QString(language.question) << "!" << "'" << "`");
}

void AACKeyboardScreen::populateSymbolsRows()
{
    m_symbolsRows.clear();

    // Brackets, math, misc
    m_symbolsRows << (QStringList()
                      << "[" << "]" << "{" << "}" << "#" << "%" << "^" << "*" << "+");

    m_symbolsRows << (QStringList()
                      << "_" << "\\" << "|" << "~" << "<" << ">" << "=" << "$" << "€");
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

    // The editing keys come after these, see EDITING_KEYS
}
// =====================================================
//  UI construction
// =====================================================

void AACKeyboardScreen::buildUi()
{
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    m_area = new AACPagedArea(m_accessibility, this);
    m_area->keepMoversBelow(); // the letters need the whole width
    outer->addWidget(m_area);
    m_mainLayout = m_area->column();
    m_mainLayout->parentWidget()->installEventFilter(this);
    m_mainLayout->setContentsMargins(0, 0, 0, 0);
    m_mainLayout->setSpacing(0);

    // Top row
    m_topRowWidget = new QWidget(this);
m_topRowWidget->setObjectName("topRowWidget");
    m_topRowLayout = new QVBoxLayout(m_topRowWidget);
    m_topRowLayout->setSpacing(4);

    buildTopRow();
    m_mainLayout->addWidget(m_topRowWidget);

    // Curated symbol strip (always visible)
    m_curatedStripWidget = new QWidget(this);
m_curatedStripWidget->setObjectName("curatedStripWidget");
    m_curatedStripLayout = new QVBoxLayout(m_curatedStripWidget);

    buildCuratedSymbolStrip();
    m_mainLayout->addWidget(m_curatedStripWidget);

    // Keyboard area
    m_keyboardWidget = new QWidget(this);
m_keyboardWidget->setObjectName("keyboardWidget");
    m_keyboardLayout = new QVBoxLayout(m_keyboardWidget);
    m_keyboardLayout->setContentsMargins(0, 0, 0, 0);
    m_keyboardLayout->setSpacing(4);

    buildKeyboardArea();
    m_mainLayout->addWidget(m_keyboardWidget, 1);
    m_area->fillWith(m_keyboardWidget);
    m_keyboardWidget->setProperty("aacNewScreen", true); // the keys, Space and Enter stay together

    // Control row
    m_controlRowWidget = new QWidget(this);
    m_controlRowLayout = new QVBoxLayout(m_controlRowWidget);
    m_controlRowLayout->setSpacing(4);

    buildControlRow();
    m_mainLayout->addWidget(m_controlRowWidget);
}
void AACKeyboardScreen::buildTopRow()
{
    //: A key that shows the letters. Use the first letters of your alphabet.
    m_lettersModeButton = new AACKeyButton(tr("ABC"), m_accessibility, m_topRowWidget);
m_lettersModeButton->setObjectName("lettersModeButton");
    m_alphabetButton = new AACKeyButton(QString(), m_accessibility, m_topRowWidget);
    m_alphabetButton->setObjectName("alphabetButton");
    AAC::setElementHelp(m_alphabetButton, tr("Changes between the letters of your language and English letters."));
    connect(m_alphabetButton, &AACKeyButton::keyActivated, this, &AACKeyboardScreen::changeAlphabet);
    m_numbersModeButton = new AACKeyButton(tr("123"), m_accessibility, m_topRowWidget);
m_numbersModeButton->setObjectName("numbersModeButton");
    m_symbolsModeButton = new AACKeyButton(tr("#+="), m_accessibility, m_topRowWidget);
m_symbolsModeButton->setObjectName("symbolsModeButton");
m_symbolsModeButton->setAccessibleName(tr("Symbols"));
    //: A key that shows pictures in rows and columns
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

    m_topRowSpacer = createSpacer(m_topRowWidget);

m_predictiveStrip = new PredictiveStrip(m_topRowWidget);
m_predictiveStrip->setObjectName("predictiveStrip");
m_predictiveStrip->setManager(m_accessibility);
m_predictiveStrip->setContentsMargins(4, 0, 4, 0);
m_predictiveStrip->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

connect(m_predictiveStrip, &PredictiveStrip::suggestionChosen,
        this, &AACKeyboardScreen::predictionChosen);
connect(m_predictiveStrip, &PredictiveStrip::suggestionsChanged,
        this, &AACKeyboardScreen::shareLayout);
connect(m_accessibility, &AACAccessibilityManager::predictionEnabledChanged,
        this, &AACKeyboardScreen::applyLargeTargets, Qt::QueuedConnection); // a line more or less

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
    for (AACKeyButton* old : std::as_const(m_curatedKeys)) {
        old->hide();
        old->deleteLater();
    }
    m_curatedKeys.clear();
    m_plan = Plan();

    for (const QString& sym : CURATED_SYMBOLS) {
        auto* btn = new AACKeyButton(sym, m_accessibility, m_curatedStripWidget);

        const QString tag = semanticTagForSymbol(sym);
btn->setObjectName("curatedSymbol_" + tag);
        AACElementRegistry::setWrites(btn);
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
AAC::setElementHelp(btn, helpForSymbol(sym));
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
    //: A key for when they have finished writing
    m_doneButton      = new AACKeyButton(tr("Done"), m_accessibility, m_controlRowWidget);
m_doneButton->setObjectName("doneButton");

    connect(m_backspaceButton, &AACKeyButton::keyActivated,
            this, &AACKeyboardScreen::handleBackspaceActivated);
    connect(m_spaceButton, &AACKeyButton::keyActivated,
            this, &AACKeyboardScreen::handleSpaceActivated);
    connect(m_enterButton, &AACKeyButton::keyActivated,
            this, &AACKeyboardScreen::handleEnterActivated);
    connect(m_newLineButton, &AACKeyButton::keyActivated,
            this, &AACKeyboardScreen::handleNewLineActivated);
connect(m_doneButton, &AACKeyButton::keyActivated,
        this, &AACKeyboardScreen::doneRequested);

    for (AACKeyButton* key : {m_backspaceButton, m_spaceButton, m_enterButton, m_newLineButton})
        AACElementRegistry::setWrites(key);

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

void AACKeyboardScreen::startExact(bool numbers, bool secret, bool address)
{
    if (!m_exact) {
        m_modeBefore = m_mode;
        m_englishBefore = AACKeyboardLanguages::englishLetters();
    }
    setEnglishLetters(address || m_englishBefore);
    m_exact = true;
    m_secret = secret;
    if (secret) { // a password has no lines, and has to be checked somehow
        //: A key that says what they have written, so that they can check it
        m_newLineButton->setText(tr("Read back"));
        AACElementRegistry::setWrites(m_newLineButton, false);
    }
    setAccents(false);
    if (m_shift && !m_capsLock)
        toggleShift();
    m_predictiveStrip->setPaused(secret);
    setMode(numbers ? NumbersMode : LettersMode);
    applyLargeTargets(); // a line more or less
}

void AACKeyboardScreen::endExact()
{
    if (!m_exact)
        return;
    m_exact = false;
    m_secret = false;
    m_newLineButton->setText(tr("New line"));
    AACElementRegistry::setWrites(m_newLineButton);
    setAccents(false);
    if (m_shift && !m_capsLock)
        toggleShift();
    m_predictiveStrip->setPaused(false);
    setEnglishLetters(m_englishBefore);
    setMode(m_modeBefore);
    applyLargeTargets();
}

void AACKeyboardScreen::handleModeLetters() { setMode(LettersMode); }
void AACKeyboardScreen::handleModeNumbers() { setMode(NumbersMode); }
void AACKeyboardScreen::handleModeSymbols() { setMode(SymbolsMode); }
void AACKeyboardScreen::handleModeGrid()    { setMode(GridMode); }

// =====================================================
//  Languages and alphabets
// =====================================================

void AACKeyboardScreen::useLanguage()
{
    m_language = AACKeyboardLanguages::chosen().code;
    if (!AACKeyboardLanguages::letters().capitals) { // and no Shift key to turn it off with
        if (m_capsLock)
            toggleCapsLock();
        else if (m_shift)
            toggleShift();
    }
    populateLettersRows();
    populateNumbersRows();
    showAlphabetKeys();
    rebuildKeyboard();
}

// Each key shows the start of the alphabet that it brings
void AACKeyboardScreen::showAlphabetKeys()
{
    const AACKeyboardLanguage& chosen = AACKeyboardLanguages::chosen();
    const bool english = AACKeyboardLanguages::englishLetters();
    const QString abc = tr("ABC");
    m_lettersModeButton->setText(chosen.ownAlphabet() && !english ? chosen.sample : abc);
    m_lettersModeButton->setAccessibleName(chosen.ownAlphabet() ? tr("Letters") : QString());
    //: The letters of a language. %1 is the language, such as Greek.
    m_alphabetButton->setAccessibleName(english ? tr("%1 letters").arg(chosen.name) : tr("English letters"));
    m_alphabetButton->setText(english ? chosen.sample : abc);
    m_alphabetButton->setVisible(chosen.ownAlphabet());
}

void AACKeyboardScreen::setEnglishLetters(bool on)
{
    const bool before = AACKeyboardLanguages::englishLetters();
    AACKeyboardLanguages::useEnglishLetters(on);
    if (AACKeyboardLanguages::englishLetters() != before)
        useLanguage();
}

void AACKeyboardScreen::changeAlphabet()
{
    setEnglishLetters(!AACKeyboardLanguages::englishLetters());
    setMode(LettersMode);
    m_accessibility->speechEngine()->speakNotification(
        //: The letters of a language, not how many there are. %1 is the language, such as Greek.
        tr("%1 letters are on the keyboard").arg(AACKeyboardLanguages::letters().name));
}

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
    applyLargeTargets(); // also arranges them
}

// Scanning goes by the lines on the screen, so it needs them again every time they change
void AACKeyboardScreen::shareLayout()
{
    if (!isVisible()) {
        m_shareWhenShown = true; // another screen is being scanned
        return;
    }
    m_shareWhenShown = false;
    m_inputController->setKeyboardLayout(m_keyboardGrid);
    m_accessibility->setKeyboardScanningLayout(m_inputController->extractLayoutVector(m_keyboardGrid));
    m_accessibility->focusManager()->controlsChanged();
}

void AACKeyboardScreen::clearKeyboardLayout()
{
    if (!m_keyboardGrid)
        return;

    // Not every page has these keys, and they are removed below
    m_shiftButton = nullptr;
    m_accentsButton = nullptr;
    m_accents = false;
    m_keyRows.clear();
    m_plan = Plan();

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

bool AACKeyboardScreen::Plan::operator==(const Plan& o) const
{
    return modes == o.modes && symbols == o.symbols && control == o.control && keys == o.keys
        && spans == o.spans && columns == o.columns && symbolsEach == o.symbolsEach && gap == o.gap && margin == o.margin
        && keyHeight == o.keyHeight && predictionsBelow == o.predictionsBelow && predictions == o.predictions
        && predictionsWithLetters == o.predictionsWithLetters;
}

// In high contrast aac-highcontrast.qss sizes the keys. Without it, a key that has to be
// narrower than usual is still wide enough for a finger and for its words.
int AACKeyboardScreen::widthNeeded(const AACKeyButton* key, bool narrow) const
{
    if (m_mode == LettersMode && key->text().contains(u' ')) // "Half space" goes on two lines
        return qMax(int(AACPagedArea::KeyHeight), key->minimumSizeHint().width());
    if (!narrow || m_highContrast)
        return key->sizeHint().width();
    return qMax(int(AACPagedArea::KeyHeight), key->fontMetrics().horizontalAdvance(key->text()) + 16);
}

// Puts keys on as few lines as it can, with about the same on each
static QVector<int> breakLine(const QVector<int>& spans, int columns)
{
    const auto lineEnds = [&spans](int limit) {
        QVector<int> ends;
        int used = 0;
        for (int i = 0; i < spans.size(); ++i) {
            if (used > 0 && used + spans.at(i) > limit) {
                ends << i;
                used = 0;
            }
            used += spans.at(i);
        }
        ends << int(spans.size());
        return ends;
    };
    int widest = 1;
    int all = 0;
    for (int span : spans) {
        widest = qMax(widest, span);
        all += span;
    }
    const int fewest = int(lineEnds(columns).size());
    for (int limit = qMax(widest, (all + fewest - 1) / fewest); limit < columns; ++limit) {
        if (lineEnds(limit).size() == fewest)
            return lineEnds(limit);
    }
    return lineEnds(columns);
}

AACKeyboardScreen::KeyRows AACKeyboardScreen::pageRows() const
{
    // The grid page is the symbols, then the keys that change the message
    KeyRows rows;
    for (const auto& row : m_keyRows) {
        for (int i = 0; i < row.size(); ++i) {
            AACKeyButton* key = row.at(i);
            if (!key)
                continue;
            const bool newRow = m_mode != GridMode ? i == 0
                : rows.isEmpty() || (key->text().at(0).isLetter() && !rows.last().last()->text().at(0).isLetter());
            if (newRow || rows.isEmpty())
                rows << QVector<AACKeyButton*>();
            rows.last() << key;
        }
    }
    return rows;
}

// The same letters in the same order, but with about ten on each line. Alphabets with long rows
// need fewer lines that way when the display is narrow. Shift still starts the last line.
AACKeyboardScreen::KeyRows AACKeyboardScreen::evenRows() const
{
    QVector<AACKeyButton*> letters;
    for (const QVector<AACKeyButton*>& row : pageRows()) {
        for (AACKeyButton* key : row) {
            if (key != m_shiftButton && key != m_accentsButton)
                letters << key;
        }
    }
    const int others = (m_shiftButton ? 1 : 0) + (m_accentsButton ? 1 : 0);
    const int all = int(letters.size()) + others;
    const int lines = (all + 9) / 10;
    KeyRows rows;
    for (int line = 0, from = 0; line < lines; ++line) {
        const bool last = line == lines - 1;
        const int count = all / lines + (line < all % lines ? 1 : 0) - (last ? others : 0);
        QVector<AACKeyButton*> row = letters.mid(from, count);
        from += count;
        if (last && m_shiftButton)
            row.prepend(m_shiftButton);
        if (last && m_accentsButton)
            row.append(m_accentsButton);
        rows << row;
    }
    return rows;
}

// False if a key with one letter or symbol does not fit in one of the columns
bool AACKeyboardScreen::planKeys(Plan& plan, const KeyRows& rows, int width, bool narrow) const
{
    const int columns = plan.columns;
    const int one = (width - 2 * plan.margin - plan.gap * (columns - 1)) / columns;
    bool fits = true;
    const auto spanOf = [&](const AACKeyButton* key) {
        const int needed = widthNeeded(key, narrow);
        if (plan.symbolsEach > 0) {
            const int room = needed + plan.gap;
            const int span = key->text().at(0).isLetterOrNumber() ? room : columns / plan.symbolsEach;
            fits = fits && span >= room && span <= columns;
            return span;
        }
        int span = 1;
        while (span < columns && span * (one + plan.gap) - plan.gap < needed)
            ++span;
        if (span > 1 && !key->text().at(0).isLetterOrNumber())
            fits = false;
        if (span > 1 && key->text().size() == 1)
            fits = false;
        return span;
    };

    plan.keys.clear();
    plan.spans.clear();
    for (const QVector<AACKeyButton*>& row : rows) {
        QVector<int> spans;
        for (const AACKeyButton* key : row)
            spans << spanOf(key);
        int from = 0;
        const QVector<int> ends = breakLine(spans, columns);
        for (int end : ends) {
            Line line;
            for (int i = from; i < end; ++i)
                line << row.at(i);
            plan.keys << line;
            QVector<int> widths = spans.mid(from, end - from);
            // The narrowest keys get the room that is left
            for (int used = std::accumulate(widths.cbegin(), widths.cend(), 0); plan.symbolsEach > 0 && used < columns; ++used)
                ++*std::min_element(widths.begin(), widths.end());
            plan.spans << widths;
            from = end;
        }
    }
    return fits;
}

int AACKeyboardScreen::lineHeight() const
{
    return m_highContrast ? m_spaceButton->sizeHint().height() : AACPagedArea::KeyHeight + 4;
}

bool AACKeyboardScreen::fitsOn(const Plan& plan, QSize display) const
{
    return plan.lines() * lineHeight() + 8 <= display.height();
}

int AACKeyboardScreen::typingScreenfuls(const Plan& plan, QSize display) const
{
    if (fitsOn(plan, display))
        return 1;
    const int room = qMax(1, (display.height() - m_area->heightOfMovers()) / lineHeight());
    return (plan.typingLines() + room - 1) / room;
}

int AACKeyboardScreen::screenfuls(const Plan& plan, QSize display) const
{
    if (fitsOn(plan, display))
        return 1;
    const int room = qMax(1, (display.height() - m_area->heightOfMovers()) / lineHeight());
    return (plan.lines() - plan.typingLines() + room - 1) / room + typingScreenfuls(plan, display); // which starts on a new one
}

AACKeyboardScreen::Plan AACKeyboardScreen::planFor(QSize display) const
{
    const Plan usual = planFor(display, pageRows());
    if (m_mode != LettersMode || AACKeyboardLanguages::letters().isEnglish())
        return usual;

    // The rows people know from other keyboards, unless even lines are better on this display
    const KeyRows evenly = evenRows();
    Plan even = planFor(display, evenly);
    const auto worse = [&](const Plan& plan) {
        return std::array<int, 4>{plan.wordsFit ? 0 : 1, screenfuls(plan, display),
                                  typingScreenfuls(plan, display), plan.lines()};
    };
    if (!m_shiftButton) { // nothing has to start a line, so they can also go on from one to the next
        KeyRows together(1);
        for (const auto& row : evenly)
            together.first() += row;
        const Plan flowing = planFor(display, together);
        if (worse(flowing) < worse(even))
            even = flowing;
    }
    return worse(even) < worse(usual) ? even : usual;
}

AACKeyboardScreen::Plan AACKeyboardScreen::planFor(QSize display, const KeyRows& rows) const
{
    int longest = 1;
    for (const auto& row : rows)
        longest = qMax(longest, int(row.size()));
    const QVector<int> choices = m_mode == GridMode ? QVector<int>{4, 8, 2}
        : longest > 20 ? QVector<int>{10, 9, 8, 7, 6, 5, 4} // the whole alphabet, see above
        : QVector<int>{longest, (longest + 1) / 2, (longest + 2) / 3};
    const int lineHeight = this->lineHeight();

    // Everything except the keys in the middle
    const auto planAround = [&](bool narrow) {
        Plan plan;
        plan.gap = narrow && m_highContrast ? 0 : 4;
        plan.margin = !narrow ? 4 : m_highContrast ? 0 : 2;
        const int room = display.width() - 2 * plan.margin;
        const auto widthOf = [&](const Line& line) {
            int all = -plan.gap;
            for (const QWidget* key : line)
                all += widthNeeded(static_cast<const AACKeyButton*>(key), narrow) + plan.gap;
            return all;
        };

        // Beside the page keys when there is room for words
        plan.predictions = m_predictiveStrip->isWanted();
        plan.predictionsBelow = display.width() < 600;
        Line modes{m_lettersModeButton, m_numbersModeButton, m_symbolsModeButton, m_gridModeButton};
        if (AACKeyboardLanguages::chosen().ownAlphabet())
            modes.insert(1, m_alphabetButton);
        const int half = int(modes.size() + 1) / 2;
        plan.modes = widthOf(modes) <= room ? QVector<Line>{modes} : QVector<Line>{modes.mid(0, half), modes.mid(half)};

        int widest = 1;
        for (const AACKeyButton* key : m_curatedKeys)
            widest = qMax(widest, widthNeeded(key, narrow));
        const int most = qMax(1, (room + plan.gap) / (widest + plan.gap));
        const int count = int(m_curatedKeys.size());
        const int lines = (count + most - 1) / most;
        for (int line = 0, from = 0; line < lines; ++line) {
            const int each = (count - from + lines - line - 1) / (lines - line);
            Line keys;
            for (int i = from; i < from + each; ++i)
                keys << m_curatedKeys.at(i);
            plan.symbols << keys;
            from += each;
        }

        const Line control{m_backspaceButton, m_spaceButton, m_enterButton, m_newLineButton, m_doneButton};
        plan.control = widthOf(control) <= room ? QVector<Line>{control} : QVector<Line>{control.mid(0, 3), control.mid(3)};
        return plan;
    };
    const auto fits = [&](const Plan& plan) { return fitsOn(plan, display); };

    Plan best;
    bool found = false;
    for (bool narrow : {false, true}) {
        Plan plan = planAround(narrow);
        for (int columns : choices) {
            plan.columns = columns;
            plan.wordsFit = planKeys(plan, rows, display.width(), narrow);
            if (!plan.wordsFit && (found || !narrow || columns != choices.last()))
                continue;
            if (!found || fits(plan) || plan.lines() < best.lines())
                best = plan;
            found = true;
            if (fits(best))
                break;
        }
        if (found && fits(best))
            break;
    }

    const auto finish = [&](Plan& plan) {
        if (fits(plan)) {
            plan.predictionsWithLetters = plan.predictions && plan.predictionsBelow;
            return;
        }
        // On screenfuls: suggestions are above the letters, unless that would push Space and Enter,
        // which are on the first line after the letters, off a screenful they fit on. Those are
        // needed more often.
        if (plan.predictions) {
            const int room = (display.height() - m_area->heightOfMovers()) / lineHeight;
            const int together = plan.typingLines() <= room ? plan.typingLines() : int(plan.keys.size()) + 1;
            plan.predictionsWithLetters = together != room;
            plan.predictionsBelow = plan.predictionsBelow || plan.predictionsWithLetters;
        }
        // The keys for typing fill their screenful, if they fit on one
        if (!m_highContrast) {
            const int most = qMax(plan.typingLines(), plan.lines() - plan.typingLines());
            plan.keyHeight = qMax(int(AACPagedArea::KeyHeight), (display.height() - AACPagedArea::KeyHeight - 8) / most - 4);
        }
    };
    finish(best);

    // Equal columns waste room when a word needs more than one of them
    const bool wideWord = std::any_of(best.spans.cbegin(), best.spans.cend(), [](const QVector<int>& line) {
        return std::any_of(line.cbegin(), line.cend(), [](int span) { return span > 1; });
    });
    if (m_mode != GridMode || !wideWord)
        return best;

    // So each word gets the room it needs, but only to save a screenful or make the keys taller
    const auto heightOfKeys = [&](const Plan& plan) {
        return fits(plan) ? display.height() / plan.lines() : m_highContrast ? lineHeight : plan.keyHeight;
    };
    for (bool narrow : {false, true}) {
        for (int each : {8, 4}) {
            Plan plan = planAround(narrow);
            plan.symbolsEach = each;
            plan.columns = display.width() - 2 * plan.margin + plan.gap;
            if (!planKeys(plan, rows, display.width(), false)) // every key keeps its full width
                continue;
            finish(plan);
            const int more = screenfuls(plan, display) - screenfuls(best, display);
            if (more < 0 || (more == 0 && heightOfKeys(plan) > heightOfKeys(best)))
                best = plan;
        }
    }
    return best;
}

// Puts controls on lines of their own. The controls themselves stay the same.
static void placeLines(QVBoxLayout* column, const QVector<QVector<QWidget*>>& lines, int gap, const QWidget* widest)
{
    for (int i = 0; i < column->count(); ++i) {
        while (QLayoutItem* item = column->itemAt(i)->layout()->takeAt(0))
            delete item;
    }
    while (column->count() < lines.size())
        column->addLayout(new QHBoxLayout());
    for (int i = 0; i < lines.size(); ++i) {
        auto* line = static_cast<QHBoxLayout*>(column->itemAt(i)->layout());
        line->setSpacing(gap);
        for (QWidget* control : lines.at(i))
            line->addWidget(control, control == widest ? 1 : 0);
    }
}

void AACKeyboardScreen::arrangeRows()
{
    if (m_arranging || m_keyRows.isEmpty() || width() <= 0 || height() <= 0)
        return;
    const Plan plan = planFor(size());
    if (plan == m_plan)
        return;
    QScopedValueRollback<bool> arranging(m_arranging, true);
    m_plan = plan;

    const int gap = m_highContrast ? 0 : 4; // the stylesheet has its own gap above and below
    QWidget* predictions = findChild<QWidget*>("predictiveStrip"); // sizes its own words
    QVector<Line> top = plan.modes;
    m_topRowSpacer->setVisible(!plan.predictionsBelow);
    m_keyboardLayout->removeWidget(predictions);
    if (plan.predictionsWithLetters)
        m_keyboardLayout->insertWidget(0, predictions);
    else if (plan.predictionsBelow)
        top << Line{predictions};
    else
        top.last() << m_topRowSpacer << predictions;
    placeLines(m_topRowLayout, top, plan.gap, predictions);
    predictions->setVisible(plan.predictions); // now, so the letters move only once
    placeLines(m_curatedStripLayout, plan.symbols, plan.gap, nullptr);
    placeLines(m_controlRowLayout, plan.control, plan.gap, m_spaceButton);
    for (const Line& line : plan.control) {
        for (QWidget* key : line) // or the others would take room that Space needs for its word
            key->setMinimumWidth(widthNeeded(static_cast<AACKeyButton*>(key), true));
    }
    for (QVBoxLayout* part : {m_topRowLayout, m_curatedStripLayout, m_controlRowLayout})
        part->setSpacing(gap);
    m_topRowLayout->setContentsMargins(plan.margin, gap, plan.margin, gap);
    m_curatedStripLayout->setContentsMargins(plan.margin, 0, plan.margin, gap);
    m_keyboardLayout->setContentsMargins(plan.margin, 0, plan.margin, 0);
    m_controlRowLayout->setContentsMargins(plan.margin, gap, plan.margin, gap);

    while (QLayoutItem* item = m_keyboardGrid->takeAt(0))
        delete item; // the keys themselves stay
    // Columns of one pixel have the gap inside them
    const int gapInside = plan.symbolsEach > 0 ? plan.gap : 0;
    m_keyboardGrid->setHorizontalSpacing(plan.gap - gapInside);
    m_keyboardGrid->setVerticalSpacing(gap);
    for (int i = 0; i < plan.keys.size(); ++i) {
        for (int k = 0, column = 0; k < plan.keys.at(i).size(); ++k) {
            m_keyboardGrid->addWidget(plan.keys.at(i).at(k), i, column, 1, plan.spans.at(i).at(k) - gapInside);
            column += plan.spans.at(i).at(k);
        }
    }
    // AACFocus goes in the order the keys are stacked, and a key can have moved to another line
    if (m_mode == LettersMode && !AACKeyboardLanguages::letters().isEnglish()) {
        for (const Line& line : plan.keys) {
            for (QWidget* key : line)
                key->raise();
        }
    }
    for (int column = 0; column < qMax(plan.columns, m_keyboardGrid->columnCount()); ++column)
        m_keyboardGrid->setColumnStretch(column, column < plan.columns - gapInside ? 1 : 0);

    // Every line of keys gets as much of the display as the others, so no height is wasted
    m_mainLayout->setStretchFactor(m_topRowWidget, int(plan.modes.size()));
    m_mainLayout->setStretchFactor(m_curatedStripWidget, int(plan.symbols.size()));
    m_mainLayout->setStretchFactor(m_keyboardWidget, int(plan.keys.size()));
    m_mainLayout->setStretchFactor(m_controlRowWidget, int(plan.control.size()));
    for (QWidget* part : {m_topRowWidget, m_curatedStripWidget, m_keyboardWidget, m_controlRowWidget}) {
        const auto keys = part->findChildren<AACKeyButton*>();
        for (AACKeyButton* key : keys) {
            if (!predictions->isAncestorOf(key))
                key->setMinimumHeight(plan.keyHeight);
        }
    }

    // Everything moves at once, so keys never overlap on the way. The inside goes first,
    // because each layout remembers how tall the ones inside it were.
    const std::initializer_list<QLayout*> inside = {m_topRowLayout, m_curatedStripLayout, m_keyboardGrid,
                                                    m_keyboardLayout, m_controlRowLayout, m_mainLayout};
    for (QLayout* layout : inside) {
        layout->invalidate();
        layout->activate();
    }
    m_area->arrange();
    shareLayout();
}

QWidget* AACKeyboardScreen::startingKey() const
{
    if (m_area->parts() < 2 || m_plan.keys.isEmpty())
        return nullptr;
    return m_plan.keys.first().first();
}

bool AACKeyboardScreen::eventFilter(QObject* watched, QEvent* e)
{
    if (e->type() == QEvent::LayoutRequest && watched == m_mainLayout->parentWidget())
        arrangeRows(); // words can have a new size
    return QWidget::eventFilter(watched, e);
}

void AACKeyboardScreen::showEvent(QShowEvent* e)
{
    QWidget::showEvent(e);
    if (m_shareWhenShown)
        shareLayout();
}

void AACKeyboardScreen::resizeEvent(QResizeEvent* e)
{
    QWidget::resizeEvent(e);
    arrangeRows();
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

        if (isLastRow && AACKeyboardLanguages::letters().capitals) {
            //: The key for one capital letter, as on a real keyboard
            auto* shift = new AACKeyButton(tr("Shift"), m_accessibility, this);
            shift->setObjectName("shiftButton");
            AACElementRegistry::setWrites(shift);
            m_shiftButton = shift;
            connect(shift, &AACKeyButton::keyActivated,
                    this, &AACKeyboardScreen::toggleShift);
            shift->setHighlighted(m_shift || m_capsLock);
            m_keyboardGrid->addWidget(shift, row, col++);
        }

        for (const QString& key : rowKeys) {
            const bool halfSpace = key == AACHalfSpace; // there is nothing to see
            //: A key for Persian. It keeps two letters from joining, and nothing can be seen.
            auto* btn = new AACKeyButton(halfSpace ? tr("Half space") : key, m_accessibility, this);
btn->setObjectName("key_" + key);
            AACElementRegistry::setWrites(btn);

            connect(btn, &AACKeyButton::keyActivated,
                    this, [this, key]() { handleKeyButtonActivated(key); });
            addVariants(btn);
connect(btn, &AACKeyButton::hovered,
        this, [this, btn]() {
            m_inputController->handleHoverKey(btn);
        });
            m_keyboardGrid->addWidget(btn, row, col++);
        }

        if (isLastRow)
            m_keyboardGrid->addWidget(makeAccentsKey(), row, col++);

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
            AACElementRegistry::setWrites(btn);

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
        if (row == m_numbersRows.size())
            m_keyboardGrid->addWidget(makeAccentsKey(), row - 1, col);
    }
}

// No symbol here has other versions, so there is no Accents key
void AACKeyboardScreen::buildSymbolsLayout()
{
    int row = 0;
    for (const QStringList& rowKeys : m_symbolsRows) {
        int col = 0;
        for (const QString& key : rowKeys) {
            auto* btn = new AACKeyButton(key, m_accessibility, this);
btn->setObjectName("key_" + key);
            AACElementRegistry::setWrites(btn);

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

    auto place = [&](AACKeyButton* btn, const QString& help, const QString& role) {
        connect(btn, &AACKeyButton::keyActivated,
                this, [this, btn]() { m_inputController->handleActivation(btn); });
        AAC::setElementHelp(btn, help);
        AAC::setRole(btn, role);
        m_keyboardGrid->addWidget(btn, row, col);
        if (++col >= columns) {
            col = 0;
            ++row;
        }
    };

    for (const QString& item : std::as_const(m_gridItems)) {
        auto* btn = new AACKeyButton(item, m_accessibility, this);
        btn->setObjectName("item_" + item);
        btn->setPressEarcon(AACEvent::Action);
        AAC::setSemanticTag(btn, semanticTagForSymbol(item));
        AACElementRegistry::setWrites(btn);
        place(btn, helpForSymbol(item), "gridSymbol");
    }

    for (const EditingKey& key : EDITING_KEYS) {
        auto* btn = new AACKeyButton(tr(key.words), m_accessibility, this);
        btn->setObjectName(QLatin1String(key.name));
        btn->setPressEarcon(key.kind == EditingKey::Moves ? AACEvent::MoveCursor : AACEvent::Action);
        if (key.kind == EditingKey::Deletes)
            btn->setDeepWell(true);
        place(btn, tr(key.help), "control");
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
        m_predictiveStrip->setContext(text.left(cursorPosition));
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
        // Keys in a pop-up keep their own size, and Up and Down look after themselves
        if (btn->window() == window() && btn->parentWidget() != m_area && !(predictions && predictions->isAncestorOf(btn)))
            m_accessibility->layoutEngine()->scaleInteractiveWidget(btn, largeTargets);
    }

    // Keys fill the height of their line. Without this there are gaps where a finger misses.
    for (QWidget* part : {m_topRowWidget, m_curatedStripWidget, m_keyboardWidget, m_controlRowWidget}) {
        const auto keys = part->findChildren<AACKeyButton*>();
        for (AACKeyButton* key : keys) {
            if (!(predictions && predictions->isAncestorOf(key))) {
                key->setWordWrap(true);
                QSizePolicy policy = key->sizePolicy();
                policy.setVerticalPolicy(QSizePolicy::Expanding);
                if (part == m_keyboardWidget)
                    policy.setHorizontalPolicy(QSizePolicy::Ignored); // columns are all as wide as each other
                key->setSizePolicy(policy);
            }
        }
    }

    m_plan = Plan(); // keys can have a new size
    arrangeRows();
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
bool AACKeyboardScreen::handleEditingButton(const AACKeyButton* btn)
{
    for (const EditingKey& key : EDITING_KEYS) {
        if (btn->objectName() == QLatin1String(key.name)) {
            emit (this->*key.press)();
            return true;
        }
    }
    return false;
}

void AACKeyboardScreen::handleKeyButtonActivated(const QString& text)
{
    if (takeForAccents(text))
        return;

    QString out = m_exact ? text : applySmartSpacing(applyAutoCapitalization(text));

    if ((m_shift || m_capsLock) && out.size() == 1)
        out = AACKeyboardLanguages::letters().capital(out.at(0));

    emit characterTyped(out);

    if (m_shift && !m_capsLock)
        toggleShift();
}

void AACKeyboardScreen::handleBackspaceActivated()
{
    // At the start there may still be a selection. The box says if there is nothing to delete.
    if (m_exact || m_cursorPosition <= 0) {
        emit backspacePressed();
        return;
    }

    const int pos = m_cursorPosition;
    const QString& t = m_currentText;

    // --- 1. DELETE SPACE AFTER PUNCTUATION AS A UNIT (".␣" → ".")
    if (pos >= 2 &&
        t.at(pos - 1) == ' ' &&
        AACKeyboardLanguages::isPunctuation(t.at(pos - 2))) {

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
    if (m_secret) {
        emit readBackRequested();
        return;
    }
    emit characterTyped(QStringLiteral("\n"));
}

void AACKeyboardScreen::handleSpaceActivated()
{
    if (m_exact) {
        emit spacePressed();
        return;
    }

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

        if (AACKeyboardLanguages::isPunctuation(prev)) {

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
        if (AACKeyboardLanguages::endsSentence(prev) || prev == '\n')
            return true;

        // punctuation before spaces
        if (prev.isSpace()) {
            int i = cursorPos - 1;
            while (i > 0 && text.at(i).isSpace())
                --i;

            if (i >= 0) {
                QChar beforeSpace = text.at(i);
                if (AACKeyboardLanguages::endsSentence(beforeSpace))
                    return true;
            }
        }

        return false;
    }

    // --- LETTERS MODE ---
    QChar prev = text.at(cursorPos - 1);

    if (AACKeyboardLanguages::endsSentence(prev) || prev == '\n')
        return true;

    if (prev.isSpace()) {
        int i = cursorPos - 1;
        while (i > 0 && text.at(i).isSpace())
            --i;

        if (i >= 0) {
            QChar beforeSpace = text.at(i);
            if (AACKeyboardLanguages::endsSentence(beforeSpace))
                return true;
        }
    }

    return false;
}
QString AACKeyboardScreen::applyAutoCapitalization(const QString& input) const
{
    if (input.size() == 1 && input.at(0).isLetter()) {
        if (shouldAutoCapitalize(m_currentText, m_cursorPosition))
            return AACKeyboardLanguages::letters().capital(input.at(0));
    }
    return input;
}

QString AACKeyboardScreen::applySmartSpacing(const QString& typed) const
{
    // Remove space before punctuation
    if (typed.size() == 1 && !m_currentText.isEmpty() && m_cursorPosition > 0) {
        const QChar ch = typed.at(0);
        if (AACKeyboardLanguages::isPunctuation(ch)) {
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

    // Only the word or phrase being written, never a full stop or symbol before it
    AACPredictionEngine::placeFor(m_currentText, m_cursorPosition, replacement, &start, &end);

    QString before = m_currentText.left(start);
    QString after  = m_currentText.mid(end);

    // --- 1. CURSOR-AWARE CAPITALIZATION ---
    QString word = replacement;
    if (!m_exact && shouldAutoCapitalize(m_currentText, start))
        word[0] = AACKeyboardLanguages::letters().capital(word.at(0));

    // --- 2. CURSOR-AWARE PUNCTUATION MERGING ---
    const QChar afterFirst = after.isEmpty() ? QChar() : after.at(0);
    const bool afterIsPunct = AACKeyboardLanguages::isPunctuation(afterFirst);

    // If replacement ends with punctuation and after also starts with punctuation → collapse
    if (!after.isEmpty() && afterIsPunct && !word.isEmpty()) {
        const QChar last = word.at(word.size() - 1);
        if (AACKeyboardLanguages::isPunctuation(last)) {
            // Remove duplicate punctuation
            if (last == afterFirst)
                after.remove(0, 1);
        }
    }

    // --- 3. CURSOR-AWARE SPACING ---
    const bool beforeHasSpace = !before.isEmpty()
        && (before.endsWith(' ') || QStringLiteral("([{\"'").contains(before.back()));
    const bool afterHasSpace  = !after.isEmpty() && after.startsWith(' ');

    QString newText = before;

    // Leading space if needed
    if (!m_exact && !beforeHasSpace && !before.isEmpty() && !before.endsWith('\n'))
        newText += ' ';

    int wordStartPos = newText.size();
    newText += word;
    int wordEndPos = newText.size();

    // Trailing space rules
    bool needTrailingSpace = false;

    if (m_exact) {
        // Nothing that was not chosen
    } else if (after.isEmpty()) {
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
        if (AACKeyboardLanguages::isPunctuation(last)) {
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

    if (m_shiftButton)
        m_shiftButton->setHighlighted(m_shift || m_capsLock);
}

void AACKeyboardScreen::toggleCapsLock()
{
    m_capsLock = !m_capsLock;

    if (m_capsLock && !m_shift)
        m_shift = true;
    else if (!m_capsLock && m_shift)
        m_shift = false;

    emit shiftStateChanged(m_shift);

    if (m_shiftButton)
        m_shiftButton->setHighlighted(m_shift || m_capsLock);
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
