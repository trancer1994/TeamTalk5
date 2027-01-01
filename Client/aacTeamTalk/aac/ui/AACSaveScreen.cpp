#include "AACSaveScreen.h"
#include "AACConversationRecorder.h"
#include "AACEarconRouter.h"
#include "AACFocusManager.h"
#include "AACKeyButton.h"
#include "AACPagedArea.h"
#include "AACTextField.h"

#include <QAccessible>
#include <QCloseEvent>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QVBoxLayout>
#include <algorithm>

#if defined(Q_OS_WIN)
#include <windows.h>
#include <winioctl.h>
#endif

// Disks that people plug in. The ones inside the computer are left out, because Windows keeps
// some of those for itself.
static QList<QStorageInfo> removableDisks()
{
    QList<QStorageInfo> out;
#if defined(Q_OS_WIN)
    const QFileInfoList drives = QDir::drives();
    for (const QFileInfo& drive : drives) {
        const QString letter = drive.absolutePath().left(1);
        const std::wstring root = (letter + QStringLiteral(":\\")).toStdWString();
        const UINT type = GetDriveTypeW(root.c_str());
        bool plugged = type == DRIVE_REMOVABLE;
        if (type == DRIVE_FIXED) { // a big USB disk says that it is fixed
            const std::wstring device = (QStringLiteral("\\\\.\\") + letter + QLatin1Char(':')).toStdWString();
            const HANDLE handle = CreateFileW(device.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                              nullptr, OPEN_EXISTING, 0, nullptr);
            if (handle != INVALID_HANDLE_VALUE) {
                STORAGE_PROPERTY_QUERY query = {};
                query.PropertyId = StorageDeviceProperty;
                query.QueryType = PropertyStandardQuery;
                alignas(STORAGE_DEVICE_DESCRIPTOR) char answer[1024] = {};
                DWORD size = 0;
                if (DeviceIoControl(handle, IOCTL_STORAGE_QUERY_PROPERTY, &query, sizeof(query),
                                    answer, sizeof(answer), &size, nullptr))
                    plugged = reinterpret_cast<STORAGE_DEVICE_DESCRIPTOR*>(answer)->BusType == BusTypeUsb;
                CloseHandle(handle);
            }
        }
        if (!plugged)
            continue;
        const QStorageInfo disk(drive.absolutePath());
        if (disk.isValid() && disk.isReady() && !disk.isReadOnly())
            out << disk;
    }
#else
    const QList<QStorageInfo> disks = QStorageInfo::mountedVolumes();
    for (const QStorageInfo& disk : disks) {
        const QString path = disk.rootPath();
        if (disk.isValid() && disk.isReady() && !disk.isReadOnly() && !disk.isRoot()
            && (path.startsWith("/media/") || path.startsWith("/run/media/") || path.startsWith("/mnt/")
                || path.startsWith("/Volumes/") || path.startsWith("/storage/")))
            out << disk;
    }
#endif
    return out;
}

AACSaveScreen::AACSaveScreen(const AACSaveJob& job, AACAccessibilityManager* aac, QWidget* parent)
    : AACScreenBase(aac, parent)
    , m_job(job)
{
    setScreenTitle(job.title);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    m_area = new AACPagedArea(m_aac, this);
    outer->addWidget(m_area);
    QVBoxLayout* column = m_area->column();

    m_status = new QLabel(this);
    m_status->setWordWrap(true);
    column->addWidget(m_status);

    // First, because the rest is already filled in
    m_save = new AACKeyButton(tr("Save"), m_aac, this);
    connect(m_save, &AACKeyButton::keyActivated, this, &AACSaveScreen::save);
    column->addWidget(m_save);

    m_name = new AACTextField(m_aac, this);
    m_name->setText(job.name);
    //: The name of the file
    m_name->setAccessibleName(tr("Name"));
    connect(m_name, &AACTextField::enterPressed, this, &AACSaveScreen::save);
    column->addWidget(m_name);

    m_type = new AACKeyButton(tr("Change the name"), m_aac, this);
    m_type->setAccessibleDescription(tr("Opens the keyboard."));
    connect(m_type, &AACKeyButton::keyActivated, this, [this]() {
        emit requestTyping(m_name, tr("Name"));
    });
    column->addWidget(m_type);

    if (job.kinds.size() > 1) {
        QList<QWidget*> row;
        for (int i = 0; i < job.kinds.size(); ++i) {
            auto* key = new AACKeyButton(QString(), m_aac, this);
            connect(key, &AACKeyButton::keyActivated, this, [this, i]() {
                choose(m_place, i);
                //: %1 is a place or a kind of file
                tell(tr("%1, chosen").arg(m_job.kinds.at(i).label));
            });
            m_kindKeys << key;
            row << key;
        }
        m_area->addKeys(row);
    }

    m_placesAt = column->count();
    m_places = places();
    showPlaces();
    // A USB stick can be put in or taken out at any time
    m_placesTimer.setInterval(2000);
    connect(&m_placesTimer, &QTimer::timeout, this, &AACSaveScreen::checkPlaces);
    m_placesTimer.start();

    if (job.remove) {
        m_remove = new AACKeyButton(tr("Delete it instead"), m_aac, this);
        connect(m_remove, &AACKeyButton::keyActivated, this, [this]() { askToRemove(true); });
        column->addWidget(m_remove);
        // The safe key is first, so a switch or a dwell that goes on too long does not delete
        m_keep = new AACKeyButton(tr("No, keep it"), m_aac, this);
        connect(m_keep, &AACKeyButton::keyActivated, this, [this]() { askToRemove(false); });
        m_reallyRemove = new AACKeyButton(tr("Yes, delete it"), m_aac, this);
        connect(m_reallyRemove, &AACKeyButton::keyActivated, this, [this]() {
            m_job.remove();
            tell(tr("Deleted"));
            close();
        });
        m_area->addRow({m_keep, m_reallyRemove});
        m_keep->hide();
        m_reallyRemove->hide();
    }

    m_back = new AACKeyButton(tr("Back"), m_aac, this);
    connect(m_back, &AACKeyButton::keyActivated, this, [this]() { close(); });
    column->addWidget(m_back);

    choose(0, 0);
}

QVector<AACSaveScreen::Place> AACSaveScreen::places()
{
    QVector<Place> out;
    out << Place{tr("Recordings"), AACConversationRecorder::recordingsFolder()};
    const auto standard = [&out](const QString& name, QStandardPaths::StandardLocation where) {
        const QString folder = QStandardPaths::writableLocation(where);
        if (!folder.isEmpty())
            out << Place{name, folder};
    };
    standard(tr("Documents"), QStandardPaths::DocumentsLocation);
    //: The Music folder of the computer
    standard(tr("Music"), QStandardPaths::MusicLocation);

    const QList<QStorageInfo> disks = removableDisks();
    for (const QStorageInfo& disk : disks) {
        const QString path = QDir::toNativeSeparators(disk.rootPath());
#if defined(Q_OS_WIN)
        const QString where = path.left(1);
#else
        const QString where = QFileInfo(path).fileName();
#endif
        const QString name = disk.name();
        //: %1 is where the disk is, such as E:
        out << Place{name.isEmpty() || name == where ? tr("USB disk %1").arg(where)
                                                     //: %1 is the name of the disk, %2 is where it is, such as E:
                                                     : tr("%1, USB disk %2").arg(name, where),
                     disk.rootPath()};
    }
    return out;
}

void AACSaveScreen::showPlaces()
{
    QList<QWidget*> row;
    for (int i = 0; i < m_places.size(); ++i) {
        auto* key = new AACKeyButton(QString(), m_aac, this);
        connect(key, &AACKeyButton::keyActivated, this, [this, i]() {
            choose(i, m_kind);
            tell(tr("%1, chosen").arg(m_places.at(i).name));
        });
        m_placeKeys << key;
        row << key;
        // Two beside each other stay big enough to look at or point at
        if (row.size() == 2 || i + 1 == m_places.size()) {
            m_placeRows << m_area->addKeys(row, m_placesAt + int(m_placeRows.size()));
            row.clear();
        }
    }
}

// The keys are only made again when something was put in or taken out
void AACSaveScreen::checkPlaces()
{
    if (m_busy || m_done || !isVisible())
        return;
    const QVector<Place> now = places();
    const auto missingFrom = [](const QVector<Place>& all, const Place& place) {
        return std::none_of(all.begin(), all.end(), [&place](const Place& other) {
            return other.folder == place.folder && other.name == place.name;
        });
    };
    QStringList news;
    for (const Place& place : now)
        if (missingFrom(m_places, place))
            //: %1 is a disk that was put in
            news << tr("%1 can be used now").arg(place.name);
    for (const Place& place : std::as_const(m_places))
        if (missingFrom(now, place))
            //: %1 is a disk
            news << tr("%1 was taken out").arg(place.name);
    if (news.isEmpty())
        return;

    const QString chosen = m_places.at(m_place).folder;
    QString reached; // where AACFocus is
    for (int i = 0; i < m_placeKeys.size(); ++i)
        if (m_aac->focusManager()->current() == m_placeKeys.at(i))
            reached = m_places.at(i).folder;
    for (AACKeyButton* key : std::as_const(m_placeKeys)) {
        key->hide();
        key->deleteLater();
    }
    m_placeKeys.clear();
    for (QBoxLayout* row : std::as_const(m_placeRows)) {
        m_area->column()->removeItem(row);
        delete row;
    }
    m_placeRows.clear();

    m_places = now;
    showPlaces();
    int place = 0;
    AACKeyButton* back = nullptr;
    for (int i = 0; i < m_places.size(); ++i) {
        if (m_places.at(i).folder == chosen)
            place = i;
        if (m_places.at(i).folder == reached)
            back = m_placeKeys.at(i);
    }
    choose(place, m_kind);
    m_aac->focusManager()->controlsChanged();
    if (!reached.isEmpty()) {
        QPointer<AACKeyButton> key(back ? back : m_placeKeys.first());
        QTimer::singleShot(0, this, [this, key]() { // once it is on the screen
            if (key)
                m_aac->focusManager()->focusOn(key);
        });
    }
    tell(news.join(QStringLiteral(". ")));
}

// The one that is chosen says so in words, not only by its look
void AACSaveScreen::choose(int place, int kind)
{
    m_place = place;
    m_kind = kind;
    const auto show = [](AACKeyButton* key, const QString& name, bool chosen) {
        key->setText(chosen ? QStringLiteral("✓ ") + name : name);
        key->setAccessibleName(chosen ? AACSaveScreen::tr("%1, chosen").arg(name) : name);
    };
    for (int i = 0; i < m_placeKeys.size(); ++i)
        //: %1 is a folder or a disk
        show(m_placeKeys.at(i), tr("Save in %1").arg(m_places.at(i).name), i == place);
    for (int i = 0; i < m_kindKeys.size(); ++i)
        show(m_kindKeys.at(i), m_job.kinds.at(i).label, i == kind);
}

void AACSaveScreen::showEvent(QShowEvent* event)
{
    AACScreenBase::showEvent(event);
    if (!m_done && !m_busy && m_status->text().isEmpty())
        m_status->setText(tr("Press Save, or change the name or place first."));
}

void AACSaveScreen::closeEvent(QCloseEvent* event)
{
    if (m_busy) {
        tell(tr("Still saving. Please wait."), true);
        event->ignore();
        return;
    }
    AACScreenBase::closeEvent(event);
}

void AACSaveScreen::save()
{
    if (m_busy || m_done || m_job.kinds.isEmpty())
        return;
    QString name = AACConversationRecorder::usableName(m_name->text());
    if (name.isEmpty())
        name = AACConversationRecorder::usableName(m_job.name);
    const Place place = m_places.at(m_place);
    if (!QDir().mkpath(place.folder)) {
        tell(tr("Could not save in %1. It may have been taken out. Please choose another place.").arg(place.name), true);
        if (m_aac->earcons())
            m_aac->earcons()->error();
        return;
    }
    askToRemove(false);
    m_finalName = name;
    // Only gets its real name when it is complete
    m_partPath = AACConversationRecorder::freePath(place.folder, name + QStringLiteral(" saving"),
                                                   m_job.kinds.at(m_kind).ending);
    m_busy = true;
    tell(tr("Saving"));

    QPointer<AACSaveScreen> self(this);
    m_job.write(m_partPath, m_kind,
        [self](int percent) {
            if (self && self->m_busy)
                self->m_status->setText(tr("Saving, %n percent", nullptr, percent));
        },
        [self](bool good) {
            if (self)
                self->written(good);
        });
}

void AACSaveScreen::written(bool good)
{
    if (!m_busy)
        return;
    m_busy = false;
    const Place place = m_places.at(m_place);
    const QString ending = m_job.kinds.at(m_kind).ending;

    QString path;
    if (good) {
        path = AACConversationRecorder::freePath(place.folder, m_finalName, ending);
        good = QFile::rename(m_partPath, path);
    }
    if (!good) {
        QFile::remove(m_partPath);
        const QStorageInfo disk(place.folder);
        tell(disk.isValid() && disk.bytesAvailable() < 50 * 1024 * 1024
             ? tr("Not saved. There is not enough room in %1. Please choose another place.").arg(place.name)
             : tr("Not saved in %1. Nothing is lost. Please try another place or kind of file.").arg(place.name), true);
        if (m_aac->earcons())
            m_aac->earcons()->error();
        return;
    }

    bool transcriptSaved = true;
    if (!m_job.transcript.isEmpty()) {
        QFile text(AACConversationRecorder::freePath(place.folder, QFileInfo(path).completeBaseName(),
                                                     QStringLiteral("txt")));
        const QByteArray words = m_job.transcript.toUtf8();
        transcriptSaved = text.open(QIODevice::WriteOnly) && text.write(words) == words.size() && text.flush();
    }

    m_done = true;
    if (m_job.saved)
        m_job.saved();
    const QString name = QFileInfo(path).completeBaseName();
    tell(!transcriptSaved ? tr("Saved in %1 as %2, but its transcript could not be saved.").arg(place.name, name)
         //: %1 is a folder or a disk, %2 is the name of the file
         : m_job.transcript.isEmpty() ? tr("Saved in %1 as %2").arg(place.name, name)
                                      : tr("Saved in %1 as %2, with its transcript").arg(place.name, name),
         !transcriptSaved);
    if (m_aac->earcons())
        m_aac->earcons()->confirm();

    // Nothing left to do here but go back
    QList<QWidget*> over{m_save, m_name, m_type, m_remove, m_keep, m_reallyRemove};
    for (AACKeyButton* key : std::as_const(m_placeKeys))
        over << key;
    for (AACKeyButton* key : std::as_const(m_kindKeys))
        over << key;
    for (QWidget* control : std::as_const(over))
        if (control)
            control->hide();
    //: A key for when the file has been saved
    m_back->setText(tr("Done"));
    m_aac->focusManager()->controlsChanged();
}

void AACSaveScreen::askToRemove(bool ask)
{
    if (!m_remove || m_busy || m_keep->isHidden() != ask)
        return;
    m_remove->setVisible(!ask);
    m_keep->setVisible(ask);
    m_reallyRemove->setVisible(ask);
    if (ask)
        tell(tr("Delete this recording? It cannot be brought back."));
    m_aac->focusManager()->controlsChanged();
    if (isVisible())
        QTimer::singleShot(0, this, [this, ask]() {
            m_aac->focusManager()->focusOn(ask ? m_keep : m_remove);
        });
}

void AACSaveScreen::tell(const QString& text, bool problem)
{
    m_status->setText(text);
    if (m_aac->speechEngine() && (problem || !m_aac->modes().fatigueMode || QAccessible::isActive()))
        m_aac->speechEngine()->speakNotification(text);
}

QList<QWidget*> AACSaveScreen::interactiveWidgets() const
{
    QList<QWidget*> all{m_save, m_name, m_type};
    for (AACKeyButton* key : m_kindKeys)
        all << key;
    for (AACKeyButton* key : m_placeKeys)
        all << key;
    all << m_remove << m_keep << m_reallyRemove << m_back;
    QList<QWidget*> there;
    for (QWidget* control : std::as_const(all))
        if (control && !control->isHidden())
            there << control;
    return there;
}

QList<QWidget*> AACSaveScreen::primaryWidgets() const
{
    return interactiveWidgets();
}

QString AACSaveScreen::shortHelp() const
{
    if (m_keep && !m_keep->isHidden())
        return tr("Delete this recording? It cannot be brought back.");
    if (m_busy || m_done)
        return m_status->text();
    return tr("Press Save, or change the name or place first.");
}

// What can be done here changes while it saves, afterwards, and while it asks about deleting
QString AACSaveScreen::contextualHelp() const
{
    if (m_keep && !m_keep->isHidden())
        return shortHelp() + QLatin1Char(' ')
            + tr("Choose No, keep it, or Yes, delete it. "
                 "Press Escape to go back without deleting it.");
    if (m_busy || m_done) {
        QString now = m_status->text();
        if (!now.endsWith(QLatin1Char('.')))
            now += QLatin1Char('.');
        return now + QLatin1Char(' ')
            + (m_busy ? tr("You can go back when it is saved.")
                      : tr("Choose Done, or press Escape, to go back."));
    }
    return tr("The name and place are already filled in, so you can press Save now. "
              "You can also change the name, the kind of file, or where it goes. "
              "Another file is never replaced. Press Escape to go back.");
}
