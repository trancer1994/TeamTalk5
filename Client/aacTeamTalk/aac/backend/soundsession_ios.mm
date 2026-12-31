#import <AVFoundation/AVFoundation.h>
#import <UIKit/UIKit.h>

#include "AACSoundSession.h"

#include <QList>
#include <QTimer>

namespace {

// Everything in the app shares one sound session: the TeamTalk library, Qt and the voice.
class AppleSoundSession final : public AACSoundSession
{
public:
    explicit AppleSoundSession(QObject* parent)
        : AACSoundSession(parent)
    {
        watch(UIApplicationDidEnterBackgroundNotification, ^(NSNotification*) { emit wentToBackground(); });
        watch(UIApplicationWillEnterForegroundNotification, ^(NSNotification*) { emit cameBack(); });
        // The end of an interruption is not always told
        watch(UIApplicationDidBecomeActiveNotification, ^(NSNotification*) { tryToContinue(); });
        watch(AVAudioSessionInterruptionNotification, ^(NSNotification* news) { onInterruption(news); });
        watch(AVAudioSessionRouteChangeNotification, ^(NSNotification* news) { onRouteChange(news); });
        // The system's own sound program has started again, so nothing that was open works
        watch(AVAudioSessionMediaServicesWereResetNotification, ^(NSNotification*) {
            if (m_started && !m_interrupted && start())
                emit deviceLost();
        });

        m_tryAgain.setInterval(5000);
        connect(&m_tryAgain, &QTimer::timeout, this, [this]() {
            if ([UIApplication sharedApplication].applicationState == UIApplicationStateActive)
                tryToContinue();
        });

        // The TeamTalk library has taken the sound for itself when it started, which stops music
        // in other apps. This lets the music go on.
        stop();
        start();
    }

    ~AppleSoundSession() override
    {
        for (id observer : m_observers)
            [[NSNotificationCenter defaultCenter] removeObserver:observer];
        giveTimeBack();
    }

    bool start() override
    {
        takeCategory();
        m_started = true;
        m_interrupted = ![[AVAudioSession sharedInstance] setActive:YES error:nil];
        if (m_interrupted)
            m_tryAgain.start();
        else
            m_tryAgain.stop();
        chooseSpeaker();
        return !m_interrupted;
    }

    void stop() override
    {
        m_started = false;
        [[AVAudioSession sharedInstance] setActive:NO
                                       withOptions:AVAudioSessionSetActiveOptionNotifyOthersOnDeactivation
                                             error:nil];
    }

    void askForTime() override
    {
        if (m_time != UIBackgroundTaskInvalid)
            return;
        m_time = [[UIApplication sharedApplication] beginBackgroundTaskWithName:@"Reconnecting"
                                                              expirationHandler:^{
            emit timeUp();
            giveTimeBack(); // or the system would close the app
        }];
    }

    void giveTimeBack() override
    {
        if (m_time == UIBackgroundTaskInvalid)
            return;
        const UIBackgroundTaskIdentifier time = m_time;
        m_time = UIBackgroundTaskInvalid;
        [[UIApplication sharedApplication] endBackgroundTask:time];
    }

    void useEarpiece(bool on) override
    {
        if (on == m_earpiece)
            return;
        m_earpiece = on;
        if (on && m_started && !m_interrupted)
            [[AVAudioSession sharedInstance] overrideOutputAudioPort:AVAudioSessionPortOverrideNone error:nil];
        chooseSpeaker();
    }

private:
    // Apple also has an option for this that lasts, DefaultToSpeaker, but its pages do not agree on
    // whether headphones are still used with it. This ends by itself when something is plugged in,
    // and is only asked for when the sound is going to the earpiece. A call, unplugged headphones
    // and a new category all change where it goes, so it is looked at again after each.
    void chooseSpeaker()
    {
        if (m_earpiece || !m_started || m_interrupted)
            return;
        AVAudioSession* const session = [AVAudioSession sharedInstance];
        for (AVAudioSessionPortDescription* port in session.currentRoute.outputs) {
            if ([port.portType isEqualToString:AVAudioSessionPortBuiltInReceiver]) {
                [session overrideOutputAudioPort:AVAudioSessionPortOverrideSpeaker error:nil];
                return;
            }
        }
    }

    void watch(NSNotificationName name, void (^then)(NSNotification*))
    {
        m_observers.append([[NSNotificationCenter defaultCenter] addObserverForName:name
                                                                             object:nil
                                                                              queue:[NSOperationQueue mainQueue]
                                                                         usingBlock:then]);
    }

    // The same as the TeamTalk library asks for, and also: other apps can be heard at the same
    // time, and closing the cover of an iPad, which turns its microphone off, does not stop the
    // channel.
    static constexpr AVAudioSessionCategoryOptions options()
    {
        return AVAudioSessionCategoryOptionAllowBluetooth | AVAudioSessionCategoryOptionMixWithOthers |
               AVAudioSessionCategoryOptionOverrideMutedMicrophoneInterruption;
    }

    void takeCategory()
    {
        AVAudioSession* const session = [AVAudioSession sharedInstance];
        if (![session.category isEqualToString:AVAudioSessionCategoryPlayAndRecord] ||
            (session.categoryOptions & options()) != options())
            [session setCategory:AVAudioSessionCategoryPlayAndRecord withOptions:options() error:nil];
    }

    void tryToContinue()
    {
        if (m_interrupted && start())
            emit canContinue();
    }

    void onInterruption(NSNotification* news)
    {
        const NSUInteger type = [news.userInfo[AVAudioSessionInterruptionTypeKey] unsignedIntegerValue];
        if (type != AVAudioSessionInterruptionTypeBegan) {
            tryToContinue();
        } else if (m_started && !m_interrupted) {
            m_interrupted = true;
            m_tryAgain.start();
            emit interrupted();
        }
    }

    void onRouteChange(NSNotification* news)
    {
        if (!m_started || m_interrupted)
            return;
        const NSUInteger reason = [news.userInfo[AVAudioSessionRouteChangeReasonKey] unsignedIntegerValue];
        if (reason == AVAudioSessionRouteChangeReasonOldDeviceUnavailable)
            emit deviceLost();
        else if (reason == AVAudioSessionRouteChangeReasonCategoryChange)
            takeCategory(); // Qt may choose another one when it plays something
        chooseSpeaker();
    }

    QList<id> m_observers;
    QTimer m_tryAgain;
    UIBackgroundTaskIdentifier m_time = UIBackgroundTaskInvalid;
    bool m_started = false;
    bool m_interrupted = false;
    bool m_earpiece = false; // the person wants it
};

} // namespace

AACSoundSession* makeAppleSoundSession(QObject* parent)
{
    return new AppleSoundSession(parent);
}

bool deviceHasEarpiece()
{
    return [UIDevice currentDevice].userInterfaceIdiom == UIUserInterfaceIdiomPhone;
}
