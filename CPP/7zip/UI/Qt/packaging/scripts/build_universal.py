#!/usr/bin/env python3
"""Build portable Linux .tar.gz tarball and self-extracting .run installer."""

from __future__ import annotations

import argparse
import os
import shutil
import stat
import subprocess
import sys
import tempfile
from pathlib import Path


INSTALLER_STUB = r"""#!/bin/sh
# Self-extracting universal installer for 7-Zip Qt6 Linux (7zFM, 7zG, 7z.so)
set -eu

show_help() {
    cat << 'EOF'
7-Zip Qt6 Linux Universal Installer (__VERSION__ / __ARCH__)

Usage:
  __SCRIPT_NAME__ [OPTIONS]

Options:
  --user            Install to ~/.local (no root required)
  --system          Install to /usr/local (requires root)
  --prefix DIR      Install to custom prefix DIR
  --destdir DIR     Install into staging directory DIR
  --uninstall       Uninstall from the selected prefix (--user / --system / --prefix)
  --check           Verify runtime Qt6 shared library dependencies and exit
  --skip-db         Skip desktop/MIME/icon database refresh
  --skip-dep-check  Skip ldd runtime dependency check
  --extract DIR     Extract portable bundle to DIR without installing
  -h, --help        Show this help

Default behavior (when neither --user, --system, nor --prefix is given):
  Installs to /usr/local if running as root, or ~/.local otherwise.
EOF
}

EXTRACT_ONLY=""
FORWARD_ARGS=""
HAS_MODE=0

quote_sh() {
    printf "'%s'" "$(printf '%s' "$1" | sed "s/'/'\\\\''/g")"
}

# Parse --help and --extract early; forward remaining flags cleanly
while [ "$#" -gt 0 ]; do
    case "$1" in
        -h|--help)
            show_help
            exit 0
            ;;
        --extract)
            [ "$#" -ge 2 ] || { echo "Missing directory after --extract" >&2; exit 2; }
            EXTRACT_ONLY="$2"
            shift 2
            ;;
        --extract=*)
            EXTRACT_ONLY="${1#--extract=}"
            shift
            ;;
        --user|--system|--prefix|--prefix=*)
            HAS_MODE=1
            if [ "$1" = "--prefix" ]; then
                [ "$#" -ge 2 ] || { echo "Missing directory after --prefix" >&2; exit 2; }
                FORWARD_ARGS="$FORWARD_ARGS --prefix $(quote_sh "$2")"
                shift 2
            else
                FORWARD_ARGS="$FORWARD_ARGS $(quote_sh "$1")"
                shift
            fi
            ;;
        --destdir)
            [ "$#" -ge 2 ] || { echo "Missing directory after --destdir" >&2; exit 2; }
            FORWARD_ARGS="$FORWARD_ARGS --destdir $(quote_sh "$2")"
            shift 2
            ;;
        --destdir=*|--skip-db|--skip-dep-check|--uninstall|--check)
            FORWARD_ARGS="$FORWARD_ARGS $(quote_sh "$1")"
            shift
            ;;
        *)
            echo "Unknown option: $1" >&2
            show_help >&2
            exit 2
            ;;
    esac
done

for tool in tar gzip awk tail mktemp; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "Error: required tool '$tool' not found." >&2
        exit 1
    fi
done

ARCHIVE_LINE=$(awk '/^__ARCHIVE_BELOW__$/{print NR + 1; exit 0}' "$0")
if [ -z "$ARCHIVE_LINE" ]; then
    echo "Error: corrupted installer archive marker." >&2
    exit 1
fi

if [ -n "$EXTRACT_ONLY" ]; then
    mkdir -p "$EXTRACT_ONLY"
    tail -n +"$ARCHIVE_LINE" "$0" | tar -xz -C "$EXTRACT_ONLY"
    echo "Extracted portable bundle to $EXTRACT_ONLY/__BUNDLE_NAME__"
    exit 0
fi

TMP_WORK=$(mktemp -d "${TMPDIR:-/tmp}/7zip-qt-install.XXXXXX")
cleanup() {
    rm -rf "$TMP_WORK"
}
trap cleanup EXIT INT TERM

tail -n +"$ARCHIVE_LINE" "$0" | tar -xz -C "$TMP_WORK"
BUNDLE_DIR="$TMP_WORK/__BUNDLE_NAME__"

if [ "$HAS_MODE" = "0" ] && [ -z "${PREFIX:-}" ]; then
    if [ "$(id -u)" -eq 0 ]; then
        FORWARD_ARGS="--system $FORWARD_ARGS"
    else
        FORWARD_ARGS="--user $FORWARD_ARGS"
    fi
fi

# shellcheck disable=SC2086
eval "set -- $FORWARD_ARGS"
exec "$BUNDLE_DIR/install.sh" "$@"

__ARCHIVE_BELOW__
"""


def strip_binary(src: Path, dst: Path) -> None:
    shutil.copy2(src, dst)
    strip_exe = shutil.which("strip")
    if strip_exe:
        subprocess.run([strip_exe, "--strip-unneeded", str(dst)], check=True)
    os.chmod(dst, 0o755)


def build_bundle_tree(qt_dir: Path, bin_dir: Path, stage_root: Path, bundle_name: str, version: str) -> Path:
    bundle = stage_root / bundle_name
    lib_dir = bundle / "lib" / "7zip-qt"
    bin_out = bundle / "bin"
    apps_dir = bundle / "share" / "applications"
    mime_dir = bundle / "share" / "mime" / "packages"
    doc_dir = bundle / "share" / "doc" / "7zip-qt"

    for d in (lib_dir, bin_out, apps_dir, mime_dir, doc_dir):
        d.mkdir(parents=True, exist_ok=True)

    for binary in ("7zFM", "7zG", "7z.so"):
        src = bin_dir / binary
        if not src.is_file():
            raise FileNotFoundError(f"Missing built artifact: {src}")
        strip_binary(src, lib_dir / binary)

    os.symlink("../lib/7zip-qt/7zFM", bin_out / "7zFM")
    os.symlink("../lib/7zip-qt/7zG", bin_out / "7zG")

    pkg_dir = qt_dir / "packaging"
    shutil.copy2(pkg_dir / "7zFM.desktop", apps_dir / "7zFM.desktop")
    shutil.copy2(pkg_dir / "7zG.desktop", apps_dir / "7zG.desktop")
    shutil.copy2(pkg_dir / "7zip-qt.xml", mime_dir / "7zip-qt.xml")
    for p in (apps_dir / "7zFM.desktop", apps_dir / "7zG.desktop", mime_dir / "7zip-qt.xml"):
        os.chmod(p, 0o644)

    res_dir = qt_dir / "resources"
    for sz in (16, 32, 48):
        icon_out = bundle / "share" / "icons" / "hicolor" / f"{sz}x{sz}" / "apps"
        icon_out.mkdir(parents=True, exist_ok=True)
        shutil.copy2(res_dir / f"7zip_{sz}.png", icon_out / "7zip.png")
        os.chmod(icon_out / "7zip.png", 0o644)

    repo_doc_dir = qt_dir.parents[3] / "DOC"
    for doc_name in ("linux-gui.md", "License.txt", "copying.txt", "readme.txt", "unRarLicense.txt"):
        doc_src = repo_doc_dir / doc_name
        if doc_src.is_file():
            shutil.copy2(doc_src, doc_dir / doc_name)
            os.chmod(doc_dir / doc_name, 0o644)

    shutil.copy2(pkg_dir / "install.sh", bundle / "install.sh")
    os.chmod(bundle / "install.sh", 0o755)

    uninstall_sh = bundle / "uninstall.sh"
    uninstall_sh.write_text(
        "#!/bin/sh\n"
        "SELF_DIR=$(CDPATH= cd -- \"$(dirname -- \"$0\")\" && pwd)\n"
        "exec \"$SELF_DIR/install.sh\" --uninstall \"$@\"\n",
        encoding="utf-8",
    )
    os.chmod(uninstall_sh, 0o755)

    (bundle / "README.txt").write_text(
        f"7-Zip Qt6 Linux Portable Bundle ({version})\n"
        "==========================================\n\n"
        "Run directly without installing:\n"
        "  ./bin/7zFM\n"
        "  ./bin/7zG --help\n\n"
        "Install for current user (~/.local):\n"
        "  ./install.sh --user\n\n"
        "Install system-wide (/usr/local):\n"
        "  sudo ./install.sh --system\n\n"
        "Check Qt6 runtime dependencies:\n"
        "  ./install.sh --check\n\n"
        "Uninstall:\n"
        "  ./uninstall.sh --user    # or sudo ./uninstall.sh --system\n",
        encoding="utf-8",
    )
    os.chmod(bundle / "README.txt", 0o644)
    return bundle


def main() -> int:
    parser = argparse.ArgumentParser(description="Build portable tarball and .run installer")
    parser.add_argument("--qt-dir", required=True, type=Path)
    parser.add_argument("--bin-dir", required=True, type=Path)
    parser.add_argument("--out-dir", required=True, type=Path)
    parser.add_argument("--version", default="26.06")
    parser.add_argument("--arch", default="x86_64")
    args = parser.parse_args()

    args.out_dir.mkdir(parents=True, exist_ok=True)
    bundle_name = f"7zip-qt-{args.version}-linux-{args.arch}"
    tarball_path = args.out_dir / f"{bundle_name}.tar.gz"
    installer_path = args.out_dir / f"{bundle_name}-installer.run"

    with tempfile.TemporaryDirectory(prefix="z7_univ_") as tmp:
        stage_root = Path(tmp)
        bundle = build_bundle_tree(args.qt_dir, args.bin_dir, stage_root, bundle_name, args.version)
        os.chmod(bundle, 0o755)
        for root, dirs, _ in os.walk(bundle):
            os.chmod(root, 0o755)
            for dname in dirs:
                os.chmod(Path(root) / dname, 0o755)

        subprocess.run(
            [
                "tar",
                "--sort=name",
                "--owner=0",
                "--group=0",
                "--numeric-owner",
                "-czf",
                str(tarball_path),
                "-C",
                str(stage_root),
                bundle_name,
            ],
            check=True,
        )

    stub = (
        INSTALLER_STUB.lstrip("\n")
        .replace("__VERSION__", args.version)
        .replace("__ARCH__", args.arch)
        .replace("__SCRIPT_NAME__", installer_path.name)
        .replace("__BUNDLE_NAME__", bundle_name)
    )
    with open(installer_path, "wb") as out_f:
        out_f.write(stub.encode("utf-8"))
        with open(tarball_path, "rb") as tar_f:
            shutil.copyfileobj(tar_f, out_f)
    os.chmod(installer_path, 0o755)
    print(f"Built {tarball_path}")
    print(f"Built {installer_path}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
