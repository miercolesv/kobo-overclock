"""Build dist/kobo-clara-overclock-VERSION.zip with what users need.
Usage: python3 tools/make-release.py VERSION
Everything sits under one top folder, kobo-clara-overclock, as in docs/folders.svg."""

import sys
import zipfile
from pathlib import Path

if len(sys.argv) != 2:
    sys.exit(__doc__)
root = Path(__file__).resolve().parents[1]
files = ["README.md", "LICENSE", "docs/folders.svg", "docs/how-it-works.md",
         "dist/clara_oc.ko", "dist/SHA256SUMS", "tools/oc-test.sh"]
files += sorted(str(p.relative_to(root)) for p in (root / "install").rglob("*") if p.is_file())
out = root / "dist" / f"kobo-clara-overclock-{sys.argv[1]}.zip"
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
    for name in files:
        info = zipfile.ZipInfo(f"kobo-clara-overclock/{name}", date_time=(2026, 12, 17, 0, 0, 0))
        info.external_attr = 0o644 << 16
        info.compress_type = zipfile.ZIP_DEFLATED
        z.writestr(info, (root / name).read_bytes())
print(out.relative_to(root))
for name in files:
    print("  kobo-clara-overclock/" + name)
