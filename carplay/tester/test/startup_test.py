"""Simulate inserting the main card after a failed BACK launch."""
from pathlib import Path
import subprocess
import tempfile

menu = (Path(__file__).resolve().parents[1]/"mmi/fs0_menu.sh").read_text()
snapshot = menu[menu.index("boot_snapshot()"):menu.index("if [ -f /mnt/efs-system")]
with tempfile.TemporaryDirectory() as work:
    root = Path(work)
    watch = root/"mmi-cp-watch"
    for folder in ("disk", "bin", "mmi-cp-watch"):
        (root/folder).mkdir()
    for name in ("ami-wired.tag", "installed.sh", "disk/installed.sh", "bin/cp-view"):
        (root/name).touch()
    snapshot = snapshot.replace("/mnt/mediadisk/mmi-carplay-wired", "disk")
    def run():
        subprocess.run(["sh", "-c", """SD=. RAM=. R=./mmi-fs0
pidin() { echo private-process-name; [ ! -f waiter-running ] || echo ./waiter; }
""" + snapshot], cwd=root, check=True)
        return (root/"carplay-startup.txt").read_text()
    report = run()
    assert "copied-listener no" in report and "waiter absent" in report
    (watch/"phase").write_text("listening")
    (watch/"back-seen").touch()
    (watch/"back-state").write_text("short")
    (watch/"waiter").touch()
    (root/"waiter-running").touch()
    (watch/"carplay.log").write_text("Opening display\nUSB trust accepted\nUSB session starting\nConnecting 60s\nExit BACK before picture\nWheel detected\nWheel sent\nButton sent\nRelease sent\nPhone requested Audi\nSession completed\nPCM stream opened\nPCM stream past one second\nPCM stream fallback\nSBC stream opened\nSBC stream past one second\nSBC buffer ran dry\nPCM private-message\nDisplay open failed\n")
    report = run()
    assert "copied-listener yes" in report and "waiter running" in report
    assert "back-state short" in report
    assert "phase listening" in report and "back-seen yes" in report
    assert "USB trust accepted\nUSB session starting" in report
    assert "Connecting 60s\nExit BACK before picture" in report
    assert "Wheel detected\nWheel sent\nButton sent\nRelease sent\nPhone requested Audi\nSession completed" in report
    assert "PCM stream opened\nPCM stream past one second\nPCM stream fallback" in report
    assert "Display open failed" in report and "private" not in report
    audio = root/"carplay-audio.txt"
    prior = audio.read_text()
    assert "SBC stream opened\nSBC stream past one second\nSBC buffer ran dry" in prior
    assert "private" not in prior and "Wheel" not in prior
    (watch/"carplay.log").unlink()
    run()
    assert audio.read_text() == prior
    print("PASS startup snapshot, listener detection and log filtering")
