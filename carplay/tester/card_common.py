"""Use the shared Audi SD encoder with the CarPlay menu templates."""
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "android-auto" / "tester"))
from make_card import autorun, cksum, script as render


def script(name, values):
    template = HERE / "mmi" / name
    # The common launcher and optional development helpers live with Audi's tools.
    return render(str(template) if template.is_file() else name, values)
