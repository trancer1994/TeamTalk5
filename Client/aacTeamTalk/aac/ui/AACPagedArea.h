#pragma once

#include <QBoxLayout>
#include <QPointer>
#include <QVector>
#include <QWidget>

class AACAccessibilityManager;
class AACKeyButton;
class AACScreenBase;

// A column of controls that fits every display size without shrinking a key.
// What does not fit is on the next screenful, and no key is ever cut in half. Up and Down
// go from one to the next, and are only there when they are needed. They are below the
// controls, or beside them on a phone on its side, where height is short. AACFocus brings
// its own control into view.
class AACPagedArea : public QWidget
{
    Q_OBJECT
public:
    // Big enough for a finger, eye gaze or a shaky hand
    static constexpr int KeyHeight = 60;

    explicit AACPagedArea(AACAccessibilityManager* aac, QWidget* parent = nullptr);

    // Makes one that fills a screen, and gives back the column to put controls in
    static QVBoxLayout* fill(AACScreenBase* screen, AACAccessibilityManager* aac);

    QVBoxLayout* column() const { return m_column; }
    // Controls beside each other, or below each other when the display is too narrow
    QBoxLayout* addRow(const QList<QWidget*>& controls, int at = -1, int roomEach = 0);
    // The same for a row that is inside something else in the column, such as a message.
    // With roomEach they are beside each other when each has that much room, or as much as its
    // longest word needs if that is more. Without it, only when all their words fit on one line.
    static constexpr int LongestWord = 1; // no more room than that
    void arrangeRow(QBoxLayout* row, int roomEach = 0);
    // Keys beside each other when their words fit on one line, and also when each has 200
    // pixels, with long words on a second line. A phone on its side then shows more at once.
    static constexpr int RoomForKey = 200;
    QBoxLayout* addKeys(const QList<QWidget*>& keys, int at = -1);
    // The same for a row of keys that is inside something else in the column
    void arrangeKeys(QBoxLayout* row);
    // A row of two keys inside a row with one more has the property "aacTwoKeys" set to true and
    // a stretch of 2, so they are only all beside each other when every word fits.
    // A name above its control goes beside it on wide displays when their QBoxLayout has the
    // property "aacBesideWhenWide" set to true.
    // Two keys to put in a row as if they were one, so a narrow display has two beside each
    // other before it has one. It takes up no room when both are hidden.
    QWidget* pair(QWidget* first, QWidget* second, int roomEach);
    // The first by itself, and then the others beside each other where they fit. On a phone on
    // its side, where the last one would need two lines, there are two rows of two instead.
    void addFourKeys(AACKeyButton* first, AACKeyButton* second, AACKeyButton* third, AACKeyButton* fourth);
    // Words with their keys below them, beside each other. On a wide, short display where that
    // does not fit, the words go beside the keys, so that both can be seen at once.
    void addWordsAndKeys(const QList<QWidget*>& words, const QList<AACKeyButton*>& keys);
    // A widget in the column with the property "aacNewScreen" set to true starts a new
    // screenful when not everything fits, such as the letters of a keyboard.
    // A container with the property "aacTogether" set to true stays on one screenful if it
    // can, such as a message with who wrote it.

    // Gets the room that is left when everything fits, such as a list that can show more
    void fillWith(QWidget* control);

    void showControl(QWidget* control);
    int parts() const { return int(m_tops.size()); }
    int part() const { return m_part; }
    void showPart(int part);
    // For a screen to read. AACFocus goes to Down, if there is more than fits.
    void startAtTop();
    // On a very short display, such as a phone on its side, the controls are no further apart
    // than this. It never makes a control smaller. With narrowToo, that is also so on displays
    // narrower than 360 pixels.
    void setShortSpacing(int spacing, bool narrowToo = false)
    {
        m_shortSpacing = spacing;
        m_shortWhenNarrow = narrowToo;
    }
    // Up and Down stay below on a phone on its side too, for a screen that works out its own
    // rows from the whole width, such as the keyboard
    void keepMoversBelow() { m_moversBelow = true; }
    // How tall one control can be and still be seen whole when Up and Down are there
    int roomForOne() const;
    // How tall Up and Down are, when they are there and below the controls
    int heightOfMovers() const;
    // For a screen that has just moved its controls, so nothing overlaps on the way
    void arrange();

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    void arrangeOnce();
    int widthBeside() const;
    bool isMoversOnLeft() const;
    int roomAcross() const { return width() - m_beside; }
    void putNamesBeside(int room);
    void putTwoAndTwo(int room);
    void step(int by);

    AACAccessibilityManager* m_aac = nullptr;
    QWidget* m_view = nullptr;  // the part being shown
    QWidget* m_page = nullptr;  // everything, in one column
    QVBoxLayout* m_column = nullptr;
    AACKeyButton* m_up = nullptr;
    AACKeyButton* m_down = nullptr;
    QVector<QPointer<QBoxLayout>> m_rows;
    void useShortSpacing();
    int m_shortSpacing = 0;
    bool m_shortWhenNarrow = false;
    int m_fullSpacing = 0; // what it was, for when the display is taller again
    void putWordsBeside(bool beside);
    QVector<AACKeyButton*> m_fourKeys;
    QBoxLayout* m_fourTop = nullptr;   // the first, or the first two
    QBoxLayout* m_fourPair = nullptr;  // the second and third, or only the third
    QBoxLayout* m_fourBelow = nullptr; // those, and the fourth
    int heightOfPage() const;
    QBoxLayout* m_wordsAndKeys = nullptr;
    QBoxLayout* m_wordKeys = nullptr;
    QVector<int> m_tops{0};
    QVector<QRect> m_places; // where everything was after the last arrange()
    int m_unchanged = 0;     // how many times in a row nothing moved
    int m_part = 0;
    bool m_moversBelow = false;
    int m_beside = 0;       // how wide Up and Down are beside the controls, or 0
    QSize m_besideSize;     // the size of this when they went there
    int m_besideHeight = 0; // the shortest the page has been since then
    int m_wheel = 0;
    QPointer<QWidget> m_filler;
    // Off once the person has looked somewhere else, so that a change on the screen,
    // such as somebody starting to talk, does not take them back
    bool m_followFocus = true;
    bool m_arranging = false;
};
