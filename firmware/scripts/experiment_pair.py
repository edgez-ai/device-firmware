#!/usr/bin/env python3
"""Version and package the AP UDP baseline pair; never build or flash hardware."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[2]
CONFIG = ROOT / "firmware/experiments/pair.json"


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def git(*args):
    return subprocess.check_output(["git", "-C", str(ROOT), *args], text=True).strip()


def identity():
    config = json.loads(CONFIG.read_text())
    revision = git("rev-parse", "HEAD")
    if not re.fullmatch(r"[0-9a-f]{40}", revision):
        raise ValueError("A full source commit is required")
    if os.environ.get("GITHUB_ACTIONS") == "true":
        if revision != os.environ.get("GITHUB_SHA") or git("diff", "HEAD", "--name-only"):
            raise ValueError("CI must build the unchanged workflow source commit")
    return {"schema": 1, "source_revision": revision,
            "protocol_sha256": sha(ROOT / config["protocol_header"]),
            "mesh_revision": config["mesh_revision"]}


def write_json(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value, indent=2) + "\n")


def header(path):
    info = identity()
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("/* Generated experiment identity. */\n#pragma once\n"
                    f'#define EZ_PAIR_REVISION "{info["source_revision"]}"\n'
                    f'#define EZ_PAIR_PROTOCOL "{info["protocol_sha256"]}"\n')


def package(role, output):
    config = json.loads(CONFIG.read_text())
    target = config["targets"][role]
    if output.exists():
        raise ValueError("Output must be a new directory")
    info = identity()
    if role == "nrf54":
        source = Path(os.environ["EDGEZ_HALOW_MESH_SOURCE_ROOT"])
        actual = subprocess.check_output(["git", "-C", str(source), "rev-parse", "HEAD"], text=True).strip()
        dirty = subprocess.check_output(["git", "-C", str(source), "diff", "HEAD", "--name-only"], text=True).strip()
        if actual != config["mesh_revision"] or dirty:
            raise ValueError("Editable Mesh source differs from the pinned revision")
    info.update(role=role, environment=target["environment"], files={})
    output.mkdir(parents=True)
    for source, name in target["files"].items():
        shutil.copy2(ROOT / target["build"] / source, output / name)
        info["files"][name] = sha(output / name)
    binary = output / ("firmware.elf" if role == "nrf54" else "application.bin")
    if info["source_revision"].encode() not in binary.read_bytes():
        raise ValueError("Built image lacks the source revision marker")
    if info["protocol_sha256"].encode() not in binary.read_bytes():
        raise ValueError("Built image lacks the protocol marker")
    (output / "SOURCE-MANIFEST.txt").write_text(git("rev-parse", "HEAD") + "\n" +
                                              git("submodule", "status", "--recursive") + "\n")
    write_json(output / "manifest.json", info)


def combine(inputs, output):
    expected = identity()
    manifests = {}
    for role in ("nrf54", "hc33"):
        folder = inputs / role
        data = json.loads((folder / "manifest.json").read_text())
        if data.get("role") != role or any(data.get(k) != v for k, v in expected.items()):
            raise ValueError("Mismatched pair source, protocol, mesh revision or role")
        target = json.loads(CONFIG.read_text())["targets"][role]
        if data.get("environment") != target["environment"] or set(data["files"]) != set(target["files"].values()):
            raise ValueError("Unexpected firmware profile or artifact files")
        if any(p.is_symlink() for p in folder.rglob("*")):
            raise ValueError("Artifact symlinks are not allowed")
        for name, digest in data["files"].items():
            if Path(name).name != name or sha(folder / name) != digest:
                raise ValueError("Artifact checksum/path mismatch")
        manifests[role] = data
    if output.exists():
        raise ValueError("Output must be a new directory")
    shutil.copytree(inputs, output)
    write_json(output / "pair-manifest.json", dict(expected, targets=manifests))
    entries = [f"{sha(p)}  {p.relative_to(output).as_posix()}" for p in sorted(output.rglob("*")) if p.is_file()]
    (output / "SHA256SUMS").write_text("\n".join(entries) + "\n")


def check():
    config = json.loads(CONFIG.read_text())
    if not re.fullmatch(r"[0-9a-f]{40}", config["mesh_revision"]):
        raise ValueError("Pin Mesh source to a full commit")
    for target in config["targets"].values():
        project = ROOT / target["project"]
        if not (project / "platformio.ini").is_file():
            raise ValueError("Missing experiment project")
        if target["environment"] not in (project / "platformio.ini").read_text():
            raise ValueError("Missing build environment")
    if not (ROOT / config["protocol_header"]).is_file():
        raise ValueError("Missing shared protocol")
    print("Pair configuration, paths and source revision format checked")


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    sub = p.add_subparsers(dest="command", required=True)
    sub.add_parser("check")
    sub.add_parser("identity").add_argument("--header", type=Path, required=True)
    pack = sub.add_parser("package")
    pack.add_argument("role", choices=("nrf54", "hc33"))
    pack.add_argument("output", type=Path)
    merge = sub.add_parser("combine")
    merge.add_argument("inputs", type=Path)
    merge.add_argument("output", type=Path)
    a = p.parse_args()
    if a.command == "check": check()
    elif a.command == "identity": header(a.header)
    elif a.command == "package": package(a.role, a.output)
    else: combine(a.inputs, a.output)
