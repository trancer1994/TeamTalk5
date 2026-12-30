#import <AppKit/AppKit.h>

namespace HapticBackend_macOS {

// Always false. The trackpad may only vibrate under a finger, and nothing says whether it did.
// People who use switches, dwell or eye gaze have no finger there, so they get the click and
// the dimming as well.
bool perform(int strength)
{
    @autoreleasepool {
        // A Mac has no strengths, only patterns
        const NSHapticFeedbackPattern pattern = strength == 1 ? NSHapticFeedbackPatternAlignment
            : strength == 2 ? NSHapticFeedbackPatternGeneric
                            : NSHapticFeedbackPatternLevelChange;
        [[NSHapticFeedbackManager defaultPerformer] performFeedbackPattern:pattern
                                                           performanceTime:NSHapticFeedbackPerformanceTimeNow];
        return false;
    }
}

}
