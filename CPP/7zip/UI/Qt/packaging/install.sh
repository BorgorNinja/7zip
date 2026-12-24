#!/bin/sh
# Install / uninstall the 7-Zip Qt6 Linux port (7zFM, 7zG, 7z.so, desktop integration).
#
# Works both from the source tree (CPP/7zip/UI/Qt/packaging/install.sh) and
# from an extracted portable tarball (./install.sh).
#
# Usage:
#   ./install.sh [OPTIONS] [install|uninstall]
#
# Options:
#   --user            Install to ~/.local (no root required)
#   --system          Install to /usr/local (or $PREFIX)
#   --prefix DIR      Set installation prefix (default: /usr/local)
#   --destdir DIR     Set staging root for packagers
#   --uninstall       Remove installed files from target prefix
#   --check           Check runtime Qt6 shared library dependencies and exit
#   --skip-db         Skip mime/desktop/icon database updates
#   --skip-dep-check  Skip ldd runtime dependency check during install
#   -h, --help        Show this help

set -eu

SELF_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)

# Auto-detect portable tarball layout vs source tree layout
if [ -d "$SELF_DIR/lib/7zip-qt" ] && [ -d "$SELF_DIR/share/applications" ]; then
    LAYOUT="bundle"
    DEFAULT_BIN_SRC="$SELF_DIR/lib/7zip-qt"
    DESKTOP_SRC="$SELF_DIR/share/applications"
    MIME_SRC="$SELF_DIR/share/mime/packages/7zip-qt.xml"
    ICON_MODE="bundle"
    DOC_SRC="$SELF_DIR/share/doc/7zip-qt"
    DEFAULT_QT_DIR="$SELF_DIR"
else
    LAYOUT="source"
    QT_DIR=$(CDPATH= cd -- "$SELF_DIR/.." && pwd)
    SRC_ROOT=$(CDPATH= cd -- "$QT_DIR/../../../.." && pwd)
    DEFAULT_BIN_SRC="$QT_DIR/bin"
    DESKTOP_SRC="$SELF_DIR"
    MIME_SRC="$SELF_DIR/7zip-qt.xml"
    ICON_MODE="source"
    DOC_SRC="$SRC_ROOT/DOC"
    DEFAULT_QT_DIR="$QT_DIR"
fi

PREFIX=${PREFIX:-/usr/local}
DESTDIR=${DESTDIR:-}
BIN_SRC=${BIN_SRC:-$DEFAULT_BIN_SRC}
LIBDIR_NAME=${LIBDIR_NAME:-lib}
SKIP_UPDATE_DB=${SKIP_UPDATE_DB:-0}
SKIP_DEP_CHECK=${SKIP_DEP_CHECK:-0}
ACTION=""

usage() {
    cat << 'EOF'
7-Zip Qt6 Linux Installer

Usage:
  install.sh [OPTIONS] [install|uninstall]

Options:
  --user            Install for current user under ~/.local (no root required)
  --system          Install system-wide under /usr/local (requires root)
  --prefix DIR      Override installation prefix (default: /usr/local)
  --destdir DIR     Staging root for distro packaging
  --uninstall       Uninstall from the selected prefix
  --check           Verify runtime Qt6 & C++ library dependencies via ldd
  --skip-db         Do not run update-mime-database / update-desktop-database /
                    gtk-update-icon-cache
  --skip-dep-check  Skip runtime shared library check during install
  -h, --help        Show this help message
EOF
}

while [ "$#" -gt 0 ]; do
    case "$1" in
        --user)
            PREFIX="${HOME}/.local"
            shift
            ;;
        --system)
            PREFIX="/usr/local"
            shift
            ;;
        --prefix)
            [ "$#" -ge 2 ] || { echo "install.sh: --prefix requires an argument" >&2; exit 2; }
            PREFIX="$2"
            shift 2
            ;;
        --prefix=*)
            PREFIX="${1#--prefix=}"
            shift
            ;;
        --destdir)
            [ "$#" -ge 2 ] || { echo "install.sh: --destdir requires an argument" >&2; exit 2; }
            DESTDIR="$2"
            shift 2
            ;;
        --destdir=*)
            DESTDIR="${1#--destdir=}"
            shift
            ;;
        --uninstall)
            ACTION="uninstall"
            shift
            ;;
        --check)
            ACTION="check"
            shift
            ;;
        --skip-db)
            SKIP_UPDATE_DB=1
            shift
            ;;
        --skip-dep-check)
            SKIP_DEP_CHECK=1
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        install|uninstall|check)
            ACTION="$1"
            shift
            ;;
        *)
            echo "install.sh: unknown option: $1" >&2
            usage >&2
            exit 2
            ;;
    esac
done

ACTION=${ACTION:-install}

APP_DIR="$DESTDIR$PREFIX/$LIBDIR_NAME/7zip-qt"
BIN_DIR="$DESTDIR$PREFIX/bin"
APPS_DIR="$DESTDIR$PREFIX/share/applications"
MIME_DIR="$DESTDIR$PREFIX/share/mime"
ICON_DIR="$DESTDIR$PREFIX/share/icons/hicolor"
DOC_DIR="$DESTDIR$PREFIX/share/doc/7zip-qt"

print_distro_hints() {
    cat >&2 << 'EOF'

Missing runtime libraries detected. Install Qt6 runtime packages for your distro:
  Debian / Ubuntu / Mint / Pop!_OS:
    sudo apt-get update && sudo apt-get install -y libqt6widgets6t64 libqt6gui6t64 libqt6core6t64 libglx0 libopengl0 shared-mime-info hicolor-icon-theme xdg-utils
    # (On Ubuntu 22.04 / Debian 12, use libqt6widgets6 libqt6gui6 libqt6core6 without 't64')
  Fedora / RHEL / Rocky / AlmaLinux:
    sudo dnf install -y qt6-qtbase-gui qt6-qtbase shared-mime-info hicolor-icon-theme xdg-utils
  Arch / CachyOS / Manjaro / EndeavourOS:
    sudo pacman -S --needed qt6-base libglvnd shared-mime-info hicolor-icon-theme xdg-utils
  openSUSE Tumbleweed / Leap:
    sudo zypper install -y libQt6Widgets6 libQt6Gui6 libQt6Core6 shared-mime-info hicolor-icon-theme xdg-utils
  Alpine Linux:
    sudo apk add qt6-qtbase qt6-qtbase-x11 shared-mime-info hicolor-icon-theme xdg-utils
EOF
}

check_runtime_deps() {
    if ! command -v ldd >/dev/null 2>&1; then
        echo "Warning: ldd not found; skipping runtime dependency check." >&2
        return 0
    fi

    missing_summary=""
    for f in 7zFM 7zG 7z.so; do
        target="$BIN_SRC/$f"
        [ -f "$target" ] || { echo "install.sh: missing $target" >&2; return 1; }
        ldd_out=$(ldd "$target" 2>&1 || true)
        missing=$(printf '%s\n' "$ldd_out" | grep 'not found' || true)
        if [ -n "$missing" ]; then
            echo "Missing dependencies for $f:" >&2
            printf '%s\n' "$missing" >&2
            missing_summary="${missing_summary}${missing}\n"
        fi
    done

    if [ -n "$missing_summary" ]; then
        print_distro_hints
        return 1
    fi
    return 0
}

run_db_updates() {
    [ -n "$DESTDIR" ] && return 0
    [ "$SKIP_UPDATE_DB" = "1" ] && return 0
    command -v update-mime-database >/dev/null 2>&1 &&
        update-mime-database "$MIME_DIR" >/dev/null 2>&1 || true
    command -v update-desktop-database >/dev/null 2>&1 &&
        update-desktop-database "$APPS_DIR" >/dev/null 2>&1 || true
    command -v gtk-update-icon-cache >/dev/null 2>&1 &&
        gtk-update-icon-cache -q -t -f "$ICON_DIR" >/dev/null 2>&1 || true
    return 0
}

do_install() {
    for f in 7zFM 7zG 7z.so; do
        if [ ! -f "$BIN_SRC/$f" ]; then
            echo "install.sh: missing $BIN_SRC/$f (build first: make -C $DEFAULT_QT_DIR)" >&2
            exit 1
        fi
    done

    if [ -z "$DESTDIR" ] && [ "$SKIP_DEP_CHECK" != "1" ]; then
        check_runtime_deps || exit 1
    fi

    install -d "$APP_DIR" "$BIN_DIR" "$APPS_DIR" "$MIME_DIR/packages" "$DOC_DIR"
    install -m 0755 "$BIN_SRC/7zFM" "$APP_DIR/7zFM"
    install -m 0755 "$BIN_SRC/7zG"  "$APP_DIR/7zG"
    install -m 0755 "$BIN_SRC/7z.so" "$APP_DIR/7z.so"

    # Symlinks resolve through /proc/self/exe, so applicationDirPath() still finds 7z.so.
    ln -sf "$PREFIX/$LIBDIR_NAME/7zip-qt/7zFM" "$BIN_DIR/7zFM"
    ln -sf "$PREFIX/$LIBDIR_NAME/7zip-qt/7zG"  "$BIN_DIR/7zG"

    install -m 0644 "$DESKTOP_SRC/7zFM.desktop" "$APPS_DIR/7zFM.desktop"
    install -m 0644 "$DESKTOP_SRC/7zG.desktop"  "$APPS_DIR/7zG.desktop"
    install -m 0644 "$MIME_SRC" "$MIME_DIR/packages/7zip-qt.xml"

    for sz in 16 32 48; do
        install -d "$ICON_DIR/${sz}x${sz}/apps"
        if [ "$ICON_MODE" = "bundle" ]; then
            install -m 0644 "$SELF_DIR/share/icons/hicolor/${sz}x${sz}/apps/7zip.png" \
                "$ICON_DIR/${sz}x${sz}/apps/7zip.png"
        else
            install -m 0644 "$QT_DIR/resources/7zip_${sz}.png" \
                "$ICON_DIR/${sz}x${sz}/apps/7zip.png"
        fi
    done

    for d in linux-gui.md License.txt copying.txt readme.txt unRarLicense.txt; do
        [ -f "$DOC_SRC/$d" ] && install -m 0644 "$DOC_SRC/$d" "$DOC_DIR/"
    done

    run_db_updates
    echo "7-Zip Qt installed to $DESTDIR$PREFIX (binaries in $APP_DIR)"
    if [ -z "$DESTDIR" ]; then
        case ":$PATH:" in
            *":$PREFIX/bin:"*) ;;
            *) echo "Note: add $PREFIX/bin to PATH (e.g. export PATH=\"$PREFIX/bin:\$PATH\")" ;;
        esac
    fi
}

do_uninstall() {
    rm -f "$BIN_DIR/7zFM" "$BIN_DIR/7zG"
    rm -rf "$APP_DIR"
    rm -f "$APPS_DIR/7zFM.desktop" "$APPS_DIR/7zG.desktop"
    rm -f "$MIME_DIR/packages/7zip-qt.xml"
    for sz in 16 32 48; do
        rm -f "$ICON_DIR/${sz}x${sz}/apps/7zip.png"
    done
    rm -rf "$DOC_DIR"
    run_db_updates
    echo "7-Zip Qt removed from $DESTDIR$PREFIX"
}

case "$ACTION" in
    install)   do_install ;;
    uninstall) do_uninstall ;;
    check)
        check_runtime_deps
        echo "All runtime shared library dependencies for 7zFM, 7zG, and 7z.so are satisfied."
        ;;
    *) usage >&2; exit 2 ;;
esac
