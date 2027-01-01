#include "UserListWidget.h"

#include "AACFocusManager.h"
#include "AACFramework.h"
#include "AACKeyButton.h"
#include "aac/backend/BackendAdapter.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QPixmap>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

// One person, and their volume
class UserRowWidget : public QWidget
{
    Q_OBJECT
public:
    UserRowWidget(const ChannelUser& user, AACAccessibilityManager* aac,
                  BackendAdapter* backend, QWidget* parent)
        : QWidget(parent)
        , m_user(user)
        , m_aac(aac)
        , m_backend(backend)
    {
        m_row = new QBoxLayout(QBoxLayout::LeftToRight, this);
        m_row->setContentsMargins(4, 0, 4, 0);
        m_row->setSpacing(8);

        auto* person = new QHBoxLayout();
        m_row->addLayout(person, 1);
        m_volume = new QBoxLayout(QBoxLayout::LeftToRight);
        m_volume->setSpacing(8);
        m_row->addLayout(m_volume);

        m_nameButton = new AACKeyButton(QString(), m_aac, this);
        person->addWidget(m_nameButton, 1);
        connect(m_nameButton, &AACKeyButton::keyActivated, this, [this]() {
            if (m_user.isSelf)
                say(m_nameButton->accessibleName());
            else
                emit chosen(m_user.id, m_user.name);
        });

        m_micLabel = new QLabel(this);
        m_micLabel->setPixmap(QPixmap(":/icons/mic.png").scaled(24, 24));
        m_micLabel->setVisible(false);
        person->addWidget(m_micLabel);

        // Nobody hears their own voice, so there is no volume for it
        if (!m_user.isSelf) {
            auto* steps = new QHBoxLayout(); // - and + stay beside each other
            steps->setSpacing(8);
            m_volume->addLayout(steps);
            m_quieterBtn = addButton(steps, tr("−"), 60, [this]() { changeVolume(volume() - VolumeStep); });
            m_louderBtn = addButton(steps, tr("+"), 60, [this]() { changeVolume(volume() + VolumeStep); });
            //: A key that makes a person as loud as they were at first
            m_resetBtn = addButton(m_volume, tr("Normal"), 90, [this]() {
                // At their own volume, people are heard as loudly as the channel
                changeVolume(AACAccessibilityManager::NormalVolume);
            });
        }

        setUser(user);
    }

    int userId() const { return m_user.id; }
    // On the narrowest displays: the name, then - and +, then Normal
    bool isThreeRows() const
    {
        return m_volume->direction() == QBoxLayout::TopToBottom && m_row->direction() == QBoxLayout::TopToBottom;
    }
    AACKeyButton* nameButton() const { return m_nameButton; }

    QList<AACKeyButton*> controls() const
    {
        QList<AACKeyButton*> out{m_nameButton};
        if (m_quieterBtn)
            out << m_quieterBtn << m_louderBtn << m_resetBtn;
        return out;
    }

    void setUser(const ChannelUser& user)
    {
        m_user = user;
        m_nameButton->setText(shownName());
        showState();
        if (m_quieterBtn) {
            //: %1 is a person who is turned down
            m_quieterBtn->setAccessibleName(tr("Quieter, %1").arg(m_user.name));
            //: %1 is a person who is turned up
            m_louderBtn->setAccessibleName(tr("Louder, %1").arg(m_user.name));
            m_resetBtn->setAccessibleName(tr("Normal volume, %1").arg(m_user.name));
        }
    }

    void setSpeaking(bool speaking)
    {
        m_speaking = speaking;
        m_micLabel->setVisible(speaking);
        showState();
    }

signals:
    void chosen(int userId, const QString& username);

protected:
    // On a narrow display, or with big words, the volume goes below the name
    bool event(QEvent* event) override
    {
        const bool handled = QWidget::event(event);
        if (event->type() == QEvent::Resize || event->type() == QEvent::LayoutRequest) {
            int volume = 0;
            for (AACKeyButton* button : controls())
                if (button != m_nameButton && !button->isHidden()) // Ultra-Minimal Mode hides them
                    volume += qMax(button->minimumWidth(), button->sizeHint().width()) + m_volume->spacing();
            const int room = contentsRect().width() - 8;
            const auto direction = [room](int needed) {
                return needed > room ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight;
            };
            m_row->setDirection(direction(m_nameButton->sizeHint().width() + 32 + volume));
            m_volume->setDirection(direction(volume - m_volume->spacing()));
            // Three rows for one person are closer together, so more people are seen at once.
            // In high contrast the keys have 4 pixels of their own around them as well.
            const int gap = isThreeRows() && m_aac && m_aac->highContrastEnabled() ? 4 : 8;
            if (m_row->spacing() != gap)
                m_row->setSpacing(gap);
            if (m_volume->spacing() != gap)
                m_volume->setSpacing(gap);
        }
        return handled;
    }

private:
    static constexpr int VolumeStep = 10;

    AACKeyButton* addButton(QBoxLayout* row, const QString& text, int width, std::function<void()> pressed)
    {
        auto* button = new AACKeyButton(text, m_aac, this);
        button->setMinimumWidth(width);
        row->addWidget(button);
        connect(button, &AACKeyButton::keyActivated, this, [pressed]() { pressed(); });
        return button;
    }

    QString shownName() const
    {
        //: %1 is the nickname of the person using the app
        return m_user.isSelf ? tr("%1 (you)").arg(m_user.name) : m_user.name;
    }

    void showState()
    {
        //: %1 is a person who is talking now
        m_nameButton->setAccessibleName(m_speaking ? tr("%1, speaking").arg(shownName()) : shownName());
    }

    int volume() const
    {
        const int saved = m_aac ? m_aac->userVolume(m_user.name) : -1;
        return saved < 0 ? int(AACAccessibilityManager::NormalVolume) : saved;
    }

    void changeVolume(int percent)
    {
        if (!m_aac || !m_backend)
            return;

        percent = std::clamp(percent, 0, 100);
        m_aac->setUserVolume(m_user.name, percent);
        m_aac->saveProfile();
        m_backend->setUserVolume(m_user.id, percent);
        //: %1 is a person
        say(tr("%1, volume %n percent", nullptr, percent).arg(m_user.name));
    }

    void say(const QString& text)
    {
        if (m_aac && m_aac->speechEngine() && m_aac->saysNotices())
            m_aac->speechEngine()->speakNotification(text);
    }

    ChannelUser m_user;
    bool m_speaking = false;
    AACAccessibilityManager* m_aac = nullptr;
    BackendAdapter* m_backend = nullptr;
    QBoxLayout* m_row = nullptr;
    QBoxLayout* m_volume = nullptr;
    QLabel* m_micLabel = nullptr;
    AACKeyButton* m_nameButton = nullptr;
    AACKeyButton* m_quieterBtn = nullptr;
    AACKeyButton* m_louderBtn = nullptr;
    AACKeyButton* m_resetBtn = nullptr;
};

static constexpr int BetweenPeople = 12; // two fit above Up and Down on a sideways phone

UserListWidget::UserListWidget(AACAccessibilityManager* aac, BackendAdapter* backend, QWidget* parent)
    : QWidget(parent)
    , m_aac(aac)
    , m_backend(backend)
{
    // Up and Down go from person to person, and Home and End to the first and last person
    setProperty("aacList", "rows");
    setAccessibleName(tr("User list"));
    setAccessibleDescription(tr("People currently in the channel"));
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(BetweenPeople);
}

void UserListWidget::setUsers(const QList<ChannelUser>& users)
{
    AACFocusManager* focus = m_aac ? m_aac->focusManager() : nullptr;
    int focusLeftFrom = -1;

    for (int i = int(m_rows.size()) - 1; i >= 0; --i) {
        UserRowWidget* row = m_rows.at(i);
        const bool here = std::any_of(users.begin(), users.end(),
            [row](const ChannelUser& user) { return user.id == row->userId(); });
        if (here)
            continue;
        if (focus && focus->current() && row->isAncestorOf(focus->current()))
            focusLeftFrom = i;
        else if (focusLeftFrom > i)
            --focusLeftFrom;
        m_rows.removeAt(i);
        m_layout->removeWidget(row);
        row->hide();
        row->deleteLater();
    }

    for (const ChannelUser& user : users) {
        const auto found = std::find_if(m_rows.begin(), m_rows.end(),
            [&user](const UserRowWidget* row) { return row->userId() == user.id; });
        if (found != m_rows.end()) {
            (*found)->setUser(user);
            continue;
        }
        auto* row = new UserRowWidget(user, m_aac, m_backend, this);
        connect(row, &UserRowWidget::chosen, this, &UserListWidget::personChosen);
        m_rows.append(row);
        m_layout->addWidget(row);
        row->show();
    }

    // If the person in focus has left, go to the next person
    if (focusLeftFrom >= 0 && !m_rows.isEmpty())
        focus->focusOn(m_rows.at(qMin(focusLeftFrom, int(m_rows.size()) - 1))->nameButton());
    else if (focus)
        focus->controlsChanged();
}

// People are always a little further apart than the keys of one person
bool UserListWidget::event(QEvent* event)
{
    const bool handled = QWidget::event(event);
    if (event->type() == QEvent::Resize || event->type() == QEvent::LayoutRequest) {
        const bool closer = m_aac && m_aac->highContrastEnabled()
            && std::any_of(m_rows.begin(), m_rows.end(), [](const UserRowWidget* row) { return row->isThreeRows(); });
        const int gap = closer ? 6 : BetweenPeople;
        if (m_layout->spacing() != gap)
            m_layout->setSpacing(gap);
    }
    return handled;
}

void UserListWidget::setUserSpeaking(int userId, bool speaking)
{
    for (UserRowWidget* row : m_rows)
        if (row->userId() == userId)
            row->setSpeaking(speaking);
}

QList<QWidget*> UserListWidget::controls() const
{
    QList<QWidget*> out;
    for (const UserRowWidget* row : m_rows)
        for (AACKeyButton* button : row->controls())
            out << button;
    return out;
}

QList<QWidget*> UserListWidget::people() const
{
    QList<QWidget*> out;
    for (const UserRowWidget* row : m_rows)
        out << row->nameButton();
    return out;
}

#include "UserListWidget.moc"
