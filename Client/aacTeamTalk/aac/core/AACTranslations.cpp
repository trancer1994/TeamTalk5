#include "AACTranslations.h"

#include <QDir>
#include <QGuiApplication>
#include <QLibraryInfo>
#include <QLocale>
#include <QSettings>
#include <QTranslator>

static const QString Folder = QStringLiteral(":/translations");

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

void AACTranslations::load()
{
    const QString code = toUse(QSettings().value(QStringLiteral("aac/profile/languageCode")).toString());
    if (code.isEmpty())
        return;

    auto* words = new QTranslator(qApp);
    if (!words->load(Folder + QStringLiteral("/aac_") + code) || !qApp->installTranslator(words))
        return;
    // The few that Qt says itself, such as what a screen reader can do with a control
    auto* qtWords = new QTranslator(qApp);
    if (qtWords->load(QLocale(code), QStringLiteral("qtbase"), QStringLiteral("_"),
                      QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        qApp->installTranslator(qtWords);

    // Dates and times go with the words, and so does the side that lines start from
    QLocale::setDefault(QLocale(code));
    qApp->setLayoutDirection(QLocale(code).textDirection());
}
