#pragma once

#include <QList>
#include <QWidget>

#include "aac/backend/BackendEvents.h"

class AACAccessibilityManager;
class BackendAdapter;
class QVBoxLayout;
class UserRowWidget;

// The people in the channel. Each row is a person, with their volume beside them.
// People keep their place in the list, so nothing moves while somebody is using it.
class UserListWidget : public QWidget
{
    Q_OBJECT
public:
    UserListWidget(AACAccessibilityManager* aac, BackendAdapter* backend, QWidget* parent = nullptr);

    void setUsers(const QList<ChannelUser>& users);
    void setUserSpeaking(int userId, bool speaking);

    // For AACFocus, in order
    QList<QWidget*> controls() const;
    // Only the names, without the volumes
    QList<QWidget*> people() const;

signals:
    // Somebody was chosen, to write them a private message
    void personChosen(int userId, const QString& username);

protected:
    bool event(QEvent* event) override;

private:
    AACAccessibilityManager* m_aac = nullptr;
    BackendAdapter* m_backend = nullptr;
    QVBoxLayout* m_layout = nullptr;
    QList<UserRowWidget*> m_rows;
};
