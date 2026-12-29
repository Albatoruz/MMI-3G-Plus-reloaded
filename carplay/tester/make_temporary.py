"""Build only the temporary SD tree. Never package private identity files."""

import argparse
from pathlib import Path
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
    card.mkdir(parents=True, exist_ok=False)
    (card / "bin").mkdir()
    (card / "MFI").mkdir()
    (card / "MFI/README.txt").write_text(
        "Place your authorized certificate.p7b and identity.pk8 here. Keep this card private.\n"
    )
    (card / "bin/cp-view").write_bytes(view)
    (card / "bin/mmi-wired").write_bytes(wired)
    (card / "session.sh").write_bytes(session)
    (card / "run.sh").write_bytes(run)
    (card / "copie_scr.sh").write_bytes(autorun(script("launcher.sh", {})))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("view", type=Path)
    parser.add_argument("receiver", type=Path)
    parser.add_argument("card", type=Path)
    args = parser.parse_args()
    package(
        args.card,
        program(args.view, b"/dev/ipc/ch8"),
        program(args.receiver, b"com.apple.carkit.service"),
    )
