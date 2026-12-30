#import <CoreHaptics/CoreHaptics.h>
#import <UIKit/UIKit.h>

namespace HapticBackend_iOS {

// False when there is nothing to vibrate with, which is so for iPads. UIKit does not say.
bool perform(int strength)
{
    @autoreleasepool {
        static const bool canVibrate = [CHHapticEngine capabilitiesForHardware].supportsHaptics;
        if (!canVibrate)
            return false;

        // Strong is one knock too. Apple's pattern for errors would also be felt at the end of
        // holding a deep well button, where nothing has gone wrong.
        static UIImpactFeedbackGenerator* const soft =
            [[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleLight];
        static UIImpactFeedbackGenerator* const medium =
            [[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleMedium];
        static UIImpactFeedbackGenerator* const strong =
            [[UIImpactFeedbackGenerator alloc] initWithStyle:UIImpactFeedbackStyleHeavy];

        UIImpactFeedbackGenerator* const knock = strength == 1 ? soft : strength == 2 ? medium : strong;
        [knock impactOccurred];
        [knock prepare]; // so the next one is not late
        return true;
    }
}

}
