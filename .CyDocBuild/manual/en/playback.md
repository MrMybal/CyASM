---
id: playback
title: Play a note in an audio callback
description: Prepare a persistent instrument, schedule events and release a note by ID.
section: C++
order: 6
parent: integration
revision: 1
---

## Load before starting audio {#load}

Create one `cyasm::Instrument` outside the callback. Let the host read a `.cyasm` file into memory. Pass those bytes and the actual sample rate to this function while both threads are idle.

```cpp
#include <cyasm/CyASM.h>

cyasm::Status load(cyasm::Instrument& synth,
                   std::span<const std::byte> bytes, double rate) {
    cyasm::Model model;
    auto status = cyasm::readModel(bytes, model);
    if (status != cyasm::Status::ok)
        return status;
    status = synth.prepare(rate, {.voices = 16});
    if (status != cyasm::Status::ok)
        return status;
    return synth.setModel(model.sound);
}
```

Only start playback after `Status::ok`. The instrument keeps the shared sound alive after the local model goes out of scope. Use [the file status](doc:files#errors) to diagnose a failed read.

## Schedule within a block {#events}

Here the host supplies two writable channels of 256 floats each. Send the attack once. At frame 128 the target pitch rises by one semitone. The ratio applies to note ID 7.

```cpp
#include <array>
#include <cyasm/CyASM.h>

cyasm::Status firstBlock(cyasm::Instrument& synth,
                         float* left, float* right) noexcept {
    float* channels[]{left, right};
    const std::array events{
        cyasm::Event::noteOn(0, 7, 69, 0.8),
        cyasm::Event::pitch(128, 7, 1.059463)
    };
    return synth.process(cyasm::AudioBlock<float>(channels, 2, 256), events);
}
```

Call `process(block)` with no events for the next blocks. To release the note later, pass an array containing `cyasm::Event::noteOff(0, 7)` at the start of the chosen block.

| Event | Meaning |
| --- | --- |
| `noteOn(frame, id, note, velocity)` | MIDI 0–127, including fractional pitches. Velocity runs from 0 to 1. Use distinct IDs for overlapping notes. |
| `pitch(frame, id, ratio)` | 1 is the original pitch. The allowed range is 1/16 to 16. |
| `noteOff(frame, id)` | Release the note with that ID. A held pedal delays the release. |
| `pedal(frame, down)` | Set sustain for the instrument. |
| `EventType::allNotesOff` | Release all keys while respecting the pedal. |
| `EventType::allSoundOff` | Fade all sounds out quickly. |

## Keep the callback predictable {#blocks}

Pass one or two planar channels, using `float` or `double`. CyASM overwrites the output. Mix it into the host separately. Offsets start at zero and must be smaller than the block length. Sort events by increasing offset, preserving the order of simultaneous events.

An invalid event rejects the entire block without changing the state or output. Handle the returned status and silence the host buffer on failure. If the host changes block size, recalculate offsets relative to each block. Keep absolute event times unchanged.
