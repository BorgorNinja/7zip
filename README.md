# 7-Zip on GitHub
7-Zip website: [7-zip.org](https://7-zip.org)

## Linux Qt6 GUI (`7zFM` / `7zG`)

This fork adds a native Qt6 Widgets port of the 7-Zip File Manager (`7zFM`) and standalone archive GUI (`7zG`), backed by `7z.so`, with Linux desktop integration and multi-distro packaging.

Quick install with the universal installer (after building or downloading from `CPP/7zip/UI/Qt/dist/`):

```sh
./7zip-qt-26.06-linux-x86_64-installer.run --user     # install to ~/.local (no root)
sudo ./7zip-qt-26.06-linux-x86_64-installer.run --system  # install to /usr/local
```

Build binaries and all distribution packages from source:

```sh
make -C CPP/7zip/UI/Qt package
```

See [DOC/linux-gui.md](DOC/linux-gui.md) for full build, usage, and distro installation instructions (Ubuntu 24.04, Debian 12, Fedora 41, openSUSE Tumbleweed, Arch/CachyOS, Alpine, NixOS, Gentoo, Flatpak). Release workflows in [`.github/workflows/linux-gui-release.yml`](.github/workflows/linux-gui-release.yml) build native packages for all supported distros on `v*` tags.

## License & Attribution

This repository follows the upstream 7-Zip multi-license structure ([DOC/License.txt](DOC/License.txt), [DOC/copying.txt](DOC/copying.txt), [DOC/unRarLicense.txt](DOC/unRarLicense.txt), and [debian/copyright](CPP/7zip/UI/Qt/packaging/debian/copyright)):

- **7-Zip Core & Qt6 Linux GUI (`CPP/7zip/UI/Qt/`)**: **GNU Lesser General Public License v2.1 or later** (`LGPL-2.1-or-later`). Copyright (C) 1999-2026 Igor Pavlov and contributors.
- **RAR / unRAR Modules (`CPP/7zip/Compress/Rar*`, `CPP/7zip/Crypto/Rar*`)**: **GNU LGPL** combined with the **unRAR license restriction** (Copyright (C) Alexander L. Roshal). The unRAR source code may only be used to handle/extract RAR archives and **must not** be used to re-create the RAR compression algorithm or build a RAR/WinRAR-compatible archiver.
- **Zstd & LZFSE Decoders (`C/ZstdDec.c`, `CPP/7zip/Compress/LzfseDecoder.cpp`)**: **BSD 3-Clause License**. Copyright (c) Facebook, Inc. (Zstd reference), Copyright (c) 2015-2017 Apple Inc. (LZFSE), and Copyright Igor Pavlov.
- **XXH64 (`C/Xxh64.c`)**: **BSD 2-Clause License**. Copyright (c) 2012-2021 Yann Collet and Copyright (c) 2023-2026 Igor Pavlov.
- **LZMA SDK Files**: Public domain where explicitly stated in individual source files.
- **Qt6 Libraries**: Linux packages dynamically link against system-provided Qt 6 (`Qt6Core`, `Qt6Gui`, `Qt6Widgets`).

## Disclaimer

- **Unofficial Community Port**: This is an independent fork adding a Qt6 Linux GUI and UI customizations. It is **not affiliated with, sponsored by, or endorsed by** Igor Pavlov / 7-Zip, Alexander Roshal / WinRAR, Apple Inc., Meta / Facebook, Yann Collet, or The Qt Company. Per the BSD and unRAR license terms, upstream names may not be used for endorsement or promotion without written permission.
- **No Warranty ("AS IS")**: Consistent with GNU LGPL v2.1 (§§15-16), the BSD licenses, and the unRAR license, this software and prebuilt packages are provided **"AS IS"** without warranty of any kind, express or implied (including merchantability, fitness for a particular purpose, or protection against data loss). Always verify checksums and back up important archives or files before modifying or overwriting them.
