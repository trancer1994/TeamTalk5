#pragma once

#include "AACScreenBase.h"
#include <QTimer>
#include <QVector>

class QGridLayout;
class QHBoxLayout;
class AACAccessibilityManager;
class AACKeyButton;
class AACPagedArea;
class AACSymbolButton;
struct AACVocabItem;

class AACSymbolGridScreen : public AACScreenBase
{
    Q_OBJECT

public:
    explicit AACSymbolGridScreen(AACAccessibilityManager* aac,
                                 QWidget* parent = nullptr);

    QString contextualHelp() const override;
    // Any width will do. The Keyboard key moves when there is no room beside the message.
    QSize minimumSizeHint() const override { return QSize(0, AACScreenBase::minimumSizeHint().height()); }

    // What is being written, above the symbols. The title is for something that is not a
    // message, such as the name of a recording.
    void setWriting(const QString& text, const QString& title = QString());

    // From a topic back to the topics
    bool goBack() override;

public slots:
    void setSemanticHighlight(const QString& tag);

signals:
    void symbolActivated(const QString& label);
    void keyboardRequested();
    void speakRequested();
    void deleteRequested();

private slots:
    void onHighContrastChanged(bool enabled);
    void onSymbolClicked(const QString& label);

private:
    void rebuildGrid();
    void openTopic(const QString& category);
    void placeKeys();
    void placeSymbols();
    // Where each symbol goes: its row, its first column and how many columns it takes
    struct Place {
        int row; int column; int columns;
        bool operator==(const Place& o) const { return row == o.row && column == o.column && columns == o.columns; }
    };
    int arrangeSymbols(int columns, QVector<Place>& places, QVector<int>& heights) const;
    int columnsThatFit() const;
    void showWriting();
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void publishScanningLayout();
    void showDwell(QWidget* target, float progress);

    // AACScreenAdapter overrides via AACScreenBase
    QList<QWidget*> interactiveWidgets() const override;
    QList<QWidget*> primaryWidgets() const override;
    QLayout* rootLayout() const override;

private:
    AACAccessibilityManager* m_aac = nullptr;
    AACPagedArea* m_area = nullptr;
    QGridLayout* m_layout = nullptr;
    int m_columns = 0;
    QVector<int> m_rowHeights;
    QVector<Place> m_places;
    QTimer m_placeTimer;
    QVector<AACSymbolButton*> m_buttons;
    AACKeyButton* m_keyboardButton = nullptr;
    AACKeyButton* m_writingKey = nullptr;
    AACKeyButton* m_deleteKey = nullptr;
    AACKeyButton* m_backKey = nullptr;
    QString m_topic;    // the category of the open topic, or empty
    QString m_semanticTag; // the meaning of what is being written
    QString m_landOn;   // the topic AACFocus goes back to
    bool m_moveFocus = false;
    QHBoxLayout* m_writingRow = nullptr;
    QHBoxLayout* m_topRow = nullptr;
    QHBoxLayout* m_pinnedRow = nullptr;
    QString m_writing;
    QString m_writingTitle;
    QTimer m_rebuildTimer; // many words can change at once
};
