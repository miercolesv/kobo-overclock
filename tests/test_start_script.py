"""Exercise the boot loader script against a temporary folder and fake module tools."""

import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class StartScript(unittest.TestCase):
    def run_start(self, d, enabled="1303000", strikes=None, loaded="", version="4.46.23852",
                  insmod_ok=True):
        folder = Path(d)
        (folder / "bin").mkdir()
        (folder / "version").write_text(f"x,x,{version}\n")
        (folder / "modules").write_text(loaded)
        if enabled is not None:
            (folder / "enabled").write_text(enabled + "\n")
        if strikes is not None:
            (folder / "strikes").write_text(f"{strikes}\n")
        for name, body in {
            "insmod": f'echo "$@" > {d}/insmod.args\n' + ("exit 0\n" if insmod_ok else
                                                           "echo 'File exists' >&2; exit 1\n"),
            "sleep": f'echo "$1" >> {d}/slept\n',
            "sync": "true\n",
        }.items():
            path = folder / "bin" / name
            path.write_text("#!/bin/sh\n" + body)
            path.chmod(0o755)
        script = (ROOT / "install/clara_oc/start.sh").read_text()
        script = (script.replace("/mnt/onboard/.adds/clara_oc", d)
                  .replace("/mnt/onboard/.kobo", d).replace("/proc/modules", f"{d}/modules"))
        self.assertNotIn("/mnt/", script)
        env = {"PATH": f"{d}/bin:/usr/bin:/bin"}
        return subprocess.run(["sh", "-s"], input=script, capture_output=True, text=True,
                              timeout=10, env=env)

    def read(self, d, name):
        path = Path(d) / name
        return path.read_text() if path.exists() else None

    def test_loads_and_clears_strikes(self):
        with tempfile.TemporaryDirectory() as d:
            self.assertEqual(self.run_start(d, strikes=1).returncode, 0)
            self.assertEqual(self.read(d, "insmod.args").split()[1], "khz=1303000")
            self.assertEqual(self.read(d, "slept").split(), ["30", "600"])
            self.assertEqual(self.read(d, "strikes"), "0\n")
            log = self.read(d, "log.txt")
            self.assertIn("loaded at 1303000 kHz", log)
            self.assertIn("ten minutes", log)

    def test_speed_from_enabled_file(self):
        with tempfile.TemporaryDirectory() as d:
            self.run_start(d, enabled="1266000")
            self.assertEqual(self.read(d, "insmod.args").split()[1], "khz=1266000")

    def test_three_strikes_disable(self):
        with tempfile.TemporaryDirectory() as d:
            self.run_start(d, strikes=3)
            self.assertIsNone(self.read(d, "insmod.args"))
            self.assertIsNone(self.read(d, "enabled"))
            self.assertIsNotNone(self.read(d, "disabled-after-unfinished-starts"))
            self.assertIn("disabled", self.read(d, "log.txt"))

    def test_nothing_to_do(self):
        for kwargs in ({"enabled": None},
                       {"loaded": "clara_opp 16384 0 - Live 0xbf000000\n"},
                       {"loaded": "clara_oc 16384 0 - Live 0xbf000000\n"},
                       {"version": "4.47.00000"}):
            with self.subTest(**kwargs), tempfile.TemporaryDirectory() as d:
                self.assertEqual(self.run_start(d, **kwargs).returncode, 0)
                self.assertIsNone(self.read(d, "insmod.args"))
                self.assertIsNone(self.read(d, "strikes"))

    def test_failed_insmod_keeps_strike(self):
        with tempfile.TemporaryDirectory() as d:
            self.run_start(d, insmod_ok=False)
            self.assertEqual(self.read(d, "strikes"), "1\n")
            self.assertIn("insmod failed: File exists", self.read(d, "log.txt"))
            self.assertEqual(self.read(d, "slept").split(), ["30"])


if __name__ == "__main__":
    unittest.main()
