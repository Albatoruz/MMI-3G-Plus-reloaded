#!/usr/bin/env python3
"""Extract the SH4 (shle) build subset of QNX Momentics 6.3.2 from the *Windows* installer JAR.

Adapted from qnx632-openssh-main/extract_qnx632.py (BSD 2-Clause, Copyright (c) 2026, chundla), which
does the same for the Linux JAR. Reads the installer archive only: the installer is never run, nothing
is registered in Windows. Every file is checked against the MD5 and length in the installer's own index.
No QNX files are distributed with this script; the SDK is the user's, under their own licence.

usage: python -I extract_qnx632_win.py <qnx_win32_setup.jar> C:\\QNX632
The destination must be new and must not contain spaces (the 2007 gcc/qcc break on them).
"""
import argparse
import hashlib
import struct
import zlib
from pathlib import Path, PurePosixPath
from zipfile import ZipFile

JAR_SIZE = 522289442            # 6.3.2-win32-200709062316 media (checksum.txt: 2109132064 522289442)

KEEP = ("host/win32/x86/", "target/qnx6/usr/include/", "target/qnx6/shle/", "target/qnx6/etc/",
        "target/qnx6/usr/share/")
OTHER_ARCH = ("ntomips", "mips-unknown", "ntoarm", "arm-unknown", "ntox86", "i386-pc", "ntoppc", "powerpc-unknown")
SKIP_HOST = ("host/win32/x86/usr/qde/", "host/win32/x86/_jvm142/", "host/win32/x86/usr/photon/")


def entries(archive, base):
    data = archive.read(base + "/index")
    version, chunks = struct.unpack_from(">II", data)
    if version != 1000:
        raise ValueError("Unsupported installer index version")
    offset, expected = 8, 0
    for _ in range(chunks):
        size = struct.unpack_from(">I", data, offset)[0]
        offset += 4
        block = zlib.decompress(data[offset:offset + size])
        offset += size
        count = struct.unpack_from(">I", block)[0]
        cur = 4
        for _ in range(count):
            index = struct.unpack_from(">I", block, cur)[0]
            digest = block[cur + 4:cur + 20].hex()
            length = struct.unpack_from(">H", block, cur + 20)[0]
            name = block[cur + 22:cur + 22 + length].decode()
            cur += 22 + length
            meta = block[cur:cur + 45]
            cur += 45
            if index != expected or len(meta) != 45:
                raise ValueError("Invalid installer index record")
            expected += 1
            yield name, digest, meta


def wanted(name):
    if not name.startswith(KEEP):
        return False
    if name.startswith(SKIP_HOST):
        return False
    if name.startswith("host/"):
        rest = name[len("host/win32/x86/"):]
        for part in rest.split("/"):
            if part.startswith(OTHER_ARCH):            # other targets' compilers/binutils/gdb
                return False
    return True


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("setup_jar", type=Path)
    ap.add_argument("destination", type=Path)
    a = ap.parse_args()
    if a.setup_jar.stat().st_size != JAR_SIZE:
        ap.error("installer JAR size differs from the 6.3.2-win32-200709062316 media")
    if " " in str(a.destination):
        ap.error("destination must not contain spaces")
    a.destination.mkdir(parents=True, exist_ok=False)
    count = total = 0
    with ZipFile(a.setup_jar) as z:
        base = next(n for n in z.namelist() if n.endswith("/index")).rsplit("/", 1)[0]
        for name, digest, meta in entries(z, base):
            if not wanted(name):
                continue
            rel = PurePosixPath(name)
            if rel.is_absolute() or ".." in rel.parts:
                raise ValueError("Unsafe archive path: %s" % name)
            path = a.destination.joinpath(*rel.parts)
            flags = int.from_bytes(meta[22:26], "big")
            if flags & 0x1000:
                path.mkdir(parents=True, exist_ok=True)
                continue
            data = z.read(base + "/md5/" + digest)
            data = zlib.decompress(data) if data else b""
            if hashlib.md5(data).hexdigest() != digest or len(data) != int.from_bytes(meta[4:12], "big"):
                raise ValueError("Installer content verification failed: %s" % name)
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
            count += 1
            total += len(data)
    # unversioned library names (the installer normally creates these as links); copies on Windows
    made = 0
    for d in ("lib", "usr/lib"):
        parent = a.destination / "target/qnx6/shle" / d
        for lib in sorted(parent.glob("*.so.*")):
            plain = lib.with_name(lib.name.split(".so.")[0] + ".so")
            if not plain.exists():
                plain.write_bytes(lib.read_bytes())
                made += 1
    print("Extracted and verified %d files (%.1f MB) into %s; %d .so names added" % (count, total / 1e6, a.destination, made))


if __name__ == "__main__":
    main()
