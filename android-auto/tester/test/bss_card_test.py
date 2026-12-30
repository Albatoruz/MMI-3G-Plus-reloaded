"""Check the real ZIP and run its launcher against a temporary mock MMI."""
from pathlib import Path
import subprocess
import sys
import tempfile
import zipfile

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
from make_card import autorun, cksum, script

with tempfile.TemporaryDirectory() as work:
    root=Path(work)
    card=root/"SD"
    ram=root/"RAM"
    ram.mkdir()
    with zipfile.ZipFile(sys.argv[1]) as archive:
        assert archive.testzip() is None
        assert set(archive.namelist())=={"copie_scr.sh","run.sh","fs0-backup.tag",
                                          "bt-test/cp-view","bt-test/bss-link","bt-test/fs0-pages.bin"}
        archive.extractall(card)
    assert autorun((card/"copie_scr.sh").read_bytes())==script("launcher.sh",{})
    text=(card/"run.sh").read_text()
    for item in (card/"bt-test").iterdir():
        assert f'stage {item.name} "{cksum(item.read_bytes())}"' in text
    viewer=card/"bt-test/cp-view"
    old=cksum(viewer.read_bytes())
    viewer.write_text('#!/bin/sh\ntest -x ./bss-link && echo "probe finished" > bluetooth.log\n')
    text=text.replace(old,cksum(viewer.read_bytes())).replace('/fs/tmpfs',str(ram))
    text=text.replace('/etc/pci-3g_9411.cfg',str(viewer))
    text=text.replace("umask 077",f"umask 077\nmount() {{ echo 'tmp {ram} tmp'; }}")
    runner=root/"runner"
    runner.write_text(text)
    def run():
        return subprocess.run(["sh",runner,card]).returncode
    assert run()==0 and not list(ram.iterdir())
    assert (card/"bluetooth.log").read_text()=="probe finished\n"
    assert run()==0 and (card/"bluetooth-previous.log").read_text()=="probe finished\n"
    (card/"bt-test/bss-link").write_bytes(b"corrupt")
    assert run()!=0 and not list(ram.iterdir())
    assert "integrity" in (card/"bt-status.txt").read_text()
    print("PASS archive, staging, log rotation, corruption guard and cleanup")
