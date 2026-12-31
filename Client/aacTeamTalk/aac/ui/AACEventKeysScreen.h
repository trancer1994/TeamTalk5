#pragma once
#include "AACConversationRecorder.h"
#include "AACKeyButton.h"
#include "AACScreenBase.h"

class AACPagedArea;
class QGridLayout;
class QLabel;

// A list of events to jump to: the jump history, the bookmarks and the timeline.
// One below the other. On a wide, short display where they do not all fit, two go beside each other.
class AACEventKeysScreen : public AACScreenBase
{
    Q_OBJECT
public:
    AACEventKeysScreen(const QString& title, AACAccessibilityManager* aac, QWidget* parent = nullptr);

signals:
    void requestJumpToIndex(int index);

protected:
    void addEvent(int index, const AACConversationRecorder::Event& ev, const QString& means = QString());
    // For a list that can be emptied. Nobody is asked if they are sure, because it can be put
    // back until they leave.
    void addClearKey(const QString& text, const QString& name, const QString& putBackHelp);
    // After everything else. "nothing" is shown when the list is empty.
    void finish(const QString& nothing, const QString& closeName);

    virtual void clearAll() {}
    virtual void putBack() {}
    virtual QString clearedWords() const { return QString(); }
    virtual QString backWords() const { return QString(); }

    void showEvent(QShowEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    void setCleared(bool cleared);
    void arrangeRows();
    void putBeside(int howMany);

    AACPagedArea* m_area = nullptr;
    QGridLayout* m_list = nullptr;
    QList<AACKeyButton*> m_rows;
    QLabel* m_empty = nullptr;
    AACKeyButton* m_clear = nullptr;
    AACKeyButton* m_putBackKey = nullptr;
};
