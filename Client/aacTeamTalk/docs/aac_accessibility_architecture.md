# AAC Accessibility Architecture Documentation
Accessibility Framework for QTTeamTalk AAC Client

This document describes the parts that make the app accessible, and how they work together. `aac_focus_design.md` has the details and the decisions behind them.

------------------------------------------------------------
1. OVERVIEW
------------------------------------------------------------

The parts are:
    - AACAccessibilityManager
    - AACFocusManager
    - AACInputController
    - AACLayoutEngine
    - AACKeyButton
    - AACElementRegistry
    - AACSpeechEngine
    - AACEarconRouter and AACFeedbackEngine
    - the help system

`AACFramework.h` and `AACInputController.h` have many classes in them on purpose. Look there first, and do not split them.

------------------------------------------------------------
2. AACACCESSIBILITYMANAGER
------------------------------------------------------------

There is one, and every screen is given it. It owns the other parts, so there is only one of each.

Responsibilities:
    - keep and save the person's settings (AACModeFlags)
    - make sure that settings fit together, such as turning dwell off when scanning is turned on
    - tell every part when a setting changes
    - put things back when a change is not kept

------------------------------------------------------------
3. FOCUS MANAGEMENT
------------------------------------------------------------

AACFocusManager is the one source of truth for where the person is. Qt's focus is not used.

    - Every key press and all dictated text arrive there first.
    - The highlight, scanning, dwell, help and the screen reader all follow the same position.
    - `AACAccessibleControls` describes keys, toggles, text boxes and the message log to screen readers.

Still to do: `AACSlider` and `AACComboBox` use Qt's own descriptions, which look at Qt's focus. They need descriptions of their own.

------------------------------------------------------------
4. AACINPUTCONTROLLER
------------------------------------------------------------

There is one for the whole app. Never create another. It does:
    - scanning and step scanning
    - dwell
    - switches, whether they type keys or click a mouse button
    - sips and puffs, game controllers and joysticks

They all move AAC focus and choose through it.

------------------------------------------------------------
5. AACKEYBUTTON
------------------------------------------------------------

Every button in the app is an AACKeyButton, or is made from one, such as AACToggle and AACSymbolButton.

    - It is a plain widget that owns its press, and not a Qt button. Connect to keyActivated, never to clicked.
    - The mouse, touch, Enter, Space, scanning, switches, dwell and a screen reader all press it in the same way, and one press never counts twice.
    - It draws the highlight and how far a dwell has come.
    - Holding it can do something else, such as opening accents.
    - Keys are big on purpose. When there is too little room, change the layout and not the size of the keys.

------------------------------------------------------------
6. SPEECH ENGINE
------------------------------------------------------------

AACSpeechEngine is the only voice of the app. It uses the voice, speed and output from Speech Settings.

It says:
    - the person's own messages
    - control names, when no screen reader is running
    - help
    - notices, such as people joining
    - what is typed, if the person wants that

Rules:
    - Nothing cuts off the person's own words, except help they ask for, Stop, or a new message of theirs.
    - Notices wait and then follow in order. Of the answers to what the person did, only the newest is said.
    - When a screen reader is running, it says everything except the person's own messages, so nothing is said twice.

------------------------------------------------------------
7. EARCON SYSTEM
------------------------------------------------------------

Earcons provide non‑speech audio feedback, such as for pressing a key, choosing, errors, messages, people joining, and the microphone.

Every earcon goes through AACEarconRouter, from earcons() on AACAccessibilityManager.
There is one router. It decides which earcon plays and when, and AACFeedbackEngine makes
the sound. Less important earcons are held back for a moment, and news such as a new
message plays straight afterwards.

Earcons:
    - are at most 200 ms long
    - each have their own pattern, so nobody needs a good ear for pitch
    - are made by the app itself, without sound files
    - play where the person's speech plays

AACFeedbackEngine also does the vibration. It has three strengths: soft for moving and typing, medium for choosing and sending, and strong for errors. When nothing can vibrate, the control is dimmed for a moment instead.

------------------------------------------------------------
8. HELP SYSTEM INTEGRATION
------------------------------------------------------------

Shift + F12, "Help with this screen" in the Menu, and Help Mode. See `aac_help_system.md`.

------------------------------------------------------------
9. SCANNING
------------------------------------------------------------

Rules:
    - one control highlighted at a time
    - a switch, a sip or a puff chooses it
    - it covers every control on every screen
    - its speed is the person's choice, and nothing else changes that
    - the keyboard and help keys go on working

------------------------------------------------------------
10. DWELL
------------------------------------------------------------

Dwell:
    - starts when the pointer rests on a control
    - chooses the control when the dwell time has passed
    - survives a wobble of up to a quarter of a second
    - stops when the pointer leaves, or AAC focus moves in another way

Dwell and scanning are never on together. Eye gaze and head tracking work with dwell when their own software moves the pointer.

Planned: getting movements straight from an eye or head tracker. handleEyeTrackingMove and handleHeadTrackingMove are written, but nothing calls them.

------------------------------------------------------------
11. SUMMARY
------------------------------------------------------------

Every kind of input ends up in the same few actions, on one position, with one voice and one source of sounds. A new input device or a new screen only has to connect to these parts.
