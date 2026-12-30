"""Drive the actual ch8 decoder and confirmation pages on a simulated display."""
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time
import zipfile

tester = Path(__file__).resolve().parents[1]
native = tester.parent / "native"
shared = tester.parents[1] / "android-auto/native"


def run(wd, args, inputs, expected):
    def send(byte, value, wheel=0):
        packet = bytearray(27)
        packet[14] = 1
        packet[6] = wheel
        packet[byte] = value
        send_fd.send(packet)

    (wd/"layers").unlink(missing_ok=True)
    send_fd, receive_fd = socket.socketpair(type=socket.SOCK_DGRAM)
    with send_fd, receive_fd, subprocess.Popen(
        [wd / "viewer", args], cwd=wd,
        env=dict(os.environ, BUTTON_FD=str(receive_fd.fileno()), MMI_BACKUP_SD=str(wd)),
        pass_fds=(receive_fd.fileno(),),
    ) as proc:
        try:
            if args == "--wait-back":
                send(1,64)
                send(1,0)
                time.sleep(.15)
                assert proc.poll() is None
                if inputs == ["triple"]:
                    send(1,128)  # a separate key cancels the preceding short press
                    send(1,0)
                    for i in range(3):
                        send(1,64,1)
                        send(1,0,1)
                        time.sleep(.08)
                        if i < 2:
                            assert proc.poll() is None
                else:
                    send(1,64)
                    time.sleep(2.15)
                    send(1,0)
            else:
                for _ in range(150):
                    if (wd/"layers").exists():
                        break
                    time.sleep(.02)
                assert (wd/"layers").exists()
                for key in inputs:
                    time.sleep(.15)
                    if key == "ok":
                        send(1,128)
                        send(1,0)
                    elif key == "back":
                        send(1,64)
                    else:
                        send(6,key)
            assert proc.wait(5)==expected, (inputs,expected,proc.returncode)
        finally:
            if proc.poll() is None:
                proc.kill()


with tempfile.TemporaryDirectory() as work:
    wd=Path(work)
    subprocess.run(["gcc","-O2","-pthread","-std=gnu99","-I",shared,
                    native/"cp_view.c",shared/"fbscreen.c",shared/"yuvdraw.c",
                    *sorted((shared/"swdec").glob("*.c")),native/"test/temporary_platform.c",
                    "-Wl,--wrap=open","-o",wd/"viewer"],check=True)
    with zipfile.ZipFile(sys.argv[1]) as z:
        assert {"carplay.sh", "session.sh"}.isdisjoint(z.namelist())
        assert b"carplay.sh" not in z.read("run.sh")
        assert b"--speaker" in z.read("bin/cp-view")
        assert b"maps:" in z.read("bin/mmi-wired")
        (wd/"fs0-pages.bin").write_bytes(z.read("fs0-pages.bin"))
    for name in ("manage.tag","combined.tag","fs0-backup.tag","identity.tag"):
        (wd/name).touch()
    run(wd,"--wait-back",[],0)
    assert (wd/"back-state").read_text().strip()=="held"
    run(wd,"--wait-back",["triple"],0)
    assert (wd/"back-state").read_text().strip()=="triple"
    print("PASS short BACK ignored, long release and triple tap accepted")
    for inputs, expected in [(["ok"],0),([1,"ok"],22),([2,"ok","ok","back"],0),
                             ([2,"ok",1,"ok"],23),([3,"ok",1,"ok"],21)]:
        run(wd,"fs0-pages.bin",inputs,expected)
    (wd/"identity.tag").unlink()
    run(wd,"fs0-pages.bin",[2,"ok",1,"ok","back"],0)
    (wd/"installed.tag").touch()
    (wd/"identity.tag").touch()
    run(wd,"fs0-pages.bin",[2,"ok",1,"ok"],25)
    run(wd,"fs0-pages.bin",[2,"ok",2,"ok",1,"ok"],23)
    run(wd,"fs0-pages.bin",[2,"ok","ok","ok"],0)
    print("PASS extraction, cancel, install, Android Auto, missing identity and reinstall")
