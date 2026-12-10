# SPDX-License-Identifier: Apache-2.0
Import("env")
import os
os.environ["PIP_ONLY_BINARY"] = "cryptography"
from pathlib import Path
root = Path(env.subst("$PROJECT_DIR")).resolve().parents[1]
os.environ["MORSE_ZEPHYR_MODULE"] = str(root / "platforms/mm-iot-zephyr")
exec(compile((root / "scripts/pre_build_nrf54.py").read_text(), str(root / "scripts/pre_build_nrf54.py"), "exec"))

os.environ["AP_MESH_ZEPHYR_ROOT"] = env.PioPlatform().get_package_dir("framework-zephyr-nrf54l15")

dtim_period = int(env.GetProjectOption("custom_dtim_period", "0"))
if not 0 <= dtim_period <= 255:
    raise ValueError("custom_dtim_period must be 0 (SDK default) or 1..255")
os.environ["AP_MESH_DTIM_PERIOD"] = str(dtim_period)
