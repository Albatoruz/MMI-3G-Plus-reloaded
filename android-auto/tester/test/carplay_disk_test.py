"""Simulate installer with a private disk tree and fake mount operations."""
from pathlib import Path
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from make_card import cksum, script

with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    disk = root / "disk"
    dest = disk / "mmi-carplay"
    disk.mkdir()
    (root / "bin").mkdir()
    (root / "combined-menu.tag").touch()
    sums = {}
    for key, name in dict(VIEW="cp-view", WIRED="mmi-wired", WLAN="mmi-wlan", PROBE="wlan-probe").items():
        (root / "bin" / name).write_bytes(key.encode())
        sums[key] = cksum(key.encode())
    body = script("carplay_disk.sh", sums).decode().replace("/mnt/mediadisk", str(disk))
    body = body.replace("/etc/pci-3g_9411.cfg", str(root / "combined-menu.tag"))
    helper = root / "manage.sh"
    helper.write_text('''
mount() {
    if [ "$#" = 0 ]; then echo "test on $PWD/disk type fake"; return; fi
    echo "$*" >> mounts
    if [ "$1" = -uw ]; then touch writable; else rm -f writable; fi
}
mkdir() { [ -f writable ] && command mkdir "$@"; }
cp() {
    command cp "$@" || return 1
    if [ -f damage ]; then echo bad >> "$2"; fi
}
''' + body)

    def run(action, success):
        p = subprocess.run(["sh", helper, root, str(action)], cwd=root, timeout=5)
        assert (p.returncode == 0) == success, (action, (root / "status.txt").read_text())
        assert not (root / "writable").exists()
        assert not (disk / ".mmi-carplay-new").exists()

    (root / "damage").touch()
    run(23, False)
    assert not dest.exists()
    (root / "damage").unlink()
    run(23, True)
    run("check", True)
    assert (dest / "mmi-wlan").read_bytes() == b"WLAN"
    run(23, False)
    (dest / "foreign").touch()
    run(24, False)
    (dest / "foreign").unlink()
    run(24, True)
    assert not dest.exists()
    dest.symlink_to(root / "bin")
    run(24, False)
    run(23, False)
    assert (root / "bin/mmi-wired").read_bytes() == b"WIRED"
    assert (root / "mounts").read_text().splitlines() == [f"-uw {disk}", f"-u -r {disk}"] * 3
    print("PASS install, verification, corruption, repeat, foreign files, symlinks, removal and read-only restore")
