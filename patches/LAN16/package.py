"""Package only the public LAN16 files and their notices."""
from pathlib import Path
import json
import subprocess
import sys
import zipfile

here = Path(__file__).resolve().parent
root = here.parents[1]
version = json.loads((root / "plugin.json").read_text("utf8"))["internalVersion"]
out = root / "build" / f"SignalCultLink-{version}-LAN16.zip"
out.parent.mkdir(exist_ok=True)
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as archive:
    for name in ("LAN16 - PC A.vcv", "LAN16 - PC B.vcv", "README.md", "Anleitung.md", "signal cult.vcvm"):
        archive.write(here / name, name)
    for name in ("LICENSE", "NOTICES.md", "Signal Cult Link.html"):
        archive.write(root / name, name)
subprocess.run([sys.executable, "shared/kit/check_licenses.py", str(out)], cwd=root, check=True)
