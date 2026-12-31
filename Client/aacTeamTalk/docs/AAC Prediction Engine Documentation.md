# AAC Prediction Engine Documentation
Semantic Prediction Architecture for QTTeamTalk AAC Client

This document describes the AAC prediction engine, `AACPredictionEngine`: where its suggestions come from, where they are shown, and what it learns. Things marked "Planned" are not in the app yet.

------------------------------------------------------------
1. OVERVIEW
------------------------------------------------------------

The engine suggests:
- the rest of the word being written
- the next word
- whole phrases

The suggestions are keys on the predictive strip, `PredictiveStrip`. It is on the AAC keyboard and on the message screen, and has up to five of them. "Predictive strip" in AAC settings turns it on and off.

Prediction is there to save key presses and make communicating faster.

------------------------------------------------------------
2. SEMANTIC CONTEXT MODEL
------------------------------------------------------------

The context is what the person is talking about. It is a tag such as "need_help" or "emotion_happy", and comes from:
- symbols they choose, such as 🆘
- words that mean the same
- messages they send

It adds phrases that belong to that meaning, and moves related words up. It counts for less with each new thing that is learned, and stops after 50.

People never see or hear a tag. `meaningInWords` has the words for them.

Planned: using the active screen, the active channel and the settings as context too.

------------------------------------------------------------
3. NEXT WORD PREDICTION
------------------------------------------------------------

The engine looks at the text up to the cursor. It uses, in this order:
- phrases that go on from the sentence, or that belong to the context, in up to half of the places, rounded up
- words that followed the last two words before
- words that followed the last word before
- the words that are used most, and the app's vocabulary
- words the person has used at least twice that are spelled almost like the one being written
- any phrases there was no room for earlier

Suggestions at the start of a sentence get a capital letter. Words that the person writes with a capital, such as names, keep it. Between words, the suggestions stay as they are when most of the new ones would be the same.

The app's vocabulary and its first phrases are in English. When the keyboard is in another language they are left out, and only what the person has written is suggested.

------------------------------------------------------------
4. SYMBOL GRID PREDICTION
------------------------------------------------------------

The symbol grid is hidden for now (project owner, 29 December 2026). See `symbolGridShown()` in `AACSetupConfig.h`.

Its symbols set the context, and symbols that mean the same as what is being written are marked, except in fatigue mode.

Planned: a row on the grid with predicted symbols, categories and phrases.

------------------------------------------------------------
5. KEYBOARD PREDICTION
------------------------------------------------------------

The strip changes a moment after each change to the text, however it was written: a real keyboard, the AAC keyboard, a switch, dwell, dictation or a symbol. The same keys are used again for the new words, so nobody loses their place.

Choosing a suggestion takes the place of the unfinished word. If the text already has the start of a phrase, that part is not written twice.

------------------------------------------------------------
6. WHAT IT LEARNS
------------------------------------------------------------

The engine learns from messages as they are written and sent, and from symbols and suggestions that are chosen:
- words, and which words follow each other
- whole phrases
- words that have capitals
- phrases that belong to a context
- suggestions that were not wanted, which move down

What is learned is kept after the app closes, in `learned_words.txt` in the app's own data folder. It is saved within a few seconds, because a device can lose its power at any time.

Nothing is learned while suggestions are off, or from a password. There is no key that forgets learned words.

------------------------------------------------------------
7. ACCESSIBILITY INTEGRATION
------------------------------------------------------------

- Suggestions are ordinary keys, so AAC focus, scanning, switches, dwell, sip and puff, touch and screen readers all reach them.
- Short words need less dwell time than long ones.
- If the word on a key changes while the person is on it, the app says the new word before they choose it. A screen reader does that by itself. It is quiet for a moment after moving to another screen or asking for help.
- Nothing is suggested while a password is written.

------------------------------------------------------------
8. PERFORMANCE REQUIREMENTS
------------------------------------------------------------

Prediction must remain responsive. It must:
- update quickly
- avoid blocking the UI
- avoid blocking speech output
- remain responsive during scanning and dwell

------------------------------------------------------------
9. PLANNED
------------------------------------------------------------

- `applyProfile`, so that an `AACProfile` can change how words are predicted.
- `onSymbolChosen`, `onPredictionChosen`, `onCharacterTyped` and `predictionsUpdated`, which would connect the engine to the keyboard. Until then `AACMainWindow` and `PredictiveStrip` do this. See `AACFramework::AACFramework`.
- `AACLayoutEngine::applyPredictiveStrip`, which would decide where the strip goes. It is empty.
- Counting a suggestion as not wanted after a time (`onPredictionBarShown` and `tick`), and counting one chosen by dwell separately (`reinforceDwellChoice`). They are written, but nothing calls them.
