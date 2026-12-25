#!/usr/bin/env python3
"""Build a genuine binary RPM package (Lead + Signature Header + Header + XZ CPIO)."""

from __future__ import annotations

import argparse
import hashlib
import lzma
import os
import shutil
import stat
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path


# RPM tag types
RPM_INT16_TYPE = 3
RPM_INT32_TYPE = 4
RPM_STRING_TYPE = 6
RPM_BIN_TYPE = 7
RPM_STRING_ARRAY_TYPE = 8
RPM_I18NSTRING_TYPE = 9

# RPM Signature header tags
RPMSIGTAG_SIZE = 1000
RPMSIGTAG_MD5 = 1004
RPMSIGTAG_PAYLOADSIZE = 1007
RPMSIGTAG_SHA1 = 269
RPMSIGTAG_SHA256 = 273

# RPM Main header tags
RPMTAG_NAME = 1000
RPMTAG_VERSION = 1001
RPMTAG_RELEASE = 1002
RPMTAG_SUMMARY = 1004
RPMTAG_DESCRIPTION = 1005
RPMTAG_BUILDTIME = 1006
RPMTAG_BUILDHOST = 1007
RPMTAG_SIZE = 1009
RPMTAG_LICENSE = 1014
RPMTAG_GROUP = 1016
RPMTAG_URL = 1020
RPMTAG_OS = 1021
RPMTAG_ARCH = 1022
RPMTAG_PREIN = 1023
RPMTAG_POSTIN = 1024
RPMTAG_POSTUN = 1026
RPMTAG_FILESIZES = 1028
RPMTAG_FILEMODES = 1030
RPMTAG_FILERDEVS = 1033
RPMTAG_FILEMTIMES = 1034
RPMTAG_FILEDIGESTS = 1035
RPMTAG_FILELINKTOS = 1036
RPMTAG_FILEFLAGS = 1037
RPMTAG_FILEUSERNAME = 1039
RPMTAG_FILEGROUPNAME = 1040
RPMTAG_SOURCERPM = 1044
RPMTAG_PROVIDENAME = 1047
RPMTAG_REQUIREFLAGS = 1048
RPMTAG_REQUIRENAME = 1049
RPMTAG_REQUIREVERSION = 1050
RPMTAG_FILEINODES = 1095
RPMTAG_FILELANGS = 1096
RPMTAG_PREFIXES = 1097
RPMTAG_PROVIDEFLAGS = 1112
RPMTAG_PROVIDEVERSION = 1113
RPMTAG_DIRINDEXES = 1116
RPMTAG_BASENAMES = 1117
RPMTAG_DIRNAMES = 1118
RPMTAG_PAYLOADFORMAT = 1124
RPMTAG_PAYLOADCOMPRESSOR = 1125
RPMTAG_PAYLOADFLAGS = 1126
RPMTAG_ENCODING = 5001
RPMTAG_FILEDIGESTALGO = 5010


def align_store(buf: bytearray, align: int) -> int:
    rem = len(buf) % align
    if rem:
        buf.extend(b"\x00" * (align - rem))
    return len(buf)


def build_rpm_header(entries: list[tuple[int, int, object]]) -> bytes:
    """Build an RPM header section from sorted (tag, type, value) tuples."""
    entries_sorted = sorted(entries, key=lambda e: e[0])
    index_bytes = bytearray()
    store = bytearray()

    for tag, rtype, val in entries_sorted:
        if rtype == RPM_INT16_TYPE:
            vals = val if isinstance(val, (list, tuple)) else [val]
            offset = align_store(store, 2)
            for v in vals:
                store.extend(struct.pack(">H", int(v) & 0xFFFF))
            count = len(vals)
        elif rtype == RPM_INT32_TYPE:
            vals = val if isinstance(val, (list, tuple)) else [val]
            offset = align_store(store, 4)
            for v in vals:
                store.extend(struct.pack(">I", int(v) & 0xFFFFFFFF))
            count = len(vals)
        elif rtype in (RPM_STRING_TYPE, RPM_I18NSTRING_TYPE):
            offset = len(store)
            store.extend(str(val).encode("utf-8") + b"\x00")
            count = 1
        elif rtype == RPM_STRING_ARRAY_TYPE:
            vals = list(val)  # type: ignore[arg-type]
            offset = len(store)
            for s in vals:
                store.extend(str(s).encode("utf-8") + b"\x00")
            count = len(vals)
        elif rtype == RPM_BIN_TYPE:
            raw = bytes(val)  # type: ignore[arg-type]
            offset = len(store)
            store.extend(raw)
            count = len(raw)
        else:
            raise ValueError(f"Unsupported RPM type: {rtype}")

        index_bytes.extend(struct.pack(">IIII", tag, rtype, offset, count))

    magic = b"\x8e\xad\xe8\x01\x00\x00\x00\x00"
    counts = struct.pack(">II", len(entries_sorted), len(store))
    return magic + counts + bytes(index_bytes) + bytes(store)


def build_rpm_lead(nvra_name: str) -> bytes:
    name_bytes = nvra_name.encode("ascii")[:65]
    name_padded = name_bytes + b"\x00" * (66 - len(name_bytes))
    return (
        b"\xed\xab\xee\xdb"
        + struct.pack(">BBHH", 3, 0, 0, 1)  # v3.0, binary(0), x86_64(1)
        + name_padded
        + struct.pack(">HH", 1, 5)  # Linux(1), signature_type=Header(5)
        + b"\x00" * 16
    )


def cpio_newc_entry(
    rel_path: str,
    mode: int,
    mtime: int,
    ino: int,
    nlink: int,
    data: bytes,
) -> bytes:
    name_bytes = rel_path.encode("utf-8") + b"\x00"
    hdr = (
        f"070701"
        f"{ino:08x}"
        f"{mode:08x}"
        f"{0:08x}"
        f"{0:08x}"
        f"{nlink:08x}"
        f"{mtime:08x}"
        f"{len(data):08x}"
        f"{0:08x}"
        f"{0:08x}"
        f"{0:08x}"
        f"{0:08x}"
        f"{len(name_bytes):08x}"
        f"{0:08x}"
    ).encode("ascii")
    out = bytearray(hdr)
    out.extend(name_bytes)
    while len(out) % 4 != 0:
        out.append(0)
    out.extend(data)
    while len(out) % 4 != 0:
        out.append(0)
    return bytes(out)


def strip_binary(src: Path, dst: Path) -> None:
    shutil.copy2(src, dst)
    strip_exe = shutil.which("strip")
    if strip_exe:
        subprocess.run([strip_exe, "--strip-unneeded", str(dst)], check=True)
    os.chmod(dst, 0o755)


def main() -> int:
    parser = argparse.ArgumentParser(description="Build binary .rpm package for 7zip-qt")
    parser.add_argument("--qt-dir", required=True, type=Path)
    parser.add_argument("--bin-dir", required=True, type=Path)
    parser.add_argument("--out-dir", required=True, type=Path)
    parser.add_argument("--version", default="26.06")
    parser.add_argument("--release", default="1")
    parser.add_argument("--arch", default="x86_64")
    args = parser.parse_args()

    args.out_dir.mkdir(parents=True, exist_ok=True)
    rpm_path = args.out_dir / f"7zip-qt-{args.version}-{args.release}.{args.arch}.rpm"
    pkg_dir = args.qt_dir / "packaging"
    res_dir = args.qt_dir / "resources"
    repo_doc_dir = args.qt_dir.parents[3] / "DOC"

    now = int(time.time())

    with tempfile.TemporaryDirectory(prefix="z7_rpm_") as tmp:
        stage = Path(tmp)
        usr_bin = stage / "usr" / "bin"
        usr_lib = stage / "usr" / "lib64" / "7zip-qt" if False else stage / "usr" / "lib" / "7zip-qt"
        # Note: ArchiveService searches ../lib/7zip, /usr/lib/7zip, and applicationDirPath();
        # symlink /usr/bin/7zFM -> /usr/lib/7zip-qt/7zFM works cleanly across Fedora & openSUSE.
        usr_apps = stage / "usr" / "share" / "applications"
        usr_mime = stage / "usr" / "share" / "mime" / "packages"
        usr_doc = stage / "usr" / "share" / "doc" / "7zip-qt"
        for d in (usr_bin, usr_lib, usr_apps, usr_mime, usr_doc):
            d.mkdir(parents=True, exist_ok=True)

        for binary in ("7zFM", "7zG", "7z.so"):
            src = args.bin_dir / binary
            if not src.is_file():
                raise FileNotFoundError(f"Missing built artifact: {src}")
            strip_binary(src, usr_lib / binary)

        os.symlink("../lib/7zip-qt/7zFM", usr_bin / "7zFM")
        os.symlink("../lib/7zip-qt/7zG", usr_bin / "7zG")

        shutil.copy2(pkg_dir / "7zFM.desktop", usr_apps / "7zFM.desktop")
        shutil.copy2(pkg_dir / "7zG.desktop", usr_apps / "7zG.desktop")
        shutil.copy2(pkg_dir / "7zip-qt.xml", usr_mime / "7zip-qt.xml")

        for sz in (16, 32, 48):
            icon_dir = stage / "usr" / "share" / "icons" / "hicolor" / f"{sz}x{sz}" / "apps"
            icon_dir.mkdir(parents=True, exist_ok=True)
            shutil.copy2(res_dir / f"7zip_{sz}.png", icon_dir / "7zip.png")

        for doc_name in ("linux-gui.md", "License.txt", "copying.txt", "readme.txt", "unRarLicense.txt"):
            doc_src = repo_doc_dir / doc_name
            if doc_src.is_file():
                shutil.copy2(doc_src, usr_doc / doc_name)

        # Collect owned package entries in deterministic path order
        entries: list[tuple[str, str, int, bytes, str]] = []
        # Include owned directories explicitly
        for owned_dir in ("/usr/lib/7zip-qt", "/usr/share/doc/7zip-qt"):
            entries.append((owned_dir, "dir", 0o040755, b"", ""))

        for root, dirs, files in os.walk(stage):
            root_p = Path(root)
            for fname in sorted(files):
                fpath = root_p / fname
                abs_p = "/" + fpath.relative_to(stage).as_posix()
                if fpath.is_symlink():
                    target = os.readlink(fpath)
                    entries.append((abs_p, "link", stat.S_IFLNK | 0o777, target.encode("utf-8"), target))
                else:
                    is_exec = fpath.parent == usr_lib
                    mode = stat.S_IFREG | (0o755 if is_exec else 0o644)
                    entries.append((abs_p, "file", mode, fpath.read_bytes(), ""))

        entries.sort(key=lambda e: e[0])

        dirnames: list[str] = []
        dir_map: dict[str, int] = {}
        basenames: list[str] = []
        dirindexes: list[int] = []
        filesizes: list[int] = []
        filemodes: list[int] = []
        filerdevs: list[int] = []
        filemtimes: list[int] = []
        filedigests: list[str] = []
        filelinktos: list[str] = []
        fileflags: list[int] = []
        fileusers: list[str] = []
        filegroups: list[str] = []
        fileinodes: list[int] = []
        filelangs: list[str] = []

        cpio_buf = bytearray()
        total_size = 0

        for idx, (abs_p, kind, mode, data, linkto) in enumerate(entries, start=1):
            parent = abs_p.rsplit("/", 1)[0] + "/"
            base = abs_p.rsplit("/", 1)[1]
            if parent not in dir_map:
                dir_map[parent] = len(dirnames)
                dirnames.append(parent)
            dirindexes.append(dir_map[parent])
            basenames.append(base)
            filemodes.append(mode)
            filerdevs.append(0)
            filemtimes.append(now)
            filelinktos.append(linkto)
            fileflags.append(0)
            fileusers.append("root")
            filegroups.append("root")
            fileinodes.append(idx)
            filelangs.append("")

            if kind == "file":
                filesizes.append(len(data))
                filedigests.append(hashlib.sha256(data).hexdigest())
                total_size += len(data)
                cpio_buf.extend(cpio_newc_entry("." + abs_p, mode, now, idx, 1, data))
            elif kind == "link":
                filesizes.append(len(data))
                filedigests.append("")
                cpio_buf.extend(cpio_newc_entry("." + abs_p, mode, now, idx, 1, data))
            else:
                filesizes.append(0)
                filedigests.append("")
                cpio_buf.extend(cpio_newc_entry("." + abs_p, mode, now, idx, 2, b""))

        cpio_buf.extend(cpio_newc_entry("TRAILER!!!", 0, 0, 0, 1, b""))
        raw_cpio = bytes(cpio_buf)
        xz_payload = lzma.compress(raw_cpio, format=lzma.FORMAT_XZ, preset=6)

        post_script = (
            "update-mime-database /usr/share/mime >/dev/null 2>&1 || :\n"
            "update-desktop-database /usr/share/applications >/dev/null 2>&1 || :\n"
            "gtk-update-icon-cache -q -t -f /usr/share/icons/hicolor >/dev/null 2>&1 || :\n"
        )

        # Standard RPM dependency flags: RPMSENSE_LESS=2, GREATER=4, EQUAL=8
        req_names = [
            "libc.so.6()(64bit)",
            "libstdc++.so.6()(64bit)",
            "libgcc_s.so.1()(64bit)",
            "libQt6Core.so.6()(64bit)",
            "libQt6Gui.so.6()(64bit)",
            "libQt6Widgets.so.6()(64bit)",
            "libGLX.so.0()(64bit)",
            "libOpenGL.so.0()(64bit)",
            "shared-mime-info",
            "hicolor-icon-theme",
            "xdg-utils",
        ]
        req_flags = [0] * len(req_names)
        req_vers = [""] * len(req_names)

        prov_names = ["7zip-qt", f"7zip-qt({args.arch})"]
        prov_flags = [8, 8]
        prov_vers = [f"{args.version}-{args.release}", f"{args.version}-{args.release}"]

        main_header = build_rpm_header([
            (RPMTAG_NAME, RPM_STRING_TYPE, "7zip-qt"),
            (RPMTAG_VERSION, RPM_STRING_TYPE, args.version),
            (RPMTAG_RELEASE, RPM_STRING_TYPE, args.release),
            (RPMTAG_SUMMARY, RPM_I18NSTRING_TYPE, "7-Zip File Manager and GUI for Linux (Qt6)"),
            (RPMTAG_DESCRIPTION, RPM_I18NSTRING_TYPE,
             "Native Qt6 Widgets port of the 7-Zip File Manager (7zFM) and standalone GUI (7zG), backed by 7z.so."),
            (RPMTAG_BUILDTIME, RPM_INT32_TYPE, now),
            (RPMTAG_BUILDHOST, RPM_STRING_TYPE, "localhost"),
            (RPMTAG_SIZE, RPM_INT32_TYPE, total_size),
            (RPMTAG_LICENSE, RPM_STRING_TYPE, "LGPL-2.1-or-later AND BSD-3-Clause AND BSD-2-Clause AND LicenseRef-unRAR"),
            (RPMTAG_GROUP, RPM_I18NSTRING_TYPE, "Applications/Archiving"),
            (RPMTAG_URL, RPM_STRING_TYPE, "https://www.7-zip.org/"),
            (RPMTAG_OS, RPM_STRING_TYPE, "linux"),
            (RPMTAG_ARCH, RPM_STRING_TYPE, args.arch),
            (RPMTAG_POSTIN, RPM_STRING_TYPE, post_script),
            (RPMTAG_POSTUN, RPM_STRING_TYPE, post_script),
            (RPMTAG_FILESIZES, RPM_INT32_TYPE, filesizes),
            (RPMTAG_FILEMODES, RPM_INT16_TYPE, filemodes),
            (RPMTAG_FILERDEVS, RPM_INT16_TYPE, filerdevs),
            (RPMTAG_FILEMTIMES, RPM_INT32_TYPE, filemtimes),
            (RPMTAG_FILEDIGESTS, RPM_STRING_ARRAY_TYPE, filedigests),
            (RPMTAG_FILELINKTOS, RPM_STRING_ARRAY_TYPE, filelinktos),
            (RPMTAG_FILEFLAGS, RPM_INT32_TYPE, fileflags),
            (RPMTAG_FILEUSERNAME, RPM_STRING_ARRAY_TYPE, fileusers),
            (RPMTAG_FILEGROUPNAME, RPM_STRING_ARRAY_TYPE, filegroups),
            (RPMTAG_SOURCERPM, RPM_STRING_TYPE, f"7zip-qt-{args.version}-{args.release}.src.rpm"),
            (RPMTAG_PROVIDENAME, RPM_STRING_ARRAY_TYPE, prov_names),
            (RPMTAG_REQUIREFLAGS, RPM_INT32_TYPE, req_flags),
            (RPMTAG_REQUIRENAME, RPM_STRING_ARRAY_TYPE, req_names),
            (RPMTAG_REQUIREVERSION, RPM_STRING_ARRAY_TYPE, req_vers),
            (RPMTAG_FILEINODES, RPM_INT32_TYPE, fileinodes),
            (RPMTAG_FILELANGS, RPM_STRING_ARRAY_TYPE, filelangs),
            (RPMTAG_PREFIXES, RPM_STRING_ARRAY_TYPE, ["/usr"]),
            (RPMTAG_PROVIDEFLAGS, RPM_INT32_TYPE, prov_flags),
            (RPMTAG_PROVIDEVERSION, RPM_STRING_ARRAY_TYPE, prov_vers),
            (RPMTAG_DIRINDEXES, RPM_INT32_TYPE, dirindexes),
            (RPMTAG_BASENAMES, RPM_STRING_ARRAY_TYPE, basenames),
            (RPMTAG_DIRNAMES, RPM_STRING_ARRAY_TYPE, dirnames),
            (RPMTAG_PAYLOADFORMAT, RPM_STRING_TYPE, "cpio"),
            (RPMTAG_PAYLOADCOMPRESSOR, RPM_STRING_TYPE, "xz"),
            (RPMTAG_PAYLOADFLAGS, RPM_STRING_TYPE, "2"),
            (RPMTAG_ENCODING, RPM_STRING_TYPE, "utf-8"),
            (RPMTAG_FILEDIGESTALGO, RPM_INT32_TYPE, 8),  # SHA256
        ])

        header_and_payload = main_header + xz_payload
        sig_header = build_rpm_header([
            (RPMSIGTAG_SHA1, RPM_STRING_TYPE, hashlib.sha1(main_header).hexdigest()),
            (RPMSIGTAG_SHA256, RPM_STRING_TYPE, hashlib.sha256(main_header).hexdigest()),
            (RPMSIGTAG_SIZE, RPM_INT32_TYPE, len(header_and_payload)),
            (RPMSIGTAG_MD5, RPM_BIN_TYPE, hashlib.md5(header_and_payload).digest()),
            (RPMSIGTAG_PAYLOADSIZE, RPM_INT32_TYPE, len(raw_cpio)),
        ])
        sig_pad = b"\x00" * ((8 - (len(sig_header) % 8)) % 8)

        lead = build_rpm_lead(f"7zip-qt-{args.version}-{args.release}.{args.arch}")
        with open(rpm_path, "wb") as out_f:
            out_f.write(lead)
            out_f.write(sig_header)
            out_f.write(sig_pad)
            out_f.write(header_and_payload)

    print(f"Built {rpm_path}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
