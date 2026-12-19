"""Safely install the Inpulse MIDI profile. Never overwrite a user's edits."""
import csv
import os
from pathlib import Path
import tempfile
from mapping import HERE, HARDWARE, physical

FOLDER = Path.home() / "Library/Application Support/Pioneer/rekordbox6/MidiMappings"


def rows(data, name):
    """Allow rekordbox's sorting, pad alias and trailing option separators."""
    records = list(csv.reader(data.decode("ascii").splitlines()))
    if not records or records[0] != ["@file", "1", name]:
        raise ValueError(f"Unexpected device in {name} mapping")
    commands = []
    for row in records[1:]:
        if not row or row[0].startswith("#"):
            continue
        if len(row) != 15:
            raise ValueError("Wrong number of CSV fields")
        if row[2] == "DdjSxPad":
            row[2] = "Pad"
        row[13] = row[13].rstrip(";")
        commands.append(tuple(row))
    return sorted(commands)


def install(folder, mapping):
    name = mapping.name
    expected = mapping.encode()
    dest = folder / (name + ".midi.csv")
    if dest.is_symlink():
        raise ValueError(f"Refusing symbolic link {dest}")
    before = dest.read_bytes() if dest.exists() else None
    suffix = ".original"
    if before is not None and rows(before, name):
        old = rows(before, name)
        if old == rows(expected, name):
            print(f"{name} already installed")
            return
        # Only the exact old mapping may be upgraded. Never undo user edits.
        previous = rows((HERE / "tests/rekordbox-roundtrip.csv").read_bytes(), "Inpulse Check")
        interim = [r for r in previous if r[0] != "Quantize"]
        if name != HARDWARE or old not in (previous, interim):
            raise ValueError(f"Existing custom mapping left untouched: {dest}")
        suffix = ".before-vinyl"
    if before is not None:
        backup = folder.parent / "InpulseBackup" / (dest.name + suffix)
        backup.parent.mkdir(exist_ok=True)
        if not backup.exists():
            with backup.open("xb") as f:
                f.write(before)
    with tempfile.NamedTemporaryFile(dir=folder, delete=False) as stream:
        staging = Path(stream.name)
        stream.write(expected)
    try:
        if (dest.read_bytes() if dest.exists() else None) != before:
            raise RuntimeError(f"{dest} changed during install")
        os.replace(staging, dest)
    finally:
        staging.unlink(missing_ok=True)
    if dest.read_bytes() != expected:
        raise RuntimeError(f"Could not verify {dest}")
    print(f"Installed and verified {dest}")


def archive_old(folder):
    for name, ref in (("Inpulse Wheels", "previous-wheels.csv"), ("Inpulse Decks", "Decks.csv"),
                      ("Inpulse Loops", "Loops.csv")):
        target = folder / (name + ".midi.csv")
        if target.is_symlink() or not target.is_file():
            continue
        expected = (HERE / "tests/diagnostics" / ref).read_bytes()
        data = target.read_bytes()
        if rows(data, name) != rows(expected, name):
            print("Keeping customized profile", name)
            continue
        backup = folder.parent / "InpulseBackup" / (target.name + ".retired")
        backup.parent.mkdir(exist_ok=True)
        if not backup.exists() and target.read_bytes() == data:
            target.rename(backup)
            print("Archived", name)


if __name__ == "__main__":
    import subprocess
    if subprocess.run(["/usr/bin/pgrep", "-x", "rekordbox"], stdout=subprocess.DEVNULL).returncode != 1:
        raise SystemExit("Quit rekordbox before updating the user profile.")
    if not FOLDER.is_dir():
        raise SystemExit("Connect the Inpulse 200 and open rekordbox Performance mode once.")
    install(FOLDER, physical())
    archive_old(FOLDER)
