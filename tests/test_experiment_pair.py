#!/usr/bin/env python3
"""Exercise artifact pairing failures without compiling or accessing hardware."""
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("pair", ROOT / "firmware/scripts/experiment_pair.py")
pair = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pair)


class PairTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.inputs = self.root / "input"
        self.output = self.root / "output"
        self.config = json.loads(pair.CONFIG.read_text())
        for role, target in self.config["targets"].items():
            folder = self.inputs / role
            folder.mkdir(parents=True)
            files = {}
            for name in target["files"].values():
                (folder / name).write_bytes((role + name).encode())
                files[name] = pair.sha(folder / name)
            pair.write_json(folder / "manifest.json", dict(pair.identity(), role=role,
                            environment=target["environment"], files=files))

    def change(self, key, value):
        path = self.inputs / "hc33/manifest.json"
        data = json.loads(path.read_text())
        data[key] = value
        pair.write_json(path, data)

    def test_complete_pair_and_checksums(self):
        pair.combine(self.inputs, self.output)
        self.assertTrue((self.output / "pair-manifest.json").is_file())
        for line in (self.output / "SHA256SUMS").read_text().splitlines():
            digest, name = line.split("  ", 1)
            self.assertEqual(digest, pair.sha(self.output / name))

    def test_mixed_versions_protocols_and_roles_rejected(self):
        original = (self.inputs / "hc33/manifest.json").read_bytes()
        for key, value in (("source_revision", "0" * 40), ("protocol_sha256", "0" * 64),
                           ("mesh_revision", "0" * 40), ("role", "nrf54"),
                           ("environment", "ht-hc33-sensor")):
            with self.subTest(key=key):
                self.change(key, value)
                with self.assertRaises(ValueError): pair.combine(self.inputs, self.output)
                self.assertFalse(self.output.exists())
                (self.inputs / "hc33/manifest.json").write_bytes(original)

    def test_corrupt_payload_rejected(self):
        (self.inputs / "hc33/application.bin").write_bytes(b"corrupt")
        with self.assertRaises(ValueError): pair.combine(self.inputs, self.output)

    def test_missing_peer_rejected(self):
        (self.inputs / "hc33/manifest.json").unlink()
        with self.assertRaises(FileNotFoundError): pair.combine(self.inputs, self.output)

    def test_unexpected_files_in_manifest_rejected(self):
        self.change("files", {"../outside.bin": "0" * 64})
        with self.assertRaises(ValueError): pair.combine(self.inputs, self.output)


if __name__ == "__main__": unittest.main()
