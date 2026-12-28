#pragma once
#include <QWidget>
#include <QLabel>
#include <QTimer>

class AACTitleBar : public QWidget
{
    Q_OBJECT
public:
    explicit AACTitleBar(QWidget *parent = nullptr);

public slots:
    void setTitle(const QString &title);
    // Something the person has to know that is spoken too, for anybody who can't hear it. It is
    // on every screen, and the bar stays as tall as it was, so nothing moves under dwell or eye
    // gaze. One that is passing goes after a while. The others stay until there is a new one,
    // or an empty one. On a phone it covers the title at first. Then the title comes back, with
    // the few words beside it, or only the symbol if the title needs the room.
    void showNotice(const QString &symbol, const QString &words, const QString &fewWords, bool passing);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    void colourNotice();
    void keepHeight();
    void makeRoom();
    int widthOf(QLabel *label, const QString &text) const;

    QLabel *m_label;
    QLabel *m_notice;
    QTimer m_noticeTimer;
    QString m_title;
    QString m_symbol;
    QString m_words;
    QString m_fewWords;
    bool m_passing = false;
    bool m_covering = false; // the notice may take the place of the title
};
