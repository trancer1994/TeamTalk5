/*
 * Startup code for TeamTalk with the AAC-native interface.
 *
 * Modified in 2026 for the AAC-native interface. Based on
 * Client/qtTeamTalk/main.cpp and mainwindow.cpp,
 * Copyright (C) 2023, Bjørn D. Rasmussen, BearWare.dk
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include "aac/ui/AACMainWindow.h"
#include "aac/AACAccessibleControls.h"
#include "aac/AACFramework.h"
#include "aac/backend/AACTeamTalk.h"
#include "aac/backend/BackendAdapter.h"
#include "aac/core/AACTranslations.h"
#include "aac/services/discovery/aac_server_discovery.h"
#include "aac/services/AACLinkReceiver.h"
#include "aac/services/serverservice.h"

#include "license.h" // from Client/qtTeamTalk

#include <QApplication>
#include <QTimer>

#include <vector>

#if defined(Q_OS_WIN32)
#include <windows.h>
#include <shellapi.h>
#endif

// As they were given. On Windows argv has lost every letter that is not in the old code page.
static QStringList givenArguments(int argc, char* argv[])
{
    QStringList given;
#if defined(Q_OS_WIN32)
    Q_UNUSED(argc);
    Q_UNUSED(argv);
    int count = 0;
    if (LPWSTR* wide = CommandLineToArgvW(GetCommandLineW(), &count)) {
        for (int i = 0; i < count; ++i)
            given << QString::fromWCharArray(wide[i]);
        LocalFree(wide);
    }
#else
    for (int i = 0; i < argc; ++i)
        given << QString::fromLocal8Bit(argv[i]);
#endif
    return given;
}

int main(int argc, char* argv[])
{
    const QString link = AACLinkReceiver::linkIn(givenArguments(argc, argv));

    std::vector<char*> args(argv, argv + argc);
    // A link comes from a web page or a message, and a .tt file is opened in the same way. Whatever else is in it must never reach Qt,
    // which has options that load files.
    if (!link.isEmpty())
        args.resize(1);
#if defined(Q_OS_WIN32)
    // Distinguish Alt+Gr from Ctrl+Alt on Windows
    static char platformOption[] = "-platform";
    static char platformValue[] = "windows:altgr";
    args.push_back(platformOption);
    args.push_back(platformValue);
#endif
    int count = int(args.size());
    args.push_back(nullptr);

    QApplication app(count, args.data());
    // Before anything else is started, so that only one window ever opens
    if (!link.isEmpty() && AACLinkReceiver::giveToOpenApp(link))
        return 0;
    installAACAccessibility();

    QApplication::setOrganizationName(AACTeamTalk::Company);
    QApplication::setApplicationName(AACTeamTalk::AppName);
    AACTranslations::load(); // before anything has words

    // Must be set before BackendAdapter creates the TeamTalk instance
    TT_SetLicenseInformation(AACTeamTalk::toText(REGISTRATION_NAME).c_str(),
                             AACTeamTalk::toText(REGISTRATION_KEY).c_str());

    AACFramework framework;
    BackendAdapter backend;
    backend.setAACFramework(&framework);
    AACServerDiscovery discovery;
    ServerService serverService;

    // Opens the setup screens itself when no profile has been configured
    AACMainWindow window(&framework, &backend,
                         &discovery, &serverService);

    // BackendAdapter has to be asked for new TeamTalk events
    QTimer eventTimer;
    QObject::connect(&eventTimer, &QTimer::timeout, &backend, &BackendAdapter::processEvents);
    eventTimer.start(20);

    window.show();

    AACLinkReceiver links;
    QObject::connect(&links, &AACLinkReceiver::linkOpened, &window, &AACMainWindow::openLink);
    links.start();
    AACLinkReceiver::offerToWindows();
    // Once the window is there, so that AACFocus can go to Connect
    if (!link.isEmpty())
        QTimer::singleShot(0, &window, [&window, link]() { window.openLink(link); });

    return app.exec();
}
