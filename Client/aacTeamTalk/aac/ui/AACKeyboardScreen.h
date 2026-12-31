#pragma once

#include <QWidget>
#include <QVector>
#include <QStringList>
#include <QPointer>

class AACAccessibilityManager;
class AACInputController;
class AACKeyButton;
class AACPagedArea;
class PredictiveStrip;
class QVBoxLayout;
class QHBoxLayout;
class QGridLayout;
class QTimer;
class QKeyEvent;

class AACKeyboardScreen : public QWidget
{
    Q_OBJECT

public:
    enum KeyboardMode {
        LettersMode,
        NumbersMode,
        SymbolsMode,
        GridMode
    };
    Q_ENUM(KeyboardMode)

    explicit AACKeyboardScreen(AACAccessibilityManager* accessibility,
                               QWidget* parent = nullptr);
    ~AACKeyboardScreen();

    void setText(const QString& text);
    void updateCursorContext(int cursorPosition, const QString& text);
    void setPredictions(const QStringList& words);
    QString contextualHelp() const;
    // The two parts of its help while a message is written: choosing keys here, and real keys
    static QString messageHelp();
    static QString keyboardHelp();

    // For names, addresses and passwords. Only what is chosen is written, with no capitals, spaces
    // or full stops added. The page they were on comes back afterwards.
    // Server addresses are always in English letters.
    void startExact(bool numbers, bool secret, bool address = false);
    void endExact();

    enum CursorPlacementMode {
        CursorAfterSpace,         // Proloquo style
        CursorAfterWord,          // LAMP style
        CursorBetweenWordAndSpace, // TD Snap style
    CursorAfterPunctuation       // ⭐ NEW
    };

public slots:
    void setMode(KeyboardMode mode);
    void onFreezeStateChanged(bool frozen);
    void onHighContrastChanged(bool enabled);
    // Kept for scanning the strip of core symbols
    void setCoreSymbolsFirst(bool enabled);
    void setCuratedStripDwellEnabled(bool enabled);
    void setHighContrastEnabled(bool enabled);

    // Where writing starts when the keyboard opens. When it takes more than one screenful,
    // that is the first letter, so the letters are there at once. Otherwise there is none.
    QWidget* startingKey() const;

signals:
    void characterTyped(const QString& text);
    void backspacePressed();
    void spacePressed();
    void doubleSpacePressed(); // the space before the cursor becomes a full stop and a space
    void enterPressed();
    void modeChanged(KeyboardMode mode);
    void shiftStateChanged(bool shiftOn);
    void predictionInserted(const QString& word);
    void replaceText(const QString& text, int cursorPosition);
    void symbolSemantic(const QString& tag); // what the symbol just written means

    // Curated strip semantic context
    void curatedStripSymbolsChanged(const QStringList& symbols);

    // Grid navigation
    void clearRequested();
    void deleteWordRequested();
    void clearSentenceRequested();
    void undoRequested();

    void doneRequested();
    void readBackRequested(); // while writing a password
    void moveCursorLeft();
    void moveCursorRight();
    void moveCursorWordLeftRequested();
    void moveCursorWordRightRequested();
    void selectLeftRequested();
    void selectRightRequested();
    void selectWordLeftRequested();
    void selectWordRightRequested();

protected:
    // UI builders
    void buildUi();
    void buildTopRow();
    void buildCuratedSymbolStrip();
    void buildKeyboardArea();
    void buildControlRow();

    // Layout builders
    void buildLettersLayout();
    void buildNumbersLayout();
    void buildSymbolsLayout();
    void buildGridLayout();
    void rebuildKeyboard();
    void shareLayout();
    void clearKeyboardLayout();

    // Fitting the display. Keys never get smaller: rows go onto more lines, and what is
    // still too tall goes onto screenfuls, with the keys for typing together.
    using Line = QVector<QWidget*>;
    struct Plan {
        QVector<Line> modes, symbols, control;
        QVector<Line> keys;
        QVector<QVector<int>> spans; // how many columns each key takes
        int columns = 1;
        int symbolsEach = 0; // on a line, when words have just the room they need, in columns of one pixel
        int gap = 4;
        int margin = 4;
        int keyHeight = 60;
        bool wordsFit = true; // no key is too narrow for what is on it
        bool predictions = false;
        bool predictionsBelow = false;       // on a line of their own
        bool predictionsWithLetters = false; // which is just above the letters
        int typingLines() const { return int(keys.size() + control.size()) + (predictionsWithLetters ? 1 : 0); }
        int lines() const
        {
            return int(modes.size() + symbols.size()) + typingLines()
                + (predictions && predictionsBelow && !predictionsWithLetters ? 1 : 0);
        }
        bool operator==(const Plan& o) const;
    };
    bool eventFilter(QObject* watched, QEvent* e) override;
    void resizeEvent(QResizeEvent* e) override;
    void showEvent(QShowEvent* e) override;
    void arrangeRows();
    using KeyRows = QVector<QVector<AACKeyButton*>>;
    KeyRows pageRows() const;
    KeyRows evenRows() const;
    Plan planFor(QSize display) const;
    Plan planFor(QSize display, const KeyRows& rows) const;
    bool planKeys(Plan& plan, const KeyRows& rows, int width, bool narrow) const;
    int lineHeight() const;
    bool fitsOn(const Plan& plan, QSize display) const;
    int screenfuls(const Plan& plan, QSize display) const;
    int typingScreenfuls(const Plan& plan, QSize display) const;
    int widthNeeded(const AACKeyButton* key, bool narrow) const;

    // Mode keys
    void handleModeLetters();
    void handleModeNumbers();
    void handleModeSymbols();
    void handleModeGrid();

    // The language in the settings, and English letters for somebody who writes in another alphabet
    void useLanguage();
    void showAlphabetKeys();
    void setEnglishLetters(bool on);
    void changeAlphabet();

    // Keyboard content population
    void populateLettersRows();
    void populateNumbersRows();
    void populateSymbolsRows();
    void populateGridItems();

    // Popup
    QWidget* buildPopupForKey(AACKeyButton* btn, const QRect& room);
    void addVariants(AACKeyButton* btn);
    void openVariants(AACKeyButton* btn);

    // The next key chosen after "Accents" opens its other versions
    AACKeyButton* makeAccentsKey();
    void setAccents(bool on);
    bool takeForAccents(const QString& text);

    // Key handling
    void handleKeyButtonActivated(const QString& text);
    bool handleEditingButton(const AACKeyButton* btn);
    void handleBackspaceActivated();
    void handleEnterActivated();
    void handleNewLineActivated();
    void handleSpaceActivated();

    // Auto-capitalization + spacing
    bool shouldAutoCapitalize(const QString& text, int cursorPos) const;
    QString applyAutoCapitalization(const QString& input) const;
    QString applySmartSpacing(const QString& typed) const;

    // Shift / CapsLock
    void toggleShift();
    void toggleCapsLock();

    // Highlight helpers
    QString currentTokenAtCursor() const;
    QString previousToken(int cursorPos) const;
    void replaceTokenAtCursor(const QString& replacement);
    void predictionChosen(const QString& word);

    // Visual settings
    void applyVisualSettings();
    void applyLargeTargets();

    // Keyboard navigation via arrow keys
    void keyPressEvent(QKeyEvent* e) override;

private:
    // Core managers
    AACAccessibilityManager* m_accessibility = nullptr;
    AACInputController* m_inputController = nullptr;

    // Layouts
    AACPagedArea* m_area = nullptr;
    QVBoxLayout* m_mainLayout = nullptr; // the column of m_area
    QVBoxLayout* m_topRowLayout = nullptr;
    QVBoxLayout* m_curatedStripLayout = nullptr;
    QVBoxLayout* m_keyboardLayout = nullptr;
    QVBoxLayout* m_controlRowLayout = nullptr;
    QHBoxLayout* m_predictiveLayout = nullptr;

    QWidget* m_topRowWidget = nullptr;
    QWidget* m_curatedStripWidget = nullptr;
    QWidget* m_keyboardWidget = nullptr;
    QWidget* m_controlRowWidget = nullptr;
    PredictiveStrip* m_predictiveStrip = nullptr;

    QGridLayout* m_keyboardGrid = nullptr;
    QVector<QVector<QPointer<AACKeyButton>>> m_keyRows; // this page's rows before any are split
    QVector<QPointer<AACKeyButton>> m_curatedKeys;
    Plan m_plan; // what is on the display now
    bool m_arranging = false;
    bool m_shareWhenShown = false;
    QWidget* m_topRowSpacer = nullptr;

    // Buttons
    AACKeyButton* m_lettersModeButton = nullptr;
    AACKeyButton* m_alphabetButton = nullptr; // hidden for the languages in English letters
    AACKeyButton* m_numbersModeButton = nullptr;
    AACKeyButton* m_symbolsModeButton = nullptr;
    AACKeyButton* m_gridModeButton = nullptr;

    AACKeyButton* m_backspaceButton = nullptr;
    AACKeyButton* m_spaceButton = nullptr;
    AACKeyButton* m_enterButton = nullptr;
    AACKeyButton* m_newLineButton = nullptr;
    AACKeyButton* m_doneButton = nullptr;

    AACKeyButton* m_shiftButton = nullptr;
    AACKeyButton* m_accentsButton = nullptr;

    // State
    CursorPlacementMode m_cursorPlacement = CursorAfterSpace;
    QString m_currentText;
    int m_cursorPosition = 0;

    bool m_exact = false;
    bool m_secret = false; // a password
    bool m_accents = false;
    KeyboardMode m_modeBefore = LettersMode;
    bool m_englishBefore = false;
    QString m_language; // on the keys now
    bool m_shift = false;
    bool m_capsLock = false;
    bool m_frozen = false;
    bool m_highContrast = false;
    bool m_coreSymbolsFirst = false;
    bool m_curatedStripDwell = false;

    // Backspace repeat
    QTimer* m_backspaceRepeatTimer = nullptr;

    // Keyboard mode
    KeyboardMode m_mode = LettersMode;

    // Rows
    QVector<QStringList> m_lettersRows;
    QVector<QStringList> m_numbersRows;
    QVector<QStringList> m_symbolsRows;
    QStringList m_gridItems;
};
