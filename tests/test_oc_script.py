"""Exercise the overclock trial against a temporary policy and fake module tools."""

import hashlib
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FAKE_KO = b"not a real module"


def tool(folder, name, body):
    path = folder / "bin" / name
    path.write_text("#!/bin/sh\n" + body)
    path.chmod(0o755)


class OverclockTrial(unittest.TestCase):
    def run_trial(self, d, khz="1133000", sha=None, temp=30000, unstable=False, revert=False,
                  pll="1132999512"):
        folder = Path(d)
        (folder / "bin").mkdir()
        files = {
            "scaling_governor": "interactive",
            "scaling_setspeed": "<unsupported>",
            "scaling_max_freq": 1000000,
            "scaling_cur_freq": 1000000,
            "scaling_driver": "mtk-cpufreq",
            "type": "mtktscpu",
            "temp": temp,
            "version": "x,x,4.46.23852",
            "clk_rate": 999999451,
            "modules": "wlan_drv_gen4m 1 0 - Live 0xbf000000",
            "tb_enable": 1,
        }
        for name, val in files.items():
            (folder / name).write_text(f"{val}\n")
        (folder / "clara_oc.ko").write_bytes(FAKE_KO)
        loaded_khz = "1000000" if revert else '"${2#khz=}"'
        tool(folder, "insmod", f'[ "$(cat {d}/tb_enable)" = 0 ] || exit 1\n'
             f'echo {loaded_khz} > {d}/scaling_cur_freq\n'
             f'echo {pll} > {d}/clk_rate\ntouch {d}/loaded\n')
        tool(folder, "rmmod", f'echo 1000000 > {d}/scaling_cur_freq\n'
             f'echo 999999451 > {d}/clk_rate\nrm -f {d}/loaded\ntouch {d}/unloaded\n')
        tool(folder, "dmesg", "echo '[1] clara_oc: 1133000 kHz at 750000 uV'\n"
             "echo '[2] clara_oc: policy update 600000-1000000 kHz'\necho '[3] Backtrace:'\n")
        if unstable:
            tool(folder, "md5sum", f'if [ -e {d}/loaded ]; then echo bad -; '
                 'else echo good -; fi\ncat >/dev/null\n')
        script = (ROOT / "tools/oc-test.sh").read_text()
        for path, new in [
            ("/sys/devices/system/cpu/cpufreq/policy0", d),
            ("/sys/class/thermal/thermal_zone0", d),
            ("/sys/kernel/debug/clk/armpll/clk_rate", f"{d}/clk_rate"),
            ("/proc/modules", f"{d}/modules"),
            ("/proc/perfmgr/tchbst/kernel/tb_enable", f"{d}/tb_enable"),
            ("/tmp/clara_oc.ko", f"{d}/clara_oc.ko"),
            ("/mnt/onboard/.kobo", d),
        ]:
            script = script.replace(path, new)
        self.assertNotIn("/sys/", script)
        script = (
            script.replace("$(uname -m)", "armv7l")
            .replace("$(uname -v)", "#1 SMP PREEMPT e5649aba8-20251107T154948-B1107155140")
            .replace("win=10", "win=1")
            .replace("count=256", "count=4")
        )
        sha = sha or hashlib.sha256(FAKE_KO).hexdigest()
        env = {**os.environ, "PATH": f"{d}/bin:{os.environ['PATH']}"}
        return subprocess.run(
            ["sh", "-s", "--", khz, sha],
            input=script,
            check=False,
            capture_output=True,
            text=True,
            timeout=30,
            env=env,
        )

    def test_cases(self):
        for case, kwargs, ok, message in [
            ("passes", {}, True, "Passed: 1133000"),
            ("too warm", {"temp": 56000}, False, "too warm"),
            ("bad speed", {"khz": "1500000"}, False, "Choose"),
            ("not whole MHz", {"khz": "1300500"}, False, "Choose"),
            ("between points", {"khz": "1300000", "pll": "1299999755"}, True, "Passed: 1300000"),
            ("wrong module", {"sha": "0" * 64}, False, "checksum differs"),
            ("unstable", {"unstable": True}, False, "Checksum mismatch"),
            ("policy update", {"revert": True}, True, "clara_oc: policy update 600000"),
            ("PLL unchanged", {"khz": "1400000", "pll": "999999451"}, False, "the clock did not change"),
        ]:
            with self.subTest(case), tempfile.TemporaryDirectory() as d:
                r = self.run_trial(d, **kwargs)
                self.assertEqual(r.returncode == 0, ok, r.stderr)
                self.assertIn(message, r.stdout + r.stderr)
                folder = Path(d)
                self.assertEqual((folder / "scaling_governor").read_text(), "interactive\n")
                self.assertEqual((folder / "tb_enable").read_text(), "1\n")
                self.assertFalse((folder / "loaded").exists())
                self.assertEqual((folder / "scaling_cur_freq").read_text(), "1000000\n")
                if case == "passes":
                    self.assertTrue((folder / "unloaded").exists())
                    self.assertEqual(len(r.stdout.splitlines()), 9, r.stdout)


if __name__ == "__main__":
    unittest.main()
