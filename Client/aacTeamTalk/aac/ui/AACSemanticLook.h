#pragma once

#include <QColor>
#include <QString>

// How an event looks in the recorder, from its semantic tag

inline QColor semanticColorForTag(const QString& tag, bool emergency)
{
    if (emergency)
        return QColor("#FF3333"); // bright emergency red
    if (tag == "need_help")
        return QColor("#FF6666"); // soft red
    if (tag == "emotion_happy")
        return QColor("#66CC66"); // green
    if (tag == "emotion_sad")
        return QColor("#6699FF"); // blue
    if (tag == "system")
        return QColor("#AAAAAA"); // grey
    return QColor("#CCCCCC");     // neutral
}

inline QColor semanticBackgroundForTag(const QString& tag, bool emergency)
{
    if (emergency)
        return QColor("#FFCCCC"); // pale emergency red
    if (tag == "need_help")
        return QColor("#FFE5E5"); // pale soft red
    if (tag == "emotion_happy")
        return QColor("#E6FFE6"); // pale green
    if (tag == "emotion_sad")
        return QColor("#E6EEFF"); // pale blue
    if (tag == "system")
        return QColor("#F2F2F2"); // pale grey
    return QColor("#F7F7F7");     // neutral
}

inline QColor semanticBorderForTag(const QString& tag, bool emergency)
{
    if (emergency)
        return QColor("#CC0000"); // strong emergency red
    if (tag == "need_help")
        return QColor("#CC4444"); // strong soft red
    if (tag == "emotion_happy")
        return QColor("#33AA33"); // strong green
    if (tag == "emotion_sad")
        return QColor("#3366CC"); // strong blue
    if (tag == "system")
        return QColor("#888888"); // strong grey
    return QColor("#999999");     // neutral
}

inline QString semanticIconForTag(const QString& tag, bool emergency)
{
    if (emergency)
        return QStringLiteral("🚨");
    if (tag == "need_help")
        return QStringLiteral("🆘");
    if (tag == "emotion_happy")
        return QStringLiteral("😊");
    if (tag == "emotion_sad")
        return QStringLiteral("😢");
    if (tag == "system")
        return QStringLiteral("⚙️");
    return QStringLiteral("🔹");
}

// The colours for a key. The words are always dark on pale, so that they can be read.
// In high contrast there are none here, because aac-highcontrast.qss has every colour.
inline QString semanticStyle(const QString& tag, bool emergency, bool highContrast)
{
    if (highContrast)
        return QString();
    return QStringLiteral("color: #111111; background-color: %1; border: 2px solid %2; "
                          "border-radius: 6px; padding: 6px;")
        .arg(semanticBackgroundForTag(tag, emergency).name(), semanticBorderForTag(tag, emergency).name());
}
