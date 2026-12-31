# AAC F‑Key Reference Sheet
AAC‑Native Function Key Map for QTTeamTalk AAC Client

This document lists what the function keys do. `AACMainWindow` handles them all, so they are the same on every screen. The keys marked "Planned" do nothing yet.

Nobody needs a function key. Everything here can also be done with controls on the screen (project owner, 30 December 2026).

------------------------------------------------------------
1. SETTINGS, SERVERS AND HELP
------------------------------------------------------------

F1 — AAC Settings
    Always opens at the list of sections.
F2 — Speech Settings
    Always opens at the list of sections.
F3 — App Settings
F12 — Find Servers
Shift + F12 — Help
    Says what the current control does, and then what the screen can do.
    In fatigue mode it says only one of them, and keeps it short.

These work on every screen. If a screen that has to be finished first is open, such as saving a recording, the new one is there when it closes.

Without a keyboard, the Menu key opens the same places. Its "Help with this screen" also shows the help as text. Where there are many function keys, they are on a page of their own, opened with "Keyboard keys".

------------------------------------------------------------
2. AAC COMMUNICATION CLUSTER (F4–F7)
------------------------------------------------------------

F4 — Keyboard
F5 — Symbol Grid
F6 — Speak Message
F7 — Clear Message

These work in a channel, on the message screen and on the AAC keyboard.

While the AAC keyboard is writing in another box, such as a server address, F6 says what is in it and F7 clears it. A password is only said if "Say password keys" is on.

The symbol grid is hidden for now (project owner, 29 December 2026), so F5 does not open it. See `symbolGridShown()` in `AACSetupConfig.h`.

F5 has another job on three screens:

- Connect: reconnects to the last server that let the person in.
- Channel list: refreshes the list.
- QR scanner: starts the camera again.

------------------------------------------------------------
3. AAC VOICE / TRANSMISSION CLUSTER (F8–F11)
------------------------------------------------------------

F8 — Microphone on or off
    Works in every transmit mode while in a channel, also while writing.
    Outside a channel, the app says that the person is not in one.

Planned: F9 — Mute / Unmute Self
Planned: F10 — Silence Output
Planned: F11 — Clear Text Buffer

------------------------------------------------------------
4. SHIFT AND A FUNCTION KEY
------------------------------------------------------------

In a channel, these say something and change nothing:

Shift + F3 — Who is here
Shift + F4 — Who is speaking
Shift + F6 — How many messages have not been read
Shift + F10 — Whether the microphone is on
Shift + F11 — Which channel this is

Shift + F9 opens Switch Account, in a channel and in the channel list.

------------------------------------------------------------
5. OTHER KEYS
------------------------------------------------------------

Tab / Shift + Tab
    Next and previous control.

Arrow Keys
    Move within a grid or list. In a slider they change the value, and in a text box they move the cursor.

Home / End
    First and last item in a list, or first and last control on the screen.

Control + Home / Control + End
    First and last control on the screen, even from inside a list.

Control + Tab / Control + Shift + Tab
    The next and previous way of connecting, on the Connect screen.

Enter / Space
    Choose.

Escape
    The same as Back. In a channel it only closes an open panel, because a channel is only left on purpose.

`aac_focus_design.md` has all the details.

------------------------------------------------------------
6. SCANNING & DWELL
------------------------------------------------------------

Function keys, Escape and the arrow keys go on working while scanning or dwell is on, so nobody is trapped.

A person's own switches come first. If a switch box types keys, the app learns which ones they are, and while scanning is on those keys are switches. F1 to F12 and Escape can never be learned as switches.

------------------------------------------------------------
7. SUMMARY TABLE
------------------------------------------------------------

Key        Action                        Where
------------------------------------------------------------
F1         AAC Settings                  Everywhere
F2         Speech Settings               Everywhere
F3         App Settings                  Everywhere
F4         Keyboard                      Channel and messages
F5         Symbol Grid (hidden)          Channel and messages
F5         Reconnect                     Connect screen
F5         Refresh                       Channel list
F5         Start the camera again        QR scanner
F6         Speak Message                 Channel and messages
F7         Clear Message                 Channel and messages
F8         Microphone on or off          In a channel
F9         Mute / Unmute                 Planned
F10        Silence Output                Planned
F11        Clear Buffer                  Planned
F12        Find Servers                  Everywhere
Shift+F3   Who is here                   Channel
Shift+F4   Who is speaking               Channel
Shift+F6   Unread messages               Channel
Shift+F9   Switch Account                Channel and channel list
Shift+F10  Is the microphone on?         Channel
Shift+F11  Which channel is this?        Channel
Shift+F12  Help                          Everywhere
Escape     Back                          Everywhere but the channel

------------------------------------------------------------
8. NOTES FOR DEVELOPERS
------------------------------------------------------------

- `AACMainWindow::keyPressEvent` handles every key here. Put new shortcuts there, and not in a screen.
- `AACScreenBase::keyPressEvent` and `InChannelScreen::keyPressEvent` still have older function keys. Key presses go to the main window, so those are never reached.
- `InChannelScreen::speakStatus` has the words for the Shift keys.
- Anything new on a function key also needs a control on the screen.

------------------------------------------------------------
9. COMPARISON WITH COMMERCIAL AAC SYSTEMS
------------------------------------------------------------

The groups of keys were planned to follow the groups of functions in commercial AAC systems. This has not been checked against the systems themselves:

- Proloquo: Speak, Clear, Keyboard, Grid
- TD Snap: Speak, Clear, Page, Keyboard
- Grid 3: Speak, Clear, Keyboard, Grid
- PRC Accent: Menu, Voice, Settings
- Jabbla Mind Express: Speak, Clear, Settings
