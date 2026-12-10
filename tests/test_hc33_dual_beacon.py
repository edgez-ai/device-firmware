#!/usr/bin/env python3
"""Exercise the shared raw-Beacon parser against S1G and real Mesh frames."""
from pathlib import Path
import os
import subprocess
import tempfile
ROOT=Path(__file__).resolve().parents[1]
MESH=Path(os.environ.get('EDGEZ_HALOW_MESH_SOURCE_ROOT',ROOT.parent/'edgez-halow-mesh'))
if __name__=='__main__':
    with tempfile.TemporaryDirectory() as folder:
        output=Path(folder)/'beacons'
        subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined',
            '-I'+str(ROOT/'firmware/experiments/hc33_ap_mesh_probe/main'),'-I'+str(MESH/'include'),
            '-I'+str(ROOT/'firmware/platforms/mm-iot-zephyr/submodules/edgez-rf-api/include'),
            str(ROOT/'tests/native/hc33_dual_beacon.c'),
            str(ROOT/'firmware/experiments/hc33_ap_mesh_probe/main/beacon_parser.c'),
            str(MESH/'common/src/edgez_mesh_beacon.c'),'-o',str(output)],check=True)
        subprocess.run([str(output)],check=True)
