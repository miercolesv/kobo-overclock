"""Symbol versions for the modules, checked against firmware 4.46.23852.
firmware-exports.txt is the export and CRC table of that kernel (build e5649aba8).
symvers:    print Module.symvers lines for locally built exports whose CRC matches.
check NAME: confirm build/NAME.ko imports only matching symbols, with the firmware's
            CRCs, and carries the vermagic of the shipped Wi-Fi modules."""

import struct
import sys
from pathlib import Path

here = Path(__file__).resolve().parent
firmware = {}
for line in (here / "firmware-exports.txt").read_text().splitlines():
    crc, name, kind = line.split("\t")
    firmware[name] = (int(crc, 16), kind)
local = {}
for line in Path("build/exports.nm").read_text().splitlines():
    if " A __crc_" in line:
        value, name = line.split(" A __crc_")
        local[name] = int(value, 16)
matched = {n for n, crc in local.items() if n in firmware and firmware[n][0] == crc}

if sys.argv[1:] == ["symvers"]:
    for n in sorted(matched):
        print(f"0x{local[n]:08x}\t{n}\tvmlinux\t{firmware[n][1]}")
elif len(sys.argv) == 3 and sys.argv[1] == "check":
    m = sys.argv[2]
    imports = {s.split()[-1] for s in Path(f"build/{m}-imports.nm").read_text().splitlines()}
    data = Path(f"build/{m}-versions.bin").read_bytes()
    versions = {n.split(b"\0")[0].decode(): v for v, n in struct.iter_unpack("<I60s", data)}
    required = imports | {"module_layout"}
    missing = sorted(n for n in required if n not in matched)
    if missing:
        sys.exit(f"No matching local ABI for {missing}")
    if versions != {n: firmware[n][0] for n in required}:
        sys.exit("Module versions differ from the firmware")
    info = Path(f"build/{m}-modinfo.bin").read_bytes().split(b"\0")
    magic = next(f for f in info if f.startswith(b"vermagic="))
    if magic != b"vermagic=4.9.77 SMP preempt mod_unload modversions ARMv7 p2v8 ":
        sys.exit(f"Unexpected {magic!r}")
    print(f"{m}: all {len(required)} imports match the firmware's CRCs")
else:
    sys.exit(__doc__)
