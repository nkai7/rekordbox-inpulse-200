"""Build the Inpulse 200 MIDI Learn profile. Uses the Python standard library."""
from pathlib import Path
import csv
import io

HERE = Path(__file__).resolve().parent
HARDWARE = "DJControl Inpulse 200"
HEADER = "#name,function,type,input,deck1,deck2,deck3,deck4,output,deck1,deck2,deck3,deck4,option,comment".split(",")


class Mapping:
    def __init__(self, name):
        self.name = name
        self.rows = []
        self.used = set()

    def add(self, action, code, kind="Button", *, led=False, option="", label=""):
        # A string is global. A pair is one absolute MIDI address per deck.
        controls = [code, "", "", "", ""] if isinstance(code, str) else ["", *code, "", ""]
        if len(controls) != 5:
            raise ValueError(controls)
        for address in filter(None, controls):
            midi = bytes.fromhex(address)
            if len(midi) != 2 or midi[1] >= 128 or midi[0] >> 4 != (9 if kind in ("Button", "Pad") else 11):
                raise ValueError(address)
            messages = {midi}
            if kind == "KnobSliderHiRes":
                if midi[1] >= 32:
                    raise ValueError("Not a high-resolution CC pair")
                messages.add(bytes([midi[0], midi[1] + 32]))
            if self.used & messages:
                raise ValueError(f"Duplicate MIDI input {address}")
            self.used.update(messages)
        self.rows.append([action, "", kind, *controls, *(controls if led else [""] * 5), option, label])

    def encode(self):
        stream = io.StringIO(newline="")
        writer = csv.writer(stream)
        writer.writerow(["@file", "1", self.name])
        writer.writerow(HEADER)
        writer.writerows(self.rows)
        return stream.getvalue().encode("ascii")


def pair(status, number):
    return tuple(f"{s:02X}{number:02X}" for s in (status, status + 1))


def physical():
    m = Mapping(HARDWARE)
    m.add("Browse", "B001", "Rotary", label="Browse")
    m.add("Forward", "9000", label="Open folder or focus track list")
    m.add("Back", "9300", label="Shift + Browse")
    m.add("Zoom", "B301", "Rotary", label="Shift + turn Browse")
    m.add("RelatedTracks", "9003", label="Assistant")
    m.add("Load", pair(0x91, 13))
    m.add("CrossFader", "B000", "KnobSliderHiRes", option="Fast")
    # Master and headphone volume knobs on this model are hardware attenuators.
    # Do not multiply their gain by also linking software master volume.
    for action, cc in (("ChannelFader", 0), ("EQLow", 2), ("EQHigh", 4),
                       ("Gain", 5), ("TempoSlider", 8)):
        m.add(action, pair(0xB1, cc), "KnobSliderHiRes", option="Fast")
    for deck in (1, 2):
        m.add(f"CFXParameterCH{deck}", f"B{deck}01", "KnobSliderHiRes", option="Fast", label="Filter")
    for action, note, option in (("PlayPause", 7, "Fast;Priority=50"), ("Cue", 6, "Fast;Priority=50"),
                                 ("Sync", 5, "Blink=600"), ("HeadphoneCue", 12, ""),
                                 ("LoopIn", 9, "Fast")):
        m.add(action, pair(0x91, note), led=True, option=option)
    # OUT is routed in wheels.c according to the live loop state.
    m.add("4BeatLoopLongPress", pair(0x91, 11), option="Fast", label="Hold IN")
    m.add("ReloopExit", pair(0x94, 7), option="Fast", label="Shift + Play")
    m.add("LoopHalf", pair(0x94, 9), label="Shift + IN")
    m.add("LoopDouble", pair(0x94, 10), label="Shift + OUT")
    m.add("Master", pair(0x94, 5), led=True, label="Shift + Sync")
    m.add("JumpToTrackStart", pair(0x94, 6), label="Shift + Cue")
    # The platter helper exclusively owns 91/92 03 (Vinyl switch and LEDs).
    m.add("MasterTempo", pair(0x94, 3), label="Shift + Vinyl")
    # The firmware changes the note numbers itself. No software Shift latch.
    for index, mode in enumerate(("HotCue", "BeatLoop", "PadFx1", "Sampler")):
        m.add(mode, pair(0x91, 15 + index))
    for i in range(4):
        pad = f"PAD{i+1}_"
        for mode, base in (("HotCue", 0), ("HotCue+Shift", 8), ("PadFx1", 32),
                           ("Sampler", 48), ("Sampler+Shift", 56)):
            m.add(pad + mode, pair(0x96, base + i), "Pad", led=True, option="Fast")
        m.add(f"BeatLoop{2**i}", pair(0x96, 16 + i), led=True, label="Roll bank")
    return m


if __name__ == "__main__":
    (HERE / "Inpulse200.csv").write_bytes(physical().encode())
