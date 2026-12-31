#pragma once

#include <QStringList>

// The app's own words in other languages. They are built into the app from translations/aac_*.ts,
// one file for each language, such as aac_fr.ts. Anything not translated stays in English.
class AACTranslations
{
public:
    // Before the first words are made, so only when the app starts. A new choice needs a restart.
    static void load();
    // The codes of the languages that are built in, such as "fr" or "pt_BR". English is not one
    // of them, because the words in the code are English.
    static QStringList languages();
    // The chosen language, or that of the computer for no choice. Empty means English.
    static QString toUse(const QString& chosen);
};
