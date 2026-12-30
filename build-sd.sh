#!/usr/bin/env bash
# Build the combined local CarPlay card from a Git checkout. Never read a live SD.
set -euo pipefail

if [[ $# != 1 || $1 == --help || $1 == -h ]]; then
    echo "Usage: ./build-sd.sh /path/to/install-card-v0.5.6-beta.zip"
    echo "An unmodified extracted install-card directory also works."
    [[ $# == 1 ]] && exit 0
    exit 2
fi
installer=$(realpath -e -- "$1")
cd "$(dirname "$0")"
root=$PWD
bmw=third_party/bmw-cic-mmi
export CC=${CC:-sh-unknown-nto-qnx6.3.0-gcc}
strip=${STRIP:-ntosh-strip}
for tool in git tar awk python3 "$CC" "$strip"; do
    command -v "$tool" >/dev/null || { echo "Missing build tool: $tool" >&2; exit 1; }
done
export PYTHONDONTWRITEBYTECODE=1
python3 - "$installer" <<'PY'
import hashlib, sys
from pathlib import Path
from PIL import ImageFont
sys.path.insert(0, "carplay/tester")
from make_sd_menu import STOCK, STOCK_TREE, stock_digest
ImageFont.truetype("DejaVuSans.ttf", 19)
path = Path(sys.argv[1])
if path.is_dir():
    valid = stock_digest(path) == STOCK_TREE
else:
    valid = hashlib.sha256(path.read_bytes()).hexdigest() == STOCK
if not valid:
    sys.exit("Expected the original v0.5.6-beta installer ZIP or unmodified install-card directory.")
PY

echo "Preparing the wired receiver and decoder"
git submodule update --init --checkout -- "$bmw"
deps=(aa/third_party/mbedtls cpl/third_party/lwip cpl/third_party/monocypher)
git -C "$bmw" submodule update --init --checkout -- "${deps[@]}"

# Build from exactly the source snapshot that will accompany the binaries.
mkdir -p out
work=$(mktemp -d "$root/out/.build-ami.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
python3 carplay/tester/release.py stage "$work"
cd "$work/source"
echo "Compiling QNX SH4 receiver and viewer"
bash carplay/build-binaries.sh "$work/bin"

echo "Packaging SD card"
python3 carplay/tester/make_sd_menu.py "$work/bin/cp-view" \
    "$work/bin/mmi-wired" "$installer" "$work/card"
cp carplay/tester/SD-README.txt "$work/card/README.txt"
cp carplay/third_party/libsbc/LICENSE "$work/card/libsbc-LICENSE.txt"
echo 'mm=170x101' > "$work/card/display.conf"
python3 carplay/tester/release.py bundle "$work"
cd "$root"
python3 - "$work" <<'PY'
import sys
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED

work = Path(sys.argv[1])
card = work / "card"
archive = work / "ami-sd-menu.zip"
with ZipFile(archive, "w", ZIP_DEFLATED) as z:
    for path in sorted(card.rglob("*")):
        if path.is_file():
            name = path.relative_to(card).as_posix()
            if path.suffix.lower() in {".log", ".key", ".crt", ".pem", ".pk8", ".p7b", ".img"}:
                sys.exit(f"Unexpected private file: {name}")
            z.write(path, name)
with ZipFile(archive) as z:
    names = set(z.namelist())
    required = {"copie_scr.sh", "run.sh", "bin/cp-view", "bin/mmi-wired",
                "display.conf", "install-card/run.sh", "source.zip", "SHA256SUMS",
                "licenses/carplay/LICENSE", "licenses/LICENSE.md", "licenses/NOTICE.md",
                "licenses/THIRD-PARTY.md", "licenses/BMW-NOTICE.txt"}
    if names & {"carplay.sh", "session.sh"}:
        sys.exit("Unexpected temporary launcher")
    required.update({"boot-hook.sh", "installed.sh", "carplay_disk.sh",
                     "carplay-recovery/run.sh", "carplay-recovery/copie_scr.sh",
                     "carplay-recovery/boot-hook.sh", "carplay-recovery/carplay_disk.sh"})
    if z.testzip() or required - names or {n for n in names if n.startswith("MFI/")} != {"MFI/README.txt"}:
        sys.exit("SD archive verification failed")
# Keep a separate, matching restore ZIP even if the primary card is lost.
restore = work / "carplay-recovery.zip"
with ZipFile(restore, "w", ZIP_DEFLATED) as z:
    recovery = card / "carplay-recovery"
    for path in sorted(recovery.rglob("*")):
        if path.is_file():
            z.write(path, path.relative_to(recovery))
with ZipFile(restore) as z:
    if z.testzip():
        sys.exit("CarPlay recovery ZIP verification failed")
restore.replace("out/carplay-recovery.zip")
archive.replace("out/ami-sd-menu.zip")
PY
echo "Local build only. Resolve the cp-view licensing conflict before redistribution."
echo "Ready: $root/out/ami-sd-menu.zip"
echo "Separate removal card: $root/out/carplay-recovery.zip"
