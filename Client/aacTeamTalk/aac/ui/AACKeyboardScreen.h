#pragma once

#include <QWidget>
#include <QVector>
#include <QStringList>
#include <QPointer>

class AACAccessibilityManager;
class AACInputController;
class AACKeyButton;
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
    QSize minimumSizeHint() const override;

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

    // Curated strip semantic context
    void curatedStripSymbolsChanged(const QStringList& symbols);

    // Grid navigation
    void clearRequested();
    void deleteWordRequested();
    void clearSentenceRequested();

    void doneRequested();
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
    void clearKeyboardLayout();

    // Rows that are too wide for the display go onto two lines, in the same order
    bool event(QEvent* e) override;
    void resizeEvent(QResizeEvent* e) override;
    void arrangeRows();
    void placeKeys(bool split);
    void placeCuratedSymbols(bool split);
    int keysWidth(bool split) const;
    int curatedWidth(bool split) const;

    // Mode keys
    void handleModeLetters();
    void handleModeNumbers();
    void handleModeSymbols();
    void handleModeGrid();

    // Keyboard content population
    void populateLettersRows();
    void populateNumbersRows();
    void populateSymbolsRows();
    void populateGridItems();

    // Popup
    QWidget* buildPopupForKey(AACKeyButton* btn);
    void addVariants(AACKeyButton* btn);

    // Key handling
    void handleKeyButtonActivated(const QString& text);
    bool handleEditingButton(const QString& text);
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
    QVBoxLayout* m_mainLayout = nullptr;
    QHBoxLayout* m_topRowLayout = nullptr;
    QHBoxLayout* m_curatedStripLayout = nullptr;
    QHBoxLayout* m_curatedStripSecondLine = nullptr;
    QVBoxLayout* m_keyboardLayout = nullptr;
    QHBoxLayout* m_controlRowLayout = nullptr;
    QHBoxLayout* m_predictiveLayout = nullptr;

    QWidget* m_topRowWidget = nullptr;
    QWidget* m_curatedStripWidget = nullptr;
    QWidget* m_keyboardWidget = nullptr;
    QWidget* m_controlRowWidget = nullptr;
    PredictiveStrip* m_predictiveStrip = nullptr;

    QGridLayout* m_keyboardGrid = nullptr;
    QVector<QVector<QPointer<AACKeyButton>>> m_keyRows; // this page's rows before any are split
    QVector<QPointer<AACKeyButton>> m_curatedKeys;
    bool m_keysSplit = false;
    bool m_curatedSplit = false;

    // Buttons
    AACKeyButton* m_lettersModeButton = nullptr;
    AACKeyButton* m_numbersModeButton = nullptr;
    AACKeyButton* m_symbolsModeButton = nullptr;
    AACKeyButton* m_gridModeButton = nullptr;

    AACKeyButton* m_backspaceButton = nullptr;
    AACKeyButton* m_spaceButton = nullptr;
    AACKeyButton* m_enterButton = nullptr;
    AACKeyButton* m_newLineButton = nullptr;

    AACKeyButton* m_shiftButtonLeft = nullptr;
    AACKeyButton* m_shiftButtonRight = nullptr;

    // State
    CursorPlacementMode m_cursorPlacement = CursorAfterSpace;
    QString m_currentText;
    int m_cursorPosition = 0;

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
