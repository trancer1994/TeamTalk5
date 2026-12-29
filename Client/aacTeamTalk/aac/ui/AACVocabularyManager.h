#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

struct AACVocabItem {
    int id = -1;
    QString label;
    QString iconPath;
    QString category;
};

class QJsonArray;
class QSqlDatabase;

class AACVocabularyManager : public QObject {
    Q_OBJECT
public:
    explicit AACVocabularyManager(QObject* parent = nullptr);

    bool initialize();

    QStringList categories() const;
    QVector<AACVocabItem> wordsInCategory(const QString& category) const;
    // The topics of the Topic vocabulary, such as Family. Their words are in item.category.
    QVector<AACVocabItem> topics() const;

    bool addCategory(const QString& name, const QString& iconPath);
    bool addWord(const QString& category, const QString& label, const QString& iconPath);

    bool updateWord(int id, const QString& newLabel, const QString& newIconPath);
    bool deleteWord(int id);

    // NEW: Provide all vocabulary words for prediction
    QStringList allWords() const;

    // The set of pictures the profile asks for
    void setSymbolPack(const QString& pack) { m_symbolPack = pack; }
    QString symbolPack() const { return m_symbolPack; }

signals:
    void categoriesChanged();
    void vocabularyChanged();

private:
    bool createSchema();
    bool addFirstWords();
    bool forgetOldPictures();
    bool insertCategory(const QString& name, const QJsonArray& symbols);
    bool ensureUserIconDir();

    QSqlDatabase* m_db = nullptr;
    QString m_dbPath;
    QString m_symbolPack;
};
