#!/usr/bin/env python3
"""Build a spec-compliant Debian .deb binary package using ar + tar.xz."""

from __future__ import annotations

import argparse
import gzip
import hashlib
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path


def write_ar_archive(out_path: Path, members: list[tuple[str, bytes]]) -> None:
    mtime = int(time.time())
    with open(out_path, "wb") as f:
        f.write(b"!<arch>\n")
        for name, payload in members:
            if len(name) > 15:
                raise ValueError(f"ar member name too long: {name}")
            header = (
                f"{name:<16}"
                f"{mtime:<12}"
                f"{'0':<6}"
                f"{'0':<6}"
                f"{'100644':<8}"
                f"{len(payload):<10}"
                "`\n"
            ).encode("ascii")
            assert len(header) == 60
            f.write(header)
            f.write(payload)
            if len(payload) % 2 == 1:
                f.write(b"\n")


def strip_binary(src: Path, dst: Path) -> None:
    shutil.copy2(src, dst)
    strip_exe = shutil.which("strip")
    if strip_exe:
        subprocess.run([strip_exe, "--strip-unneeded", str(dst)], check=True)
    os.chmod(dst, 0o755)


def extract_binary_control(deb_dir: Path, installed_size_kib: int, version: str, arch: str) -> str:
    src_control = (deb_dir / "control").read_text(encoding="utf-8")
    # Split source stanza and binary stanza
    stanzas = [s.strip() for s in src_control.split("\n\n") if s.strip()]
    pkg_stanza = stanzas[-1]
    homepage = ""
    for line in stanzas[0].splitlines():
        if line.startswith("Homepage:"):
            homepage = line
        elif line.startswith("Maintainer:") and "Maintainer:" not in pkg_stanza:
            pkg_stanza = line + "\n" + pkg_stanza

    lines = pkg_stanza.splitlines()
    out_lines: list[str] = []
    inserted_meta = False
    for line in lines:
        if line.startswith("Architecture:"):
            out_lines.append(f"Architecture: {arch}")
            continue
        if line.startswith("Description:") and not inserted_meta:
            out_lines.append(f"Version: {version}")
            out_lines.append(f"Installed-Size: {installed_size_kib}")
            if homepage and "Homepage:" not in pkg_stanza:
                out_lines.append(homepage)
            inserted_meta = True
        out_lines.append(line)
    return "\n".join(out_lines) + "\n"


def main() -> int:
    parser = argparse.ArgumentParser(description="Build .deb package for 7zip-qt")
    parser.add_argument("--qt-dir", required=True, type=Path)
    parser.add_argument("--bin-dir", required=True, type=Path)
    parser.add_argument("--out-dir", required=True, type=Path)
    parser.add_argument("--version", default="26.06-1")
    parser.add_argument("--arch", default="amd64")
    parser.add_argument("--distro-tag", default="")
    args = parser.parse_args()

    args.out_dir.mkdir(parents=True, exist_ok=True)
    suffix = f"_{args.distro_tag}" if args.distro_tag else ""
    deb_path = args.out_dir / f"7zip-qt_{args.version}{suffix}_{args.arch}.deb"
    pkg_dir = args.qt_dir / "packaging"
    deb_meta_dir = pkg_dir / "debian"
    res_dir = args.qt_dir / "resources"
    repo_doc_dir = args.qt_dir.parents[3] / "DOC"

    with tempfile.TemporaryDirectory(prefix="z7_deb_") as tmp:
        tmp_path = Path(tmp)
        data_root = tmp_path / "data"
        ctrl_root = tmp_path / "control"
        data_root.mkdir()
        ctrl_root.mkdir()

        usr_bin = data_root / "usr" / "bin"
        usr_lib = data_root / "usr" / "lib" / "7zip-qt"
        usr_apps = data_root / "usr" / "share" / "applications"
        usr_mime = data_root / "usr" / "share" / "mime" / "packages"
        usr_doc = data_root / "usr" / "share" / "doc" / "7zip-qt"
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
            icon_dir = data_root / "usr" / "share" / "icons" / "hicolor" / f"{sz}x{sz}" / "apps"
            icon_dir.mkdir(parents=True, exist_ok=True)
            shutil.copy2(res_dir / f"7zip_{sz}.png", icon_dir / "7zip.png")

        shutil.copy2(deb_meta_dir / "copyright", usr_doc / "copyright")
        changelog_bytes = (deb_meta_dir / "changelog").read_bytes()
        with gzip.GzipFile(usr_doc / "changelog.Debian.gz", mode="wb", mtime=0) as gz:
            gz.write(changelog_bytes)
        for doc_name in ("linux-gui.md", "License.txt", "copying.txt", "readme.txt", "unRarLicense.txt"):
            doc_src = repo_doc_dir / doc_name
            if doc_src.is_file():
                shutil.copy2(doc_src, usr_doc / doc_name)

        # Normalize permissions & compute md5sums + Installed-Size
        md5_lines: list[str] = []
        installed_kib = 0
        os.chmod(data_root, 0o755)
        for root, dirs, files in os.walk(data_root):
            root_p = Path(root)
            os.chmod(root_p, 0o755)
            for dname in sorted(dirs):
                os.chmod(root_p / dname, 0o755)
            for fname in sorted(files):
                fpath = root_p / fname
                if fpath.is_symlink():
                    continue
                is_exec = fpath.parent == usr_lib
                os.chmod(fpath, 0o755 if is_exec else 0o644)
                raw = fpath.read_bytes()
                installed_kib += (len(raw) + 1023) // 1024
                rel = fpath.relative_to(data_root).as_posix()
                digest = hashlib.md5(raw).hexdigest()
                md5_lines.append(f"{digest}  {rel}")

        (ctrl_root / "control").write_text(
            extract_binary_control(deb_meta_dir, installed_kib, args.version, args.arch),
            encoding="utf-8",
        )
        os.chmod(ctrl_root / "control", 0o644)

        (ctrl_root / "md5sums").write_text("\n".join(sorted(md5_lines)) + "\n", encoding="utf-8")
        os.chmod(ctrl_root / "md5sums", 0o644)

        for script in ("postinst", "postrm"):
            shutil.copy2(deb_meta_dir / script, ctrl_root / script)
            os.chmod(ctrl_root / script, 0o755)

        os.chmod(ctrl_root, 0o755)
        for root, dirs, _ in os.walk(ctrl_root):
            os.chmod(root, 0o755)
            for dname in dirs:
                os.chmod(Path(root) / dname, 0o755)

        data_tar = tmp_path / "data.tar.xz"
        ctrl_tar = tmp_path / "control.tar.xz"

        subprocess.run(
            [
                "tar",
                "--sort=name",
                "--owner=0",
                "--group=0",
                "--numeric-owner",
                "-cJf",
                str(data_tar),
                "-C",
                str(data_root),
                ".",
            ],
            check=True,
        )
        subprocess.run(
            [
                "tar",
                "--sort=name",
                "--owner=0",
                "--group=0",
                "--numeric-owner",
                "-cJf",
                str(ctrl_tar),
                "-C",
                str(ctrl_root),
                ".",
            ],
            check=True,
        )

        write_ar_archive(
            deb_path,
            [
                ("debian-binary", b"2.0\n"),
                ("control.tar.xz", ctrl_tar.read_bytes()),
                ("data.tar.xz", data_tar.read_bytes()),
            ],
        )

    print(f"Built {deb_path}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
