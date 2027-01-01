# AAC Focus Design

Status (31 December 2026): this is in the app, except where it says "planned" or "still to do". The app compiles on Windows. The last tests ran on 29 December 2026, and what was built since then has only been compiled, and measured on many display sizes. It has never been built for other systems.

`aac_navigation.md` describes how people move between screens, and `aac_fkeys.md` has the function keys.

## Where decisions come from

The source of truth is the project conversation "Today's Development Plan Summary", together with what the project owner has said and decided since (project owner, 25 December 2026).

- If two decisions disagree, the project owner's newest one wins.
- A Copilot suggestion counts only if the project owner accepted it.
- The code shows what has been built so far, not what was decided.

## 1. The main rule

All code is AAC-native and AAC-idiomatic, not Qt-native or Qt-idiomatic (project owner, 25 December 2026). Some layouts and structures differ from normal Qt code on purpose.

AAC focus replaces Qt focus completely.

- AAC focus alone decides where the person is.
- Qt focus is not used, not even as a copy. No control ever has it, and Qt's own Tab order stays off.
- The app tells screen readers directly which control has AAC focus.
- Key presses and dictated text arrive at the window. The window passes them to AAC focus, which passes them to the right control.
- If anything gives a control Qt focus, AAC focus takes it away again.
- The app does not use `QLineEdit`. Text is typed into our own `AACTextField`.

Qt is still used to draw the controls, arrange them on screen and connect the parts of the app.

This is "Way 2" from the test on 25 December 2026. The project owner reported that it worked with NVDA.

## 2. Who it is for

The same screens must work for everyone, with no separate "blind mode":

- blind AAC users
- blind non-AAC users
- sighted AAC users and sighted non-AAC users
- people who use a keyboard, touch, a mouse, switches, sip and puff, dwell or eye gaze
- AAC users we don't support yet

New input devices should only need to be connected to AAC focus. They should not need changes to every screen.

## 3. What exists now

- `AACFocusManager` holds the one position, for every screen and every kind of input.
- `AACInputController` has the actions: next, previous, up, down, activate, cancel, jump to group, and emergency. There is one, in `AACAccessibilityManager`, and it moves the position in `AACFocusManager`.
- The keyboard screen also passes its layout to the controller, which scans it key by key. Every other control is reached with "next".
- "Next" goes through every control on the screen, from row to row.
- `AACKeyButton`, `AACSymbolButton` and `AACToggle` share one way of being pressed.
- `AACTextField` draws its own text and turns off Qt's text input support. `AACFocusManager` hands it key presses and dictated text instead.

## 4. The parts

### AACFocusManager

There is one for the whole app. It holds:

- the current screen
- the controls on that screen, in order, and in rows where the screen has rows
- the current control
- the last control used on each screen, so going back returns to the same place

No code calls Qt's `setFocus`.

AAC focus is global. Qt focus was turned off for every screen in August 2026, and `AACFocusManager` replaces it for every screen. `AACAccessibilityManager` owns it, because every screen is already given that object. No screen keeps a focus of its own.

AAC focus is always on, for everyone. Scanning and dwell are not: they are only for people who turn them on, and when they are on, they move the same AAC focus.

### Screen reader descriptions

Qt keeps its own descriptions of buttons and text boxes private, and they report Qt focus. We need our own for each kind of control. `AACAccessibleControls` has them for:

- buttons and symbol buttons, also in lists of people, channels and messages
- toggles, which turn on and off
- sliders and drop-down lists
- text boxes
- the message log

A screen reader can also choose a slider or drop-down list, which opens `AACChangeValueScreen`, and make a slider go up or down.

Each one gives the control's name, type, state, and whether it has AAC focus. A control without one could be silent or give the wrong information, so no new kind of control is finished until it has one.

This does not decide who speaks. See section 10.

### AACInputController

It has scanning, dwell, timing, profiles and motor plans. It asks `AACFocusManager` to move, instead of keeping a separate position of its own. Two positions could disagree. For the same reason, the whole app shares one controller.

### Screens

Each screen gives `AACFocusManager` its controls in order. It gives them again when they change, such as when a channel list is refreshed. `AACScreenBase` keeps blocking Qt's own Tab movement. It is the one base for every screen, and also handles dwell on a screen's controls, visual pulses, and telling the controller and layout which screen is open.

## 5. Actions

Every input becomes one of these:

- **Next** and **Previous**: move through every control on the screen, crossing from row to row.
- **Up, Down, Left and Right**: move within a grid or list.
- **First** and **Last**: move to either end.
- **Choose**: press the current control.
- **Cancel**: stop scanning, close a panel, or go back.
- **Emergency**: jump to the most urgent item of the AAC keyboard. An emergency stop is separate, and stops dwell, scanning and speech.

## 6. Keyboard

- **Tab** and **Shift+Tab**: next and previous.
- **Arrow keys**: move within a grid or list. In a slider they change the value. In a text box they move the cursor. In a text box with one line, Up and Down leave it.
- **Home** and **End**: in a list, the first and last item in that list. Anywhere else, the first and last control on the screen. In a text box they move the cursor.
- **Control+Home** and **Control+End**: the first and last control on the screen, even from inside a list. Not in a text box.
- **Up** and **Down** stop at each end of a list. Tab leaves it.
- A list is any container with the property `aacList` set to true.
- **Enter** and **Space**: choose. In a text box, Space types a space. Enter in the message box sends, and Shift+Enter adds a line. In a box for notes, Enter adds a line. In a box with one line, Enter does what the screen is for, such as joining after a password.
- **Escape**: cancel.

Keys that AAC focus doesn't use are passed on, so the function keys, Windows shortcuts and screen reader commands keep working.

The keyboard also works while scanning or dwell is on, and so do Escape and the help key. Moving with it stops a dwell that is running, and gives scanning its whole time on the new control. Only keys that have been learned as switches do something else while scanning is on.

## 7. Controls

### Buttons

`AACKeyButton` has one "choose" path, and `AACSymbolButton` and `AACToggle` use it too. Mouse, touch, Enter, Space, scanning, switches and a screen reader's press command all go through it. Long press, deep well and the fatigue guard are kept. One press never counts twice. Dwell uses it too, through `startDwellOn` in the shared `AACInputController`. Sip and puff cancel does the same as Escape.

Holding Enter or Space is the same as holding the mouse button. Switches and dwell can only press, not hold, so the Accents key opens the other versions of a letter for them.

Long presses, from the project conversation:

- **Letters and punctuation:** holding a key opens its other versions, such as á and à for "a" (24 April 2026). The popup opens above the key, and AAC focus moves into it. Choosing one types it and returns to the key. Escape closes it.
- **The Accents key** does the same without holding (project owner, 30 December 2026). Choose Accents, then the key. It works for one key and then turns itself off, and choosing it again turns it off too. A key with no other versions is written as usual, and the app says there are none.
  - It takes the place of the second Shift key, and is also on the numbers page. The symbols page has none, because no symbol there has other versions.
  - The popup goes onto as many lines as it needs, stays inside the window, and has Back last. Its keys are 64 pixels, with letters 28 pixels high, or 34 with Large targets, because é and ě look alike. Dwell works in it whenever dwell is on.
  - The app says "Accents for e", and then each choice as AAC focus reaches it, such as "e acute". In a password box it says neither letter, unless "Say password keys" is on.
- **Backspace:** one press deletes once, and holding keeps deleting until it is let go.

Languages (project owner, 31 December 2026): every language has its own alphabet on the AAC keyboard, built on the accent table in `AACKeyboardScreen`.

- "Keyboard language" is in AAC settings, under Writing. It starts as "Same as this computer". Presets and Reset leave it alone. It has nothing to do with the language of the app's own words.
- `AACKeyboardLanguages` has the letters of 38 languages, where each language's own keyboards have them, and its own accents, which come before the rest of the table. Speakers of each language still have to check the letter orders and the spoken names.
- Greek, Russian, Ukrainian, Bulgarian, Arabic, Persian and Hebrew have a key beside Letters for English letters and back. Server addresses, links and join codes always open on English letters.
- On a narrow display the letters are shared evenly between the lines, in the same order, when that saves a screenful. Alphabets without capitals have no Shift key.
- Text that starts with an Arabic, Persian or Hebrew letter starts on the right of its box, and Left and Right go the way they say. The letter keys are not mirrored.
- Question marks, commas, capitals and the end of a sentence follow the language. The English suggestions stop in other languages, and learned words stay.
- If the chosen voice does not speak the language, the app says so once the language is chosen, and letters are said by their English names. Otherwise the voice says the letters itself.
- Lists of more than eight choices have two or four beside each other where their words fit.
- **Recorded conversations:** press for details, hold to replay the audio, double press to export (July 2026). A single press waits a moment, in case a second one follows.
- **Deep well buttons**, such as Clear, Delete word and Leave: a safety lock for actions that would be bad to trigger by accident. Their hold time is 650 milliseconds instead of 500 (11 May 2026). A normal press still activates them, as the May code did. The lock is only the stronger look and feedback so far.

On a button with no long press action, a long hold does the normal action, so people who press slowly are not shut out (25 December 2026).

### Toggles

A toggle keeps the same name whether it is on or off, such as "Microphone" (project owner, 26 December 2026). AACFocus says the name and then "on" or "off". A toggle that can be refused, or that can change by itself, only asks (`setAsksFirst`). It turns on once that has really happened.

`AACToggle` must give screen readers its own on or off state. If a setting needs confirming first, it must not be announced as on until the person has confirmed.

How a setting is confirmed, from the project conversation (5 July 2026):

- **Normal:** changes straight away.
- **Dangerous:** confirmed by holding it (deep well), by dwell or by scanning, whichever the person uses.
- **Very dangerous:** asks "are you sure?" in `AACDangerDialog`.

Built: holding works with the mouse, touch, Enter and Space, and dwell confirms. A normal press on a dangerous or very dangerous setting asks for the "are you sure?" question (`dialogRequested`). Nothing shows that question yet, so for now the app says "Not changed" and why.

No setting is marked as dangerous, and the app asks no "are you sure?" questions. Putting things back is used instead (project owner, 30 December 2026). The code for the questions stays. They would mean more presses each time for people with switches, dwell or sip and puff.

### Undo and putting back

- **Undo** on the AAC keyboard is on the page with Clear, Delete word and Clear sentence, right after Clear, where it takes the least room (project owner, 30 December 2026). When it saves a screenful or makes the keys taller, the words on that page are on fewer lines, each with the room it needs, instead of being in equal columns. None is narrower than its full size. It does the same as Control+Z in the box being written in, and says what is different. In a password box there is nothing to undo.
- Undo never goes back past the last message sent, or past changing who the message is for, so nothing is sent twice or to somebody else by mistake.
- **Put it back** is only there after something was deleted or reset, and goes when the person leaves the screen: removed servers, a deleted message in the history, all bookmarks and the jump history ("Put them back"), and Reset in AAC settings and in Speech settings. Only the last deleted message can be put back. A second Reset straight after the first keeps what was there before the first.
- The jump history, bookmarks and timeline are all an `AACEventKeysScreen`. On a wide, short display where the keys do not all fit, two go beside each other. The jump history lists each place once, the newest first. The timeline stays in the order things happened.
- People never see or hear a code name such as "need_help". `AACPredictionEngine::meaningInWords` has the words for the timeline, the message history and the symbols on the AAC keyboard.
- If Reset would take away dwell or scanning, "Keep this setting?" comes first. If the person keeps it, "Put it back" is there too.

### Sliders and drop-down lists

They join the same order as buttons. Choosing one opens `AACChangeValueScreen`, because somebody with one or two switches has no "previous". A slider gets More, Less and Back. A drop-down list gets a key for each choice, starting on the one chosen now. The arrow keys, mouse and touch still change them where they are (project owner, 29 December 2026).

### Text boxes

Every text box is an `AACTextField`. It never takes focus for itself. AAC focus moves to it like any other control.

`AACTextField` has to do these jobs itself:

- take typed text from the keyboard, the AAC keyboard, symbols and predictions
- move the cursor by letter and by word, select, copy, cut, paste and undo
- accept dictation, on-screen keyboards and languages that build letters from several keys
- tell screen readers its name, its text, the cursor position and each change
- hide passwords on screen, and never pass them to a screen reader or speak them, unless the person asks to hear what they type (see "Hearing a password")

Every `QLineEdit` and `QTextEdit` has been replaced:

- `AACTextBar`: the message

- `ConnectScreen`: server address, port, username, password, join code and TeamTalk link
- `ChannelPasswordScreen`: password
- `NicknameScreen`: nickname. This screen is not in the app yet.
- `AppSettingsScreen`: nickname
- `AACConversationRecorderViewer`: search
- `AACSaveScreen`: the name of the recording
- `AACSpeechSettingsScreen`: pronunciations, and notes with several lines

How it works:

- Every way of writing calls the same few editing functions, so each change is announced once and can be undone.
- Text the app fills in itself, such as a saved name, is not announced and does not count as an edit.
- A password is shown as dots, and dots are all a screen reader or on-screen keyboard gets. It cannot be copied, and undo keeps no old copies.
- **Hearing a password** (project owner, 30 December 2026): "Say password keys" (`AACPasswordToggle`) is before the password box on `ConnectScreen` and `ChannelPasswordScreen`, for people who can't see the keys and have no screen reader.
  - It is never saved, and is off again when they finish, leave the box after typing, go to another screen, or another program comes to the front. Turning it on warns that people near may hear.
  - While it is on, each key is said as it is reached. Typing says "s, 5 characters", deleting says "s deleted, 4 characters", and moving the cursor says the character there. "Read back", in place of "New line" on the keyboard, reads the whole password one character at a time. F6 does the same.
  - While it is off, only the length is said, such as "Deleted, 4 characters".
  - A password the app filled in is never said, not even by deleting it. Nor is one that has been used to log in.
  - It is only said on the person's own device. The microphone is paused meanwhile, and comes back by itself.
- Letters, emoji and accents are never cut in half.
- When the cursor is moved from the AAC keyboard, the app says the letter or word it reached.
- The Grid page of the AAC keyboard has buttons that edit the message: Left, Right, Word Left, Word Right, Clear, Delete word and Clear sentence. They never type their own names. Clear sentence deletes only the sentence the cursor is in and leaves the rest of the message alone (project owner, 25 December 2026). A sentence ends at a full stop, question mark or exclamation mark followed by a space, or at a new line.

### The AAC keyboard

The symbol grid, the setup questions about it and its settings are hidden until the app can get pictures from a symbol library (project owner, 29 December 2026). All the code is kept, and changing `symbolGridShown()` in `AACSetupConfig.h` brings it back. The quick symbols on the AAC keyboard are ordinary emoji, so they stay.

Messages are written with the AAC keyboard or symbol grid. It opens straight away when someone chooses to write a message, either to the channel or privately to one person. With Enter or Space on a real keyboard, the message screen opens instead. Joining a channel opens neither.

Why: opening it on joining dated from June 2026. By then the design already covered blind AAC users and people who use switches, eye gaze, dwell or a keyboard, but nobody had considered people who join to listen or to talk with their own voice. Opening it when someone chooses to write suits all of them, and blind AAC users still don't need to press F4 or F5 first.

Names, passwords, server addresses and other settings are different. They use the person's normal keyboard, and the AAC keyboard does not open for them (project owner, 11 June 2026). There is one exception: choosing such a box with a switch, dwell, or sip and puff opens it (project owner, 30 December 2026). See section 15.

How it works:

1. On the channel screen, the person chooses the channel message box, or chooses to send a private message to someone.
2. The AAC keyboard opens straight away, and the app says who the message is for.
3. Sending or cancelling returns to the channel screen, to the control they came from.

After sending, the app says who the message went to: "Sent to Anna, private" or "Sent to the channel" (the project owner asked for what AAC users would want, 25 December 2026). The name comes early and it is short.

The chosen person must stay attached to the message until it is sent. An unfinished message is kept for that person, and is there the next time somebody writes to them. If the person has gone, the message is not sent to anybody. A private message must never go to the channel by mistake.

- The app draws the AAC keyboard itself, so it works the same way on every operating system.
- Real keyboards, and the on-screen keyboards that come with Windows, Android and iOS, do differ. The app should use the letter it receives, not guess it from the key's position.
- **Enter** sends the message once and clears the box. **New line**, a separate key, adds a line break. An empty message is not sent, and the app says it is empty.
- The box is cleared once the message has been handed over for sending. If it could not be handed over, the app says so and the message stays.
- **A message has no length limit.** The app never cuts one, never warns about length and never asks the person to split one.
- When the app and the server both use this fork's TeamTalk library, a message travels in one piece, whatever its length. Other servers and other TeamTalk apps only take short pieces, so for them the library sends hidden parts and joins them again on arrival. The person sees one message either way.
- If the server refuses a message, or the connection is lost before it answers, the message goes back in the box if the box is empty and still for the same person. Otherwise it is kept until the next time somebody writes to that person or channel. It never comes back into a message to somebody else.
- Pressing Space twice after a word puts in a full stop and a space. A third press adds an ordinary space (July 2026). It works the same from the Space button and a real keyboard.
- Typing on a real keyboard should go into the same message. Choosing the message box or a person with Enter or Space on a real keyboard opens the message screen, with AAC focus in its text box. Switches, dwell, sip and puff, touch and the mouse open the AAC keyboard, and so does Enter while somebody is scanning. Some switch boxes type Tab and Enter, and the app cannot tell them from a real keyboard. "Always open the AAC keyboard" in AAC settings, off by default, opens it with Enter and Space too, and presets and Reset keep it. On the AAC keyboard screen, typed letters, editing keys and dictation go into the message, or into the box being written. Just after typing, Space types a space and Enter sends. After Tab or an arrow key, both press the key the person is on. Control+Left and Control+Right go through the message by word (project owner, 30 December 2026).
- When the AAC keyboard is open, a phone or tablet's own keyboard should not open on top of it.
- English letters are in the QWERTY order. Other languages have their own, see "Languages" above.
- The keyboard opens on its letters. If it needs more than one screenful, AAC focus goes to the first letter, or else to the first control. The person is told that the keyboard is open.

### The channel screen

The order is:

1. **People list.** Up and Down go from person to person, and End goes to the last person. Right or Tab reaches the volume buttons beside each person. Choosing a person opens the AAC keyboard for a private message to them.
2. **Message box.** Says who the message is for. Choosing it opens the AAC keyboard, or the message screen with a real keyboard.
3. **"Send to" button.** Another way to pick the channel or a person.
4. **Message log.**
5. **Microphone toggle.** Turns the microphone on or off in every transmit mode, the same as F8, for people who don't use a keyboard (project owner, 25 and 26 December 2026).
6. **Volume buttons, History, Recording toggle, Switch account, Share server, Menu, Leave.** In Ultra-Minimal Mode, More is just before Menu. Leave is always last. Turning Recording on records everybody in the channel. Turning it off stops and opens the save screen, and closing that comes back to the channel. If a recording ends by itself, no screen opens, and it waits in the recorder. The Recorder button, which opens the recorder, is on the screen where messages are written (project owner, 26 December 2026).

The channel screen fits every display by moving a screenful at a time, like the settings and recorder screens. Up and Down keys appear only when something does not fit, and AAC focus brings its own control into view. They are below the controls. On a phone on its side they are beside them instead, Up above Down, on every screen except the AAC keyboard, because height is short there: on the right, on the left in languages read from right to left, and always on the side of the hand that One-hand mode is set to. Tab and scanning go through everything in the same order (project owner, 31 December 2026). Keys in a row of the Recorder, the save screen, the first run screen and the connect screen stay beside each other when each has at least 200 pixels, with long words on two lines, or when their words fit on one line. The message box and Send to stay beside each other when each has 200 pixels, unless a long message would not be seen whole there. Then it has the whole row (project owner, 1 January 2027). Every key is at least 60 pixels high, and none is made smaller to fit. In a narrow row, keys go below each other. Quieter and Louder, and Switch account and Share server, stay beside each other whenever their longest words fit. On a phone on its side, where "Set as normal" would need two lines, Microphone and Quieter are in one row and Louder and Set as normal in the next, so all four are on one screenful (project owner, 31 December 2026). The gaps between people let two of them fit on each screenful of a sideways phone. On displays narrower than 360 pixels, the rows of the channel are at most 12 pixels apart. In high contrast, where a person needs three rows, the gaps in the list are smaller too, and people stay a little further apart than the keys of one person. No key gets smaller (project owner, 31 December 2026). The − and + keys of a person keep their size, although the list would be shorter with smaller ones (project owner, 31 December 2026). When everything fits, the message log gets the spare room (project owner, 26 December 2026).

Speech Settings opens as a list of sections, like AAC Settings: Voice and output, Speed, pitch and volume, Typing, Pronunciation, Quick phrases, About your voice, Earlier voices, and Save and reset. F2, the Menu and AAC Settings always open the list. Back and Escape go from a section to the list, on the key that opened it, and from the list out of the settings. A section that does not fit moves by screenfuls, and Back is always last. In Speed, pitch and volume, the names are beside the sliders where a slider still gets 320 pixels, and Preview, Preview slow and Preview fast are beside each other where they fit. "Say voice details", first in About your voice, says what is only shown there (project owner, 31 December 2026). Its pronunciation table is made of pairs of `AACTextField`: a word, and how it should sound. There is always an empty pair at the end, so it never runs out. The words are saved with the person's speech profile. Reset clears them (project owner, 29 December 2026).

Speech Settings decides the voice of everything the app says: voice, rate, pitch, volume and pronunciations count at once, and again after a restart (project owner, 27 December 2026).

- Rate goes from half as fast to three and a half times as fast. Small steps are the same size in both directions, and they grow towards the fast end for people who listen very fast (project owner, 27 December 2026). `aacSpeechSpeed` is the scale. Both kinds of Windows voices are measured. Older SAPI voices can go at most three times as fast.
- Rate and pitch go from -1 to 1, and 0 is the voice's own. Fatigue mode and the other softer modes take a little away from them, so they also work for a slow or low voice.
- The voice starts at full volume, and full volume is normal for presets, reset and importing too. Only the two presets that are meant to be soft, "Calm / soft" and "Fatigue: Low effort", have less (project owner, 27 December 2026).
- Pronunciations change only what is heard, here and in the channel. Messages, the log and the transcript keep the words as they were written. Whole words only, and a letter being typed stays a letter.
- The voice is who somebody is. Presets, importing, "Recheck voices" and starting the app never swap it for another one, except a regional preset when their voice is from somewhere else. A locked voice always stays.
- The app has one voice, in `AACSpeechEngine`. Previews use it too, and wait for a message to finish.
- Speech is played on the device the person chooses under "Speech output", never on one fixed device (project owner, 27 December 2026). Earcons follow the same choice (project owner, 29 December 2026). It starts as "Same as the computer". The choice also counts for speech that is being said.
- While the chosen device is not connected, or another program keeps it for itself, speech plays where the computer plays sound, because in another place is better than not at all. It goes back when the device does. The list says that it is not connected.
- The choice belongs to this device, so exporting leaves it out.
- Changes are saved within a quarter of a second, not when the app closes, so nobody loses their voice when a battery runs out.
- If the chosen voice is not on the device, the computer's own is used, and the choice is remembered.

- People using switches, dwell or eye gaze go through the people list with next, choose and cancel, so nobody needs arrow keys.
- Volume buttons always say whose volume they change.
- "Quieter" and "Louder" change how loudly the person hears the channel. "Set as normal" keeps that level, and the app starts at it. A user's own "Normal" button brings them back to the same level as everybody else, so there are no sudden jumps in loudness.
- When someone joins a channel, the app says the channel name and who is there. In a busy channel it gives the number and the first five names. If the microphone is already on, it ends with "Transmit on". Focus starts on the people list, once the server has said who was already there.
- When people join or leave, focus does not move. If the person in focus leaves, focus goes to the next person.
- After a channel message is sent, focus goes back to the message box.
- After a private message is sent, focus goes back to where the person started it.

Where this comes from: in May 2026 the plan already put who is here first. Choosing a person to message them was the project owner's idea on 4 May. Putting the message box before "Send to" is new, and saves switch users a step.

### Finding a server, and connecting

These are two screens, with no dialogs (project owner, 10 June 2026). Each shows only what is in use, so there is less to look at, listen to and scan. Back is always last.

`AACServerDiscoveryScreen` is the home of every way of finding a server.

- **The ways**: Reconnect when there is a server to go back to, network, public and recent servers, join code, QR code, TeamTalk link and Connect manually.
- **Lists**: network, public and recent servers are listed on this screen. Each server is a big key, and arrows, Home and End stay in the list. The app says how many were found. A new list keeps the person on their server. Back goes to the ways of finding a server.
- **The network search**: a TeamTalk server says its name as soon as something connects, so `AACServerDiscovery` tries port 10333 on every address near this one, with and without encryption, and sends nothing. It only looks when somebody asks, and only at private addresses. Servers on other ports, or in another part of a big network, are not found (project owner, 30 December 2026).
- If a list does not arrive within 20 seconds, the app says so. Look again tries once more.

`ConnectScreen` is where people connect.

- **A chosen server**: the address and port are read-only. Username and password stay hidden until they are needed or asked for. The saved password is only filled in for the server it was saved for. Back returns to that server in the list.
- **Connect manually**: address, port, username and password.
- **Join code**: Find server looks it up and shows the server, ready to connect.
- **TeamTalk link**: `tt://address?...`, as the other TeamTalk apps make them, or `teamtalk://join?...`, typed or pasted. "Open link" shows the server and the login, as for a link from another program, and nothing connects until Connect.
- **Links from other programs**: `AACLinkReceiver` gets `tt://` links that are opened in a web browser or an email. If the app is open already, that window gets them. The link goes straight to `ConnectScreen`, with AACFocus on Connect, and nobody is connected until they choose it. In a channel they stay in it until then, the screen says that connecting leaves it, and Back goes back to where they were. During setup, or while a screen is on top, such as for saving a recording, the link waits. On Windows the app adds itself to the ones that can open these links, for that person only, and never replaces the one they use (project owner, 30 December 2026).
- **Sharing a server**: links are this interface's equivalent of `.tt` files. "Share server" in the channel, just before Leave, and "Share a server" in the lists open `AACShareServerScreen`, which copies a `tt://` link that every TeamTalk app can open. "Include my login" is off each time it opens, and says that anyone with the link can use the account. The link is never shown or said, and a channel password is never in it. The screen says when a channel needs a password, when the server is on their own network, and when it has its own certificate, because a link may then not be enough (project owner, 30 December 2026).
- **`.tt` files**: old ones still open, in the same way as a link, but the app never makes one. The certificates and the channel in the file are used. Its nickname and sound settings are not. With more than one server in it, they are listed to choose from. A file that cannot be used says why, and the person stays where they are. On Windows the app adds itself to the ones that can open these files, and never replaces the one they use (project owner, 30 December 2026).
- **Which login**: when a server does not come with a username, such as from the network, a public list or a link, `ConnectScreen` looks for the logins saved for that address and port. With more than one, it fills in none and asks "Choose a login". With one, it fills it in and says which. "Use no username" is always there too. If they are on that server already, the login they are using comes first, as "Stay as". Nothing connects until Connect (project owner, 30 December 2026).
- **Switch account**: in the channel, before "Share server", and in the channel list. Shift+F9 opens it from both. `AACSwitchAccountScreen` has the other logins saved for the server. Choosing one switches straight away and goes back to the channel, with the microphone off. A login that is refused takes them back to the one they had. Recording has to be off first (project owner, 30 December 2026).
- **Channels in links and codes**: a link, QR code or join code can name a channel. `ConnectScreen` shows it, and `StateMachine` joins it once they are connected. If they are on that server already, only the channel changes. A channel that is gone, or a wrong password, is said, and the channel list opens, or the channel they are still in. A channel is never made. Its password is used once, and never saved, shown or said. A nickname in a link is not used, so nobody can rename them.

- **QR code**: `QRScannerScreen` reads codes by itself while it is open, and `AACCodeCamera` has the camera. The app says when the camera is on, when a code is too small or not still, when the picture is dark, and when there is no camera. A `tt://` or `teamtalk://join` code opens `ConnectScreen` with everything that was in it, and the person chooses Connect. Only text that looks like a join code is looked up on the TeamTalk website. Any other code is refused, and the app goes on looking. The camera stops when the screen closes, and no picture is kept. Scan again and F5 start the camera again. Other camera is only there when there is more than one (project owner, 30 December 2026).

Reconnect, and F5 on `ConnectScreen`, always go to the last server that let them in, and say which one it is.

Control+Tab and Control+Shift+Tab on `ConnectScreen` go through its ways of connecting: manual, server details when there is a server, join code and TeamTalk link. The app says which one it is, and what was typed is kept.

Escape does the same as Back on these screens, and on AAC Settings, Speech Settings, App Settings, the QR scanner, the channel list and the channel password. The main window gets every key press, and asks the screen with `goBack()`. In a channel Escape only closes a panel, so nobody leaves by accident. Holding it goes back once.

The channel list and channel password screens have big keys too, and move by screenfuls when something does not fit. Refresh comes before Back, which is last. F5 refreshes the channel list.

Presets and Reset (project owner, 30 December 2026):

- A preset only changes how someone presses keys and how much is on the screen: large targets, dwell, scanning, step scanning, ultra-minimal mode, the predictive strip and the two core symbol settings. Vibration, tired mode, Help Mode, one-hand layout, spoken messages and everything else stay. Only "Reset to defaults" puts those back, and it still keeps what is listed elsewhere here. There is no "Recommended", because it did the same as Reset.
- The Switch preset keeps step scanning for people who use it.
- Turning off dwell or scanning, with a preset, with Reset or by itself, opens "Keep this setting?" (`AACKeepSettingScreen::losesAccess`), because the person may have no other way to press a key. They keep it by pressing "Keep it" the new way. Here a sip or a puff only does what it always does. Without an answer the old settings come back, and nothing is saved before (`tryModes`). Changing between scanning and step scanning does not ask.
- Scanning that moves by itself does not give more time to answer, or the question would never end.
- A preset says that it is on, once, and shows it in the title bar. Its description says what it changes, for Shift+F12 too.
- `AACProfile` is for symbol grids and vocabulary, so it is not offered while the grid is hidden.

AAC Settings opens as a list of sections, and each key opens its own settings: Seeing and touch, Dwell and scanning, Sip and puff, Sounds and vibration, Writing (the keyboard and word suggestions), Communication, Test area, and Presets and Reset. Speech settings opens its own screen. Seeing and touch comes first, for people who need Large targets or high contrast to read the rest. Back and Escape go from a section to the list, on the key it was opened with, and from the list out of settings. F1 always starts at the list. Every control is at least 60 pixels high, even without Large targets. In high contrast the keys are as big as the stylesheet makes them, with 8 pixels between them, as without it. On a display that is wider than it is high, settings are in two columns if big words leave room, with Up, Down and Back at the side. Up and Down are only there when a section does not fit, and Back is last (project owner, 30 December 2026).

Settings can be opened from anywhere with F1, F2 and F3. Back and Escape return to the screen they were opened from, such as the channel, and one settings screen opened from another returns to that one.

The QR scanner's keys are 140 pixels high too. F5 on it starts the camera again. Back from it goes to the screen that opened it.

`ConnectionHubScreen` is only for the first run, which lasts until a server has let the person in (project owner, 29 December 2026). After that the app starts on `AACServerDiscoveryScreen` instead. Back from there goes to the channel they are in, or else to the setup summary, as it does from the hub. The hub does not replace either of these. Choosing a list there opens it straight away on `AACServerDiscoveryScreen`, and Back returns to the hub. Reconnect, Connect manually and join code go straight to `ConnectScreen`, and Back from there returns to the hub too. Its keys are 140 pixels high, two beside each other where there is room.

### Labels

Plain labels stay out of the order. Important information, such as who is speaking, must also be reachable by a shortcut or in a control.

### Message log

It is one stop in the order. Up, Down, Home and End move through the messages. Choosing it goes to the message before, so switches, dwell and eye gaze can read them too. A new message does not move somebody who is reading. It is a quick view of the last 20 messages. Message history is separate, and has all of them (project owner, 27 July 2026).

## 8. When focus moves by itself

- **A screen opens:** focus goes to the last control used there, or the first one.
- **A panel opens:** focus moves into it and stays there until it closes. It then returns to where it was.
- **The current control disappears or is turned off:** focus moves to the nearest one.
- **A list is refreshed:** focus stays on the same person, channel or message, if they are still there.
- **A new message arrives:** focus does not move.
- **The person returns to the window:** focus is where they left it.

## 9. Scanning, dwell and eye gaze

- The scanning highlight is AAC focus, so there is only ever one position.
- During automatic scanning, the app tells screen readers each time the highlight moves. This should let a screen reader or braille display follow it.
- "Scanning speed" goes from 3 seconds on each control to less than half a second, for people whose screen reader needs longer.
- While someone is only looking or hovering, focus moves when the dwell timer starts on a control, not on every control they pass.

## 10. Speech

Two voices must not talk over each other. There are three kinds of speech:

- **The AAC user's own messages:** always spoken by the app.
- **Control names, as focus moves:** spoken by the screen reader if one is running, and otherwise by the app.
- **Status, such as "Muted":** spoken once, by whichever voice is used for controls.

### Saying a control's name

When no screen reader is running, the app says the `label` from a control's `AACElementMetadata` as AAC focus reaches it (project owner, 26 December 2026). A control without a label is called what a screen reader calls it, so every control has a name (project owner, 29 December 2026). Always ask `AACElementRegistry::nameOf`.

- Keys that write, delete the last letter or change capitals keep quiet, and are marked with `AACElementRegistry::setWrites`. The keyboard's other keys, such as Done, Symbols and Clear sentence, say their names.
- While scanning, a control's name comes before its help, so the help never cuts it off.
- A name never cuts off a message. It waits, and only the newest name is said.
- `AACSlider` and `AACComboBox` say what they are set to: the name and value on arriving, and then each new value, also while going through an open list. They follow the same rules as names, so they are silent with a screen reader. A change made by a preset or another screen says nothing (project owner, 27 December 2026).
- On Windows the app makes and plays its own speech, without Qt, because Qt could lose sentences, or stop the app, when they came right behind each other (project owner, 27 December 2026). `AACSpeechMaker` makes it, with the newer voices and with the older SAPI ones that many blind people have bought. `AACSoundOutput` plays it, and the earcons too. Other systems still use Qt, inside `AACSpeechOutput`, until each has its own way, and there the output can't be chosen yet.
- Older voices that are only made for 32-bit programs work too (project owner, 27 December 2026). The 64-bit app can't load them, so a small 32-bit program without a window, `AACVoiceHelper`, makes the sound, and the app plays it. The speech goes where the person chose, like any other.
- `AACVoiceHelper` also has SAPI 4 voices, from the days of Windows 95 and 98 (project owner, 27 December 2026). They need SAPI 4 to be installed. This has only been tried with a pretend voice.
- A voice in `AACVoiceHelper` that crashes or gets stuck never stops the app. When a voice has been silent for 3 seconds, the computer's own voice says the message. After two times in a row the voice is left alone for half a minute, and longer each time.
- `AACVoiceHelper` ends by itself when the app doesn't need it, and is only ended by force when a voice is stuck. Some voices freeze for a few seconds after they were ended by force while speaking.
- 16-bit programs can't run on 64-bit Windows, so there are no 16-bit voices. Older AAC devices can still be used where they connect as a keyboard, and planned: over a serial cable.
- During scanning, the scanning speech settings decide.
- What scanning says as it moves, and the help said on coming to a control in any way, follow the same rule as names: they never cut off a message, and only the newest is said (project owner, 29 December 2026).
- Help the person asks for with Shift+F12 is said at once.
- No notice cuts off the person's own words: a message, a chosen symbol, or a message said again (project owner, 29 December 2026). Everything that happened meanwhile, such as people joining, messages, "Transmit on" and connection problems, is said afterwards in order. Of the answers to what the person did, such as the volume, only the newest is said. Reading the message log aloud is not the person's own words, so an answer is heard at once there.
- "Speak incoming messages" reads out who wrote and the whole message, however long (project owner, 31 December 2026). It is on by default. When it is off nothing is said, and the earcon, the notice on the channel screen and the message log stay. In fatigue mode only a screen reader reads them.
- Messages from others are read one after the other with `speakMessage`. Notices, names and answers wait for the one being read, and only problems go before those that are waiting. The person's own words, and an earlier message they go to in the log or history, take its place at once.
- A private message is only announced, without its words, while the microphone is on, because the channel could hear it. If the microphone goes on while one is being read, the app stops reading it. A screen reader can't be stopped that way.
- Stop goes on with the next message. "Stop speaking" in the Menu also leaves out those that are waiting.
- A message that comes while a screen reader is on the message log is read once: the log only changes its name when they come to it again.
- The words the person says themself start straight away, except that they wait for connection news and problems.
- When a screen reader is running, it says the help and what an `AACToggle` has changed to, and the app's own voice stays quiet (project owner, 29 December 2026). Help comes just after the control's name, and is left out if the control's description says the same.
- A screen reader also says every notice, such as "Connected", "Transmit on" and people joining (project owner, 29 December 2026). The person's own messages stay in the app's voice, and notices wait for them. While the person is in another program the app says its notices itself, because a screen reader ignores a program that is not in front.
- With a screen reader, scanning that moves by itself gives only each control's name, because the screen reader would fall behind with more. Scanning one step at a time gives the help words too.
- In help mode the name comes first, then the help. Pointing with dwell or eye gaze does the same.

### Announcing what is typed

`AACFocusManager` also announces letters as they are written (project owner, 25 December 2026).

- It covers every way of writing: a real keyboard, the AAC keyboard, dictation, symbols and predictions.
- Each letter is announced once.
- Spaces, capitals and punctuation are named, such as "space", "cap B" and "full stop". A screen reader can stay silent when given only a full stop.
- Deleting says what was deleted.
- Passwords are never announced, unless "Say password keys" is on.
- With a screen reader, every letter is announced and the app's own voice stays quiet.
- Without one, "speak as you type" decides what the app says in the message box: Off, Letters, Words or Sentences (project owner, 26 December 2026). It is one setting, `AACAccessibilityManager::speakAsYouType()`, used by Speech Settings and the button on the message bar. The button turns it off, and back on to the last choice.
- Typing never cuts off a message being spoken. Only the newest letter, word or sentence follows it.
- Sending says the last word or sentence if it was not finished, together with "Sent to" and the name, so neither cuts off the other (project owner, 26 December 2026). This is `echoOnSend`.
- NVDA has its own setting for speaking typed characters. If it is set to always, letters may be heard twice. This needs testing.

## 11. What is done, and what is left

Done:

- `AACFocusManager` is on every screen, and nothing uses Qt focus.
- Every button has the single "choose" path.
- Scanning, dwell, switches, and sips and puffs use the same position. So do the channel list, the message history, the symbol grid, and the app's own pop-ups.
- `AACTextField` has replaced every Qt text box. Every drop-down list is an `AACComboBox`, and every slider an `AACSlider`.
- The channel screen has the order above, and writing starts from the message box or a person.

Still to do:

- Test everything that was built after 29 December 2026, with NVDA too.
- Getting movements straight from eye and head trackers. `handleEyeTrackingMove` and `handleHeadTrackingMove` are written, but nothing calls them. Trackers whose own software moves the pointer work with dwell.
- Build the app for iPads, iPhones, Macs, Android and Linux. `aac_ipad_build.md` has the steps for iPads.

## 12. How we'll know it works

On every screen:

- Next reaches every control once, in a sensible order.
- Exactly one control has AAC focus, screen readers are told about that one, and nothing has Qt focus.
- Each way of choosing presses a control once.
- NVDA says each control's name, its type and whether it is on or off.
- Nobody gets stuck. There is always a way out by keyboard and by a single switch.

Still to be tested with real equipment: switches, sip and puff, eye gaze, braille displays, and other screen readers such as JAWS, Narrator, VoiceOver and TalkBack.

## 13. Not covered here

These groups need more than focus, so they need designs of their own:

- deaf and hard of hearing AAC users, who need captions
- people who use a communication partner to read out choices
- voice control

Joysticks and game controllers work as switches, on Windows only for now.

## 14. Three questions from the first plan

What the app does now:

- **Who speaks control names when a screen reader is running?** The screen reader does, and the app still speaks the AAC user's own messages. There is no setting for this.
- **What happens at the last control?** Next goes back to the first control, with a short sound, so that somebody with one switch never gets stuck. Up and Down stop at each end of a list. Step scanning that repeats while a switch is held stops at the last control.
- **Does the keyboard work while dwell or scanning is on?** Yes, see section 6. Blocking Escape could trap somebody.

## 15. Decided

- Nothing may depend on the English words of a key. The editing keys of the Grid page are known by their `objectName` (`EDITING_KEYS` in `AACKeyboardScreen.cpp`), because two could be the same word in another language. The symbol words that come with the app are English and a person's own are in their language, so Help, Stop, Please and "I feel" are recognised in both.
- A text with a count is written `count == 1 ? tr("%n server found", nullptr, count) : tr("%n servers found", nullptr, count)`. English is right without a translation file, and other languages can have as many forms as they need. Never use "(s)".
- `AACTranslations::load()` runs in `main` before anything has words. It uses the chosen language (`aac/profile/languageCode`), or the first one of the computer that is built in, and otherwise English. Each `translations/aac_*.ts` is built into the app. There are none yet, and Language in App Settings stays hidden until there is one.
- The Language list has each language in its own name and then in the app's words, because a voice may not be able to say its own name. A new language starts the next time the app opens, which Save says. If their voice does not speak it, Save says that too, except with a screen reader, which has a voice of its own. The language of the app, the keyboard and the voice are three separate choices.
- Voices are listed with their language and country in the app's words (`AACTranslations::voiceLanguage`). Qt only has those names in English, so the ones that voices are likely to have are in `AACTranslations` to be translated, spelled exactly as Qt spells them. The others stay in English.
- A notice too long for the title bar shows its few words instead.
- `translations/drafts` has first drafts, starting with German. They are not built into the app, because a computer in that language would use them straight away. Every text in them is marked unfinished until a speaker who uses AAC or a screen reader has checked it.
- `translations/pretend.py` makes two pretend languages for measuring, one about 40 percent longer and one that reads from right to left. They are only built in with `AAC_EXTRA_TRANSLATIONS`, never for people who use the app.
- In languages read from right to left the screens turn round, and `AACFocusManager::rowsFor` follows them, so Left always goes to the control on the left. The AAC keyboard is the same way round in every language. An empty text box starts on the right, except boxes for links and numbers.
- Long words: a word too wide for its key is drawn a little smaller, never cut off. On a narrow display Up, Down and Back in AAC Settings share their room by the length of their words. `aacAboveWhenNarrow` puts the labels of a form above what they are about when both do not fit.
- Vibration has three strengths: soft for moving around and typing, medium for choosing something or sending a message, and strong for errors (June 2026, confirmed by the project owner on 27 December 2026). Fatigue mode makes medium and strong one step softer, so an error still feels stronger than a choice.
- With TalkBack, VoiceOver or Switch Control, only moving around does not vibrate, because the screen reader has its own vibration for that (`hapticMove`). Everything done or told still vibrates. With TalkBack all three strengths are stronger, so an error still feels stronger than a choice (project owner, 31 December 2026).
- Backspace is two quick soft taps, for everyone, so that it does not feel like a letter. Left, Right, Word Left and Word Right are soft, like other moving, but keep the sound of the other editing keys.
- Each step of scanning is one soft tap (`scanStep`), and "Vibrate when scanning moves" turns only that off. Presets and Reset keep it as it was. In step scanning it is off with a screen reader, and in fatigue mode it is always off. It never uses the click or dimming, which would go on at every step.
- There is no "Feedback enabled" setting. "Auditory feedback" and "Haptic feedback" are separate, because many people need one without the other (project owner, 14 August and 29 December 2026).
- When nothing can vibrate, the control with AAC focus is dimmed for a moment instead, at most every 400 ms and without fading. There is also a click if no earcon plays.
- Scanning moves by itself at the chosen speed whenever it is on, from setup, AAC Settings or a preset. After the last key of the keyboard it goes on to the controls around it. It waits while a key is held or another program is in front, and nothing makes it faster than the person chose. Step scanning only moves when a switch is pressed or held, and wins when both are on (project owner, 29 December 2026).
- "Scanning speed" is for scanning that moves by itself. Presets and Reset keep the speed the person chose. They also keep dwell time, touch hold delay, sip and puff strengths and sensitivity, "Sip/Puff hold behaviour" and "Dual switch assignment". (project owner, 29 December 2026).
- In step scanning, the switch that moves goes on moving while it is held (project owner, 30 December 2026):
  - It moves once when it is pressed. After a second it repeats at "Step scanning speed", which has the same ten steps as "Scanning speed". The switch that chooses is still one press however long it is held.
  - It stops when the switch is let go, when the other switch is used, when another program comes to the front, when something else moves AAC focus, and at the last control. So a stuck switch cannot go round for ever.
  - "Repeat while held" turns it off, because with two switches there is no way back after going too far. It is on by default. Presets and Reset keep it, and the speed.
  - It works with learned keys and clicks, game controllers and joysticks. Bluetooth, USB and serial devices do not say when a breath ends, so they move once for each breath.
  - If "Sip/Puff hold behaviour" gives that hold something to do, it does that and does not repeat.
- **Touch hold delay** (project owner, 31 December 2026): a finger has to rest on a control for this long before it counts. It is 0 at first, which means straight away. Not tried yet.
  - `AACInputController::takeTouch` holds the touch back before any control sees it, so it is the same for keys, toggles, sliders, lists, text boxes and the message log. After the wait the key looks pressed and clicks as usual, and lifting the finger chooses it. A long press starts after the wait.
  - Sliding off stops the wait, and coming back starts it again. Controls on the way are not pressed.
  - It is only for fingers. The mouse, real keyboards, switches, sip and puff, dwell and screen readers do not wait, because a screen reader and many eye gaze devices send very quick clicks.
  - After three touches in a row that are too short, the app says "Hold the key a little longer".
  - If a finger made the delay longer, `AACKeepSettingScreen` asks "Keep this setting?", so nobody sets a time that they cannot hold. With no answer the old delay comes back.
- **Step scanning with one switch** (project owner, 30 December 2026): a short press moves when it is let go, and holding it chooses.
  - It chooses as soon as it has been held for "Hold time" (half a second to 3 seconds, 1 second at first), and only once. A hold does nothing if another program comes to the front, or AAC focus goes somewhere else.
  - "Hold to choose" in AAC Settings, and "One switch, hold to choose" in setup, first open `AACLearnSwitchesScreen`: one short press, then a hold. It is only turned on when the hold works, because some switch boxes only send a quick press. After three short ones it stops and says so.
  - Turning it off with one learned switch goes to scanning that moves by itself, because step scanning could never move then.
  - It works with learned keys and clicks, game controllers and joysticks. For those two, "Sip/Puff hold behaviour" is paused. Bluetooth, USB and serial devices do not say when a breath ends, so a sip still moves and a puff chooses.
  - "Repeat while held" does nothing then. Presets and Reset keep both settings.
  - Turning on "Step scanning" also tries the switches first, when somebody scans or has a learned switch but none that moves. Holding the same switch turns on "Hold to choose" as well. Pressing another one makes them two switches: the first moves and the second chooses. If neither happens, nothing changes, so nobody is left without a way to move.
  - Two switches can be of different kinds, such as a controller button and a switch box key, here and in "Set up switches" and setup. "Dual switch assignment" is then set to match. The other button of the controller does the other job.
  - Some people can only sip, or only puff (project owner, 30 December 2026). One is enough when the app moves by itself. When Step scanning is turned on, and for "Two switches" in setup, the screen asks for both once: the first moves and the second chooses. The other one can also be another switch, in either order. If there is only one, nothing changes.
  - In setup, the app goes on moving by itself until both have worked.
  - The app remembers a pair whose moving switch has no key (`keylessSwitchMoves`), so turning on Step scanning again does not ask again. It asks if no such device is connected, because nothing might move then. Presets and Reset keep it. Showing one switch that is held to choose forgets it.
- During the first setup the app does not know yet how somebody uses it (project owner, 30 December 2026):
  - After 15 seconds with no key, touch, pointer movement, sip or puff, `AACSetupHelp` says so and moves through the choices by itself, every 3 seconds. Space, Enter, a sip or a puff chooses. A click from a pointer that has been still chooses too. Any other key or click, touch or pointer movement stops it. It rests after three times round, and starts again after a minute. Somebody who has used other keys, a click or touch also gets a minute, because they can move by themself.
  - "Gaze + Dwell" can be dwelled on for 3 seconds while dwell is off. No other key can, and a pointer that was already there does nothing.
  - A choice works at once, but `tryModes` keeps it out of what is saved until Finish, or until another setting is changed. Scanning starts at speed 2 and dwell at 1.5 seconds, and the Summary has Slower and Faster keys.
  - Switch Scanning asks about one switch, one switch that is held to choose, two switches, or sip and puff.
  - Finish pressed while the app moves by itself turns scanning on, because that person needs it. It asks for their switch and shows the Summary again.
- Switch boxes type keys, so the app learns which keys are switches (project owner, 30 December 2026):
  - `AACLearnSwitchesScreen` opens in setup after One switch and Two switches, and from "Set up switches" in AAC Settings. It asks for the switch that moves, then the one that chooses, or only the second when the app scans by itself. After 30 seconds with no switch it goes back and changes nothing. With one switch, setup goes on instead, because the app already moves by itself.
  - Escape, F1 to F12, Shift, Control, Alt, Windows, Insert and the lock keys cannot be learned. A sip, a puff or a controller already works, so the screen says so and goes on.
  - `AACFocusManager::switchHandler` takes the learned keys before anything else, only while scanning or step scanning is on. Holding the one that chooses is one press. Presets and Reset keep them.
  - In a text box they are switches too. Once somebody types something else there on a real keyboard, they are ordinary keys until that person leaves the box or stops typing for 30 seconds.
- Some switch boxes click a mouse button instead (project owner, 30 December 2026):
  - A click counts as a switch when the pointer has been still for 3 seconds, because people move a mouse just before they click. Touch never counts. Movement of 4 pixels or less is ignored.
  - "Set up switches" learns any mouse button as well as keys, and one switch can be a key and the other a click. They are saved in the same two settings (`AACInputController::switchFor`).
  - `AACFocusManager::clickHandler` sees each click before any control does. While scanning or step scanning is on, a learned one does the same as a learned key, and what is under the pointer is not pressed. Clicks that were not learned stay ordinary.
  - In first setup, any such click chooses while the app moves by itself. During the few seconds when it says that it is about to move, the click does nothing.
  - When scanning starts, and when somebody comes back to the app, a pointer outside the window is moved to its left edge, or Windows would give the click to another program. This only happens when a click is one of the learned switches.
- Choosing a text box with a switch, dwell, or sip and puff opens the AAC keyboard for it (project owner, 30 December 2026). This is the one exception to the rule above that names, passwords and addresses use the normal keyboard. Arriving at a box never opens it, and neither does a real keyboard, a touch or the mouse:
  - `AACFocusManager::writingRequested` says which box was chosen, and `AACMainWindow::startTyping` opens the keyboard. Done, Enter or Escape goes back to the box and keeps what was written.
  - `startExact` writes only what is chosen, with no capitals, spaces or full stops added. The port opens on numbers.
  - A password is dots in the title. F6 says that it is hidden, and F6 and Done only say how many characters there are. Nothing is suggested or learned.
  - The Symbols page has $ and €, and the Numbers page has a backtick, on rows with room, so that no key is smaller.
- Switch 1 is A, joystick button 1 or a sip. Switch 2 is B, joystick button 2 or a puff. With step scanning, "Dual switch assignment" says which one moves and which one chooses. With scanning that moves by itself, either one chooses. With neither, Sip-and-Puff Settings decide (project owner, 29 December 2026).
- On Windows, the controller somebody is using for sips and puffs is the one that vibrates. If it says it has no motors, the click and dimming are used (project owner, 29 December 2026).
- iPads have nothing to vibrate with, so they get the click and dimming. On a Mac the trackpad may only vibrate under a finger, so the click and dimming are used as well. On an iPhone strong is one strong knock, not Apple's pattern for errors, because holding a deep well button ends with it too. On Linux the first controller that can vibrate is used, with the same strengths as Windows (project owner, 30 December 2026). None of these four has been built or tried yet.
- Everything the function keys F1, F2, F3, F12 and Shift+F12 do can also be reached without a keyboard. A Menu key is just before the last key on the hub, Find Servers, the channel list, the channel and the message screen, and it stays in Ultra-Minimal Mode. It opens `AACMenuScreen`: Help with this screen, AAC settings, Speech settings, App settings, Find servers (not from the hub or Find Servers), Stop speaking and Back. `AACHelpScreen` shows the help as well as saying it, one sentence at a time so that none is cut in two, and starts at the top. On every screen with a Menu key, it starts with what can be chosen on the screen. "Keyboard keys" opens a page about the keys of a real keyboard. The channel and message screens also have "Help with the AAC keyboard", because that keyboard has no Menu key (project owner, 31 December 2026). Menu has its keys one below the other. When they do not all fit, two or three go beside each other, never less tall, in the same order and with Back last. Large targets finds the controls and labels of any screen that does not list its own. Keys added while a screen is open need applyLargeTargets() called after them. The message screen has a Back key, which does the same as Escape. If there is no channel any more, both go to Find Servers (project owner, 30 December 2026).
- Ultra-Minimal Mode hides extras, and never the only way to do something important. A screen that hides anything has a More key (`AACScreenBase::makeMoreKey`) just before Menu, or before Back where there is no Menu. More shows everything until the person leaves the screen, and is called Less while it is open. A screen without a More key hides nothing: settings, help, setup, passwords, saving, questions and the keyboard. If only one control would be hidden, it stays and there is no More key. The channel keeps the names of the people, the message box, Send to, the message log, Microphone, Recording while it is on, Menu and Leave. The message screen keeps the message, Keyboard, the Send key that can be used, Speak, Menu and Back. The history keeps the messages with Replay and Speak. Refresh and Look again stay when a list is empty. Paste link always stays, because links are long to type. On the Connect screen, Paste link is beside Open link, and Connect manually is beside Back, wherever there is room, so a sideways phone needs fewer screenfuls. Server address is beside Port, Username beside "Say password keys", and Password beside "Encrypted server", where each has 270 pixels or more (the `roomEach` of `AACPagedArea::addRow`). The order does not change. On displays with less than 360 pixels for the controls, the rows there are at most 12 pixels apart (`setShortSpacing`). Back stays on a row away from Connect. The channel, message, message history, channel list and Find Servers screens put keys and lines of information beside each other in the same way, in the same order as before. `AACPagedArea::pair` keeps two keys together, so a narrow display has two beside each other before it has one. Who sent a message is beside it only when the whole message can still be seen at once. A screen says what it hides with `primaryWidgets()` or `extraWidgets()`, shows and hides those controls with `setWanted()`, and calls `updateExtras()` after a change (project owner, 30 December 2026).
- "Sip and puff device" in AAC Settings chooses which kind comes first when more than one is connected: Automatic, Game controller or Joystick. Only one is used at a time. If the chosen kind is not connected, the app uses another, so a wrong choice locks nobody out, and it changes back when that kind is there. The app says which one it uses. The choice turns neither dwell nor scanning off, and presets and Reset keep it. USB, serial and Bluetooth devices that send nothing but breaths are neither in the list nor looked for (`breathOnlyDevicesShown()`), because no real one was found: the names and numbers in `SipPuffManager` are made up. Real devices work as a keyboard, mouse, joystick or controller. The code is kept (project owner, 30 December 2026).
- "Swap sip and puff" is for devices that are the wrong way round. It is off at first, and changes strengths, holds and everything else a sip or puff does. "Keep this setting?" asks about it, and presets and Reset keep it. If somebody has shown which of them moves in step scanning, that one goes on moving (project owner, 30 December 2026).
- For a joystick or controller, "Calibrate Sip-and-Puff" opens `AACTeachBreathsScreen`, which learns the buttons: a sip, a longer sip, a puff and a longer puff. Waiting 15 seconds skips one, because some people can only sip, only puff, or cannot hold a breath. What is skipped stays as it was. Setup shows the same screen after "Sip and puff" when one is connected (project owner, 30 December 2026).
  - Buttons are saved for each kind of device, by its maker and product numbers. Teaching turns "Swap sip and puff" off, or the two would cancel each other out.
  - "Keep this setting?" asks afterwards, but not in setup. Somebody who only showed a sip, or only a puff, does that one twice to keep it.
  - The two keys of "Keep this setting?" are beside each other where there is room, so that a phone on its side shows more at once.
  - Here and in `AACCalibrateScreen`, everything has to be on one screenful while it is learning or measuring, because sips and puffs cannot press Down then. "Try again" and "Back" are always beside each other below the words. On a wide, short display where that does not fit, the words go beside the keys (`AACPagedArea::addWordsAndKeys`). Messages such as "No device is connected" are not headings, so their words are the ordinary size.
  - Some devices send another button for a long breath. That button does what "Sip/Puff hold behaviour" says, or is an ordinary sip or puff if it says nothing. With "Hold to choose", it chooses.
  - The Breeze can say how strong a breath is, when its small switches 1 and 2 are off. It moves both directions of its joystick by the same amount, up for a puff and down for a sip, and presses its buttons as well. The first breath shows this, so nothing more is learned: `AACCalibrateScreen` measures the breaths next, and one "Keep this setting?" asks about it all. Setup only learns that it is such a device, and strengths stay in AAC Settings (project owner, 30 December 2026).
  - Its buttons are ignored while it says a strength, so one breath never counts twice. A breath starts at the person's strength and ends at 60 percent of it. Where the joystick rests is learned while nobody breathes. None of this has been tried with a real Breeze.
- On iPads and iPhones the USB and serial parts are left out (`AAC_USB_DEVICES` in CMake, `AAC_NO_USB_DEVICES` in the code), because Qt SerialPort and hidapi do not work there. Devices that work as a keyboard or mouse do not need them. "Sip and puff device" is hidden in AAC Settings where there is nothing to choose, which is everywhere but Windows for now. Building Windows with `-DAAC_USB_DEVICES=OFF` checks that the app still compiles without them.
- On a game controller, A is a sip and B is a puff, unless the person has taught or swapped them. Holding one for a second does what "Sip/Puff hold behaviour" says; only a button with a hold waits until it is let go. A quick B counts before A is let go, and the other way round, but both within 80 milliseconds are one press. The other buttons do nothing (project owner, 29 December 2026).
- Theme in App Settings makes the whole app light or dark, or follows the computer, as soon as it is saved. High contrast wins while it is on. Do not give words a fixed colour without a fixed background, because one of the themes would hide them. Language is hidden (`languageShown()`) until there are translations; its saved setting stays (project owner, 29 December 2026).
- "Calibrate Sip-and-Puff" opens `AACCalibrateScreen`. The person sips three times, then puffs three times. Each strength becomes 60 percent of their middle breath, and "Keep this setting?" asks about it at once. Sensitivity is lowered if a strength would be over 100. Waiting 30 seconds skips the sips or the puffs, for people who can only do one of them, and that strength stays as it was. With neither, nothing changes. Devices that do not say how strong a breath is are told so (project owner, 29 December 2026).
- Fatigue mode leaves out notices, but not when a screen reader is running. Being taken out of a channel is always said (project owner, 29 December 2026).
- `AACConversationRecorder` replaces TeamTalk's own recording. Nothing is recorded until Start. Everyone is mixed together, media files are included, and channels that forbid recording are respected. Each recording is saved as MP3 or WAV with a transcript, which leaves out private messages (project owner, 26 December 2026).
- `AACSaveScreen` replaces the standard save dialog. It uses AAC focus, big keys and the one shared AAC keyboard, and it never replaces a file that is already there (project owner, 26 December 2026).
- "Speak" always plays on the person's own device. It also goes into the channel if they turn on "Speak into the channel too". Private messages never do (project owner, 26 December 2026).
- The type for a control's words is `AACElementMetadata`, not `AACMetadata`, and it includes `label` and `speechText` (project owner, 26 December 2026).
- The server password is saved after a successful login, with the rest of the server details (project owner, 25 December 2026). Each username on a server is saved separately, so a guest login from a link does not replace the person's own. Recent servers then shows the username, or "no username", after the name of that server. Removing one leaves the others (project owner, 30 December 2026).
- Enter on the AAC keyboard sends the message once and clears the box. A separate "New line" key adds a line break (project owner, 25 December 2026).
- `AACKeyButton` is a plain widget that handles its own press. It is not a Qt button, so use its `keyActivated` and never `clicked` (project owner, 26 December 2026).
- All code is AAC-native and AAC-idiomatic, and every Qt text box becomes an `AACTextField` (project owner, 25 December 2026).
- Enter presses buttons, long presses work, and Backspace deletes once (project owner, 25 December 2026).
- The channel list, symbol grid, scanning, dwell and the app's own pop-ups all use AAC focus instead of keeping their own position. In the channel list, End goes to the last channel, not Refresh (project owner, 25 December 2026).
- AAC focus always replaces Qt focus and is the one source of truth for where the person is (project owner, 25 December 2026). `AACToggle` also keeps only its own on or off state, not a second one in Qt.
- AAC focus announces typed letters as well as controls (project owner, 25 December 2026).
- AAC focus replaces Qt focus completely, with no copy kept in Qt (project owner, 25 December 2026). This replaces the earlier choice of Way 1.
- AAC focus is global and replaces Qt focus on every screen. It comes before the channel screen work (project owner, 25 December 2026).
- The channel screen starts with who is in the channel (project owner, 25 December 2026).
- The app makes its own earcons and plays them from memory with `AACTonePlayer`, inside `AACFramework`. No sound files and no `QSoundEffect` (project owner, 26 December 2026). `AACEarconRouter` still decides what plays. On Windows the tones go straight to the Windows sound system. On other systems Qt still carries them to the speakers, until each has its own way.
- Every earcon has its own pattern: how many notes, going up or down, short or long. Nobody needs a good ear for pitch to tell them apart, and none is longer than 200 ms (project owner, 26 December 2026). `initSounds` in `AACFramework` lists them. Backspace, Enter, and keys that do something have their own sound instead of the click, set with `AACKeyButton::setPressEarcon`.
- Sound volume and Sound pitch are in the settings, five choices each, for people with hearing loss. Auditory feedback is on from the start. Presets and Reset never change any of the three (project owner, 27 December 2026).
- Every drop-down list is an `AACComboBox` and every slider is an `AACSlider`, never `QComboBox` or `QSlider` (project owner, 26 December 2026).
- No `QLineEdit` anywhere, because it would take focus away from AAC navigation. The app has its own focus method and its own text box (project owner, 25 December 2026).
- The AAC keyboard opens straight away when someone chooses the channel message box or to send a private message, not when they join a channel (project owner, 25 December 2026). With Enter or Space on a real keyboard, the message screen opens instead (project owner, 30 December 2026).
