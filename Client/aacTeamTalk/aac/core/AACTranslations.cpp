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

// The languages and countries that voices have, written as Qt writes them, so that they can be
// translated. Qt only has them in English. Any that is missing here stays in English.
// AACKeyboardLanguages has the names of the languages that have a keyboard.
[[maybe_unused]] static const char* const VoiceNames[] = {
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Afrikaans"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Amharic"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Armenian"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Basque"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Belarusian"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Bangla"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Bosnian"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Burmese"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Cantonese"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Chinese"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Filipino"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Galician"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Georgian"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Gujarati"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Hindi"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Indonesian"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Japanese"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Javanese"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Kannada"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Kazakh"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Khmer"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Korean"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Lao"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Luxembourgish"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Macedonian"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Malay"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Malayalam"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Marathi"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Mongolian"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Nepali"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Norwegian Nynorsk"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Pashto"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Punjabi"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Scottish Gaelic"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Serbian"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Sinhala"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Somali"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Swahili"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Tamil"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Telugu"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Thai"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Urdu"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Uzbek"),
    //: A language that a voice speaks
    QT_TRANSLATE_NOOP("AACTranslations", "Zulu"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Albania"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Algeria"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Argentina"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Armenia"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Australia"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Austria"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Azerbaijan"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Bahrain"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Bangladesh"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Belarus"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Belgium"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Bolivia"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Bosnia & Herzegovina"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Brazil"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Bulgaria"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Cambodia"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Canada"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Chile"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "China"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Colombia"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Costa Rica"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Croatia"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Cuba"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Cyprus"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Czechia"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Denmark"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Dominican Republic"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Ecuador"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Egypt"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "El Salvador"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Estonia"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Ethiopia"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Finland"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "France"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Georgia"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Germany"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Greece"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Guatemala"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Honduras"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Hong Kong SAR China"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Hungary"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Iceland"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "India"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Indonesia"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Iran"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Iraq"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Ireland"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Israel"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Italy"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Japan"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Jordan"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Kazakhstan"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Kenya"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Kuwait"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Laos"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Latvia"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Lebanon"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Libya"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Liechtenstein"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Lithuania"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Luxembourg"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Macao SAR China"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "North Macedonia"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Malaysia"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Malta"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Mexico"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Moldova"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Mongolia"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Morocco"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Myanmar (Burma)"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Nepal"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Netherlands"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "New Zealand"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Nicaragua"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Nigeria"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Norway"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Oman"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Pakistan"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Panama"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Paraguay"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Peru"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Philippines"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Poland"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Portugal"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Puerto Rico"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Qatar"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Romania"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Russia"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Saudi Arabia"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Serbia"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Singapore"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Slovakia"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Slovenia"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "South Africa"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "South Korea"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Spain"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Sri Lanka"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Sweden"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Switzerland"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Syria"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Taiwan"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Tanzania"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Thailand"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Tunisia"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Türkiye"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Ukraine"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "United Arab Emirates"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "United Kingdom"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "United States"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Uruguay"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Uzbekistan"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Venezuela"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Vietnam"),
    //: The country of a voice
    QT_TRANSLATE_NOOP("AACTranslations", "Yemen"),
};

static QString translated(const QString& name)
{
    return QCoreApplication::translate("AACTranslations", name.toUtf8().constData());
}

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

static QString languageName(QLocale::Language language)
{
    const QString code = QLocale::languageToCode(language);
    for (const AACKeyboardLanguage& known : AACKeyboardLanguages::all()) {
        if (known.code == code)
            return known.name;
    }
    return translated(QLocale::languageToString(language));
}

QString AACTranslations::name(const QString& code)
{
    const QLocale locale(code.isEmpty() ? QStringLiteral("en") : code);
    const QString name = languageName(locale.language());
    return needsCountry(code)
        ? QStringLiteral("%1 (%2)").arg(name, translated(QLocale::territoryToString(locale.territory()))) : name;
}

QString AACTranslations::voiceLanguage(const QLocale& locale)
{
    if (locale.language() == QLocale::C || locale.language() == QLocale::AnyLanguage)
        return QString();
    const QString name = languageName(locale.language());
    return locale.territory() == QLocale::AnyTerritory
        ? name : QStringLiteral("%1 (%2)").arg(name, translated(QLocale::territoryToString(locale.territory())));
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
