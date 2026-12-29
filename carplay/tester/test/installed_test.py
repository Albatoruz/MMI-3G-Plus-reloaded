"""Linux only. Exercise the generated installer with private, synthetic files.
Optionally check the saved lsd.sh and lsd.jxe pair without executing either.
"""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from make_sd_menu import wired_installer
from card_common import cksum


def test(root, real):
    sd, flash, disk, ram = [root/n for n in ("sd","system","disk","ram")]
    app = disk/"mmi-carplay-wired"
    start = flash/"lsd/lsd.sh"
    menu = flash/"lsd/lsd.jxe"
    backup = flash/"lsd/lsd.sh.carplay-stock"
    for folder in (disk,ram,start.parent,sd/"bin",sd/"MFI",sd/"install-card/files/program"):
        folder.mkdir(parents=True)
    (root/"marker").touch()
    if real:
        shutil.copyfile(sys.argv[1], start)
        shutil.copyfile(sys.argv[2], menu)
    else:
        start.write_bytes(b"#!/bin/sh\necho stock > original-started\n")
        menu.write_bytes(b"synthetic menu")
    factory = start.read_bytes()
    marker = sd/"status.txt"

    def mapped(body):
        return (body.replace("/bin/ksh","/bin/bash")
                .replace("/etc/pci-3g_9411.cfg",str(root/"marker"))
                .replace("/fs/tmpfs",str(ram)).replace("/mnt/mediadisk",str(disk))
                .replace("/mnt/efs-system",str(flash))
                .replace(" /lsd/lsd."," "+str(flash)+"/lsd/lsd.")
                .replace("sleep 45","sleep 0.1"))

    # No test can call mount on the host.
    tools=root/"tools"
    tools.mkdir()
    (tools/"mount").write_text(f'#!/bin/sh\n[ "$#" = 0 ] || exit 77\necho "dev {flash} rw"\necho "dev {disk} rw"\necho "tmp {ram} rw"\n')
    (tools/"mount").chmod(0o700)
    env=dict(os.environ, PATH=str(tools)+":/usr/bin:/bin")
    pages=b"pages"
    viewer=b"""#!/bin/sh
if [ "$1" = --wait-back ]; then
    [ ! -e tested ] || exit 1
    touch tested
    exit 0
fi
test -x ./mmi-wired && test -d state/lockdown && test -f MFI/identity.pk8 &&
test -f wait.bin && test -s "$MMI_CP_DISPLAY" && echo projected >> "$MMI_CP_TRACE"
"""
    receiver=b"receiver"
    for name,value in {"bin/cp-view":viewer, "bin/mmi-wired":receiver,
                       "MFI/identity.pk8":b"dummy","MFI/certificate.p7b":b"dummy",
                       "display.conf":b"mm=170x101\n","fs0-pages.bin":pages,
                       "install-card/files/program/aa-sound":b"sound",
                       "install-card/files/program/aa-mic":b"mic"}.items():
        (sd/name).write_bytes(value)
    sums=dict(VIEW=cksum(viewer),PAGES=cksum(pages))
    wired_installer(sd,sums,receiver,[b"sound",b"mic"])
    manager=(sd/"carplay_disk.sh").read_text()
    if not real:
        manager=manager.replace("1355093819 2841",cksum(factory)).replace("3713640781 27890368",cksum(menu.read_bytes()))
    previous=(sd/"boot-hook.sh").read_text().replace(cksum((sd/"installed.sh").read_bytes()),"1972191080 1736")
    assert cksum(previous.encode())=="1752243188 484"
    manager=manager.replace("1752243188 484",cksum(mapped(previous).encode()))
    for name in ("installed.sh","boot-hook.sh"):
        f=sd/name
        before=cksum(f.read_bytes())
        f.write_text(mapped(f.read_text()))
        after=cksum(f.read_bytes())
        if name=="installed.sh":
            hook=sd/"boot-hook.sh"
            old=cksum(hook.read_bytes())
            hook.write_text(hook.read_text().replace(before,after))
            manager=manager.replace(old,cksum(hook.read_bytes()))
        manager=manager.replace(before,after)
    (sd/"carplay_disk.sh").write_text(mapped(manager))
    recovery=sd/"carplay-recovery"
    for name in ("carplay_disk.sh","boot-hook.sh"):
        shutil.copyfile(sd/name,recovery/name)
    f=recovery/"run.sh"
    f.write_text(mapped(f.read_text()).replace(sums["MANAGE"],cksum((sd/"carplay_disk.sh").read_bytes())))

    def act(n, ok=True):
        cmd = [recovery/"run.sh",recovery] if n=="rescue" else [sd/"carplay_disk.sh",sd,str(n)]
        p=subprocess.run(["bash",*cmd],env=env,cwd=root,timeout=8,capture_output=True)
        assert (p.returncode==0)==ok,(n,p.stderr,marker.read_text() if marker.exists() else None)
        assert not (ram/"mmi-cp-install").exists()

    start.write_bytes(b"unknown")
    act(23,False)
    assert start.read_bytes()==b"unknown" and not app.exists()
    start.write_bytes(factory)
    (sd/"bin/mmi-wired").write_bytes(b"broken")
    act(23,False)
    assert start.read_bytes()==factory and not list(disk.iterdir())
    (sd/"bin/mmi-wired").write_bytes(receiver)
    act(23)
    installed=start.read_bytes()
    assert installed==factory+(sd/"boot-hook.sh").read_bytes()
    assert backup.read_bytes()==factory==(sd/"carplay-backup/lsd.sh").read_bytes()
    assert (app/"MFI/identity.pk8").stat().st_mode & 0o077 == 0
    act(23,False)
    if not real:
        sd.rename(root/"disconnected")
        subprocess.run(["bash",start],env=env,cwd=root,check=True)
        assert (root/"original-started").exists()
        for _ in range(80):
            trace=ram/"mmi-cp-watch/carplay.log"
            if trace.exists() and "projected" in trace.read_text() and not (ram/"mmi-cp-test").exists():
                break
            time.sleep(.05)
        else:
            raise AssertionError("installed session did not start or clean up")
        (root/"disconnected").rename(sd)
        print("PASS stock startup, SD-free launch and RAM cleanup")
    start.write_bytes(installed+b"other")
    act(24,False)
    assert start.read_bytes()==installed+b"other"
    start.write_bytes(installed)
    (app/"foreign").touch()
    act(24,False)
    assert (app/"foreign").exists() and start.read_bytes()==factory
    (app/"foreign").unlink()
    act(24)
    assert not app.exists()
    act(23)
    act("rescue")
    assert start.read_bytes()==factory and not app.exists() and not backup.exists()
    act(23)
    start.write_bytes(factory+mapped(previous).encode())
    act(24)
    assert start.read_bytes()==factory and not app.exists()
    print("PASS exact previous wired hook removal")
    print("PASS firmware guard, failed copy, install, conflict, restore and recovery")


with tempfile.TemporaryDirectory() as work:
    test(Path(work),len(sys.argv)==3)
