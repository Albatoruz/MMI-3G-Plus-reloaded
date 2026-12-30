"""Generate a menu or raw flash backup card. No install or undo actions."""
import sys
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "carplay/tester"))
from card_common import autorun, script


def build(card, raw=False):
    kind = "fs0" if raw else "menu"
    card.mkdir(parents=True, exist_ok=False)
    (card / f"{kind}-backup.tag").write_text(f"MMI 3G Plus {kind} backup only\n")
    (card / "run.sh").write_bytes(script("fs0_backup.sh" if raw else "backup.sh", {}))
    (card / "copie_scr.sh").write_bytes(autorun(script("launcher.sh", {})))


if __name__ == "__main__":
    raw = sys.argv[1:2] == ["--fs0"]
    if len(sys.argv) != 2 + raw:
        raise SystemExit("Usage: make_backup.py [--fs0] NEW_DIRECTORY")
    build(Path(sys.argv[-1]), raw)
