#!/usr/bin/env python3
"""Makes the files that are installed on the Ulanzi TC002 from what scripts/tc002/build.sh compiled.

nsclock-tc002.bin is the firmware: the program with its checksum at the end (src/platform/tc002/Slots.h),
which the clock's settings page installs as an update. nsclock-tc002-install.zip has what the first
installation takes: the firmware, the file system for the clock's "res" partition, and install.py.
"""

import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import zipfile

PROJECT = Path(__file__).resolve().parents[2]
MAX_FIRMWARE = 3 * 1024 * 1024  # src/platform/tc002/FirmwareSlots.cpp


def main():
    out = Path(sys.argv[1])
    program = (out / "nsclock").read_bytes()
    firmware = program + b"NSCLKSUM" + hashlib.sha256(program).digest()
    if len(firmware) > MAX_FIRMWARE:
        sys.exit(f"The firmware has {len(firmware)} bytes, more than the clock takes ({MAX_FIRMWARE})")
    (out / "nsclock-tc002.bin").write_bytes(firmware)

    root = out / "res"
    shutil.rmtree(root, ignore_errors=True)
    for name in ("bin", "etc", "lib", "tr", "ui"):
        (root / name).mkdir(parents=True)
    (root / "bin/nsclock").write_bytes(firmware)
    (root / "bin/nsclock").chmod(0o755)
    shutil.copy(out / "libzkgui.so", root / "lib/libzkgui.so")
    shutil.copy(PROJECT / "scripts/tc002/EasyUI.cfg", root / "etc/EasyUI.cfg")
    image = out / "nsclock-tc002.squashfs"
    subprocess.run(
        ["mksquashfs", root, image, "-noappend", "-comp", "xz", "-b", "131072", "-all-root",
         "-no-xattrs", "-mkfs-time", "0", "-all-time", "0", "-quiet", "-no-progress"],
        check=True,
    )

    # For install.py, next to it in the archive and in the build directory.
    version = re.search(r'#define VERSION "(.+)"', (PROJECT / "src/globals.h").read_text()).group(1)
    files = {path.name: hashlib.sha256(path.read_bytes()).hexdigest()
             for path in (out / "nsclock-tc002.bin", image)}
    (out / "install.json").write_text(json.dumps({"version": version, "files": files}, indent=4) + "\n")
    archive = out / "nsclock-tc002-install.zip"
    archive.unlink(missing_ok=True)
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as package:
        for path in (*(out / name for name in files), out / "install.json",
                     PROJECT / "scripts/tc002/install.py"):
            package.write(path, f"nsclock-tc002/{path.name}")
    print(f"{out}/nsclock-tc002.bin: {len(firmware)} B, version {version}")
    print(f"{out}/nsclock-tc002.squashfs: {image.stat().st_size} B")


if __name__ == "__main__":
    main()
