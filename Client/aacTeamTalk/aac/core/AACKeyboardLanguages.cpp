#include "AACKeyboardLanguages.h"

#include <QCoreApplication>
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
static AACKeyboardLanguage language(const char* code, const char* name, const QString& rows,
                                    const QString& own = QString())
{
    AACKeyboardLanguage l;
    l.code = QLatin1String(code);
    l.name = QCoreApplication::translate("AACKeyboardLanguages", name);
    l.rows = rows.split(u' ');
    for (const QString& letter : own.split(u' ', Qt::SkipEmptyParts))
        l.own.insert(letter.at(0), letter.mid(1));
    return l;
}

static AACKeyboardLanguage alphabet(const char* code, const char* name, const QString& sample,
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

#define NAME(text) QT_TRANSLATE_NOOP("AACKeyboardLanguages", text)

static QVector<AACKeyboardLanguage> makeLanguages()
{
    const QString qwerty = QStringLiteral("qwertyuiop asdfghjkl zxcvbnm");
    const QString nordic = QStringLiteral("qwertyuiopå asdfghjklöä zxcvbnm");
    const QString adriatic = QStringLiteral("qwertzuiopšđ asdfghjklčćž yxcvbnm");

    QVector<AACKeyboardLanguage> all{
        language("en", NAME("English"), qwerty),
        language("sq", NAME("Albanian"), QStringLiteral("qwertzuiopç asdfghjklë yxcvbnm"), QStringLiteral("cç eë")),
        language("ca", NAME("Catalan"), QStringLiteral("qwertyuiop asdfghjklç zxcvbnm"),
                 QStringLiteral("aà cç eéè iíï lŀ oóò uúü")),
        language("hr", NAME("Croatian"), adriatic, QStringLiteral("cčć dđ sš zž")),
        language("cs", NAME("Czech"), QStringLiteral("ěščřžýáíé qwertzuiopú asdfghjklů yxcvbnm"),
                 QStringLiteral("aá cč dď eéě ií nň oó rř sš tť uúů yý zž")),
        language("da", NAME("Danish"), QStringLiteral("qwertyuiopå asdfghjklæø zxcvbnm"), QStringLiteral("aæå eé oø")),
        language("nl", NAME("Dutch"), qwerty, QStringLiteral("aáä eëé iïí oóö uüú")),
        language("eo", NAME("Esperanto"), qwerty, QStringLiteral("cĉ gĝ hĥ jĵ sŝ uŭ")),
        language("et", NAME("Estonian"), QStringLiteral("qwertyuiopüõ asdfghjklöä zxcvbnm"),
                 QStringLiteral("aä oõö sš uü zž")),
        language("fi", NAME("Finnish"), nordic, QStringLiteral("aäå oö sš zž")),
        language("fr", NAME("French"), QStringLiteral("azertyuiopéè qsdfghjklmàç wxcvbnù"),
                 QStringLiteral("aàâæ cç eéèêë iîï oôœ uùûü yÿ")),
        language("de", NAME("German"), QStringLiteral("qwertzuiopü asdfghjklöä yxcvbnmß"),
                 QStringLiteral("aä oö sß uü")),
        language("hu", NAME("Hungarian"), QStringLiteral("áéíóöőúüű qwertzuiop asdfghjkl yxcvbnm"),
                 QStringLiteral("aá eé ií oóöő uúüű")),
        language("is", NAME("Icelandic"), QStringLiteral("qwertyuiopð asdfghjklæ zxcvbnmþö"),
                 QStringLiteral("aáæ dð eé ií oóö pþ uú yý")),
        language("ga", NAME("Irish"), qwerty, QStringLiteral("aá eé ií oó uú")),
        language("it", NAME("Italian"), QStringLiteral("qwertyuiopè asdfghjklòà zxcvbnmù"),
                 QStringLiteral("aà eèé iìî oòó uù")),
        language("lv", NAME("Latvian"), qwerty, QStringLiteral("aā cč eē gģ iī kķ lļ nņ sš uū zž")),
        language("lt", NAME("Lithuanian"), QStringLiteral("ąčęėįšųūž qwertyuiop asdfghjkl zxcvbnm"),
                 QStringLiteral("aą cč eęė iį sš uųū zž")),
        language("mt", NAME("Maltese"), QStringLiteral("qwertyuiopġħ asdfghjklżċ zxcvbnm"),
                 QStringLiteral("aà cċ eè gġ hħ iìî oò uù zż")),
        language("nb", NAME("Norwegian"), QStringLiteral("qwertyuiopå asdfghjkløæ zxcvbnm"),
                 QStringLiteral("aåæ eéê oøóòô")),
        language("pl", NAME("Polish"), qwerty, QStringLiteral("aą cć eę lł nń oó sś zżź")),
        language("pt", NAME("Portuguese"), QStringLiteral("qwertyuiop asdfghjklç zxcvbnm"),
                 QStringLiteral("aãáâà cç eéê ií oõóô uúü")),
        language("ro", NAME("Romanian"), QStringLiteral("qwertyuiopăî asdfghjklșț zxcvbnmâ"),
                 QStringLiteral("aăâ iî sș tț")),
        language("sk", NAME("Slovak"), QStringLiteral("ľščťžýáíé qwertzuiopú asdfghjklô yxcvbnm"),
                 QStringLiteral("aáä cč dď eé ií lľĺ nň oóô rŕ sš tť uú yý zž")),
        language("sl", NAME("Slovenian"), adriatic, QStringLiteral("cč sš zž")),
        language("es", NAME("Spanish"), QStringLiteral("qwertyuiop asdfghjklñ zxcvbnm"),
                 QStringLiteral("aá eé ií nñ oó uúü")),
        language("sv", NAME("Swedish"), nordic, QStringLiteral("aåäá eé oö uü")),
        language("vi", NAME("Vietnamese"), QStringLiteral("ăâđêôơư qwertyuiop asdfghjkl zxcvbnm"),
                 QStringLiteral("aàáảãạ ăằắẳẵặ âầấẩẫậ dđ eèéẻẽẹ êềếểễệ iìíỉĩị "
                                "oòóỏõọ ôồốổỗộ ơờớởỡợ uùúủũụ ưừứửữự yỳýỷỹỵ")),
        language("cy", NAME("Welsh"), qwerty, QStringLiteral("aâ eêë iîï oôö uû wŵ yŷ")),
        alphabet("bg", NAME("Bulgarian"), QStringLiteral("АБВ"),
                 QStringLiteral("явертъуиопч асдфгхйклшщ зьцжбнмю"), QStringLiteral("иѝ")),
        alphabet("ru", NAME("Russian"), QStringLiteral("АБВ"),
                 QStringLiteral("йцукенгшщзхъ фывапролджэ ячсмитьбюё"), QStringLiteral("её ьъ")),
        // The apostrophe is part of many words
        alphabet("uk", NAME("Ukrainian"), QStringLiteral("АБВ"),
                 QStringLiteral("йцукенгшщзхї фівапролджєґ ячсмитьбю'"), QStringLiteral("гґ еє ії")),
        fromRight(alphabet("ar", NAME("Arabic"), QStringLiteral("أبج"),
                           QStringLiteral("ضصثقفغعهخحجد شسيبلاتنمكط ذئءؤرىةوزظ"),
                           QStringLiteral("اأإآٱ يئى وؤ هة 0٠ 1١ 2٢ 3٣ 4٤ 5٥ 6٦ 7٧ 8٨ 9٩")), true),
        fromRight(alphabet("fa", NAME("Persian"), QStringLiteral("ابپ"),
                           QStringLiteral("ضصثقفغعهخحجچ شسیبلاتنمکگ ظطزرذدپوژ") + AACHalfSpace,
                           QStringLiteral("اآأإ یئي وؤ هةۀ کك 0۰ 1۱ 2۲ 3۳ 4۴ 5۵ 6۶ 7۷ 8۸ 9۹")), true),
        fromRight(alphabet("he", NAME("Hebrew"), QStringLiteral("אבג"),
                           QStringLiteral("קראטוןםפ שדגכעיחלךף זסבהנמצתץ"), QStringLiteral("כך מם נן פף צץ")), false),
    };

    AACKeyboardLanguage turkish = language("tr", NAME("Turkish"), QStringLiteral("qwertyuıopğü asdfghjklşi zxcvbnmöç"),
                                           QStringLiteral("aâ cç gğ iıî oö sş uüû"));
    turkish.dottedCapitalI = true;
    all << turkish;

    // Its keyboards have ü where w is on others
    AACKeyboardLanguage azerbaijani = language("az", NAME("Azerbaijani"),
                                               QStringLiteral("qüertyuiopöğ asdfghjklıə zxcvbnmçş"),
                                               QStringLiteral("cç eə gğ iı oö sş uü vw"));
    azerbaijani.dottedCapitalI = true;
    all << azerbaijani;

    AACKeyboardLanguage greek = alphabet("el", NAME("Greek"), QStringLiteral("ΑΒΓ"),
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
    static const QHash<QChar, QString> all = []() {
        QHash<QChar, QString> found;
        const QStringList list = QStringLiteral(
            "ə schwa|ơ o with horn|ư u with horn|"
            // Greek
            "α alpha|β beta|γ gamma|δ delta|ε epsilon|ζ zeta|η eta|θ theta|ι iota|κ kappa|λ lambda|μ mu|"
            "ν nu|ξ xi|ο omicron|π pi|ρ rho|σ sigma|ς final sigma|τ tau|υ upsilon|φ phi|χ chi|ψ psi|ω omega|"
            // Russian, Ukrainian and Bulgarian
            "а Cyrillic a|б be|в ve|г ghe|ґ ghe with upturn|д de|е ye|ё yo|є Ukrainian ye|ж zhe|з ze|"
            "и Cyrillic i|ѝ Cyrillic i grave|і Ukrainian i|ї yi|й short i|к ka|л el|м em|н en|"
            "о Cyrillic o|п pe|р er|с es|т te|у Cyrillic u|ф ef|х kha|ц tse|ч che|ш sha|щ shcha|"
            "ъ hard sign|ы yeru|ь soft sign|э Cyrillic e|ю yu|я ya|"
            // Arabic and Persian
            "ا alef|أ alef with hamza above|إ alef with hamza below|آ alef madda|ٱ alef wasla|ب beh|پ peh|"
            "ت teh|ة teh marbuta|ث theh|ج jeem|چ cheh|ح hah|خ khah|د dal|ذ thal|ر reh|ز zain|ژ zheh|"
            "س seen|ش sheen|ص sad|ض dad|ط tah|ظ zah|ع ain|غ ghain|ف feh|ق qaf|ك kaf|ک Persian kaf|گ gaf|"
            "ل lam|م meem|ن noon|ه heh|ۀ heh with yeh above|و waw|ؤ waw with hamza|ي yeh|ی Persian yeh|"
            "ى alef maksura|ئ yeh with hamza|ء hamza|"
            "٠ Arabic zero|١ Arabic one|٢ Arabic two|٣ Arabic three|٤ Arabic four|٥ Arabic five|"
            "٦ Arabic six|٧ Arabic seven|٨ Arabic eight|٩ Arabic nine|"
            "۰ Persian zero|۱ Persian one|۲ Persian two|۳ Persian three|۴ Persian four|۵ Persian five|"
            "۶ Persian six|۷ Persian seven|۸ Persian eight|۹ Persian nine|"
            // Hebrew
            "א alef|ב bet|ג gimel|ד dalet|ה he|ו vav|ז zayin|ח het|ט tet|י yod|כ kaf|ך final kaf|ל lamed|"
            "מ mem|ם final mem|נ nun|ן final nun|ס samekh|ע ayin|פ pe|ף final pe|צ tsadi|ץ final tsadi|"
            "ק qof|ר resh|ש shin|ת tav").split(u'|');
        for (const QString& one : list)
            found.insert(one.at(0), one.mid(2));
        return found;
    }();
    return all;
}

QString AACKeyboardLanguages::spokenName(QChar c)
{
    if (c == AACHalfSpace)
        return QStringLiteral("half space");
    if (c == u'،')
        return QStringLiteral("comma");
    if (c == u'؟' || c == u'۔')
        return c == u'؟' ? QStringLiteral("question mark") : QStringLiteral("full stop");
    if (c == u'؛')
        return QStringLiteral("semicolon");
    if (letters().question == u';' && (c == u';' || c == u'·'))
        return c == u';' ? QStringLiteral("question mark") : QStringLiteral("semicolon");

    const QChar lower = c.toLower();
    if (s_voiceSpeaksIt && !chosen().isEnglish() && c.unicode() > 127 && chosen().has(lower))
        return QString(lower);
    return names().value(lower);
}
