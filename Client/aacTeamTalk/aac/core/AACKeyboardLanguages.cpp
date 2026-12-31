#include "AACKeyboardLanguages.h"

#include <QLocale>
#include <algorithm>

static QString s_chosen; // empty is the same as the computer
static bool s_englishLetters = false;
static bool s_voiceSpeaksIt = true;

bool AACKeyboardLanguage::has(QChar letter) const
{
    const auto holds = [letter](const QString& letters) { return letters.contains(letter); };
    return std::any_of(rows.begin(), rows.end(), holds) || std::any_of(own.begin(), own.end(), holds);
}

QChar AACKeyboardLanguage::capital(QChar letter) const
{
    if (letter == u'ß')
        return u'ẞ';
    if (dottedCapitalI && letter == u'i')
        return u'İ';
    return letter.toUpper();
}

// Letters are where they are on each language's own keyboards. "aáà" means that a has á and à.
static AACKeyboardLanguage language(const char* code, const QString& name, const QString& rows,
                                    const QString& own = QString())
{
    AACKeyboardLanguage l;
    l.code = QLatin1String(code);
    l.name = name;
    l.rows = rows.split(u' ');
    for (const QString& letter : own.split(u' ', Qt::SkipEmptyParts))
        l.own.insert(letter.at(0), letter.mid(1));
    return l;
}

static AACKeyboardLanguage alphabet(const char* code, const QString& name, const QString& sample,
                                    const QString& rows, const QString& own = QString())
{
    AACKeyboardLanguage l = language(code, name, rows, own);
    l.sample = sample;
    return l;
}

// These have no capitals, and are written from the right
static AACKeyboardLanguage fromRight(AACKeyboardLanguage l, bool arabicMarks)
{
    l.capitals = false;
    l.fromRight = true;
    if (arabicMarks) {
        l.comma = u'،';
        l.semicolon = u'؛';
        l.question = u'؟';
        l.own.insert(u'،', QStringLiteral(","));
        l.own.insert(u'؛', QStringLiteral(";"));
        l.own.insert(u'؟', QStringLiteral("?"));
    }
    return l;
}

static QVector<AACKeyboardLanguage> makeLanguages()
{
    const QString qwerty = QStringLiteral("qwertyuiop asdfghjkl zxcvbnm");
    const QString nordic = QStringLiteral("qwertyuiopå asdfghjklöä zxcvbnm");
    const QString adriatic = QStringLiteral("qwertzuiopšđ asdfghjklčćž yxcvbnm");

    QVector<AACKeyboardLanguage> all{
        language("en", AACKeyboardLanguages::tr("English"), qwerty),
        language("sq", AACKeyboardLanguages::tr("Albanian"), QStringLiteral("qwertzuiopç asdfghjklë yxcvbnm"), QStringLiteral("cç eë")),
        language("ca", AACKeyboardLanguages::tr("Catalan"), QStringLiteral("qwertyuiop asdfghjklç zxcvbnm"),
                 QStringLiteral("aà cç eéè iíï lŀ oóò uúü")),
        language("hr", AACKeyboardLanguages::tr("Croatian"), adriatic, QStringLiteral("cčć dđ sš zž")),
        language("cs", AACKeyboardLanguages::tr("Czech"), QStringLiteral("ěščřžýáíé qwertzuiopú asdfghjklů yxcvbnm"),
                 QStringLiteral("aá cč dď eéě ií nň oó rř sš tť uúů yý zž")),
        language("da", AACKeyboardLanguages::tr("Danish"), QStringLiteral("qwertyuiopå asdfghjklæø zxcvbnm"), QStringLiteral("aæå eé oø")),
        language("nl", AACKeyboardLanguages::tr("Dutch"), qwerty, QStringLiteral("aáä eëé iïí oóö uüú")),
        language("eo", AACKeyboardLanguages::tr("Esperanto"), qwerty, QStringLiteral("cĉ gĝ hĥ jĵ sŝ uŭ")),
        language("et", AACKeyboardLanguages::tr("Estonian"), QStringLiteral("qwertyuiopüõ asdfghjklöä zxcvbnm"),
                 QStringLiteral("aä oõö sš uü zž")),
        language("fi", AACKeyboardLanguages::tr("Finnish"), nordic, QStringLiteral("aäå oö sš zž")),
        language("fr", AACKeyboardLanguages::tr("French"), QStringLiteral("azertyuiopéè qsdfghjklmàç wxcvbnù"),
                 QStringLiteral("aàâæ cç eéèêë iîï oôœ uùûü yÿ")),
        language("de", AACKeyboardLanguages::tr("German"), QStringLiteral("qwertzuiopü asdfghjklöä yxcvbnmß"),
                 QStringLiteral("aä oö sß uü")),
        language("hu", AACKeyboardLanguages::tr("Hungarian"), QStringLiteral("áéíóöőúüű qwertzuiop asdfghjkl yxcvbnm"),
                 QStringLiteral("aá eé ií oóöő uúüű")),
        language("is", AACKeyboardLanguages::tr("Icelandic"), QStringLiteral("qwertyuiopð asdfghjklæ zxcvbnmþö"),
                 QStringLiteral("aáæ dð eé ií oóö pþ uú yý")),
        language("ga", AACKeyboardLanguages::tr("Irish"), qwerty, QStringLiteral("aá eé ií oó uú")),
        language("it", AACKeyboardLanguages::tr("Italian"), QStringLiteral("qwertyuiopè asdfghjklòà zxcvbnmù"),
                 QStringLiteral("aà eèé iìî oòó uù")),
        language("lv", AACKeyboardLanguages::tr("Latvian"), qwerty, QStringLiteral("aā cč eē gģ iī kķ lļ nņ sš uū zž")),
        language("lt", AACKeyboardLanguages::tr("Lithuanian"), QStringLiteral("ąčęėįšųūž qwertyuiop asdfghjkl zxcvbnm"),
                 QStringLiteral("aą cč eęė iį sš uųū zž")),
        language("mt", AACKeyboardLanguages::tr("Maltese"), QStringLiteral("qwertyuiopġħ asdfghjklżċ zxcvbnm"),
                 QStringLiteral("aà cċ eè gġ hħ iìî oò uù zż")),
        language("nb", AACKeyboardLanguages::tr("Norwegian"), QStringLiteral("qwertyuiopå asdfghjkløæ zxcvbnm"),
                 QStringLiteral("aåæ eéê oøóòô")),
        language("pl", AACKeyboardLanguages::tr("Polish"), qwerty, QStringLiteral("aą cć eę lł nń oó sś zżź")),
        language("pt", AACKeyboardLanguages::tr("Portuguese"), QStringLiteral("qwertyuiop asdfghjklç zxcvbnm"),
                 QStringLiteral("aãáâà cç eéê ií oõóô uúü")),
        language("ro", AACKeyboardLanguages::tr("Romanian"), QStringLiteral("qwertyuiopăî asdfghjklșț zxcvbnmâ"),
                 QStringLiteral("aăâ iî sș tț")),
        language("sk", AACKeyboardLanguages::tr("Slovak"), QStringLiteral("ľščťžýáíé qwertzuiopú asdfghjklô yxcvbnm"),
                 QStringLiteral("aáä cč dď eé ií lľĺ nň oóô rŕ sš tť uú yý zž")),
        language("sl", AACKeyboardLanguages::tr("Slovenian"), adriatic, QStringLiteral("cč sš zž")),
        language("es", AACKeyboardLanguages::tr("Spanish"), QStringLiteral("qwertyuiop asdfghjklñ zxcvbnm"),
                 QStringLiteral("aá eé ií nñ oó uúü")),
        language("sv", AACKeyboardLanguages::tr("Swedish"), nordic, QStringLiteral("aåäá eé oö uü")),
        language("vi", AACKeyboardLanguages::tr("Vietnamese"), QStringLiteral("ăâđêôơư qwertyuiop asdfghjkl zxcvbnm"),
                 QStringLiteral("aàáảãạ ăằắẳẵặ âầấẩẫậ dđ eèéẻẽẹ êềếểễệ iìíỉĩị "
                                "oòóỏõọ ôồốổỗộ ơờớởỡợ uùúủũụ ưừứửữự yỳýỷỹỵ")),
        language("cy", AACKeyboardLanguages::tr("Welsh"), qwerty, QStringLiteral("aâ eêë iîï oôö uû wŵ yŷ")),
        alphabet("bg", AACKeyboardLanguages::tr("Bulgarian"), QStringLiteral("АБВ"),
                 QStringLiteral("явертъуиопч асдфгхйклшщ зьцжбнмю"), QStringLiteral("иѝ")),
        alphabet("ru", AACKeyboardLanguages::tr("Russian"), QStringLiteral("АБВ"),
                 QStringLiteral("йцукенгшщзхъ фывапролджэ ячсмитьбюё"), QStringLiteral("её ьъ")),
        // The apostrophe is part of many words
        alphabet("uk", AACKeyboardLanguages::tr("Ukrainian"), QStringLiteral("АБВ"),
                 QStringLiteral("йцукенгшщзхї фівапролджєґ ячсмитьбю'"), QStringLiteral("гґ еє ії")),
        fromRight(alphabet("ar", AACKeyboardLanguages::tr("Arabic"), QStringLiteral("أبج"),
                           QStringLiteral("ضصثقفغعهخحجد شسيبلاتنمكط ذئءؤرىةوزظ"),
                           QStringLiteral("اأإآٱ يئى وؤ هة 0٠ 1١ 2٢ 3٣ 4٤ 5٥ 6٦ 7٧ 8٨ 9٩")), true),
        fromRight(alphabet("fa", AACKeyboardLanguages::tr("Persian"), QStringLiteral("ابپ"),
                           QStringLiteral("ضصثقفغعهخحجچ شسیبلاتنمکگ ظطزرذدپوژ") + AACHalfSpace,
                           QStringLiteral("اآأإ یئي وؤ هةۀ کك 0۰ 1۱ 2۲ 3۳ 4۴ 5۵ 6۶ 7۷ 8۸ 9۹")), true),
        fromRight(alphabet("he", AACKeyboardLanguages::tr("Hebrew"), QStringLiteral("אבג"),
                           QStringLiteral("קראטוןםפ שדגכעיחלךף זסבהנמצתץ"), QStringLiteral("כך מם נן פף צץ")), false),
    };

    AACKeyboardLanguage turkish = language("tr", AACKeyboardLanguages::tr("Turkish"), QStringLiteral("qwertyuıopğü asdfghjklşi zxcvbnmöç"),
                                           QStringLiteral("aâ cç gğ iıî oö sş uüû"));
    turkish.dottedCapitalI = true;
    all << turkish;

    // Its keyboards have ü where w is on others
    AACKeyboardLanguage azerbaijani = language("az", AACKeyboardLanguages::tr("Azerbaijani"),
                                               QStringLiteral("qüertyuiopöğ asdfghjklıə zxcvbnmçş"),
                                               QStringLiteral("cç eə gğ iı oö sş uü vw"));
    azerbaijani.dottedCapitalI = true;
    all << azerbaijani;

    AACKeyboardLanguage greek = alphabet("el", AACKeyboardLanguages::tr("Greek"), QStringLiteral("ΑΒΓ"),
                                         QStringLiteral("ςερτυθιοπ ασδφγηξκλ ζχψωβνμ"),
                                         QStringLiteral("αά εέ ηή ιίϊΐ οό σς υύϋΰ ωώ ;?"));
    greek.semicolon = u'·';
    greek.question = u';';
    all << greek;

    std::sort(all.begin(), all.end(), [](const AACKeyboardLanguage& a, const AACKeyboardLanguage& b) {
        return a.name.localeAwareCompare(b.name) < 0;
    });
    return all;
}

const QVector<AACKeyboardLanguage>& AACKeyboardLanguages::all()
{
    static const QVector<AACKeyboardLanguage> languages = makeLanguages();
    return languages;
}

static const AACKeyboardLanguage* find(const QString& code)
{
    const auto& all = AACKeyboardLanguages::all();
    const auto found = std::find_if(all.begin(), all.end(),
                                    [&code](const AACKeyboardLanguage& l) { return l.code == code; });
    return found == all.end() ? nullptr : &*found;
}

const AACKeyboardLanguage& AACKeyboardLanguages::ofComputer()
{
    static const AACKeyboardLanguage* computer = []() {
        const QStringList shown = QLocale::system().uiLanguages();
        const QString full = shown.isEmpty() ? QLocale::system().name() : shown.first();
        const QString code = full.section(QLatin1Char('-'), 0, 0).section(QLatin1Char('_'), 0, 0).toLower();
        // Different codes for languages that are written with the same letters
        static const QHash<QString, QString> same{
            {QStringLiteral("no"), QStringLiteral("nb")}, {QStringLiteral("nn"), QStringLiteral("nb")},
            {QStringLiteral("bs"), QStringLiteral("hr")}, {QStringLiteral("iw"), QStringLiteral("he")}};
        const AACKeyboardLanguage* found = find(same.value(code, code));
        return found ? found : find(QStringLiteral("en"));
    }();
    return *computer;
}

void AACKeyboardLanguages::choose(const QString& code)
{
    const AACKeyboardLanguage& before = chosen();
    s_chosen = code;
    if (&chosen() != &before)
        s_englishLetters = false;
}

const AACKeyboardLanguage& AACKeyboardLanguages::chosen()
{
    const AACKeyboardLanguage* found = s_chosen.isEmpty() ? nullptr : find(s_chosen);
    return found ? *found : ofComputer();
}

void AACKeyboardLanguages::useEnglishLetters(bool on) { s_englishLetters = on && chosen().ownAlphabet(); }
bool AACKeyboardLanguages::englishLetters() { return s_englishLetters; }

const AACKeyboardLanguage& AACKeyboardLanguages::letters()
{
    static const AACKeyboardLanguage* english = find(QStringLiteral("en"));
    return s_englishLetters ? *english : chosen();
}

bool AACKeyboardLanguages::isPunctuation(QChar c)
{
    return QStringLiteral(".,!?;:،؛؟").contains(c) || c == letters().semicolon;
}

QString AACKeyboardLanguages::sentenceEnds()
{
    // The Greek question mark looks like a semicolon, and is usually written as one
    const QString greek = letters().question == u';' ? QStringLiteral(";\u037E") : QString();
    return QStringLiteral(".!?؟۔") + greek;
}

bool AACKeyboardLanguages::endsSentence(QChar c)
{
    return sentenceEnds().contains(c);
}

void AACKeyboardLanguages::setVoiceSpeaksIt(bool speaks) { s_voiceSpeaksIt = speaks; }

// Names in English, for a voice that does not speak the language
static const QHash<QChar, QString>& names()
{
    static const QHash<QChar, QString> all{
        {u'ə', /*: The letter ə */ AACKeyboardLanguages::tr("schwa")},
        {u'ơ', /*: The letter ơ */ AACKeyboardLanguages::tr("o with horn")},
        {u'ư', /*: The letter ư */ AACKeyboardLanguages::tr("u with horn")},
        // Greek
        {u'α', /*: The letter α */ AACKeyboardLanguages::tr("alpha")},
        {u'β', /*: The letter β */ AACKeyboardLanguages::tr("beta")},
        {u'γ', /*: The letter γ */ AACKeyboardLanguages::tr("gamma")},
        {u'δ', /*: The letter δ */ AACKeyboardLanguages::tr("delta")},
        {u'ε', /*: The letter ε */ AACKeyboardLanguages::tr("epsilon")},
        {u'ζ', /*: The letter ζ */ AACKeyboardLanguages::tr("zeta")},
        {u'η', /*: The letter η */ AACKeyboardLanguages::tr("eta")},
        {u'θ', /*: The letter θ */ AACKeyboardLanguages::tr("theta")},
        {u'ι', /*: The letter ι */ AACKeyboardLanguages::tr("iota")},
        {u'κ', /*: The letter κ */ AACKeyboardLanguages::tr("kappa")},
        {u'λ', /*: The letter λ */ AACKeyboardLanguages::tr("lambda")},
        {u'μ', /*: The letter μ */ AACKeyboardLanguages::tr("mu")},
        {u'ν', /*: The letter ν */ AACKeyboardLanguages::tr("nu")},
        {u'ξ', /*: The letter ξ */ AACKeyboardLanguages::tr("xi")},
        {u'ο', /*: The letter ο */ AACKeyboardLanguages::tr("omicron")},
        {u'π', /*: The letter π */ AACKeyboardLanguages::tr("pi")},
        {u'ρ', /*: The letter ρ */ AACKeyboardLanguages::tr("rho")},
        {u'σ', /*: The letter σ */ AACKeyboardLanguages::tr("sigma")},
        {u'ς', /*: The letter ς */ AACKeyboardLanguages::tr("final sigma")},
        {u'τ', /*: The letter τ */ AACKeyboardLanguages::tr("tau")},
        {u'υ', /*: The letter υ */ AACKeyboardLanguages::tr("upsilon")},
        {u'φ', /*: The letter φ */ AACKeyboardLanguages::tr("phi")},
        {u'χ', /*: The letter χ */ AACKeyboardLanguages::tr("chi")},
        {u'ψ', /*: The letter ψ */ AACKeyboardLanguages::tr("psi")},
        {u'ω', /*: The letter ω */ AACKeyboardLanguages::tr("omega")},
        // Russian, Ukrainian and Bulgarian
        {u'а', /*: The letter а */ AACKeyboardLanguages::tr("Cyrillic a")},
        {u'б', /*: The letter б */ AACKeyboardLanguages::tr("be")},
        {u'в', /*: The letter в */ AACKeyboardLanguages::tr("ve")},
        {u'г', /*: The letter г */ AACKeyboardLanguages::tr("ghe")},
        {u'ґ', /*: The letter ґ */ AACKeyboardLanguages::tr("ghe with upturn")},
        {u'д', /*: The letter д */ AACKeyboardLanguages::tr("de")},
        {u'е', /*: The letter е */ AACKeyboardLanguages::tr("ye")},
        {u'ё', /*: The letter ё */ AACKeyboardLanguages::tr("yo")},
        {u'є', /*: The letter є */ AACKeyboardLanguages::tr("Ukrainian ye")},
        {u'ж', /*: The letter ж */ AACKeyboardLanguages::tr("zhe")},
        {u'з', /*: The letter з */ AACKeyboardLanguages::tr("ze")},
        {u'и', /*: The letter и */ AACKeyboardLanguages::tr("Cyrillic i")},
        {u'ѝ', /*: The letter ѝ */ AACKeyboardLanguages::tr("Cyrillic i grave")},
        {u'і', /*: The letter і */ AACKeyboardLanguages::tr("Ukrainian i")},
        {u'ї', /*: The letter ї */ AACKeyboardLanguages::tr("yi")},
        {u'й', /*: The letter й */ AACKeyboardLanguages::tr("short i")},
        {u'к', /*: The letter к */ AACKeyboardLanguages::tr("ka")},
        {u'л', /*: The letter л */ AACKeyboardLanguages::tr("el")},
        {u'м', /*: The letter м */ AACKeyboardLanguages::tr("em")},
        {u'н', /*: The letter н */ AACKeyboardLanguages::tr("en")},
        {u'о', /*: The letter о */ AACKeyboardLanguages::tr("Cyrillic o")},
        {u'п', /*: The letter п */ AACKeyboardLanguages::tr("pe")},
        {u'р', /*: The letter р */ AACKeyboardLanguages::tr("er")},
        {u'с', /*: The letter с */ AACKeyboardLanguages::tr("es")},
        {u'т', /*: The letter т */ AACKeyboardLanguages::tr("te")},
        {u'у', /*: The letter у */ AACKeyboardLanguages::tr("Cyrillic u")},
        {u'ф', /*: The letter ф */ AACKeyboardLanguages::tr("ef")},
        {u'х', /*: The letter х */ AACKeyboardLanguages::tr("kha")},
        {u'ц', /*: The letter ц */ AACKeyboardLanguages::tr("tse")},
        {u'ч', /*: The letter ч */ AACKeyboardLanguages::tr("che")},
        {u'ш', /*: The letter ш */ AACKeyboardLanguages::tr("sha")},
        {u'щ', /*: The letter щ */ AACKeyboardLanguages::tr("shcha")},
        {u'ъ', /*: The letter ъ */ AACKeyboardLanguages::tr("hard sign")},
        {u'ы', /*: The letter ы */ AACKeyboardLanguages::tr("yeru")},
        {u'ь', /*: The letter ь */ AACKeyboardLanguages::tr("soft sign")},
        {u'э', /*: The letter э */ AACKeyboardLanguages::tr("Cyrillic e")},
        {u'ю', /*: The letter ю */ AACKeyboardLanguages::tr("yu")},
        {u'я', /*: The letter я */ AACKeyboardLanguages::tr("ya")},
        // Arabic and Persian
        {u'ا', /*: The letter ا */ AACKeyboardLanguages::tr("alef")},
        {u'أ', /*: The letter أ */ AACKeyboardLanguages::tr("alef with hamza above")},
        {u'إ', /*: The letter إ */ AACKeyboardLanguages::tr("alef with hamza below")},
        {u'آ', /*: The letter آ */ AACKeyboardLanguages::tr("alef madda")},
        {u'ٱ', /*: The letter ٱ */ AACKeyboardLanguages::tr("alef wasla")},
        {u'ب', /*: The letter ب */ AACKeyboardLanguages::tr("beh")},
        {u'پ', /*: The letter پ */ AACKeyboardLanguages::tr("peh")},
        {u'ت', /*: The letter ت */ AACKeyboardLanguages::tr("teh")},
        {u'ة', /*: The letter ة */ AACKeyboardLanguages::tr("teh marbuta")},
        {u'ث', /*: The letter ث */ AACKeyboardLanguages::tr("theh")},
        {u'ج', /*: The letter ج */ AACKeyboardLanguages::tr("jeem")},
        {u'چ', /*: The letter چ */ AACKeyboardLanguages::tr("cheh")},
        {u'ح', /*: The letter ح */ AACKeyboardLanguages::tr("hah")},
        {u'خ', /*: The letter خ */ AACKeyboardLanguages::tr("khah")},
        {u'د', /*: The letter د */ AACKeyboardLanguages::tr("dal")},
        {u'ذ', /*: The letter ذ */ AACKeyboardLanguages::tr("thal")},
        {u'ر', /*: The letter ر */ AACKeyboardLanguages::tr("reh")},
        {u'ز', /*: The letter ز */ AACKeyboardLanguages::tr("zain")},
        {u'ژ', /*: The letter ژ */ AACKeyboardLanguages::tr("zheh")},
        {u'س', /*: The letter س */ AACKeyboardLanguages::tr("seen")},
        {u'ش', /*: The letter ش */ AACKeyboardLanguages::tr("sheen")},
        {u'ص', /*: The letter ص */ AACKeyboardLanguages::tr("sad")},
        {u'ض', /*: The letter ض */ AACKeyboardLanguages::tr("dad")},
        {u'ط', /*: The letter ط */ AACKeyboardLanguages::tr("tah")},
        {u'ظ', /*: The letter ظ */ AACKeyboardLanguages::tr("zah")},
        {u'ع', /*: The letter ع */ AACKeyboardLanguages::tr("ain")},
        {u'غ', /*: The letter غ */ AACKeyboardLanguages::tr("ghain")},
        {u'ف', /*: The letter ف */ AACKeyboardLanguages::tr("feh")},
        {u'ق', /*: The letter ق */ AACKeyboardLanguages::tr("qaf")},
        {u'ك', /*: The letter ك */ AACKeyboardLanguages::tr("kaf")},
        {u'ک', /*: The letter ک */ AACKeyboardLanguages::tr("Persian kaf")},
        {u'گ', /*: The letter گ */ AACKeyboardLanguages::tr("gaf")},
        {u'ل', /*: The letter ل */ AACKeyboardLanguages::tr("lam")},
        {u'م', /*: The letter م */ AACKeyboardLanguages::tr("meem")},
        {u'ن', /*: The letter ن */ AACKeyboardLanguages::tr("noon")},
        {u'ه', /*: The letter ه */ AACKeyboardLanguages::tr("heh")},
        {u'ۀ', /*: The letter ۀ */ AACKeyboardLanguages::tr("heh with yeh above")},
        {u'و', /*: The letter و */ AACKeyboardLanguages::tr("waw")},
        {u'ؤ', /*: The letter ؤ */ AACKeyboardLanguages::tr("waw with hamza")},
        {u'ي', /*: The letter ي */ AACKeyboardLanguages::tr("yeh")},
        {u'ی', /*: The letter ی */ AACKeyboardLanguages::tr("Persian yeh")},
        {u'ى', /*: The letter ى */ AACKeyboardLanguages::tr("alef maksura")},
        {u'ئ', /*: The letter ئ */ AACKeyboardLanguages::tr("yeh with hamza")},
        {u'ء', /*: The letter ء */ AACKeyboardLanguages::tr("hamza")},
        {u'٠', /*: The number ٠ */ AACKeyboardLanguages::tr("Arabic zero")},
        {u'١', /*: The number ١ */ AACKeyboardLanguages::tr("Arabic one")},
        {u'٢', /*: The number ٢ */ AACKeyboardLanguages::tr("Arabic two")},
        {u'٣', /*: The number ٣ */ AACKeyboardLanguages::tr("Arabic three")},
        {u'٤', /*: The number ٤ */ AACKeyboardLanguages::tr("Arabic four")},
        {u'٥', /*: The number ٥ */ AACKeyboardLanguages::tr("Arabic five")},
        {u'٦', /*: The number ٦ */ AACKeyboardLanguages::tr("Arabic six")},
        {u'٧', /*: The number ٧ */ AACKeyboardLanguages::tr("Arabic seven")},
        {u'٨', /*: The number ٨ */ AACKeyboardLanguages::tr("Arabic eight")},
        {u'٩', /*: The number ٩ */ AACKeyboardLanguages::tr("Arabic nine")},
        {u'۰', /*: The number ۰ */ AACKeyboardLanguages::tr("Persian zero")},
        {u'۱', /*: The number ۱ */ AACKeyboardLanguages::tr("Persian one")},
        {u'۲', /*: The number ۲ */ AACKeyboardLanguages::tr("Persian two")},
        {u'۳', /*: The number ۳ */ AACKeyboardLanguages::tr("Persian three")},
        {u'۴', /*: The number ۴ */ AACKeyboardLanguages::tr("Persian four")},
        {u'۵', /*: The number ۵ */ AACKeyboardLanguages::tr("Persian five")},
        {u'۶', /*: The number ۶ */ AACKeyboardLanguages::tr("Persian six")},
        {u'۷', /*: The number ۷ */ AACKeyboardLanguages::tr("Persian seven")},
        {u'۸', /*: The number ۸ */ AACKeyboardLanguages::tr("Persian eight")},
        {u'۹', /*: The number ۹ */ AACKeyboardLanguages::tr("Persian nine")},
        // Hebrew
        {u'א', /*: The letter א */ AACKeyboardLanguages::tr("alef", "Hebrew")},
        {u'ב', /*: The letter ב */ AACKeyboardLanguages::tr("bet")},
        {u'ג', /*: The letter ג */ AACKeyboardLanguages::tr("gimel")},
        {u'ד', /*: The letter ד */ AACKeyboardLanguages::tr("dalet")},
        {u'ה', /*: The letter ה */ AACKeyboardLanguages::tr("he")},
        {u'ו', /*: The letter ו */ AACKeyboardLanguages::tr("vav")},
        {u'ז', /*: The letter ז */ AACKeyboardLanguages::tr("zayin")},
        {u'ח', /*: The letter ח */ AACKeyboardLanguages::tr("het")},
        {u'ט', /*: The letter ט */ AACKeyboardLanguages::tr("tet")},
        {u'י', /*: The letter י */ AACKeyboardLanguages::tr("yod")},
        {u'כ', /*: The letter כ */ AACKeyboardLanguages::tr("kaf", "Hebrew")},
        {u'ך', /*: The letter ך */ AACKeyboardLanguages::tr("final kaf")},
        {u'ל', /*: The letter ל */ AACKeyboardLanguages::tr("lamed")},
        {u'מ', /*: The letter מ */ AACKeyboardLanguages::tr("mem")},
        {u'ם', /*: The letter ם */ AACKeyboardLanguages::tr("final mem")},
        {u'נ', /*: The letter נ */ AACKeyboardLanguages::tr("nun")},
        {u'ן', /*: The letter ן */ AACKeyboardLanguages::tr("final nun")},
        {u'ס', /*: The letter ס */ AACKeyboardLanguages::tr("samekh")},
        {u'ע', /*: The letter ע */ AACKeyboardLanguages::tr("ayin")},
        {u'פ', /*: The letter פ */ AACKeyboardLanguages::tr("pe", "Hebrew")},
        {u'ף', /*: The letter ף */ AACKeyboardLanguages::tr("final pe")},
        {u'צ', /*: The letter צ */ AACKeyboardLanguages::tr("tsadi")},
        {u'ץ', /*: The letter ץ */ AACKeyboardLanguages::tr("final tsadi")},
        {u'ק', /*: The letter ק */ AACKeyboardLanguages::tr("qof")},
        {u'ר', /*: The letter ר */ AACKeyboardLanguages::tr("resh")},
        {u'ש', /*: The letter ש */ AACKeyboardLanguages::tr("shin")},
        {u'ת', /*: The letter ת */ AACKeyboardLanguages::tr("tav")}};
    return all;
}

QString AACKeyboardLanguages::spokenName(QChar c)
{
    if (c == AACHalfSpace)
        return tr("half space");
    if (c == u'،')
        return tr("comma");
    if (c == u'؟' || c == u'۔')
        return c == u'؟' ? tr("question mark") : tr("full stop");
    if (c == u'؛')
        return tr("semicolon");
    if (letters().question == u';' && (c == u';' || c == u'·'))
        return c == u';' ? tr("question mark") : tr("semicolon");

    const QChar lower = c.toLower();
    if (s_voiceSpeaksIt && !chosen().isEnglish() && c.unicode() > 127 && chosen().has(lower))
        return QString(lower);
    return names().value(lower);
}
