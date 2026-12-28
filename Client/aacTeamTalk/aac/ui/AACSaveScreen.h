#pragma once

#include "AACScreenBase.h"

#include <QPair>
#include <QVector>
#include <QTimer>
#include <functional>

class AACKeyButton;
class AACPagedArea;
class AACTextField;
class QBoxLayout;
class QLabel;

// Something to save, and how to write it
struct AACSaveJob
{
    struct Kind {
        QString label;   // such as "Smaller file (MP3)"
        QString ending;  // such as "mp3"
    };
    using Finished = std::function<void(bool good)>;
    using Progress = std::function<void(int percent)>;

    QString title;         // such as "Save recording"
    QString name;          // the name to start with
    QVector<Kind> kinds;   // the first is chosen to begin with
    // Writes the whole thing to this path, which does not exist yet
    std::function<void(const QString& path, int kind, Progress progress, Finished finished)> write;
    // A text file to put beside it with the same name, if there is any
    QString transcript;
    std::function<void()> saved;
    // Lets the person delete it instead. Without this, there is no key for it.
    std::function<void()> remove;
};

// The app's own way to save a file, in place of the computer's save window. The name and place
// are already filled in, so one press is enough. It never writes over another file.
class AACSaveScreen : public AACScreenBase
{
    Q_OBJECT
public:
    AACSaveScreen(const AACSaveJob& job, AACAccessibilityManager* aac, QWidget* parent = nullptr);

    QList<QWidget*> interactiveWidgets() const override;
    QList<QWidget*> primaryWidgets() const override;
    QString contextualHelp() const override;
    QString shortHelp() const override;

    struct Place {
        QString name;
        QString folder;
    };
    // Recordings, Documents, Music, and any USB stick, memory card or USB disk
    static QVector<Place> places();

    bool isBusy() const { return m_busy; }

signals:
    // The person wants to change the name with the AAC keyboard
    void requestTyping(AACTextField* field, const QString& title);

protected:
    void showEvent(QShowEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private:
    void save();
    void written(bool good);
    void askToRemove(bool ask);
    void showPlaces();
    void checkPlaces();
    void choose(int place, int kind);
    void tell(const QString& text, bool problem = false);

    AACSaveJob m_job;
    QVector<Place> m_places;
    QTimer m_placesTimer;
    int m_place = 0;
    int m_kind = 0;
    bool m_busy = false;
    bool m_done = false;
    QString m_partPath;
    QString m_finalName;

    AACPagedArea* m_area = nullptr;
    QList<QBoxLayout*> m_placeRows;
    int m_placesAt = 0; // where they are on the page
    QLabel* m_status = nullptr;
    AACKeyButton* m_save = nullptr;
    AACTextField* m_name = nullptr;
    AACKeyButton* m_type = nullptr;
    QVector<AACKeyButton*> m_placeKeys;
    QVector<AACKeyButton*> m_kindKeys;
    AACKeyButton* m_remove = nullptr;
    AACKeyButton* m_reallyRemove = nullptr;
    AACKeyButton* m_keep = nullptr;
    AACKeyButton* m_back = nullptr;
};
