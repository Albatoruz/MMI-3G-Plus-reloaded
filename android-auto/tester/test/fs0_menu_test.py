"""Simulate the MMI control channel and display. No hardware needed."""
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time

tester = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(tester))
cp = tester.parents[1] / "carplay"
sys.path.insert(0, str(cp / "tester"))
from make_fs0_menu import pages, encode_pages
from make_bss_card import screen

native = tester.parent / "native"
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    exe = root / "viewer"
    (root / "cp_view.c").write_bytes((cp / "native/cp_view.c").read_bytes())
    (root / "fs0_menu.h").write_text((cp / "native/fs0_menu.h").read_text().replace("/bin/ksh", "/bin/sh"))
    subprocess.run(["gcc", "-O2", "-pthread", "-std=gnu99", "-I.", "-I", cp / "native", root / "cp_view.c",
                    "fbscreen.c", "yuvdraw.c", *sorted((native / "swdec").glob("*.c")),
                    cp / "native/test/temporary_platform.c", "-Wl,--wrap=open", "-o", exe], cwd=native, check=True)
    data = pages()
    bluetooth = encode_pages(25,screen)
    combined = pages(True)
    cpl = tester.parents[2] / "bmw-cic-mmi/cpl"
    probe = root / "probe"
    subprocess.run(["gcc", "-O2", "-DMMI_NATIVE_SOCKETS", "-Isrc", "-Isrc/common",
                    "mmi/wlan_probe.c", "src/airplay/ap_net_lwip.c", "src/common/cp_log.c",
                    "-pthread", "-o", probe], cwd=cpl, check=True)
    for mode in ("bt-ok", "bt-back", "bt-camera", "bt-fail", "cp-add", "cp-remove", "cp-cancel", "wlan", "wired-option", "close", "back", "camera", "success", "combined-close",
                 "combined-copy", "carplay", "missing", "cancel", "install"):
        wd = root / mode
        wd.mkdir()
        (wd / "fs0-backup.tag").touch()
        multi = not mode.startswith("bt-") and mode not in ("close", "back", "camera", "success", "failure")
        (wd / "fs0-pages.bin").write_bytes(combined if multi else data)
        if mode.startswith("bt-"):
            (wd / "fs0-pages.bin").write_bytes(bluetooth)
            program = wd / "bss-link"
            program.write_text("#!/bin/sh\nprintf 'M\\000\\000\\000'\nsleep .2\n" +
                               ("read dummy\n" if mode in ("bt-camera","bt-back") else
                                "printf '"+("H" if mode=="bt-ok" else "E")+"\\000\\000\\000'\n"))
            program.chmod(0o700)
        if multi:
            (wd / "combined.tag").touch()
        if mode.startswith("cp-") or mode in ("wlan", "wired-option"):
            (wd / "wlan-probe").symlink_to(probe)
            if mode.startswith("cp-"):
                (wd / "manage.tag").touch()
                if mode == "cp-remove":
                    (wd / "installed.tag").touch()
        if mode in ("carplay", "wired-option"):
            (wd / "identity.tag").touch()
        (wd / "extract.sh").write_text('touch "$1/started"\nsleep 0.3\nexit %d\n' % (mode == "failure"))
        layers = wd / "layers"
        keys, reader = socket.socketpair(type=socket.SOCK_DGRAM)
        with keys, reader, subprocess.Popen([exe, "fs0-pages.bin"], cwd=wd,
                env=dict(os.environ, BUTTON_FD=str(reader.fileno()), MMI_BACKUP_SD=str(wd)),
                pass_fds=[reader.fileno()]) as proc:
            def wait(n):
                for _ in range(300):
                    if layers.exists() and layers.read_text().count("90") >= n:
                        return
                    time.sleep(.01)
                proc.kill()
                raise AssertionError(mode)

            def send(byte, value):
                packet = bytearray(27)
                packet[14] = 1
                packet[byte] = value
                keys.send(packet)

            wait(1)
            if mode.startswith("cp-") or mode in ("wlan", "wired-option"):
                send(6, 2)
                wait(3)
                send(1, 128)
                send(1, 0)
                wait(4)
                if mode.startswith("cp-"):
                    send(6, 2)
                    wait(6)
                    send(1, 128)
                    send(1, 0)
                    wait(7)
                    if mode != "cp-cancel":
                        send(6, 1)
                        wait(8)
                if mode == "wired-option":
                    send(6, 1)
                    wait(5)
                send(1, 128)
                send(1, 0)
                if mode == "cp-cancel":
                    wait(8)
                    send(1, 64)
                if mode == "wlan":
                    wait(5)
                    with socket.create_connection(("127.0.0.1", 7000), timeout=2) as browser:
                        time.sleep(0.35)
                        browser.sendall(b"GET / HTTP/1.1\r\nHost: localhost\r\nX-Test: ")
                        browser.sendall(b"x" * 1400 + b"\r\n\r\n")
                        assert b"WLAN test passed" in browser.makefile("rb").read()
                    wait(6)
                    assert "HTTP round trip completed" in (wd / "wireless.log").read_text()
                    send(1, 64)
            elif mode.startswith("bt-"):
                send(6,1)
                wait(2)
                send(1,128)
                send(1,0)
                wait(3)
                if mode=="bt-camera":
                    (wd / "camera").touch()
                else:
                    if mode!="bt-back":
                        wait(4)
                    send(1,64)
            elif mode == "camera":
                (wd / "camera").touch()
            elif mode == "back":
                send(1, 64)
            elif mode in ("carplay", "missing", "cancel", "install"):
                steps = 2 if mode in ("carplay", "missing") else 3
                send(6, steps)
                wait(steps + 1)
                send(1, 128)
                send(1, 0)
                if mode != "carplay":
                    wait(steps + 2)
                    if mode == "install":
                        send(6, 1)
                        wait(steps + 3)
                    send(1, 128)
                    send(1, 0)
                    if mode != "install":
                        wait(steps + 3)
                        send(1, 128)
            elif mode in ("close", "combined-close"):
                send(1, 128)
            else:
                send(6, 1)
                wait(2)
                send(1, 128)

            assert proc.wait(3) == {"cp-add": 23, "cp-remove": 24, "success": 22, "combined-copy": 22, "carplay": 20, "wired-option": 20, "install": 21}.get(mode, 0)
            assert not (wd / "started").exists()
            if mode in ("success", "combined-copy"):
                assert layers.read_text().split()[-1] == "16"
            print("PASS", mode)
    # Before any video arrives BACK must release the waiting page.
    wd = root / "waiting"
    wd.mkdir()
    (wd / "wait.bin").write_bytes(combined)
    (wd / "marker").touch()
    peer = wd / "mmi-wired"
    peer.write_text("#!/bin/sh\nread line\n")
    peer.chmod(0o700)
    keys, reader = socket.socketpair(type=socket.SOCK_DGRAM)
    with keys, reader, subprocess.Popen([exe, "marker"], cwd=wd,
            env=dict(os.environ, BUTTON_FD=str(reader.fileno()), MMI_CP_TRACE=str(wd / "trace")),
            pass_fds=[reader.fileno()]) as proc:
        layers = wd / "layers"
        wait(1)
        send(1, 64)
        assert proc.wait(4) == 0
        assert layers.read_text().split() == ["90", "16"]
        assert "Waiting screen shown" in (wd / "trace").read_text()
        print("PASS waiting screen and BACK")
    # AMI-only cards skip the wireless submenu and show USB phases before video.
    ami = pages(True, wired=True)
    for mode in ("ami-launch", "ami-error", "ami-pairing-back"):
        wd = root / mode
        wd.mkdir()
        layers = wd / "layers"
        env = dict(os.environ, MMI_BACKUP_SD=str(wd), MMI_AMI_VIEW="1")
        if mode == "ami-launch":
            for tag in ("fs0-backup.tag", "combined.tag", "identity.tag"):
                (wd / tag).touch()
            (wd / "fs0-pages.bin").write_bytes(ami)
            arg = "fs0-pages.bin"
        else:
            (wd / "wait.bin").write_bytes(ami)
            (wd / "marker").touch()
            arg = "marker"
            peer = wd / "mmi-wired"
            peer.write_text("#!/bin/sh\nprintf '\\043' >ami.page\nsleep .55\nprintf '\\044' >ami.page\nsleep .55\n" +
                            ("exit 1\n" if mode == "ami-error" else "read key\n"))
            peer.chmod(0o700)
        keys, reader = socket.socketpair(type=socket.SOCK_DGRAM)
        env["BUTTON_FD"] = str(reader.fileno())
        with keys, reader, subprocess.Popen([exe, arg], cwd=wd, env=env,
                                            pass_fds=[reader.fileno()]) as proc:
            wait(1)
            if mode == "ami-launch":
                send(6,2)
                wait(3)
                send(1,128)
                assert proc.wait(4) == 20
            else:
                wait(4 if mode=="ami-error" else 3)
                send(1,64)
                assert proc.wait(4) == 0
            assert layers.read_text().split()[-1]=="16"
            print("PASS", mode)
