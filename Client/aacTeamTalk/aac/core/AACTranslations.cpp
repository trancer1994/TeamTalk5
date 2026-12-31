#include "AACTranslations.h"
#include "AACKeyboardLanguages.h"

#include <QDir>
#include <QGuiApplication>
#include <QLibraryInfo>
#include <QLocale>
#include <QSettings>
#include <QTranslator>
#include <algorithm>

static const QString Folder = QStringLiteral(":/translations");
static QString s_inUse;

QStringList AACTranslations::languages()
{
    QStringList codes;
    const QStringList files = QDir(Folder).entryList({QStringLiteral("aac_*.qm")}, QDir::Files, QDir::Name);
    for (const QString& file : files)
        codes << file.sliced(4).chopped(3);
    return codes;
}

QString AACTranslations::toUse(const QString& chosen)
{
    const QStringList built = languages();
    if (!chosen.isEmpty())
        return built.contains(chosen) ? chosen : QString();

    // In the order that the person gave their computer, up to English
    const QStringList wanted = QLocale::system().uiLanguages(QLocale::TagSeparator::Underscore);
    for (QString code : wanted) {
        while (!code.isEmpty()) { // pt_BR, and then pt
            if (built.contains(code))
                return code;
            if (code == QLatin1String("en"))
                return QString();
            code.truncate(qMax(qsizetype(0), code.lastIndexOf(QLatin1Char('_'))));
        }
    }
    return QString();
}

QString AACTranslations::inUse() { return s_inUse; }

// Two kinds of one language, such as Portuguese, need their countries to tell them apart
static bool needsCountry(const QString& code)
{
    const QString language = code.section(QLatin1Char('_'), 0, 0);
    const QStringList built = AACTranslations::languages();
    return code != language && std::count_if(built.begin(), built.end(), [&language](const QString& other) {
        return other.section(QLatin1Char('_'), 0, 0) == language;
    }) > 1;
}

QString AACTranslations::ownName(const QString& code)
{
    if (code.isEmpty() || code == QLatin1String("en"))
        return QStringLiteral("English");
    const QLocale locale(code);
    QString name = locale.nativeLanguageName();
    // Qt gives "español de España" and "português europeu" for these
    if (locale.language() == QLocale::Spanish)
        name = QStringLiteral("español");
    else if (locale.language() == QLocale::Portuguese)
        name = QStringLiteral("português");
    if (name.isEmpty())
        return AACTranslations::name(code);
    name = locale.toUpper(name.left(1)) + name.mid(1);
    return needsCountry(code) ? QStringLiteral("%1 (%2)").arg(name, locale.nativeTerritoryName()) : name;
}

QString AACTranslations::name(const QString& code)
{
    const QString language = code.isEmpty() ? QStringLiteral("en") : code.section(QLatin1Char('_'), 0, 0);
    const QLocale locale(code);
    QString name = QLocale::languageToString(QLocale(language).language());
    for (const AACKeyboardLanguage& known : AACKeyboardLanguages::all()) {
        if (known.code == language)
            name = known.name; // these can be translated
    }
    return needsCountry(code) ? QStringLiteral("%1 (%2)").arg(name, QLocale::territoryToString(locale.territory())) : name;
}

void AACTranslations::load()
{
    const QString code = toUse(QSettings().value(QStringLiteral("aac/profile/languageCode")).toString());
    if (code.isEmpty())
        return;

    auto* words = new QTranslator(qApp);
    if (!words->load(Folder + QStringLiteral("/aac_") + code) || !qApp->installTranslator(words))
        return;
    s_inUse = code;
    // The few that Qt says itself, such as what a screen reader can do with a control
    auto* qtWords = new QTranslator(qApp);
    if (qtWords->load(QLocale(code), QStringLiteral("qtbase"), QStringLiteral("_"),
                      QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        qApp->installTranslator(qtWords);

    // Dates and times go with the words, and so does the side that lines start from
    QLocale::setDefault(QLocale(code));
    qApp->setLayoutDirection(QLocale(code).textDirection());
}
