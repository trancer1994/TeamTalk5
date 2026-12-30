#pragma once

#include <QString>

// What an encrypted server is checked with, as text in PEM format. Most servers have none.
struct ServerCertificates {
    QString authority;          // who vouches for the server
    QString client;             // ours, for a server that checks who connects
    QString clientKey;
    bool    checkServer = false; // refuse a server that the authority does not vouch for

    bool isEmpty() const {
        return authority.isEmpty() && client.isEmpty() && clientKey.isEmpty() && !checkServer;
    }
};

// How to reach a server, besides its address, port and login. It goes with a server from
// where it was found to where it is connected to, saved, and reconnected to.
struct ServerRoute {
    int  udpPort = 0;       // 0 if nobody has said. It is then the same as the other port.
    bool encrypted = false;
    ServerCertificates certificates;
};

// The channel a link or code leads to. The password is used once. It is never saved, shown or said.
struct ServerChannel {
    QString path; // empty if it did not name one, and "/" for the first channel
    QString password;

    bool isEmpty() const { return path.isEmpty(); }
};
