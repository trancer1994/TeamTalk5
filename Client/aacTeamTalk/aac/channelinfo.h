#ifndef CHANNELINFO_H
#define CHANNELINFO_H

#include <QString>

// The one description of a channel, for the backend and the screens
struct ChannelInfo {
    QString id;
    QString name;

    // Not filled in yet
    int userCount = 0;
    bool isPasswordProtected = false;
    QString topic;
};

#endif // CHANNELINFO_H
