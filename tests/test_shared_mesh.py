#!/usr/bin/env python3
"""Check shared RX ownership and debug beacon capabilities using the real encoder."""
from pathlib import Path
import os
import subprocess
import tempfile
ROOT = Path(__file__).resolve().parents[1]
MESH = Path(os.environ.get('EDGEZ_HALOW_MESH_SOURCE_ROOT', ROOT.parent / 'edgez-halow-mesh'))
if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as folder:
        output = Path(folder) / 'shared-policy'
        subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined',
            '-I'+str(ROOT/'firmware/experiments/ap_mesh_us915/src'),
            '-I'+str(MESH/'include'),
            '-I'+str(ROOT/'firmware/platforms/mm-iot-zephyr/submodules/edgez-rf-api/include'),
            str(ROOT/'tests/native/shared_mesh_policy.c'),
            str(MESH/'common/src/edgez_mesh_beacon.c'), '-o', str(output)], check=True)
        subprocess.run([str(output)], check=True)
