"""Run the paced copier against synthetic flash, optionally on a mounted SD."""
from pathlib import Path
import subprocess
import tempfile
import sys
import os

root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as work, tempfile.TemporaryDirectory(
    dir=sys.argv[1] if len(sys.argv) > 1 else None
) as mount:
    card = Path(mount)
    work = Path(work)
    flash = work / "flash"
    marker = work / "marker"
    marker.touch()
    with flash.open("wb") as stream:
        for i in range(128):
            stream.write(os.urandom(1024 * 1024))
    source = (root.parent / "native/fs0_copy.h").read_text().replace("/dev/fs0", str(flash))
    prefix = """#include <stdint.h>
#include <stdio.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
"""
    (work / "copy.c").write_text(prefix + source + "\nint main(void) { return copy_flash(); }\n")
    subprocess.run(["gcc", "-O2", "copy.c", "-o", "copy"], cwd=work, check=True)
    for name in ("combined-menu.tag", "fs0-backup.tag", "run.sh"):
        (card / name).touch()
    script = (root / "mmi/fs0_backup.sh").read_text()
    script = script.replace("/dev/fs0", str(flash)).replace("/etc/pci-3g_9411.cfg", str(marker))
    (work / "extract.sh").write_text(script)
    subprocess.run(["sh", work / "extract.sh", card, work / "copy"], check=True)
    subprocess.run(["sh", root / "verify_fs0.sh", card], check=True)
    subprocess.run(["cmp", flash, card / "fs0.img"], check=True)
    print("PASS paced 128 MiB copy")
