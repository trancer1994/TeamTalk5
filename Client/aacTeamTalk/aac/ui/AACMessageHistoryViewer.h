#pragma once

#include <QList>
#include <QWidget>

#include "AACScreenBase.h"
#include "AACFramework.h"
#include "AACMessageHistoryEvent.h"
#include "AACKeyButton.h"

class AACMessageHistoryItem;
class AACPagedArea;
class QLabel;
class QVBoxLayout;

// Every message of this session, oldest first, and what can be done with each of them.
// The channel and the AAC main screen both show it.
class AACMessageHistoryViewer : public AACScreenBase
{
    Q_OBJECT

public:
    explicit AACMessageHistoryViewer(AACMessageHistory* history,
                                     QWidget* parent = nullptr);

    // The key that closes the history. It is last, after the messages.
    void setBackKey(AACKeyButton* key);
    // Something above the messages, such as a heading
    void setHeading(QWidget* heading);

    // AACScreenAdapter overrides
    QList<QWidget*> interactiveWidgets() const override;
    QList<QWidget*> primaryWidgets() const override;
    QString contextualHelp() const override;
    QString shortHelp() const override;

    // Goes to the newest message, or says that there are none. Call it when the history opens.
    void jumpToLastEvent();
    // Its key, or nothing
    QWidget* newestMessage() const;

protected:
    void showEvent(QShowEvent* e) override;
    void hideEvent(QHideEvent* e) override;

private slots:
    void onHistoryChanged();

private:
    void catchUp();
    void addItem(const AACMessageEvent& ev, int at);
    void removeItem(int at);
    void showEarlier();
    void deleteMessage(AACMessageHistoryItem* item);
    void putMessageBack();
    void tell(const QString& text);

    // So many messages at a time. The rest are one key away, however long the history is.
    static constexpr int MessagesAtATime = 40;

    AACMessageHistory* m_history = nullptr;

    AACPagedArea* m_area = nullptr;
    QLabel* m_empty = nullptr;
    AACKeyButton* m_earlier = nullptr;
    AACKeyButton* m_back = nullptr;
    AACKeyButton* m_putBackKey = nullptr; // only there after a message was deleted
    AACMessageEvent m_deleted;
    int m_deletedFrom = -1; // its place in the history
    QVBoxLayout* m_listLayout = nullptr;

    QList<AACMessageHistoryItem*> m_items;
    int m_first = 0; // the place in the history of the first message shown
};
