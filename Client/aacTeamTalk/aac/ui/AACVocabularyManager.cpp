#include "AACVocabularyManager.h"
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QDebug>

AACVocabularyManager::AACVocabularyManager(QObject* parent)
    : QObject(parent)
{
    QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dataDir);

    m_dbPath = dataDir + "/vocabulary.db";
}

bool AACVocabularyManager::initialize()
{
    m_db = new QSqlDatabase(QSqlDatabase::addDatabase("QSQLITE", "aac_vocab"));
    m_db->setDatabaseName(m_dbPath);

    if (!m_db->open()) {
        qWarning() << "Failed to open vocabulary DB:" << m_db->lastError();
        return false;
    }

    ensureUserIconDir();
    return createSchema() && addFirstWords();
}

bool AACVocabularyManager::ensureUserIconDir()
{
    QString iconDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                      + "/user_icons/";
    return QDir().mkpath(iconDir);
}

bool AACVocabularyManager::createSchema()
{
    QSqlQuery q(*m_db);

    if (!q.exec(R"(
        CREATE TABLE IF NOT EXISTS categories (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            name TEXT UNIQUE,
            iconPath TEXT
        );
    )")) return false;

    if (!q.exec(R"(
        CREATE TABLE IF NOT EXISTS words (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            categoryId INTEGER,
            label TEXT,
            iconPath TEXT,
            FOREIGN KEY(categoryId) REFERENCES categories(id)
        );
    )")) return false;

    return true;
}

static QJsonObject readWords(const QString& name)
{
    QFile file(name);
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << name << "is missing from the app"; // the app still works without it
        return QJsonObject();
    }
    return QJsonDocument::fromJson(file.readAll()).object();
}

// QIcon wants ":/", not "qrc:/"
static QString pictureOf(const QJsonObject& symbol)
{
    const QString path = symbol.value("path").toString();
    return path.startsWith(QLatin1String("qrc:")) ? path.mid(3) : path;
}

// The first time, Core gets the words and pictures of core48.json, and Topic those of
// topics.json. Only then, so words that somebody deletes do not come back.
bool AACVocabularyManager::addFirstWords()
{
    const QStringList already = categories();
    const QJsonObject core = already.contains("core") ? QJsonObject() : readWords(":/aac/core48.json");
    const QJsonObject topic = already.contains("topic") ? QJsonObject() : readWords(":/aac/topics.json");
    if (core.isEmpty() && topic.isEmpty())
        return true;

    if (!m_db->transaction())
        return false;
    bool ok = true;
    if (!core.isEmpty())
        ok = insertCategory("core", QString(), core.value("symbols").toArray());
    if (!topic.isEmpty()) {
        ok = ok && insertCategory("topic", QString(), topic.value("symbols").toArray());
        const QJsonArray topics = topic.value("topics").toArray();
        for (const QJsonValue& value : topics) {
            const QJsonObject one = value.toObject();
            ok = ok && insertCategory("topic/" + one.value("label").toString(), pictureOf(one),
                                      one.value("symbols").toArray());
        }
    }
    if (ok && m_db->commit())
        return true;
    m_db->rollback();
    return false;
}

bool AACVocabularyManager::insertCategory(const QString& name, const QString& picture, const QJsonArray& symbols)
{
    QSqlQuery q(*m_db);
    q.prepare("INSERT INTO categories (name, iconPath) VALUES (:n, :i);");
    q.bindValue(":n", name);
    q.bindValue(":i", picture);
    if (!q.exec())
        return false;
    const QVariant category = q.lastInsertId();

    q.prepare("INSERT INTO words (categoryId, label, iconPath) VALUES (:c, :l, :i);");
    for (const QJsonValue& value : symbols) {
        const QJsonObject symbol = value.toObject();
        // Small letters, as in the middle of a message. Only "I" is always a capital.
        QString word = symbol.value("id").toString();
        if (word != QLatin1String("I"))
            word = word.toLower();
        q.bindValue(":c", category);
        q.bindValue(":l", word);
        q.bindValue(":i", pictureOf(symbol));
        if (!q.exec())
            return false;
    }
    return true;
}

QVector<AACVocabItem> AACVocabularyManager::topics() const
{
    QVector<AACVocabItem> items;
    QSqlQuery q(*m_db);
    q.exec("SELECT id, name, iconPath FROM categories WHERE name LIKE 'topic/%' ORDER BY id ASC;");
    while (q.next()) {
        AACVocabItem item;
        item.id = q.value(0).toInt();
        item.category = q.value(1).toString();
        item.label = item.category.section(QLatin1Char('/'), 1);
        item.iconPath = q.value(2).toString();
        items.append(item);
    }
    return items;
}

QStringList AACVocabularyManager::categories() const
{
    QStringList list;
    QSqlQuery q(*m_db);

    q.exec("SELECT name FROM categories ORDER BY name ASC;");
    while (q.next())
        list << q.value(0).toString();

    return list;
}

QVector<AACVocabItem> AACVocabularyManager::wordsInCategory(const QString& category) const
{
    QVector<AACVocabItem> items;

    // In the order they were added. A new word goes at the end, so no other symbol moves.
    QSqlQuery q(*m_db);
    q.prepare(R"(
        SELECT w.id, w.label, w.iconPath, c.name
        FROM words w
        JOIN categories c ON w.categoryId = c.id
        WHERE c.name = :cat
        ORDER BY w.id ASC;
    )");
    q.bindValue(":cat", category);
    q.exec();

    while (q.next()) {
        AACVocabItem item;
        item.id = q.value(0).toInt();
        item.label = q.value(1).toString();
        item.iconPath = q.value(2).toString();
        item.category = q.value(3).toString();
        items.append(item);
    }

    return items;
}

bool AACVocabularyManager::addCategory(const QString& name, const QString& iconPath)
{
    QSqlQuery q(*m_db);
    q.prepare("INSERT INTO categories (name, iconPath) VALUES (:n, :i);");
    q.bindValue(":n", name);
    q.bindValue(":i", iconPath);

    if (!q.exec())
        return false;

    emit categoriesChanged();
    return true;
}

bool AACVocabularyManager::addWord(const QString& category, const QString& label, const QString& iconPath)
{
    QSqlQuery q(*m_db);

    q.prepare("SELECT id FROM categories WHERE name = :n;");
    q.bindValue(":n", category);
    q.exec();

    if (!q.next())
        return false;

    int catId = q.value(0).toInt();

    q.prepare("INSERT INTO words (categoryId, label, iconPath) VALUES (:c, :l, :i);");
    q.bindValue(":c", catId);
    q.bindValue(":l", label);
    q.bindValue(":i", iconPath);

    if (!q.exec())
        return false;

    emit vocabularyChanged();
    return true;
}

bool AACVocabularyManager::updateWord(int id, const QString& newLabel, const QString& newIconPath)
{
    QSqlQuery q(*m_db);
    q.prepare("UPDATE words SET label = :l, iconPath = :i WHERE id = :id;");
    q.bindValue(":l", newLabel);
    q.bindValue(":i", newIconPath);
    q.bindValue(":id", id);

    if (!q.exec())
        return false;

    emit vocabularyChanged();
    return true;
}

bool AACVocabularyManager::deleteWord(int id)
{
    QSqlQuery q(*m_db);
    q.prepare("DELETE FROM words WHERE id = :id;");
    q.bindValue(":id", id);

    if (!q.exec())
        return false;

    emit vocabularyChanged();
    return true;
}

// NEW: Provide all vocabulary words for prediction
QStringList AACVocabularyManager::allWords() const
{
    QStringList list;
    QSqlQuery q(*m_db);

    q.exec("SELECT label FROM words ORDER BY label ASC;");
    while (q.next())
        list << q.value(0).toString();

    return list;
}
