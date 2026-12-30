"""Shared SD payload and legacy probe test fixtures."""

import sys

sys.dont_write_bytecode = True
from card_common import autorun, cksum, script


def program(path, marker):
    data = path.read_bytes()
    if (
        data[:6] != b"\x7fELF\x01\x01"
        or data[18:20] != b"\x2a\x00"
        or marker not in data
    ):
        raise ValueError(f"{path} is not the expected QNX SH4 executable")
    return data


def package(card, view, wired, screens=None, audio=None):
    session = script("temporary_session.sh", {})
    run = script(
        "temporary.sh",
        dict(SOUND=cksum(audio[0]) if audio else "", MIC=cksum(audio[1]) if audio else "",
             VIEW=cksum(view), WIRED=cksum(wired), SESSION=cksum(session), WAIT=cksum(screens) if screens else ""),
    )
    payload(card, view, wired)
    (card / "session.sh").write_bytes(session)
    (card / "run.sh").write_bytes(run)


def payload(card, view, wired):
    card.mkdir(parents=True, exist_ok=False)
    (card / "bin").mkdir()
    (card / "MFI").mkdir()
    (card / "MFI/README.txt").write_text(
        "Place your authorized certificate.p7b and identity.pk8 here. Keep this card private.\n"
    )
    (card / "bin/cp-view").write_bytes(view)
    (card / "bin/mmi-wired").write_bytes(wired)
    (card / "copie_scr.sh").write_bytes(autorun(script("launcher.sh", {})))
