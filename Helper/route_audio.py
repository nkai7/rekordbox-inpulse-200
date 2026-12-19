"""One-time routing for this Mac. The regular launcher never sets an output."""
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time
import xml.etree.ElementTree as ET

from mapping import HERE
from setup import FOLDER

FILE = FOLDER.parent / 'rekordbox3.settings'
DEVICE = 'Inpulse Cue'
MAC = 'MacBook Air-Lautsprecher'
ACTIVE = 'audioDeviceManager'


def key(name):
    value = 0
    for c in name:
        value = (31 * value + ord(c)) & 0xffffffff
    if value >= 2**31:
        value -= 2**32
    return ACTIVE + '_PerformanceMode_' + str(value)


def section(data, name):
    matches = re.findall(rb'<VALUE name="' + re.escape(name.encode()) +
                         rb'">\s*<DEVICESETUP\s+[^>]+/>\s*</VALUE>', data)
    if len(matches) != 1:
        raise ValueError(f'Expected one {name} device entry')
    return matches[0]


def edit(block, **fields):
    for field, value in fields.items():
        block, count = re.subn(rb'(\b' + field.encode() + rb'=")[^"]*"',
                               lambda m: m[1] + value.encode() + b'"', block)
        if count != 1:
            raise ValueError('Unexpected device field ' + field)
    return block


def settings(data, name):
    entry = ET.fromstring(section(data, name)).find('DEVICESETUP')
    return entry.attrib


ROUTING = dict(MixerMode_Is_Internal='1', OutputChannel_Master_L='0',
               OutputChannel_Master_R='1', OutputChannel_Cue_L='4',
               OutputChannel_Cue_R='5', OutputChannel_Booth_L='-1',
               OutputChannel_Booth_R='-1')


def check(data):
    root = ET.fromstring(data)
    for label in (ACTIVE, key(DEVICE)):
        if len(root.findall(f'VALUE[@name="{label}"]')) != 1:
            raise ValueError(f'Missing or duplicate audio profile {label}')
        cfg = settings(data, label)
        if cfg['audioOutputDeviceName'] != DEVICE or int(cfg['audioDeviceOutChans'], 2) & 51 != 51:
            raise ValueError('Inpulse Cue outputs 1/2 and 5/6 must be active')
    if not ROUTING.items() <= cfg.items():
        raise ValueError('Unexpected master, booth or cue routing')


def routed(data):
    root = ET.fromstring(data)
    speaker = section(data, key(MAC))
    if settings(data, key(MAC))['audioOutputDeviceName'] != MAC:
        raise ValueError('Unexpected Mac speaker profile')
    current = section(data, ACTIVE)
    selected = settings(data, ACTIVE)
    if selected['audioOutputDeviceName'] not in (MAC, DEVICE) or selected['audioInputDeviceName']:
        raise ValueError('Another device is selected. Leaving it alone.')
    if selected['deviceType'] != 'CoreAudio' or float(selected['audioDeviceRate']) != 44100:
        raise ValueError('Expected CoreAudio at 44.1 kHz')
    try:
        check(data)
        return data
    except ValueError:
        pass
    # Keep all six Core Audio channels available. RCA (3/4) has no assignment.
    base = dict(audioOutputDeviceName=DEVICE, audioDeviceOutChans='111111',
                audioDeviceRate='44100.0', audioInputDeviceName='', audioDeviceInChans='0',
                audioDeviceBufferSize=selected['audioDeviceBufferSize'])
    changed = data.replace(current, edit(current, **base), 1)
    date = format(time.time_ns() // 1_000_000, '.12e').replace('e+', 'e')
    existing = root.find(f'VALUE[@name="{key(DEVICE)}"]') is not None
    src = section(data, key(DEVICE)) if existing else speaker
    dest = edit(src, name=key(DEVICE), **base, **ROUTING, SampleRate='44100.0',
                BufferSize=selected['audioDeviceBufferSize'], Date=date)
    if not existing:
        dest = speaker + (b'\r\n' if b'\r\n' in data else b'\n') + b'  ' + dest
    changed = changed.replace(src, dest, 1)
    check(changed)
    return changed


def require_closed():
    if subprocess.run(['/usr/bin/pgrep', '-x', 'rekordbox'], stdout=subprocess.DEVNULL).returncode != 1:
        raise SystemExit('Quit rekordbox before applying audio routing.')


def apply():
    require_closed()
    state = subprocess.check_output([HERE / 'cue'], text=True)
    if '44100 Hz' not in state:
        raise SystemExit('Expected 44.1 kHz on both devices.')
    if FILE.is_symlink():
        raise ValueError('Unexpected settings path')
    original = FILE.read_bytes()
    updated = routed(original)
    if original == updated:
        return
    folder = FILE.parent / 'InpulseBackup'
    folder.mkdir(exist_ok=True, mode=0o700)
    with tempfile.NamedTemporaryFile(dir=folder, prefix='before-cue-', suffix='.settings', delete=False) as backup:
        backup.write(original)
    print('Saved previous settings in', backup.name)
    with tempfile.NamedTemporaryFile(dir=FILE.parent, delete=False) as staging:
        staging.write(updated)
    path = Path(staging.name)
    try:
        require_closed()
        if FILE.read_bytes() != original or Path(backup.name).read_bytes() != original:
            raise RuntimeError('Settings changed. No changes installed.')
        os.replace(path, FILE)
    finally:
        path.unlink(missing_ok=True)


if __name__ == '__main__':
    if sys.argv[1:] == ['--apply']:
        apply()
    data = FILE.read_bytes()
    if sys.argv[1:] == ['--preview']:
        data = routed(data)
        print('Preview only.')
    check(data)
    print('Inpulse Cue in Performance mode. Master 1/2, headphones 5/6, booth off.')
