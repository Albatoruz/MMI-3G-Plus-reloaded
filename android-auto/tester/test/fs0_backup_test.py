"""Exercise the generated payload with synthetic flash on Linux."""
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as tmp:
    base = Path(tmp)
    flash = base / "flash"
    marker = base / "marker"
    marker.touch()
    for mode in ("missing", "short", "changed", "normal", "combined", "existing"):
        card = base / mode
        subprocess.run([sys.executable, "-B", root / "make_backup.py", "--fs0", card], check=True)
        run = card / "run.sh"
        data = run.read_text().replace("/dev/fs0", str(flash)).replace("/etc/pci-3g_9411.cfg", str(marker))
        data = data.replace("umask 077", "umask 077\nsync() { :; }")
        if mode != "missing":
            with flash.open("wb") as stream:
                stream.truncate(1024 if mode == "short" else 134217728)
        if mode == "changed":
            data = data.replace("live=$(", 'echo changed > "$device"\nlive=$(')
        run.write_text(data)
        cmd = ["sh", run, card]
        folder = card / "fs0-backup"
        image = folder / "fs0.bin"
        if mode in ("combined", "existing"):
            (card / "combined-menu.tag").touch()
            image = card / "fs0.img"
            if mode == "existing":
                image.write_bytes(b"keep")
                assert subprocess.run(cmd).returncode != 0
                assert image.read_bytes() == b"keep"
                print("PASS", mode)
                continue
        assert (subprocess.run(cmd).returncode == 0) == (mode in ("normal", "combined"))
        assert image.exists() == (mode in ("normal", "combined"))
        if mode in ("normal", "combined"):
            verify = ["sh", root.parents[1] / "carplay/tester/verify_fs0.sh", folder]
            subprocess.run(verify, check=True)
            assert subprocess.run(cmd, stderr=subprocess.DEVNULL).returncode != 0
            with image.open("r+b") as stream:
                stream.write(b"x")
            assert subprocess.run(verify).returncode != 0
        print("PASS", mode)
