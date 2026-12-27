---
id: overview
title: From a recording to a playable instrument
description: Choose a starting point for creating, listening to or playing a sound model.
section: Getting started
order: 1
revision: 1
---

CyASM lets you record a few pitches and play the notes between them. The Python tool follows the partials, noise and attack of each note over time. The C++20 library plays the resulting `.cyasm` model in an audio application.

```diagram
WAV -> Python · analyse -> .cyasm -> C++ · Instrument
```

## What do you have? {#start}

| Starting point | First task |
| --- | --- |
| Just the source code | [Make a test note and transpose it](doc:first-note#recording) |
| One or more recordings | [Select notes and build a model](doc:analysis#takes) |
| A CyDaw `.cysound` file | [Convert a model](doc:compare#convert) |
| A `.cyasm` file | [Listen to a WAV](doc:compare#render) or [connect an audio callback](doc:playback#load) |

## What changes when you play? {#zones}

A **zone** describes a recorded pitch and velocity. At a pitch between zones, the player blends information from nearby zones. It can change pitch independently of the speed of the recorded envelope. A recorded vibrato also travels with the sound.

Start with a few well-separated notes. Listen halfway between them, then record an extra note wherever the timbre changes abruptly. A bell or a tuned bar may need a recording for every pitch.

The software uses the MIT license. Keep track of the recording rights separately when [saving or sharing a model](doc:files#metadata).
