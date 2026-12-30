"""Audit the local SD and recovery ZIPs. Pass --rebuild to use the QNX compiler."""
import argparse
import hashlib
from pathlib import Path
import subprocess
import sys
import tempfile
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from release import BMW, LEGAL

ROOT = Path(__file__).resolve().parents[3]


def verify(card, source, recovery):
    for origin, target in LEGAL.items():
        name = "licenses/" + target
        expected = (ROOT / origin).read_bytes()
        assert card.read(name) == recovery.read(name) == source.read(str(origin)) == expected
        assert card.read("carplay-recovery/" + name) == expected
    assert card.read("install-card/licences/LICENSE.md") == card.read("licenses/LICENSE.md")
    assert b"GPL-3.0-only" in source.read("carplay/patches/bmw-cic-wired.patch")
    assert len(source.read("REVISIONS.txt").splitlines()) == 4
    for name in ("carplay/build-binaries.sh", "build-sd.sh", "carplay/tester/release.py",
                 "carplay/patches/bmw-cic-wired.patch", "carplay/tester/mmi/installed.sh",
                 "carplay/native/build_temporary.sh", "carplay/native/cp_view.c",
                 "android-auto/native/fbscreen.c", "android-auto/tester/mmi/launcher.sh",
                 "carplay/tester/make_sd_menu.py", "carplay/third_party/libsbc/sbc.c"):
        assert source.read(name) == (ROOT / name).read_bytes(), name
    for name in ("com/c64avc/src/c64avc_cabac.c", "cpl/src/wired/iphone_wired.c",
                 "aa/third_party/mbedtls/library/ssl_tls.c", "cpl/third_party/lwip/src/core/init.c",
                 "cpl/third_party/monocypher/src/monocypher.c"):
        assert source.read(str(BMW / name)), name
    for archive in (card, source, recovery):
        assert archive.testzip() is None
        for name in archive.namelist():
            assert Path(name).suffix.lower() not in {
                ".log", ".key", ".crt", ".pem", ".pk8", ".p7b", ".img", ".der", ".p12"
            }, name
            assert ".git" not in Path(name).parts
    hashes = {line.split()[1]: line.split()[0] for line in card.read("SHA256SUMS").decode().splitlines()}
    assert hashes == {name: hashlib.sha256(card.read(name)).hexdigest()
                      for name in ("source.zip", "bin/cp-view", "bin/mmi-wired")}
    print("PASS notices, licence scope, source inputs, private-file exclusions and hashes", flush=True)


def main():
    if not __debug__:
        raise SystemExit("Run with assertions enabled")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--rebuild", action="store_true")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as work, zipfile.ZipFile(ROOT / "out/ami-sd-menu.zip") as card, \
            zipfile.ZipFile(ROOT / "out/carplay-recovery.zip") as recovery:
        with zipfile.ZipFile(card.extract("source.zip", work)) as source:
            verify(card, source, recovery)
            if args.rebuild:
                source.extractall(work)
                subprocess.run(["bash", "carplay/build-binaries.sh"], cwd=work, check=True)
                for name in ("mmi-wired", "cp-view"):
                    assert (Path(work) / "out/binaries" / name).read_bytes() == card.read("bin/" + name)
                print("PASS both binaries rebuilt byte-for-byte from source.zip")


if __name__ == "__main__":
    main()
