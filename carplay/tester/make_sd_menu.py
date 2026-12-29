"""Combine the unmodified upstream install card with installed CarPlay and FS0 extraction."""
import argparse
import hashlib
import shutil
from pathlib import Path
import zipfile

from card_common import autorun, cksum, script
from make_fs0_menu import pages
from make_temporary import package, program, payload

# https://github.com/Albatoruz/MMI-3G-Plus-reloaded/releases/tag/v0.5.6-beta
STOCK = "feba00c0e25ca5acd5d72599287813d7fcfbf0077bad10ffc26c88a02d576ff2"


# Verified extracted copy from the original v0.5.6-beta card in this workspace.
STOCK_TREE = "61b886d1cbc1868de4da4d52888f3525b12f8ca33887d0087e697ff1d2a19f27"


def stock_digest(root):
    digest = hashlib.sha256()
    for path in sorted(root.rglob("*")):
        if path.is_symlink():
            raise ValueError("Unexpected symlink in installer")
        if path.is_file():
            digest.update(path.relative_to(root).as_posix().encode() + b"\0" +
                          hashlib.sha256(path.read_bytes()).digest())
    return digest.hexdigest()


def wired_installer(card, sums, receiver, audio):
    checks = dict(VIEW=sums["VIEW"], PAGES=sums["PAGES"], WIRED=cksum(receiver),
                  MIC=cksum(audio[1]), PROFILES=script("profiles.sh", {}).decode())
    start = script("installed.sh", checks)
    checks["START"] = cksum(start)
    hook = script("boot-hook.sh", checks)
    checks["HOOK"] = cksum(hook)
    manage = script("manage_wired.sh", checks)
    sums["MANAGE"] = cksum(manage)
    (card / "installed.sh").write_bytes(start)
    (card / "boot-hook.sh").write_bytes(hook)
    (card / "carplay_disk.sh").write_bytes(manage)
    # Copy this directory's contents to a separate blank card for recovery.
    recovery = card / "carplay-recovery"
    recovery.mkdir()
    (recovery / "copie_scr.sh").write_bytes(autorun(script("launcher.sh", {})))
    (recovery / "boot-hook.sh").write_bytes(hook)
    (recovery / "carplay_disk.sh").write_bytes(manage)
    (recovery / "run.sh").write_bytes(script("recover_wired.sh", sums))


def build(view, wired, installer, card, probe=None, wireless=None):
    if installer.is_dir():
        if stock_digest(installer) != STOCK_TREE:
            raise ValueError("Unrecognized extracted Android Auto card")
    elif hashlib.sha256(installer.read_bytes()).hexdigest() != STOCK:
        raise ValueError("Expected the original install-card-v0.5.6-beta.zip")
    viewer = program(view, b"/dev/ipc/ch8")
    receiver = program(wired, b"com.apple.carkit.service")
    screens = pages(True, wired=not probe)
    audio = None
    if not probe:
        paths = ["install-card/files/program/aa-" + name for name in ("sound", "mic")]
        if installer.is_dir():
            audio = [(installer / Path(n).relative_to("install-card")).read_bytes() for n in paths]
        else:
            with zipfile.ZipFile(installer) as stock:
                audio = [stock.read(n) for n in paths]
    if probe:
        package(card, viewer, receiver, screens, audio)
        (card / "run.sh").rename(card / "carplay.sh")
    else:
        payload(card, viewer, receiver)
    if installer.is_dir():
        shutil.copytree(installer, card / "install-card")
    else:
        with zipfile.ZipFile(installer) as stock:
            stock.extractall(card)
    if not probe:
        (card / "display.conf").write_text("auto\n")
        (card / "ami-wired.tag").write_text("AMI wired CarPlay\n")
    (card / "fs0-pages.bin").write_bytes(screens)
    (card / "extract.sh").write_bytes(script("fs0_backup.sh", {}))
    for marker in ("fs0-backup.tag", "combined-menu.tag"):
        (card / marker).write_text("MMI SD menu\n")
    files = dict(VIEW="bin/cp-view", COPY="extract.sh", PAGES="fs0-pages.bin",
                 AAENTRY="install-card/run.sh",
                 COMMON="install-card/common.sh", MANIFEST="install-card/files/manifest.txt")
    sums = {key: cksum((card / path).read_bytes()) for key, path in files.items()}
    sums["PROBE_LAUNCH"] = ""
    sums["PROBE"] = sums["FILTER"] = ""
    if probe:
        entry = cksum((card / "carplay.sh").read_bytes())
        sums["PROBE_LAUNCH"] = f'    20) dir=$SD; entry=carplay.sh; expected="{entry}" ;;'
        helper = script("wlan_filter.sh", {})
        (card / "wlan_filter.sh").write_bytes(helper)
        sums["FILTER"] = cksum(helper)
        data = program(probe, b"Native WLAN test started")
        (card / "bin/wlan-probe").write_bytes(data)
        sums["PROBE"] = cksum(data)
    sums["MANAGE"] = ""
    if not probe:
        wired_installer(card, sums, receiver, audio)
    if wireless:
        if not probe:
            raise ValueError("CarPlay installation requires the WLAN helper")
        wlan = program(wireless, b"mmi-wlan IDENTITY_DIR")
        (card / "bin/mmi-wlan").write_bytes(wlan)
        manage = script("carplay_disk.sh", dict(VIEW=sums["VIEW"], PROBE=sums["PROBE"],
                                                 WIRED=cksum(receiver), WLAN=cksum(wlan)))
        (card / "carplay_disk.sh").write_bytes(manage)
        sums["MANAGE"] = cksum(manage)
    (card / "run.sh").write_bytes(script("fs0_menu.sh", sums))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("view", "wired", "installer", "card"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--probe", type=Path)
    parser.add_argument("--wireless", type=Path)
    build(**vars(parser.parse_args()))
