# AAC Help System Documentation
AAC‑Native Help Architecture for QTTeamTalk AAC Client

This document describes the help in the app: how people get it, where its words come from, and who says them.

------------------------------------------------------------
1. OVERVIEW
------------------------------------------------------------

There are three ways to get help:

- Shift + F12, on any screen.
- "Help with this screen" in the Menu, for people without a keyboard. `AACHelpScreen` shows the help and says it. On the channel, the message screen and Find Servers, the function keys are on a page of their own, opened with "Keyboard keys". The channel and message screens also have "Help with the AAC keyboard".
- Help Mode, a setting that says the help of each control as AAC focus reaches it.

F1 and F12 are not help keys. F1 opens AAC Settings, and F12 opens Find Servers. See `aac_fkeys.md`.

------------------------------------------------------------
2. WHAT SHIFT + F12 SAYS
------------------------------------------------------------

First what the current control does, if there is help for it, and then what the screen can do.

- What the keys of a real keyboard do comes last. It is all said in one go, never in pages.
- On the AAC keyboard it says what the current key does, and then how the keyboard works.
- In fatigue mode it is short: what the control does, or else what the screen is for.
- In Ultra‑Minimal Mode, if a screen hides something, it adds "If something is not on the screen, choose More."
- It is said at once, even over a message, because the person asked for it.
- It works while a panel is open, and leaves the panel open.

------------------------------------------------------------
3. HELP MODE
------------------------------------------------------------

As AAC focus reaches a control, its name comes first and then its help. If the control has no help of its own, the screen's short description is said. Pointing with dwell or eye gaze does the same.

- It never cuts off a message.
- Keys that write stay quiet, or nobody could write.
- In fatigue mode only the name is said.

------------------------------------------------------------
4. WHERE THE WORDS COME FROM
------------------------------------------------------------

`AACMainWindow::speakContextualHelp` puts the help together. For the control, it looks here in order:

1. contextualHelpForElement(id) of the screen, where id is the control's objectName
2. m_helpRegistry in AACMainWindow

For the screen:

1. contextualHelp(), or shortHelp() in fatigue mode
2. screenLevelHelp()
3. m_helpRegistry in AACMainWindow

Then keyboardHelp(), if the screen has it, but not in fatigue mode. `AACMainWindow::helpPageFor` makes the pages for the Menu's help from the same words.

Help Mode starts at screenLevelHelp(), because something short is needed at every control.

`AACMainWindow::initHelpRegistry` fills the registry. The keys of the AAC keyboard have their help there too.

------------------------------------------------------------
5. HOW THE KEY ARRIVES
------------------------------------------------------------

Every key press goes to the main window, and `AACFocusManager` sees it first. It takes the keys for moving, choosing and writing. The rest, such as function keys and Escape, go to `AACMainWindow::keyPressEvent`.

A screen does not get key presses, so it cannot take over a help key. `AACScreenBase::keyPressEvent` still has older handling for F1, F12 and Escape, which is never reached.

------------------------------------------------------------
6. WHO SAYS IT
------------------------------------------------------------

When a screen reader is running, it says the help and the app's own voice stays quiet. Otherwise the app says it with the person's own voice from Speech Settings (project owner, 29 December 2026).

------------------------------------------------------------
7. SCANNING AND DWELL
------------------------------------------------------------

Shift + F12 works while scanning or dwell is on. With switches, the Menu key is reached like any other key.

While scanning, a control's name comes before its help. With a screen reader, scanning that moves by itself gives only the name, because the screen reader would fall behind.

------------------------------------------------------------
8. NOTES FOR DEVELOPERS
------------------------------------------------------------

- `AACScreenBase` is the base of the AAC screens. Give each new screen contextualHelp(), and shortHelp() if that is long.
- If the help is long, put what the keys of a real keyboard do in keyboardHelp(), and only what can be chosen on the screen in contextualHelp().
- Help must only mention keys that work on that screen.
- Keep each sentence short. `AACHelpScreen` shows them one below the other, and never cuts one in two.
- Mark the words with tr(), so that they can be translated.
- If a screen can do something new, its help has to say so.
