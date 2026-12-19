import contextlib
import csv
import io
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch, MagicMock
from xml.etree import ElementTree

import start
from mapping import HARDWARE, HERE, physical
from setup import install, rows, archive_old

DJUCED = Path("/Applications/DJUCED/DJUCED.app/Contents/Resources/midi/Hercules DJ Inpulse 200.djm")
RB = start.REKORDBOX / "Contents/Resources/MidiMappings"


class Profiles(unittest.TestCase):
    def test_rekordbox_round_trip(self):
        fixture = (HERE / "tests/rekordbox-roundtrip.csv").read_bytes()
        previous = rows(fixture, "Inpulse Check")
        unchanged = [r for r in previous if r[0] not in ("Quantize", "LoopOut", "4BeatLoop")]
        current = rows(physical().encode(), HARDWARE)
        self.assertEqual(unchanged, [r for r in current if r[0] != "4BeatLoopLongPress"])
        self.assertIn(("910B","920B"),[r[4:6] for r in current if r[0]=="4BeatLoopLongPress"])
        self.assertEqual((HERE / "Inpulse200.csv").read_bytes(), physical().encode())

    def test_controller(self):
        inputs = {code: r[0] for r in physical().rows for code in r[3:8] if code}
        self.assertEqual(len(inputs), 100)
        # Physical status dump B0 7F 7F from this unit. Exclude hardware volume controls.
        expected = {"B000"}
        for deck in (1, 2):
            expected.update(f"B{deck}0{x}" for x in (0, 1, 2, 4, 5, 8))
            self.assertEqual(inputs[f"9{deck}07"], "PlayPause")
            self.assertEqual(inputs[f"9{deck}06"], "Cue")
            self.assertEqual(inputs[f"9{deck}0D"], "Load")
            self.assertEqual(inputs[f"9{deck}0C"], "HeadphoneCue")
            self.assertEqual(inputs[f"9{deck+5}00"], "PAD1_HotCue")
            self.assertEqual(inputs[f"9{deck+5}08"], "PAD1_HotCue+Shift")
        cc = {v for r in physical().rows if r[2] == "KnobSliderHiRes" for v in r[3:8] if v}
        self.assertEqual(cc, expected)
        for v in cc:
            self.assertIn(bytes.fromhex(v)[:1] + bytes([int(v[2:],16)+32]), physical().used)
        for code in ("910A", "920A", "9103", "9203", "9108", "9208", "B109", "B209", "B10A", "B20A"):
            self.assertNotIn(code, inputs)

    def test_vinyl_migration(self):
        with tempfile.TemporaryDirectory() as d, contextlib.redirect_stdout(io.StringIO()):
            folder = Path(d) / "MidiMappings"
            folder.mkdir()
            dest = folder / (HARDWARE + ".midi.csv")
            before = (HERE / "tests/rekordbox-roundtrip.csv").read_bytes().replace(b"Inpulse Check", HARDWARE.encode())
            dest.write_bytes(before)
            install(folder, physical())
            self.assertEqual(dest.read_bytes(), physical().encode())
            self.assertEqual((folder.parent / "InpulseBackup" / (dest.name + ".before-vinyl")).read_bytes(), before)
            legacy = folder / "Inpulse Wheels.midi.csv"
            legacy.write_bytes((HERE / "tests/diagnostics/previous-wheels.csv").read_bytes())
            archive_old(folder)
            self.assertFalse(legacy.exists())

    @unittest.skipUnless(DJUCED.exists(), "DJUCED reference unavailable")
    def test_djuced(self):
        reference = ElementTree.parse(DJUCED)
        known = {bytes.fromhex(item.attrib["message"][:5]) for c in reference.iter("control")
                 for item in c if item.tag in ("input", "lsbit-input")}
        # The hardware manual also lists the FX / Sampler mode keys and Shift-Vinyl.
        known.update(bytes.fromhex(x) for x in ("9111","9112","9211","9212","9403","9503"))
        self.assertFalse(physical().used - known)

    @unittest.skipUnless(DJUCED.exists(), "DJUCED reference unavailable")
    def test_action_and_deck_for_each_control(self):
        # Check the physical label for every action, not just valid addresses.
        controls = {}
        for element in ElementTree.parse(DJUCED).iter("control"):
            for item in element.findall("input"):
                name = item.attrib["message"][:5].replace(" ", "").upper()
                controls.setdefault(name, set()).add(element.attrib["name"])
        global_names = dict(Browse="BROWSE", Forward="FILES/FOLDER", Back="BROWSE_MAIN",
                            RelatedTracks="ASSIST", CrossFader="XFADER", Zoom="BROWSE_FAST")
        deck_names = dict(Load="LOAD", ChannelFader="VOL", EQLow="LOW", EQHigh="HIGH",
                          Gain="GAIN", TempoSlider="PITCH", CFXParameterCH1="FILTER",
                          CFXParameterCH2="FILTER", PlayPause="PLAY", Cue="CUE", Sync="SYNC",
                          HeadphoneCue="PFL", LoopIn="LOOP_IN", ReloopExit="PLAY_SH",
                          LoopHalf="LOOP_IN_SH", LoopDouble="LOOP_OUT_SH", Master="MASTER",
                          JumpToTrackStart="CUE_SH", HotCue="HOTCUE_TAB", BeatLoop="LOOP_ROLL_TAB",
                          **{"4BeatLoopLongPress":"LOOP_4_BEAT"})
        for n in range(1, 5):
            for mode, pad in (("HotCue","HC"), ("HotCue+Shift","DELETE_HC"), ("PadFx1","PADFX"),
                              ("Sampler","SAMPLE"), ("Sampler+Shift","SHIFT_SAMPLE")):
                deck_names[f"PAD{n}_{mode}"] = f"{pad}{n}"
            deck_names[f"BeatLoop{2**(n-1)}"] = f"ROLL{n}"
        # These keys appear only in the original Hercules chart.
        extra = {"MasterTempo": ("9403", "9503"), "PadFx1": ("9111", "9211"),
                 "Sampler": ("9112", "9212")}
        checked = 0
        for row in physical().rows:
            action = row[0]
            if action in extra:
                self.assertEqual(tuple(row[4:6]), extra[action])
                checked += 2
            elif action in global_names:
                self.assertIn(global_names[action], controls[row[3]])
                checked += 1
            else:
                for index, side in enumerate("AB"):
                    if action.startswith("CFXParameterCH"):
                        if int(action[-1]) != index + 1:
                            continue
                        address = row[3]
                    else:
                        address = row[4+index]
                    self.assertIn(f"{deck_names[action]}_{side}", controls[address], action)
                    checked += 1
        self.assertEqual(checked, 100)
        for side, deck in enumerate("AB", 1):
            for address, label in ((f"9{side}08","JOG_TOUCH"), (f"B{side}09","JOG_bend"),
                                   (f"B{side}0A","JOG_SCRATCH"), (f"9{side}0A","LOOP_OUT"),
                                   (f"9{side}03","ScratchON_OFF"), (f"9{side}04","SHIFT")):
                self.assertIn(f"{label}_{deck}", controls[address])

    @unittest.skipUnless(RB.exists(), "rekordbox reference unavailable")
    def test_functions(self):
        known = set()
        for source in RB.glob("*.midi.csv"):
            with source.open(encoding="utf-8-sig", errors="replace") as f:
                known.update((r[0], r[2]) for r in csv.reader(f) if len(r) >= 3)
        self.assertFalse({(r[0], r[2]) for r in physical().rows} - known)

        with (RB / "PIONEER DDJ-SX.midi.csv").open() as f:
            sx = {r[3]:r[0] for r in csv.reader(f) if len(r) > 5 and r[4:6] == ["0","1"] and r[3]}
        for code, func in (("9036","JogTouch"), ("B022","JogScratch"), ("B023","JogPitchBend"),
                           ("B021","WheelPitchBend"), ("9017","Vinyl"), ("B01F","JogSearch"),
                           ("9011","LoopOut"), ("904D","ReloopExit"), ("9014","AutoLoop")):
            self.assertEqual(sx[code], func)

    def test_existing_edits(self):
        with tempfile.TemporaryDirectory() as d, contextlib.redirect_stdout(io.StringIO()):
            root = Path(d)
            folder = root / "MidiMappings"
            folder.mkdir()
            file = folder / (HARDWARE + ".midi.csv")
            original = ("@file,1," + HARDWARE).encode()
            file.write_bytes(original)
            install(folder, physical())
            self.assertEqual(file.read_bytes(), physical().encode())
            self.assertEqual((root / "InpulseBackup" / (file.name + ".original")).read_bytes(), original)
            stamp = file.stat().st_mtime_ns
            install(folder, physical())
            self.assertEqual(file.stat().st_mtime_ns, stamp)
            custom = file.read_bytes().replace(b"9107", b"9142")
            file.write_bytes(custom)
            with self.assertRaises(ValueError):
                install(folder, physical())
            self.assertEqual(file.read_bytes(), custom)

    def test_monitor_startup(self):
        with patch.object(start, "cue_enabled", return_value=True), patch.object(start, "subprocess") as proc, \
                patch.object(start.select, "select", return_value=([1], [], [])):
            proc.Popen.return_value.__enter__.return_value.wait.return_value = 0
            proc.Popen.return_value.__enter__.return_value.poll.return_value = None
            helper = MagicMock()
            helper.poll.return_value = None
            helper.stdout.readline.return_value = "Received rekordbox feedback.\n"
            start.launch(False, helper)
            self.assertEqual(proc.run.call_args.args[0], [HERE / "monitor", "--startup"])
            proc.reset_mock()
            start.launch(True, helper)
            proc.Popen.assert_not_called()
            self.assertEqual(proc.run.call_args.args[0][0], "/usr/bin/open")
            helper.stdout.readline.return_value = ""
            self.assertFalse(start.midi_ready(proc.Popen.return_value.__enter__.return_value, helper))

    @patch.object(start, "cue_enabled", return_value=False)
    @patch.object(start, "REKORDBOX", HERE)  # Directory representing the app on a clean build host.
    def test_startup_order(self, _cue):
        # Test startup on a private file while the live helper owns its own lock.
        with tempfile.TemporaryDirectory() as tmp, patch.object(start, "HERE", Path(tmp)), \
                patch.object(start, "running", return_value=False), patch.object(start, "install") as put, \
                patch.object(start, "archive_old"), patch.object(start, "subprocess") as proc, contextlib.redirect_stdout(io.StringIO()):
            (start.HERE / "wheels").touch()
            (start.HERE / "ScratchSpeed.txt").write_text("100")
            helper = MagicMock()
            helper.stdout.readline.return_value = "Connected"
            helper.poll.return_value = None
            proc.Popen.return_value = helper
            start.start()
            self.assertEqual([a.args[1].name for a in put.call_args_list], [HARDWARE])
            self.assertEqual([c[0] for c in proc.mock_calls if c[0] in ("run","Popen")], ["run","Popen","run"])
            helper.terminate.assert_called_once()
        with patch.object(start, "running", return_value=True), patch.object(start, "install") as put:
            with self.assertRaises(SystemExit):
                start.start()
            put.assert_not_called()
