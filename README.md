# Hercules DJControl Inpulse 200 with rekordbox 7

[GitHub repository](https://github.com/nkai7/rekordbox-inpulse-200) · [Report an issue](https://github.com/nkai7/rekordbox-inpulse-200/issues) · [Build from source](#build-from-source)

A MIDI mapping and a small Mac helper for the original **DJControl Inpulse 200**. The helper translates wheel movements, Vinyl and Loop Out. The other controls go straight to rekordbox.

Tested on an Apple silicon Mac with the original controller. The latest change strengthens beat nudges. The MK2, Windows and other Mac setups are untested. This is an independent project. You need rekordbox MIDI access through your own account or eligible hardware.

## Start a session

1. Quit DJUCED with **⌘Q**. Plug in the Inpulse 200 before opening rekordbox.
2. Double-click **Start.command** beside this README. Keep its Terminal window open while you mix. For the source ZIP, [build the helper first](#build-from-source).
3. Use **Performance** mode. Load a track and start at low volume. Test Play, Cue and the outer edge of a wheel before mixing.
4. Quit rekordbox with **⌘Q** when done. The helper stops with it. You can then open DJUCED.

If rekordbox is already open, the launcher can attach the helper. For the first setup or to restore a missing mapping, quit rekordbox first. Run one copy of the launcher at a time.

## Beatmatch and scratch

**Leave Vinyl lit** to use the edge and top differently.

| Action | Result |
| --- | --- |
| Turn the vertical edge clockwise while playing | Catch up a little. The track returns to its normal speed when you stop turning. |
| Turn the edge counterclockwise | Let the other track catch up. |
| Press and turn the top with Vinyl lit | Scratch forward or backward. Lift to resume a playing track. A paused track stays where you leave it. |
| Turn either surface with Vinyl off | Nudge the beat without scratching. |
| Hold Shift and turn | Search through the track. |
| Move the tempo slider | Set a lasting speed change. |

For manual beatmatching, turn **Beat Sync** off. **Q** can stay on for cues and loops. To change scratch travel, edit [ScratchSpeed.txt](Helper/ScratchSpeed.txt) and relaunch. The default is 100. A value of 50 halves the travel. The accepted range is 10 to 300. This also affects Shift search and leaves nudges alone.

## Buttons and mixer

| Control | Action |
| --- | --- |
| Browse, press, Shift + press | Select, go forward, go back |
| Shift + turn Browse, Load | Zoom the waveform, load the selected track |
| Play, Cue, Sync | Play or pause, set or return to cue, sync |
| Shift + Cue, Shift + Sync, Shift + Vinyl | Track start, master deck, Master Tempo |
| Tap IN, then OUT | Set loop start and end. Press OUT again to exit. |
| Hold IN, Shift + Play | Four-beat loop, exit or re-enter a loop |
| Shift + IN or OUT | Halve or double the loop |
| Hot Cue pads, Shift + pad | Trigger A through D, delete that cue |
| Roll pads | Select 1, 2, 4 or 8 beat loops. These are latched loops. |
| Other pad banks | Pad FX 1 and Sampler |
| Gain, High, Low, Filter | Adjust the channel. Select Filter as the Color FX. |
| Channel faders and crossfader | Set channel levels and blend the decks |
| Small headphone button above each fader | Select the channel for headphone monitoring |
| Assistant | Open Related Tracks |

For a paused Hot Cue that stops and returns when you lift your finger, enable **Gate Cue** under Controller → Deck → HOT CUE. On a playing track the pad jumps and playback continues. Energy, the Beatmatch Guide arrows and level meters are unmapped.

## Mac speakers and private headphones

Plug headphones into the controller's front jack. In rekordbox preferences choose **Audio → Inpulse Cue** and use the internal mixer. Under **Input/Output** (Eingang/Ausgang), check the channel pairs.

| Output | Channels |
| --- | --- |
| Mac speakers, master | 1 and 2 |
| Rear RCA, unused in this setup | 3 and 4 |
| Controller headphones | 5 and 6 |

Turn off MASTER headphone monitoring and move the headphone mix to CUE. Lower the incoming deck's channel fader, press its small headphone button, then slowly raise the headphone knob. The cue stays audible with the fader down. For a private preview, light only the incoming deck's headphone button.

**Only channels 1 and 2 available?** Reconnect the controller before opening rekordbox. Select Inpulse Cue again and verify channels 5 and 6. Selecting Mac speakers alone leaves the controller headphones unavailable. The launcher keeps your choice of output.

If Inpulse Cue is missing, use the same sample rate for both devices. This setup used 44.1 kHz. From the project folder run `Helper/cue` to check the aggregate device. With both DJ apps closed, `Helper/cue --create` creates it if missing. It keeps the system default output unchanged. Choose the channel pairs above in rekordbox.

For automatic cue monitoring after a fresh install, quit rekordbox and copy [Monitor.csv](Helper/tests/diagnostics/Monitor.csv) to the MIDI folder below as `Inpulse Monitor.midi.csv` only if absent. On a fresh launch the helper checks this profile and the saved routing before setting headphone mix to CUE and switching off MASTER monitoring on idle decks.

## Troubleshooting

- **Buttons work but wheels do nothing.** Launch with Start.command and keep Terminal open. After unplugging the controller, quit rekordbox, reconnect and relaunch.
- **Nothing responds.** Check MIDI access and Performance mode. To import manually, export existing mappings first, choose DJControl Inpulse 200 in MIDI and import [Inpulse200.csv](Helper/Inpulse200.csv). Close the MIDI window.
- **SX port already active.** The helper uses a virtual MIDI port named PIONEER DDJ-SX and the built-in mapping. Close the other helper or disconnect a physical SX. Leave that port's mapping unchanged.
- **A stem sounds thin.** Compare with all four parts enabled. For separation quality select the sound quality priority option under Extensions → STEMS. Changing the mode can unload tracks.

## Build from source

This project expects macOS, Python 3 at `/usr/bin/python3`, Apple command line developer tools and rekordbox at `/Applications/rekordbox 7/rekordbox.app`. From the extracted project folder run

```sh
make -C Helper probe wheels monitor cue
make -C Helper test
```

The tests run offline. They check mappings, startup, routing, loops, nudge limits, scratch timing and release behavior. Some reference checks use locally installed DJUCED and rekordbox files and skip if those are unavailable. No music or account data is needed.

## Maintaining the project

The public repository is [nkai7/rekordbox-inpulse-200](https://github.com/nkai7/rekordbox-inpulse-200). The default branch is `main`. Work in a Git checkout so changes can be reviewed and published. A downloaded ZIP is a snapshot.

1. Check `git remote -v` and `git status -sb` before editing. Preserve unrelated local changes.
2. Update the controls guide when behavior changes. If you edit `Helper/mapping.py`, regenerate the CSV with `python3 -B Helper/mapping.py`.
3. Run the build and tests above. For changes to wheel response or audio, record which checks you performed on hardware.
4. Stage the intended source and documentation files by name and check `git diff --cached`. Keep music, settings, logs, backups and compiled programs local.
5. Maintainers can publish reviewed commits with `git push origin main` and check the result on GitHub. Contributors can open a pull request from a fork.

## Restore or remove

The Mac backup ZIP includes the compiled helpers. Extract it into a separate folder, quit both DJ apps and use its Start.command. Keep the Helper folder beside the launcher. Check your output pairs and Gate Cue after a fresh install. These settings live in rekordbox.

The MIDI folder is `~/Library/Application Support/Pioneer/rekordbox6/MidiMappings/`. The launcher installs a missing or empty controller profile and recognizes specific older versions. It preserves custom edits. Previous mappings are backed up in the neighboring InpulseBackup folder when replaced.

To remove the integration, quit both apps, move the DJControl Inpulse 200 and Inpulse Monitor MIDI profiles you installed out of that folder and restore any previous mappings from your backup. Select your preferred audio device. No background login item is required.

## References

[Hercules MIDI chart](https://ts.hercules.com/download/sound/manuals/DJC_Inpulse200/DJControlInpulse200_MIDI_Commands_V_1_0.pdf) · [Hercules manual](https://ts.hercules.com/download/sound/manuals/DJC_Inpulse200/DJControl_Inpulse_200_User_Manual_EN.pdf) · [rekordbox MIDI Learn](https://cdn.rekordbox.com/files/20241203210623/rekordbox7.0.5_midi_learn_operation_guide_EN.pdf) · [Mac aggregate devices](https://support.apple.com/en-us/102171)

The wheel translation was informed by [RekordJog](https://github.com/timkondratev/RekordJog), the [Mixxx DDJ-SX implementation](https://github.com/mixxxdj/mixxx/blob/main/res/controllers/Pioneer-DDJ-SX-scripts.js) and measurements on the Inpulse 200.
