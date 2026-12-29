#pragma once

#include <QString>

#include <string>

#if defined(Q_OS_WIN32)
#if !defined(NOMINMAX)
#define NOMINMAX
#endif
#include <windows.h> // needed by TeamTalk.h
#endif
#include <TeamTalk.h>

// TeamTalk's own types, the text it uses, and the name of the app. Include this and never
// TeamTalk.h itself, which on Windows needs windows.h first.
namespace AACTeamTalk
{
    // Saved settings and servers are kept under these names, so they must not change
    inline constexpr char Company[] = "BearWare.dk";
    inline constexpr char AppName[] = "TeamTalk5";

    using Text = std::basic_string<TTCHAR>;

    // For a function that takes text: toText(name).c_str()
    inline Text toText(const QString& text)
    {
#if defined(Q_OS_WIN32)
        return text.toStdWString();
#else
        return text.toStdString();
#endif
    }

    inline QString fromText(const TTCHAR* text)
    {
#if defined(Q_OS_WIN32)
        return QString::fromWCharArray(text);
#else
        return QString::fromUtf8(text);
#endif
    }
}
