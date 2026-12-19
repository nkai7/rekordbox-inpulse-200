import unittest

import route_audio as audio


def fixture():
    props = (b'deviceType="CoreAudio" audioOutputDeviceName="MacBook Air-Lautsprecher" '
             b'audioInputDeviceName="" audioDeviceRate="44100.0" audioDeviceBufferSize="128" '
             b'audioDeviceInChans="0" audioDeviceOutChans="11"')
    # The original Mac speaker profile routed the cue onto the master.
    return (b'<PROPERTIES><VALUE name="audioDeviceManager"><DEVICESETUP ' + props +
            b'/></VALUE><VALUE name="audioDeviceManager_PerformanceMode_-895604159">'
            b'<DEVICESETUP ' + props + b' BufferSize="128" SampleRate="44100.0" Date="1" '
            b'MixerMode_Is_Internal="1" OutputChannel_Master_L="0" OutputChannel_Master_R="1" '
            b'OutputChannel_Cue_L="0" OutputChannel_Cue_R="1" OutputChannel_Booth_L="-1" '
            b'OutputChannel_Booth_R="-1"/></VALUE></PROPERTIES>')


class Routing(unittest.TestCase):
    def test_separate_outputs(self):
        original = fixture()
        new = audio.routed(original)
        self.assertEqual(audio.routed(new), new)
        label = 'audioDeviceManager_PerformanceMode_-543370905'
        settings = audio.settings(new, label)
        self.assertEqual(settings['audioOutputDeviceName'], 'Inpulse Cue')
        self.assertEqual(settings['audioDeviceBufferSize'], '128')
        for field, left, right in [('Master','0','1'),('Cue','4','5'),('Booth','-1','-1')]:
            self.assertEqual(settings[f'OutputChannel_{field}_L'], left)
            self.assertEqual(settings[f'OutputChannel_{field}_R'], right)
        self.assertIn(audio.section(original, audio.key(audio.MAC)), new)

    def test_reject_speaker_leak_and_missing_channels(self):
        good = audio.routed(fixture())
        for broken in (good.replace(b'Cue_L="4"', b'Cue_L="0"'),
                       good.replace(b'OutChans="111111"', b'OutChans="11"')):
            with self.assertRaises(ValueError):
                audio.check(broken)
            audio.check(audio.routed(broken))

    def test_preserve_other_device(self):
        with self.assertRaises(ValueError):
            audio.routed(fixture().replace(audio.MAC.encode(), b'External Speakers', 1))
