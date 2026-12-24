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
