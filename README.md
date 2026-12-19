# Inpulse 200 for rekordbox

[![macOS build and tests](https://github.com/nkai7/rekordbox-inpulse-200/actions/workflows/macos.yml/badge.svg?branch=main)](https://github.com/nkai7/rekordbox-inpulse-200/actions/workflows/macos.yml)

I built this bridge to keep using my Hercules DJControl Inpulse 200 with rekordbox 7 on macOS. You can nudge a track with the edge of a wheel, scratch with the top and preview the next track in headphones while the main mix plays through the Mac.

[Controller guide](docs/controls.md) · [Engineering notes](docs/engineering.md) · [Report an issue](https://github.com/nkai7/rekordbox-inpulse-200/issues)

## Why the track kept moving

During a fast scratch, the track kept moving after I lifted my hand. The controller sent the release immediately. The problem was the stream of small movements already in the queue.

I changed the C helper to combine wheel ticks into reports spaced 4 ms apart. Touch and release go through immediately. On release, the helper sends any remaining movement, a zero-speed sample and the release event in order.

![Time from release to the last position change reported by rekordbox on deck 1. Forward fell from 219.2 to 20.9 ms and backward from 220.7 to 36.0 ms.](docs/scratch-response.svg)

These are individual measurements from a controlled test on one Mac. They measure **rekordbox position feedback**. Audio latency was outside the scope of this test. [See the test method and its limits](docs/engineering.md#measuring-release-response).

## How it works

| Component | Responsibility |
| --- | --- |
| [Python mapping generator](Helper/mapping.py) | Assigns 100 MIDI inputs to transport, mixer, browser and performance controls. Checks for conflicting addresses. |
| [C and CoreMIDI](Helper/wheels.c) | Tracks touch, rotation and Vinyl mode per deck. Uses loop feedback to decide whether OUT sets the endpoint or exits a loop. |
| [Objective-C and Core Audio](Helper/cue.m) | Checks or creates a six-channel aggregate device for separate master and headphone outputs. |
| [Python launcher](Helper/start.py) | Checks the controller, protects existing mappings and manages the helper for the duration of the session. |

## Quick start

Tested with the **original DJControl Inpulse 200**, an Apple silicon Mac and rekordbox 7 in Performance mode. The MK2 and other platforms are untested. This independent project requires MIDI access in rekordbox.

Install the Apple command line developer tools, Git and Python 3. The launcher expects `/usr/bin/python3` and `/Applications/rekordbox 7/rekordbox.app`.

```sh
git clone https://github.com/nkai7/rekordbox-inpulse-200.git
cd rekordbox-inpulse-200
make -C Helper probe wheels monitor cue
make -C Helper test
```

Quit DJUCED and rekordbox, connect the controller, then double-click **Start.command**. Leave Terminal open while mixing. The helper uses a virtual `PIONEER DDJ-SX` MIDI port, so disconnect any physical DDJ-SX first.

See the [control map](docs/controls.md#buttons-and-mixer), [headphone setup](docs/controls.md#mac-speakers-and-private-headphones) and [troubleshooting guide](docs/controls.md#troubleshooting). The Energy control, Beatmatch Guide arrows and level meters are currently unmapped.

## Verification

The offline suite drives both wheels at 2,000 ticks per second each and checks distance, direction, release, loop state and channel isolation. It also tests mapping upgrades and audio routing. On a Mac with DJUCED and rekordbox installed, additional checks compare the mapping against their MIDI tables.

If you edit the MIDI mapping, run `python3 -B Helper/mapping.py` to regenerate the CSV before testing.

For controller issues, include your hardware revision, macOS and rekordbox versions, the deck, playback and Vinyl states, and steps to reproduce the problem.
