"""Run on Linux. Only host executables, simulated card and hardware, no USB."""

import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time

HERE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(HERE))
sys.dont_write_bytecode = True
from make_temporary import package
from card_common import cksum


def launcher(root):
    ram = root / "ram"
    ram.mkdir()
    work = ram / "mmi-cp-test"
    card = root / "sd"
    viewer = b"""#!/bin/sh
set -e
test -s MFI/certificate.p7b
test -s MFI/identity.pk8
test -d state/lockdown
if [ "$MMI_DISK_RECEIVER" = 1 ]; then
    test ! -f ./mmi-wired
    test -x "$(dirname "$0")/mmi-wired"
else
    test -x ./mmi-wired
fi
test -f "$1"
echo paired > state/lockdown/mock
echo "screen: first picture shown"
echo "private data"
"""
    package(card, viewer, b"#!/bin/sh\nexit 0\n")
    disk = root / "installed-disk"
    disk.mkdir()
    session = card / "session.sh"
    old = cksum(session.read_bytes())
    session.write_text(session.read_text().replace("/fs/tmpfs", str(ram)).replace("/mnt/mediadisk/mmi-carplay", str(disk)))
    script = (card / "run.sh").read_text().replace(old, cksum(session.read_bytes()))
    script = script.replace("mount |", "echo 'test /fs/tmpfs tmpfs' |")
    script = script.replace("/fs/tmpfs", str(ram)).replace("/bin/ksh", "/bin/bash")
    script = script.replace("/etc/pci-3g_9411.cfg", str(root / "unit"))
    script = script.replace(
        "/mnt/efs-system/mmi3gplus/enabled", str(root / "installed")
    )
    script = script.replace("/mnt/efs-persist/mmi3gplus/aa-disabled", str(root / "disabled"))
    script = script.replace("running=$(pidin", "pidin() { echo \"$PROCESSES\"; }\n    running=$(pidin")
    (card / "run.sh").write_text(script.replace("/mnt/mediadisk/mmi-carplay", str(disk)))

    def launch(expected, installed=False):
        rc = subprocess.run(
            ["bash", "run.sh", str(card)], cwd=card, timeout=5, env=dict(os.environ, MMI_DISK_RECEIVER="1" if installed else "")
        ).returncode
        status = (card / "status.txt").read_text()
        assert expected in status and "private data" not in status, status
        assert rc == (0 if "first picture" in expected else 1), rc

    launch("9411")
    (root / "unit").touch()
    launch("missing MFI")
    for item in ("certificate.p7b", "identity.pk8"):
        (card / "MFI" / item).write_text("placeholder")
    (root / "installed").touch()
    launch("already installed")
    (card / "ami-wired.tag").touch()
    launch("already installed")
    (root / "disabled").touch()
    os.environ["PROCESSES"] = "aa-hu"
    launch("USB projection already running")
    os.environ["PROCESSES"] = "MMI3GApplication"
    launch("first picture")
    del os.environ["PROCESSES"]
    (root / "installed").unlink()
    print("PASS parked AMI launcher with App connect disabled and USB owner guard")
    work.mkdir()
    launch("another session")
    work.rmdir()
    launch("first picture")
    assert not work.exists()
    for name in ("cp-view", "mmi-wired"):
        (disk / name).write_bytes((card / "bin" / name).read_bytes())
        (disk / name).chmod(0o700)
    launch("first picture", True)
    (disk / "mmi-wired").write_bytes(b"bad")
    launch("installed receiver checksum", True)
    print("PASS installed launch and integrity check")
    (card / "bin/cp-view").write_bytes(viewer + b"x")
    launch("bad copy")
    assert not work.exists()
    print("PASS staging, guards, status filtering and cleanup")


def wait_for(predicate, proc):
    end = time.monotonic() + 4
    while not predicate():
        assert proc.poll() is None and time.monotonic() < end
        time.sleep(0.01)


def exercise(root, exe, mode):
    wd = root / mode
    wd.mkdir()
    marker = wd / "card"
    marker.touch()
    layers = wd / "layers"
    peer = wd / "mmi-wired"
    peer.write_text("""#!/usr/bin/env python3
from pathlib import Path
import sys
data = Path("../frame.h264").read_bytes()
sys.stdout.buffer.write(b"V"+len(data).to_bytes(3,"big")+data)
sys.stdout.buffer.flush()
for key in sys.stdin:
    with open("keys","a") as f:
        f.write(key)
""")
    if mode == "connecting":
        peer.write_text("#!/bin/sh\ntouch waiting\ncat >/dev/null\n")
    peer.chmod(0o700)
    camera = wd / "camera"
    if mode == "busy":
        camera.touch()
    keys, reader = socket.socketpair(type=socket.SOCK_DGRAM)
    with (
        keys,
        reader,
        subprocess.Popen(
            [exe, marker],
            cwd=wd,
            env=dict(os.environ, BUTTON_FD=str(reader.fileno()), MMI_CP_TRACE="trace", MMI_AMI_VIEW="1"),
            pass_fds=[reader.fileno()],
        ) as proc,
    ):
        try:
            if mode == "busy":
                assert proc.wait(3) == 1 and not layers.exists()
                return
            if mode == "connecting":
                wait_for(lambda: (wd/"waiting").exists(), proc)
            else:
                wait_for(lambda: layers.exists() and "90" in layers.read_text(), proc)

            def press(byte, value, source=0):
                b = bytearray(27)
                b[14] = 1
                b[0] = source
                b[byte] = value
                keys.send(b)

            if mode == "connecting":
                press(1, 64)
                assert proc.wait(4) == 0
                assert "Exit BACK before picture" in (wd/"trace").read_text()
                return
            if mode == "burst":
                press(1, 128)
                for _ in range(5):
                    packet = bytearray(27)
                    packet[14], packet[1], packet[6] = 1, 128, 16
                    keys.send(packet)
                press(1, 0)
                log = wd / "keys"
                wait_for(lambda: log.exists() and "ok-" in log.read_text(), proc)
                events = log.read_text().split()
                assert events[0] == "ok+" and events[-1] == "ok-"
                assert len(events) > 2 and set(events[1:-1]) == {"right"}
                press(3, 4)
            elif mode == "keys":
                press(6, 2)
                press(7, 1)
                press(1, 128, 2)
                press(1, 128, 2)
                press(1, 0, 2)
                press(0, 16)
                press(0, 16)
                press(1, 2)
                press(1, 1)
                press(1, 8)
                press(1, 4)
                press(1, 64)
                press(1, 0)
                log = wd / "keys"
                wait_for(lambda: log.exists() and "back-" in log.read_text(), proc)
                assert log.read_text().split() == [
                    "right",
                    "right",
                    "left",
                    "ok+", "ok-",
                    "nav", "home+", "home-", "next", "prev", "play",
                    "back+", "back-",
                ]
                press(3, 4)
            elif mode == "pull":
                marker.unlink()
            elif mode == "reverse":
                camera.touch()
            else:
                proc.terminate()
            assert proc.wait(4) == 0
            assert layers.read_text().split() == (
                ["90"] if mode == "reverse" else ["90", "16"]
            )
        finally:
            if proc.poll() is None:
                proc.kill()


with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    launcher(root)
    native = HERE.parent / "native"
    shared = HERE.parents[1] / "android-auto/native"
    exe = root / "viewer"
    subprocess.run(
        [
            "gcc",
            "-O2",
            "-pthread",
            "-std=gnu99",
            "-I", shared,
            "cp_view.c",
            shared / "fbscreen.c",
            shared / "yuvdraw.c",
            *sorted((shared / "swdec").glob("*.c")),
            "test/temporary_platform.c",
            "-Wl,--wrap=open",
            "-o",
            exe,
        ],
        cwd=native,
        check=True,
    )
    subprocess.run(
        [
            os.environ.get("FFMPEG", "ffmpeg"),
            "-loglevel",
            "error",
            "-f",
            "lavfi",
            "-i",
            "testsrc2=size=800x480:rate=30",
            "-frames:v",
            "1",
            "-c:v",
            "libx264",
            "-profile:v",
            "baseline",
            "-refs",
            "1",
            "-f",
            "h264",
            root / "frame.h264",
        ],
        check=True,
    )
    for mode in ("busy", "connecting", "keys", "burst", "pull", "reverse", "signal"):
        exercise(root, exe, mode)
        print("PASS", mode)
    wd = root / "h4"
    wd.mkdir()
    peer = wd / "mmi-wlan"
    peer.write_text("""#!/usr/bin/env python3
import os,sys
assert sys.argv[1:] == ["MFI","state","network","3","H4","02:00:00:00:00:02"]
assert os.environ["MMI_CP_MIC"] == "1"
os.write(3, b"controller")
os.write(1, bytes([65,0,0,4,1,2,3,4,77,0,0,0]))
assert sys.stdin.buffer.read(258) == bytes([77,10]) + bytes(range(256))
os.write(3, b"captured")
os.write(1, bytes([109,0,0,0,69,0,0,0]))
""")
    peer.chmod(0o700)
    keys, reader = socket.socketpair(type=socket.SOCK_DGRAM)
    radio, h4 = socket.socketpair()
    speaker, sink = socket.socketpair()
    mic, source = socket.socketpair()
    with keys, reader, radio, h4, speaker, sink, mic, source:
        radio.settimeout(4)
        speaker.settimeout(4)
        source.setblocking(False)
        sink.setblocking(False)
        fds = [i.fileno() for i in (h4,sink,source)]
        p = subprocess.Popen([exe, peer, "--h4", "network", "02:00:00:00:00:02", *map(str,fds)],
                             cwd=wd, env=dict(os.environ,BUTTON_FD=str(reader.fileno())),
                             pass_fds=[reader.fileno(),*fds])
        try:
            assert radio.recv(10)==b"controller"
            assert speaker.recv(4)==bytes([1,2,3,4])
            mic.sendall(bytes(range(100)))
            time.sleep(.02)
            mic.sendall(bytes(range(100,256)))
            assert radio.recv(8)==b"captured"
            assert p.wait(4)==0
        finally:
            if p.poll() is None:
                p.kill()
                p.wait()
    print("PASS wireless viewer descriptor, PCM output and fragmented mic input")
