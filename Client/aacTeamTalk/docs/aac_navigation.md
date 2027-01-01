# AAC Navigation System Documentation
AAC‑Native Navigation Architecture for QTTeamTalk AAC Client

This document describes how people move between screens. How they move between the controls on a screen is in `aac_focus_design.md`, and the function keys are in `aac_fkeys.md`.

------------------------------------------------------------
1. OVERVIEW
------------------------------------------------------------

AAC navigation must be:
    - predictable
    - low‑cognitive‑load
    - consistent across screens
    - accessible to blind users
    - compatible with scanning and dwell
    - AAC‑idiomatic

The rules that every screen follows:
    - Back is the last control. In a channel the last one is Leave.
    - Escape does the same as Back, except in a channel.
    - No screen needs a real keyboard, a mouse or touch.
    - When something does not fit, the screen moves by a whole screenful, with Up and Down keys. On a phone on its side they are beside the controls, except on the AAC keyboard. Nothing is made smaller to fit.

------------------------------------------------------------
2. KEYS
------------------------------------------------------------

F1 — AAC Settings
F2 — Speech Settings
F3 — App Settings
F12 — Find Servers
Shift + F12 — Help

These work on every screen. `aac_fkeys.md` has the rest.

The Menu key does the same without a keyboard. It is just before the last key on the connection hub, Find Servers, the channel list, the channel and the message screen, and it is also there in Ultra‑Minimal Mode.

------------------------------------------------------------
3. MOVING ON A SCREEN
------------------------------------------------------------

`AACFocusManager` decides where the person is. Qt's focus is not used at all.

    Tab / Shift + Tab — next and previous control
    Arrow keys — within a grid or list
    Home / End — first and last item in a list, or control on the screen
    Enter / Space — choose
    Escape — back

------------------------------------------------------------
4. SCREENS
------------------------------------------------------------

`AACMainWindow` has one place for the current screen, and `showScreen` changes it.

First setup:
    How you communicate → How you use your switches, if you use them → Summary → Connection hub

Before the Summary come how you type, and which words to start with. Both are left out while the symbol grid is hidden.

After a server has let the person in once, the app starts at Find Servers instead of the connection hub.

Connecting:
    Find Servers → Connect → Channel list → Channel
    Find Servers → QR scanner → Connect
    Channel list → Channel password → Channel

Messages:
    Channel → AAC keyboard → Message screen → Channel
    Channel → Message screen, with Enter or Space on a real keyboard

Settings:
    Any screen → AAC, Speech or App Settings → back to that screen

Some screens open on top of another one, and closing them goes back to it. Examples are Menu, Help, Share Server, Switch Account, the recorder, saving a recording, and changing a slider or list.

------------------------------------------------------------
5. SCREEN TRANSITIONS
------------------------------------------------------------

Transitions:
    - go back to the control the person last used on that screen, or the first one
    - start the channel at the people list each time a channel is joined
    - keep an unfinished message
    - keep scanning and dwell as they were, but never carry a running dwell into the next screen
    - have no animations

A channel is only left on purpose, with Leave.

------------------------------------------------------------
6. SCANNING NAVIGATION
------------------------------------------------------------

`AACInputController` does the scanning, and moves the same AAC focus as every other kind of input.

Behaviour:
    - One control at a time is highlighted.
    - A switch, a sip or a puff chooses it.
    - Scanning that moves by itself goes round for ever, at the speed the person chose.
    - Step scanning moves only when a switch is used.
    - After the last key of the AAC keyboard it goes on to the controls around it.
    - The keyboard still works. Moving with it gives the new control its whole time.
    - It waits while a key is held or another program is in front.

------------------------------------------------------------
7. DWELL NAVIGATION
------------------------------------------------------------

`AACInputController` does the dwelling too, on every kind of control.

Behaviour:
    - Resting on a control moves AAC focus to it and starts the dwell.
    - The control shows how far the dwell has come, and is chosen when it completes.
    - Leaving the control for longer than a quarter of a second stops the dwell. A shorter wobble does not.
    - Moving AAC focus in another way stops it too.
    - The keyboard, the help key and Escape still work.

------------------------------------------------------------
8. SUMMARY
------------------------------------------------------------

The AAC navigation system provides:
    - the same few actions for every kind of input
    - predictable focus movement
    - a way back from every screen, without a keyboard
    - blind‑friendly behaviour
    - scanning and dwell on every screen
