"""Stage explicit source inputs before compilation, then bundle that same tree."""
from pathlib import Path
import hashlib
import shutil
import subprocess
import sys
import zipfile

BMW = Path("third_party/bmw-cic-mmi")
DEPS = {
    "aa/third_party/mbedtls": ("include", "library", "LICENSE"),
    "cpl/third_party/lwip": ("src", "COPYING"),
    "cpl/third_party/monocypher": ("src", "LICENCE.md"),
}
LEGAL = {
    "LICENSE.md": "LICENSE.md",
    "NOTICE.md": "NOTICE.md",
    "THIRD-PARTY.md": "THIRD-PARTY.md",
    "carplay/LICENSE": "carplay/LICENSE",
    "carplay/third_party/libsbc/LICENSE": "libsbc-Apache-2.0.txt",
    "android-auto/native/swdec/LICENSE.md": "h264bsd.md",
    BMW / "NOTICE": "BMW-NOTICE.txt",
    BMW / "aa/third_party/mbedtls/LICENSE": "mbedtls.txt",
    BMW / "cpl/third_party/lwip/COPYING": "lwip.txt",
    BMW / "cpl/third_party/monocypher/LICENCE.md": "monocypher.md",
}


def export(repo, target, paths):
    target.mkdir(parents=True, exist_ok=True)
    with subprocess.Popen(["git", "-C", repo, "archive", "HEAD", *paths],
                          stdout=subprocess.PIPE) as archive:
        subprocess.run(["tar", "-xf", "-", "-C", target], stdin=archive.stdout, check=True)
        if archive.wait():
            raise SystemExit(f"Cannot export {repo}")
    return subprocess.check_output(["git", "-C", repo, "rev-parse", "HEAD"], text=True).strip()


def stage(src):
    # No recursive copy of the workspace, the installer or a live card.
    paths = [
        "README.md", "LICENSE.md", "NOTICE.md", "THIRD-PARTY.md", "build-sd.sh",
        ".gitmodules", "carplay/LICENSE", "carplay/build-binaries.sh",
        "carplay/patches/bmw-cic-wired.patch", "carplay/native/*.[ch]",
        "carplay/native/build_temporary.sh", "carplay/third_party/libsbc",
        "carplay/tester/*.py", "carplay/tester/mmi/*.sh", "carplay/tester/SD-README.txt",
        "android-auto/tester/make_card.py", "android-auto/tester/mmi/launcher.sh",
        "android-auto/native/swdec", "android-auto/native/*.h",
    ]
    paths.extend("android-auto/native/" + name + ".c" for name in (
        "iomplay_qnx", "fbscreen", "lmfb_qnx", "lmshow_qnx", "yuvdraw", "camwatch", "camwatch_qnx"))
    files = subprocess.check_output(["git", "ls-files", "-z", "--", *paths]).split(b"\0")
    for raw in files:
        if raw:
            path = Path(raw.decode())
            if path.is_symlink():
                raise SystemExit(f"Unexpected symlink {path}")
            (src / path).parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(path, src / path)
    revisions = {}
    revisions[BMW] = export(BMW, src / BMW, [
        "NOTICE", ".gitmodules", "com/c64avc/LICENSE", "com/c64avc/src",
        "cpl/LICENSE", "cpl/src", "cpl/tools/verify_sh4_chacha.py", "cpl/third_party/sources.txt"])
    for dep, paths in DEPS.items():
        revisions[BMW / dep] = export(BMW / dep, src / BMW / dep, paths)
    (src / "REVISIONS.txt").write_text("".join(f"{sha}  {repo}\n" for repo, sha in revisions.items()))
    for license_path in ("com/c64avc/LICENSE", "cpl/LICENSE"):
        if (src / BMW / license_path).read_bytes() != (src / "carplay/LICENSE").read_bytes():
            raise SystemExit("BMW licence changed. Review before packaging.")


def bundle(src, card):
    for origin, dest in LEGAL.items():
        target = card / "licenses" / dest
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src / origin, target)
    shutil.copytree(card / "licenses", card / "carplay-recovery/licenses")
    archive = card / "source.zip"
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as z:
        for path in sorted(src.rglob("*")):
            if path.is_symlink() or path.suffix.lower() in {
                ".log", ".key", ".crt", ".pem", ".pk8", ".p7b", ".img", ".p12", ".der", ".pyc"
            }:
                raise SystemExit(f"Unexpected source input {path}")
            if path.is_file():
                z.write(path, path.relative_to(src))
    with zipfile.ZipFile(archive) as z:
        if z.testzip():
            raise SystemExit("Corrupt source archive")
    with (card / "SHA256SUMS").open("w") as sums:
        for path in (archive, card / "bin/mmi-wired", card / "bin/cp-view"):
            sums.write(f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.relative_to(card)}\n")


if __name__ == "__main__":
    action, work = sys.argv[1:]
    src = Path(work) / "source"
    if action == "stage":
        stage(src)
    elif action == "bundle":
        bundle(src, Path(work) / "card")
    else:
        raise SystemExit("Expected stage or bundle")
