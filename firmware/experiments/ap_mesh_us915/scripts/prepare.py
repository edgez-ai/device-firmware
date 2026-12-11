# SPDX-License-Identifier: Apache-2.0
Import("env")
import os
os.environ["PIP_ONLY_BINARY"] = "cryptography"
from pathlib import Path
root = Path(env.subst("$PROJECT_DIR")).resolve().parents[1]
os.environ["MORSE_ZEPHYR_MODULE"] = str(root / "platforms/mm-iot-zephyr")
exec(compile((root / "scripts/pre_build_nrf54.py").read_text(), str(root / "scripts/pre_build_nrf54.py"), "exec"))

source_root = Path(os.environ.get("EDGEZ_HALOW_MESH_SOURCE_ROOT", root.parents[1] / "edgez-halow-mesh")).resolve()
if not (source_root / "ports/zephyr/component.cmake").is_file():
    raise RuntimeError("EDGEZ_HALOW_MESH_SOURCE_ROOT must name an EdgeZ HaLow Mesh source checkout")
os.environ["EDGEZ_HALOW_MESH_SOURCE_ROOT"] = str(source_root)

os.environ["AP_MESH_ZEPHYR_ROOT"] = env.PioPlatform().get_package_dir("framework-zephyr-nrf54l15")

dtim_period = int(env.GetProjectOption("custom_dtim_period", "0"))
if not 0 <= dtim_period <= 255:
    raise ValueError("custom_dtim_period must be 0 (SDK default) or 1..255")
os.environ["AP_MESH_DTIM_PERIOD"] = str(dtim_period)

os.environ["AP_MESH_SHARED_DEBUG"] = env.GetProjectOption("custom_shared_mesh_debug", "0")
os.environ["AP_MESH_LIFECYCLE_CONTROL"] = env.GetProjectOption("custom_mesh_lifecycle", "0")
os.environ["AP_MESH_PREALLOCATE"] = env.GetProjectOption("custom_mesh_preallocate", "0")
os.environ["AP_MESH_FW_CONFIG"] = env.GetProjectOption("custom_mesh_fw_config", "0")

os.environ["AP_MESH_BATMAN_HTTP"] = env.GetProjectOption("custom_batman_http", "0")

os.environ["AP_MESH_AP_RELAY"] = env.GetProjectOption("custom_ap_relay", "0")
