---
id: controls
title: Adjust voices and replace a model
description: Decide which thread changes settings and which notes adopt an edited sound.
section: C++
order: 7
parent: integration
revision: 1
---

## Change the sound {#settings}

On the audio thread, copy the last settings and edit the fields you need. This raises the spectral slope by 2 dB per octave relative to a flat setting and reduces the noise component.

```cpp
auto next = synth.settings();
next.brightness = 2.0f;
next.noise = 0.6f;
const auto status = synth.setSettings(next);
```

Check for `Status::ok`. Levels `harmonics`, `noise` and `attack` accept 0 to 2. `brightness` accepts −24 to +24 dB per octave. Set `pitchCurve` to zero to suppress the recorded pitch curve. `speed` changes how fast the frames play, from 0.25 to 4 times the original rate.

Settings move toward their targets over about 50 ms. Large level changes can still produce audible steps. Try smaller moves and listen to a held note.

## Limit the cost {#limits}

Prepare 1–128 voices and 1–1024 partials per note. The defaults are 16 and 96. Use `setVoiceLimit` and `setPartialLimit` on the audio thread to reduce the live limits within the prepared capacity. Displaced notes fade out over 5 ms. `activeNotes()` excludes those fades. `reset()` silences the instrument immediately and lifts the pedal.

## Switch models {#replace}

Call `setModel` and `collect` on a single control thread. The audio thread picks up a change on the next `process` call.

- `ModelChange::nextNotes` leaves existing notes on their original sound.
- `ModelChange::heldNotes` lets held notes follow an edit if the zone layout still matches in count, pitch and velocity. Otherwise they finish on the old sound.

`collect()` releases unused models and returns the number still held, including the current model. If `setModel` returns `update_queue_full`, allow playback to progress and retry later from the control thread. Never wait in the callback.

Stop both threads before moving, destroying or preparing the instrument again. Repeating `prepare` keeps the last model and resets notes, settings and limits.
