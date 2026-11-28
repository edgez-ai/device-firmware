#!/usr/bin/env python3
"""Exercise shared firmware models through the real Wakaama data/DM core under sanitizers."""
from pathlib import Path
import subprocess, tempfile, unittest
ROOT = Path(__file__).resolve().parents[1]
W = ROOT / 'third_party/wakaama'
class Geofence(unittest.TestCase):
    def test_models(self):
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / 'geofence'
            sources = [p for folder in ('core', 'data', 'coap', 'coap/er-coap-13') for p in sorted((W/folder).glob('*.c'))]
            subprocess.run(['cc', '-std=c11', '-D_POSIX_C_SOURCE=200809L', '-DLWM2M_CLIENT_MODE', '-DLWM2M_LITTLE_ENDIAN',
                '-DLWM2M_SUPPORT_TLV', '-DLWM2M_SUPPORT_SENML_JSON', '-DLWM2M_COAP_DEFAULT_BLOCK_SIZE=256',
                '-DLWM2M_COAP_MAX_MESSAGE_SIZE=1024', '-DLWM2M_COAP_DEFAULT_MAX_RETRANSMIT=4', '-DLWM2M_COAP_SEPARATE_TIMEOUT=15',
                '-fsanitize=address,undefined', '-g', '-I'+str(ROOT/'firmware/src'),
                *['-I'+str(W/p) for p in ('include','core','coap')],
                *map(str,[ROOT/'tests/native/geofence.c', ROOT/'firmware/src/geofence.c', ROOT/'firmware/src/geofence_geometry.c',
                    ROOT/'firmware/src/device_event.c', *sources]), '-lm', '-o', str(binary)], check=True)
            subprocess.run([str(binary)], check=True)
if __name__ == '__main__': unittest.main()
