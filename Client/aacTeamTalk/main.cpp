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
#include "aac/services/discovery/aac_server_discovery.h"
#include "aac/services/serverservice.h"

#include "license.h" // from Client/qtTeamTalk

#include <QApplication>
#include <QTimer>

#include <vector>

int main(int argc, char* argv[])
{
    std::vector<char*> args(argv, argv + argc);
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
    installAACAccessibility();

    QApplication::setOrganizationName(AACTeamTalk::Company);
    QApplication::setApplicationName(AACTeamTalk::AppName);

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
    return app.exec();
}
