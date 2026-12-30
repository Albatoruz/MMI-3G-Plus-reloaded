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
    persist = root/"persist"
    persist.mkdir()
    profiles = persist/"mmi-carplay-wired"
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
                .replace("/mnt/efs-system",str(flash)).replace("/mnt/efs-persist",str(persist))
                .replace(" /lsd/lsd."," "+str(flash)+"/lsd/lsd.")
                .replace("sleep 2","sleep 0.05").replace("sleep 5","sleep 0.05"))

    # No test can call mount on the host.
    tools=root/"tools"
    tools.mkdir()
    (tools/"mount").write_text(f'#!/bin/sh\n[ "$#" = 0 ] || exit 77\necho "dev {flash} rw"\necho "dev {disk} rw"\necho "tmp {ram} rw"\necho "dev {persist} rw"\n')
    (tools/"mount").chmod(0o700)
    (tools/"mv").write_text("""#!/bin/sh
case "$1" in
    */.mmi-carplay-wired-new) [ "$FAIL_MV" != app ] || exit 77 ;;
    */lsd.sh.carplay-new) [ "$FAIL_MV" != startup ] || exit 77 ;;
esac
exec /bin/mv "$@"
""")
    (tools/"mv").chmod(0o700)
    (tools/"pidin").write_text("""#!/bin/sh
echo j9
if [ "$SIM_ACTIVE" = yes ] || [ -f listening-test ]; then echo waiter; fi
""")
    (tools/"pidin").chmod(0o700)
    env=dict(os.environ, PATH=str(tools)+":/usr/bin:/bin")
    pages=b"pages"
    viewer=b"""#!/bin/sh
if [ "$1" = --wait-back ]; then
    if [ ! -e tried ]; then touch tried; exit 1; fi
    if [ -e tested ]; then
        [ -e reopen ] || exit 1
        rm -f reopen
        touch reopened
        exit 0
    fi
    touch listening-test
    while [ -d ../mmi-cp-install ]; do sleep .05; done
    rm -f listening-test
    touch tested
    exit 0
fi
test "$0" = ./cp-view && test ! -L ./cp-view && test ! -L ./mmi-wired &&
test -x ./mmi-wired && test -d state/lockdown && test -f MFI/identity.pk8 &&
test -f wait.bin && test -s "$MMI_CP_DISPLAY" && {
    if [ -f state/lockdown/phone-A.plist ]; then
        echo reloaded >> "$MMI_CP_TRACE"
    else
        echo dummy-A > state/lockdown/phone-A.plist
        echo dummy-host > state/lockdown/SystemBUID
        echo dummy-identity > state/airplay-identity
        echo dummy-pairing > state/airplay-pairings
    fi
    echo projected >> "$MMI_CP_TRACE"
}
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
    legacy = Path(__file__).with_name("boot-v1.fixture").read_text()
    old_starts = []
    for pin, expected in [("1972191080 1736","518639127 3325"), ("4247998660 1675","2670102738 3325")]:
        previous = factory + legacy.replace("@START@",pin).encode()
        if real:
            assert cksum(previous) == expected
        else:
            manager = manager.replace(expected,cksum(previous))
        old_starts.append(previous)
    for pin, expected in [("4277248685 2018","486481324 3791"), ("3090044674 2018","967645003 3791"), ("387534870 2427","1556987330 3790"), ("975939947 2427","2002019715 3790")]:
        v2=Path(__file__).with_name("boot-v2.fixture").read_text().replace("@START@",pin).encode()+factory
        if real:
            assert cksum(v2)==expected
        else:
            manager=manager.replace(expected,cksum(v2))
        old_starts.append(v2)
    v3=Path(__file__).with_name("boot-v3.fixture").read_text().replace("@START@","3758875660 2643").encode()+factory
    if real:
        assert cksum(v3)=="796767622 3794"
    else:
        manager=manager.replace("796767622 3794",cksum(v3))
    old_starts.append(v3)
    v4=Path(__file__).with_name("boot-v4.fixture").read_text().replace("@START@","1247755397 2854").encode()+factory
    if real:
        assert cksum(v4)=="1472876344 3794"
    else:
        manager=manager.replace("1472876344 3794",cksum(v4))
    old_starts.append(v4)
    v5=Path(__file__).with_name("boot-v5.fixture").read_text().replace("@START@","4205686341 2849").encode()+factory
    if real:
        assert cksum(v5)=="2834318687 3794"
    else:
        manager=manager.replace("2834318687 3794",cksum(v5))
    old_starts.append(v5)
    v6=Path(__file__).with_name("boot-v6.fixture").read_text().replace("@START@","1290737458 2852").encode()+factory
    if real:
        assert cksum(v6)=="3939019706 3794"
    else:
        manager=manager.replace("3939019706 3794",cksum(v6))
    old_starts.append(v6)
    v7=Path(__file__).with_name("boot-v7.fixture").read_text().replace("@START@","1415930158 4888").encode()+factory
    if real:
        assert cksum(v7)=="144515680 3794"
    else:
        manager=manager.replace("144515680 3794",cksum(v7))
    old_starts.append(v7)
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

    def act(n, ok=True, resume=False):
        cmd = [recovery/"run.sh",recovery] if n=="rescue" else [sd/"carplay_disk.sh",sd,str(n)]
        if resume:
            cmd.append("resume")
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
    assert installed==(sd/"boot-hook.sh").read_bytes()+factory
    assert backup.read_bytes()==factory==(sd/"carplay-backup/lsd.sh").read_bytes()
    assert (app/"MFI/identity.pk8").stat().st_mode & 0o077 == 0
    # Manual launch uses disk executables, even with no SD executables.
    (sd/"bin").rename(sd/"offline")
    act(25)
    report=ram/"mmi-cp-manual.log"
    assert report.read_text().splitlines()==["Persistent phone profiles","projected"]
    assert (profiles/"lockdown/phone-A.plist").read_text()=="dummy-A\n"
    assert all(not f.stat().st_mode & 0o077 for f in [profiles,*profiles.rglob("*")])
    (profiles/"lockdown/phone-B.plist").write_text("dummy-B")
    (profiles/"lockdown/phones").write_text("phone-A\nphone-B\n")
    saved={f:f.read_bytes() for f in profiles.rglob("*") if f.is_file()}
    # Clear all volatile state and verify a second launch finds both phones.
    report.unlink()
    assert not list(ram.iterdir())
    act(25)
    assert "reloaded" in report.read_text()
    assert all(f.read_bytes()==contents for f,contents in saved.items())
    assert not any("plist" in f.name or "airplay-" in f.name for f in sd.rglob("*"))
    unsafe=profiles/"lockdown/foreign.plist"
    unsafe.symlink_to(root/"marker")
    act(25)
    assert "Temporary phone profiles" in report.read_text()
    assert not (root/"marker").read_bytes()
    unsafe.unlink()
    persist.rename(root/"offline-persist")
    act(25)
    assert "Temporary phone profiles" in report.read_text()
    (root/"offline-persist").rename(persist)
    print("PASS multiple private profiles, RAM cleared, unavailable settings and symlink guard")
    assert start.read_bytes()==installed and not (ram/"mmi-cp-install").exists()
    (sd/"offline").rename(sd/"bin")
    (app/"cp-view").write_bytes(b"broken")
    act(25,False)
    (app/"cp-view").write_bytes(viewer)
    print("PASS direct launch from disk, unchanged startup, modified viewer refused")
    # Same-build reinstall replaces the program without writing flash.
    env["FAIL_MV"]="startup"
    (app/"mmi-wired").write_bytes(b"old")
    (sd/"MFI/identity.pk8").unlink()
    act(23)
    assert (app/"mmi-wired").read_bytes()==receiver
    assert (app/"MFI/identity.pk8").read_bytes()==b"dummy"
    (sd/"MFI/identity.pk8").write_bytes(b"dummy")
    del env["FAIL_MV"]
    assert all(f.read_bytes()==contents for f,contents in saved.items())
    if not real:
        stale=ram/"mmi-cp-watch-v7"
        stale.mkdir()
        (stale/"phase").write_text("listening")
        sd.rename(root/"disconnected")
        app.rename(disk/"delayed")
        subprocess.run(["bash",start],env=env,cwd=root,check=True,timeout=2)
        watch=ram/"mmi-cp-watch-v8"
        for _ in range(40):
            if (watch/"phase").exists() and (watch/"phase").read_text().strip()=="waiting-media":
                break
            time.sleep(.025)
        else:
            raise AssertionError("startup did not wait for the media disk")
        (disk/"delayed").rename(app)
        assert (root/"original-started").exists()
        assert (stale/"phase").read_text()=="listening"
        for _ in range(80):
            trace=ram/"mmi-cp-watch-v8/carplay.log"
            if trace.exists() and "projected\nSession completed" in trace.read_text() and not (ram/"mmi-cp-test").exists():
                break
            time.sleep(.05)
        else:
            raise AssertionError("installed session did not start or clean up")
        assert "reloaded" in trace.read_text()
        assert all(f.read_bytes()==contents for f,contents in saved.items())
        (root/"disconnected").rename(sd)
        assert (watch/"back-seen").exists() and (watch/"tried").exists()
        assert (profiles/"lockdown/phone-A.plist").exists()
        trace.write_text("")  # require completion of the second session
        (watch/"reopen").touch()
        for _ in range(80):
            if (watch/"reopened").exists() and "Session completed" in trace.read_text() and not (ram/"mmi-cp-test").exists():
                break
            time.sleep(.025)
        else:
            raise AssertionError("listener failed to reopen after viewer exit")
        act("listen")
        assert (profiles/"lockdown/phone-A.plist").exists()
        print("PASS persistent phone profile reused across manual launch, boot and BACK")
        print("PASS Audi startup, delayed disk, input retry, SD-free launch and cleanup")
    start.write_bytes(installed+b"other")
    act(23,False)
    act(24,False)
    assert start.read_bytes()==installed+b"other"
    start.write_bytes(installed)
    (app/"foreign").touch()
    act(23,False)
    assert start.read_bytes()==installed
    act(24,False)
    assert (app/"foreign").exists() and start.read_bytes()==factory
    (app/"foreign").unlink()
    (profiles/"foreign").touch()
    act(24,False)
    assert (profiles/"foreign").exists()
    (profiles/"foreign").unlink()
    act(24)
    assert not app.exists() and not profiles.exists()
    act(23)
    act("rescue")
    assert start.read_bytes()==factory and not app.exists() and not backup.exists()
    for previous in old_starts:
        act(23)
        start.write_bytes(previous)
        (app/"mmi-wired").write_bytes(b"old")
        (app/"MFI/identity.pk8").write_bytes(b"previous identity")
        for failure in ("app","startup"):
            env["FAIL_MV"]=failure
            act(23,False)
            assert start.read_bytes()==previous and (app/"mmi-wired").read_bytes()==b"old"
            assert list(disk.iterdir())==[app]
        del env["FAIL_MV"]
        act(23)
        assert start.read_bytes()==installed and (app/"mmi-wired").read_bytes()==receiver
        assert (app/"MFI/identity.pk8").read_bytes()==b"previous identity"
        assert backup.read_bytes()==factory==(sd/"carplay-backup/lsd.sh").read_bytes()
        act("rescue")
        assert start.read_bytes()==factory and not app.exists()
        act(23)
        start.write_bytes(previous)
        act(24)
        assert start.read_bytes()==factory and not app.exists()
    if not real:
        # Simulate a later boot where no startup job claimed the directory.
        # Move the first watch tree away without disturbing its shell.
        watch.rename(ram/"prior-boot")
        act(23)
        before=start.read_bytes()
        status=marker.read_bytes()
        act("listen",resume=True)
        assert marker.read_bytes()==status and (sd/"carplay-listener.txt").exists()
        for _ in range(80):
            if (watch/"back-seen").exists() and (profiles/"lockdown/phone-A.plist").exists() and not (ram/"mmi-cp-test").exists():
                break
            time.sleep(.05)
        else:
            raise AssertionError("card could not restart the missing listener")
        assert start.read_bytes()==before
        act("rescue")
        print("PASS missing boot listener relaunched without startup writes")
        watch.rename(ram/"second-boot")
        act(23)
        watch.mkdir()
        (watch/"phase").write_text("back-released")
        (watch/"back-seen").touch()
        (watch/"start.sh").write_bytes(b"old launcher")
        (watch/"waiter").write_bytes(b"old viewer")
        env["SIM_ACTIVE"]="yes"
        act("listen")
        assert (watch/"waiter").read_bytes()==b"old viewer"
        del env["SIM_ACTIVE"]
        act("listen")
        assert "listener running" in marker.read_text()
        assert (watch/"waiter").read_bytes()==viewer
        assert (watch/"start.sh").read_bytes()==(app/"installed.sh").read_bytes()
        assert (ram/"mmi-cp-watch-v8.previous/waiter").read_bytes()==b"old viewer"
        for _ in range(80):
            if (profiles/"lockdown/phone-A.plist").exists() and not (ram/"mmi-cp-test").exists():
                break
            time.sleep(.05)
        else:
            raise AssertionError("BACK did not launch after stale listener repair")
        assert start.read_bytes()==before
        act("rescue")
        print("PASS stale BACK listener after upgrade, active process guard and relaunch")
    # Power loss after moving the existing app aside, before publishing.
    act(23)
    shutil.copytree(app, disk/".mmi-carplay-wired-new")
    app.rename(disk/".mmi-carplay-wired-old")
    act(23,False)
    act("rescue")
    assert start.read_bytes()==factory and not list(disk.iterdir())
    print("PASS recovery from an interrupted directory swap")
    print("PASS eleven previous releases, same-version reinstall, rollback, identity and recovery")
    print("PASS firmware guard, failed copy, install, conflict, restore and recovery")


with tempfile.TemporaryDirectory() as work:
    test(Path(work),len(sys.argv)==3)
