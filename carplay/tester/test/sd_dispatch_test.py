"""Simulate the SD launcher using harmless shell stubs. Never run the installer."""
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root))
from card_common import cksum, script

with tempfile.TemporaryDirectory() as tmp:
    sd = Path(tmp)
    ram = sd / "ram"
    ram.mkdir()
    for name in ("combined-menu.tag", "fs0-backup.tag", "marker"):
        (sd / name).touch()
    for mode in ("close", "cp", "aa", "corrupt", "copy"):
        rc = {"close": 0, "cp": 20, "aa": 21, "corrupt": 21, "copy": 22}[mode]
        sums = {"MANAGE": "", "PROBE": "", "FILTER": "", "PROBE_LAUNCH": ""}
        for key, name in dict(VIEW="bin/cp-view", COPY="extract.sh", PAGES="fs0-pages.bin",
                              AAENTRY="install-card/run.sh",
                              COMMON="install-card/common.sh", MANIFEST="install-card/files/manifest.txt").items():
            f = sd / name
            f.parent.mkdir(exist_ok=True, parents=True)
            data = f"#!/bin/sh\nexit {rc}\n" if key == "VIEW" else 'echo "$1" > "$1/result"\n'
            if key == "COPY":
                data = 'test -x "$2" && echo "$1" > "$1/result"\n'
            f.write_text(data)
            sums[key] = cksum(f.read_bytes())
        if mode == "corrupt":
            (sd / "install-card/common.sh").write_text("bad")
        def render_menu():
            run = script("fs0_menu.sh", sums).decode().replace("mount |", "echo 'test /fs/tmpfs tmpfs' |")
            run = run.replace("/fs/tmpfs", str(ram)).replace("/etc/pci-3g_9411.cfg", str(sd / "marker"))
            run = run.replace("/bin/ksh", "/bin/sh").replace("/mnt/efs-system", str(sd))
            return run.replace("/mnt/mediadisk/mmi-carplay-wired", str(sd))

        (sd / "run.sh").write_text(render_menu())
        result = subprocess.run(["sh", sd / "run.sh", sd])
        assert result.returncode == (20 if mode == "cp" else int(mode == "corrupt"))
        assert not list(ram.iterdir())
        for folder in (sd, sd / "install-card"):
            output = folder / "result"
            assert output.exists() == (mode == "copy" if folder == sd else mode == "aa")
            if output.exists():
                assert output.read_text().strip() == str(folder)
                output.unlink()
        print("PASS", "retired live action refused" if mode == "cp" else mode)
        if mode == "close":
            # The manager must receive listen even when the stale RAM directory exists.
            (ram / "mmi-cp-watch").mkdir()
            (sd / "ami-wired.tag").touch()
            (sd / "owner").touch()
            manager = sd / "carplay_disk.sh"
            manager.write_text('echo "$2 $3" >> "$1/dispatch"\n')
            sums["MANAGE"] = cksum(manager.read_bytes())
            (sd / "run.sh").write_text(render_menu())
            subprocess.run(["sh", sd / "run.sh", sd], check=True)
            assert (sd / "dispatch").read_text().strip() == "listen"
            (sd / "bin/cp-view").write_text("#!/bin/sh\nexit 25\n")
            sums["VIEW"] = cksum((sd/"bin/cp-view").read_bytes())
            (sd/"run.sh").write_text(render_menu())
            subprocess.run(["sh", sd/"run.sh", sd], check=True)
            assert (sd/"dispatch").read_text().split()==["listen","25","listen","resume"]
            print("PASS disk launch dispatch")
            (sd / "ami-wired.tag").unlink()
            (ram / "mmi-cp-watch").rmdir()
            print("PASS Close checks an existing watch directory")
