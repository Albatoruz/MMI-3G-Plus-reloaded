"""Simulate the MMI filesystem and check the exact generated backup script."""
import pathlib
import subprocess
import sys
import tempfile

Path = pathlib.Path
here = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(here))
sys.dont_write_bytecode = True
from make_backup import build


def scenario(mode):
    with tempfile.TemporaryDirectory() as work:
        unit = Path(work) / "unit"
        card = Path(work) / "card"
        build(card)
        files = {"lsd/lsd.sh": b"menu", "etc/pci-3g_9411.cfg": b"model",
                 "lsd/lsd.jxe": bytes(range(256)) * 1024}
        if mode == "missing":
            del files["lsd/lsd.jxe"]
        if mode.startswith("installed"):
            files["lsd/lsd.sh"] = b"APPCONNECT-WRAPPER"
        if mode == "installed":
            files["lsd/lsd.sh.mmi3gplus-factory"] = b"original"
        for name, data in files.items():
            f = unit / name
            f.parent.mkdir(parents=True, exist_ok=True)
            f.write_bytes(data)
        script = card / "run.sh"
        text = script.read_text()
        for prefix in ("/lsd/", "/etc/", "/dev/shmem/", "/mnt/"):
            text = text.replace(prefix, str(unit) + prefix)
        if mode == "corrupt":
            text = text.replace('after=$(checksum', 'echo bad >> "$dest"; after=$(checksum')
        script.write_text(text)
        backup = card / "mmi-backup"
        def run():
            return subprocess.run(["bash", script, card], capture_output=True).returncode
        def verify():
            return subprocess.run(["sh", here / "verify_menu_backup.sh", backup],
                                  capture_output=True).returncode
        expected = 0 if mode in ("stock", "installed") else 1
        rc = run()
        assert rc == expected, (mode,rc,(card / "status.txt").read_text(),(backup / "inventory.txt").read_text())
        assert verify() == expected
        if not expected:
            assert (card / "status.txt").read_text().strip() == "RESULT: VERIFIED MENU BACKUP"
            assert run() != 0 and verify() == 0
            (backup / "lsd.jxe").write_bytes(b"damage")
            assert verify() != 0
        assert {str(f.relative_to(unit)): f.read_bytes() for f in unit.rglob("*") if f.is_file()} == files
        print("PASS", mode)


for mode in ("stock", "installed", "installed-no-factory", "missing", "corrupt"):
    scenario(mode)
