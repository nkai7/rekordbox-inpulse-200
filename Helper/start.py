"""User-initiated launcher. Leaves the selected output device alone."""
import fcntl
import os
import select
from pathlib import Path
import subprocess
import sys
from xml.etree.ElementTree import ParseError

from mapping import HERE, physical
from setup import FOLDER, install, archive_old, rows
import route_audio

REKORDBOX = Path("/Applications/rekordbox 7/rekordbox.app")


def running(name):
    status = subprocess.run(["/usr/bin/pgrep", "-x", name], stdout=subprocess.DEVNULL).returncode
    if status not in (0, 1):
        raise OSError("Could not check running DJ software.")
    return status == 0


def cue_enabled():
    # Use only the original helper mapping, never send to a customized one.
    try:
        route_audio.check(route_audio.FILE.read_bytes())
        name = 'Inpulse Monitor'
        actual = rows((FOLDER / (name + '.midi.csv')).read_bytes(), name)
        expected = rows((HERE / 'tests/diagnostics/Monitor.csv').read_bytes(), name)
        return actual == expected and (HERE / 'monitor').is_file()
    except (OSError, KeyError, ValueError, ParseError):
        return False


def midi_ready(app, helper):
    # Wait for the actual SX connection. An early monitor port can be reset
    # during device discovery, which would re-enable master monitoring.
    for _ in range(160):
        if app.poll() is not None or helper.poll() is not None:
            return False
        if select.select([helper.stdout], [], [], .25)[0]:
            return helper.stdout.readline().strip() == "Received rekordbox feedback."
    return False


def launch(already_open, helper):
    command = ["/usr/bin/open", "-W", str(REKORDBOX)]
    if already_open or not cue_enabled():
        subprocess.run(command, check=True)
        return
    with subprocess.Popen(command) as app:
        try:
            if midi_ready(app, helper):
                subprocess.run([HERE / 'monitor', '--startup'], timeout=45, check=True,
                               stdout=subprocess.DEVNULL)
            else:
                print('No MIDI confirmation. Check MASTER headphone monitoring.', flush=True)
        except (OSError, subprocess.SubprocessError):
            print('Check the MASTER headphone light in rekordbox.', flush=True)
        if app.wait():
            raise OSError("Could not open rekordbox.")


def start():
    if running("DJUCED"):
        raise SystemExit("Quit DJUCED with Command-Q, then open Start.command again.")
    if not REKORDBOX.is_dir():
        raise SystemExit("rekordbox 7 was not found in Applications.")
    already_open = running("rekordbox")
    with (HERE / "wheels").open("rb") as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            raise SystemExit("The wheel helper is already running. Stop it with Control-C first.")
        subprocess.run([HERE / "probe"], check=True, stdout=subprocess.DEVNULL)
        if not already_open:
            try:
                install(FOLDER, physical())
                archive_old(FOLDER)
            except ValueError as err:
                print(err)
        env = os.environ.copy()
        env["INPULSE_SCRATCH_PERCENT"] = (HERE / "ScratchSpeed.txt").read_text().strip()
        helper = subprocess.Popen([HERE / "wheels"], stdout=subprocess.PIPE, text=True, env=env)
        try:
            line = helper.stdout.readline()
            if not line:
                raise SystemExit("Could not start Inpulse Wheels.")
            print(line.strip())
            print("Keep this window open while mixing.", flush=True)
            # Register the virtual port before starting the app. -W waits for exit.
            launch(already_open, helper)
        finally:
            if helper.poll() is None:
                helper.terminate()
            helper.wait(timeout=3)
            helper.stdout.close()


if __name__ == "__main__":
    try:
        start()
    except KeyboardInterrupt:
        print("Wheel helper stopped.")
    except (OSError, subprocess.SubprocessError) as error:
        sys.exit(str(error))
