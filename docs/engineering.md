# From a wheel turn to a deck movement

[Project overview](../README.md) · [Controller guide](controls.md)

## Two paths through the controller

The [MIDI profile](../Helper/Inpulse200.csv) handles the controls rekordbox can map directly. The [generator](../Helper/mapping.py) reserves both bytes of every high-resolution control and rejects duplicate assignments. It leaves wheel touch, rotation, Vinyl and the unshifted OUT button to the helper.

The [CoreMIDI callback](../Helper/wheels.c) puts incoming messages in a bounded queue and wakes a run loop. The loop owns the two decks' state. Each deck stores its own touch state, direction, accumulated distance, fractional remainder and next report time. A queue overflow releases both decks to avoid a stuck touch.

| Input | Interpretation |
| --- | --- |
| Rim turn | Temporary pitch bend |
| Pressed top, Vinyl on | Scratch by a signed distance |
| Top, Vinyl off | Temporary pitch bend |
| Shift and turn | Track search |
| OUT while a loop is active | Exit the loop |

Loop state comes from the AutoLoop light. The Reloop/Exit light can stay lit after the loop has ended. The helper remembers which command it sent on a button press so a state change cannot send the release to the wrong command.

## Calibrating the wheels

A hand-turned revolution produced 506 net ticks on the left wheel and 504 on the right. I used the ratio of wheel diameters to approximate equal travel under the finger. The initial estimate was `(2048 / 505) × (90 / 206) ≈ 1.77` virtual ticks per physical tick. The implementation uses 7/4 and carries the rounding remainder between reports.

A pitch bend changes speed temporarily. Each input tick contributes 16 units, capped at 28 per report in either direction. Excess speed is discarded. Scratch distance still accumulates in full. The [offline tests](../Helper/tests/platter.h) exercise both behaviors.

## Measuring release response

I used a paused track, Vinyl enabled and a test gesture of 108 controller ticks over approximately 119 ms. I recorded the time from touch release to the last change in the 72-position jog indicator reported by rekordbox. The initial implementation sent each tick individually. The revised implementation combined ticks at a nominal 250 Hz per deck.

| Deck | Direction | Individual ticks | Paced reports |
| --- | --- | ---: | ---: |
| 1 | Forward | 219.2 ms | 20.9 ms |
| 1 | Backward | 220.7 ms | 36.0 ms |
| 2 | Forward | Unmeasured | 22.3 ms |
| 2 | Backward | Unmeasured | 36.3 ms |

Each cell contains one observed trial. The indicator updates in discrete steps. Its reporting interval, system load and the position of the track affect the reading. The measurement excludes speaker output and headphone latency. A playing deck resumes normal playback on release, so the same stopping criterion would be misleading there.

To replay this gesture offline, run `make -C Helper test` from the project root. The [release test](../Helper/tests/platter.h) feeds 108 ticks at 1.1 ms intervals in both directions on each deck. It checks that all 189 signed steps arrive before release and that no further motion follows.

The offline stress test checks a separate property. It feeds 800 ticks per deck in 400 ms and asserts that no scratch messages remain after release. It runs without hardware and does not measure rekordbox itself.

## Audio routing

The optional [Core Audio utility](../Helper/cue.m) checks the built-in stereo output and the controller's four channels. The Mac supplies the clock and the controller uses drift correction. Channels 1 and 2 carry the main mix. Channels 5 and 6 carry the headphone cue. This leaves the rear RCA pair free and preserves the Mac's system output choice.

## References

- [Hercules MIDI command chart](https://ts.hercules.com/download/sound/manuals/DJC_Inpulse200/DJControlInpulse200_MIDI_Commands_V_1_0.pdf) and [Inpulse 200 product sheet](https://www.hercules.com/wp-content/uploads/2018/09/DJControl_Inpulse_200_ProductSheet_EN.pdf)
- [rekordbox MIDI Learn guide](https://cdn.rekordbox.com/files/20241203210623/rekordbox7.0.5_midi_learn_operation_guide_EN.pdf)
- [RekordJog](https://github.com/timkondratev/RekordJog) and the [Mixxx DDJ-SX implementation](https://github.com/mixxxdj/mixxx/blob/main/res/controllers/Pioneer-DDJ-SX-scripts.js) informed the virtual wheel mapping.
