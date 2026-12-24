# 7-Zip for Linux — Qt6 GUI (7zFM / 7zG)

A native Qt6 Widgets port of the Windows 7-Zip graphical front-ends:

| Binary  | Equivalent upstream | Purpose |
|---------|---------------------|---------|
| `7zFM`  | `7zFM.exe` (`CPP/7zip/UI/FileManager`) | Two-pane file manager with archive browsing, add/extract/test, checksums, split/combine, options, benchmark |
| `7zG`   | `7zG.exe` (`CPP/7zip/UI/GUI`) | Stand-alone GUI used for compress/extract/test/benchmark/hash dialogs and progress windows |
| `7z.so` | `7z.dll` (`CPP/7zip/Bundles/Format7zF`) | All archive formats and codecs, loaded at run time via `dlopen` |

The GUI code lives in [`CPP/7zip/UI/Qt`](../CPP/7zip/UI/Qt). The upstream C/C++ codec and format sources are used unchanged.

## 1. Requirements

* GCC ≥ 11 or Clang ≥ 14 with C++17
* GNU Make
* Qt 6.5+ development files: `Qt6Core`, `Qt6Gui`, `Qt6Widgets` (and `Qt6Test` for tests, `Qt6Svg` optional)
* `qmake6` (CMake is **not** required)
* Optional for installation checks: `desktop-file-validate`, `update-mime-database`, `update-desktop-database`, `gtk-update-icon-cache`

## 2. Building

```sh
cd CPP/7zip/UI/Qt
make            # builds 7z.so (if absent), libraries, 7zG, 7zFM and tests_core
make -j8        # (NPROC is detected automatically, -j is optional)
```

Results are staged in `CPP/7zip/UI/Qt/bin/`:

```
bin/7z.so   bin/7zFM   bin/7zG
```

Useful targets:

| Target | Description |
|--------|-------------|
| `make 7z.so` | Build only the format library (`Bundles/Format7zF/makefile.gcc`) and stage it |
| `make rebuild-7zso` | Clean and rebuild `7z.so` |
| `make qmake` | Re-run `qmake6` on `7zip-qt.pro` |
| `make tests_core` / `make tests_e2e` | Build test projects (if present) |
| `make check` | Build and run all tests under `QT_QPA_PLATFORM=offscreen` |
| `make package` / `make dist` | Build all packages into `CPP/7zip/UI/Qt/dist/` + `SHA256SUMS` |
| `make package-universal` / `package-deb` / `package-rpm` / `package-arch` | Build individual package targets |
| `make install [PREFIX=/usr DESTDIR=...]` | Install with desktop integration |
| `make uninstall` | Remove installed files |
| `make clean` / `make distclean` / `make clean-dist` / `make clean-7zso` | Cleaning |

Variables: `QMAKE` (default `qmake6`), `QMAKE_FLAGS`, `NPROC`, `FORMAT7Z_WARN` (default `-Wno-array-bounds`, required for GCC 16 on upstream `HandlerCont.cpp`).

### Project layout

```
CPP/7zip/UI/Qt/
├── 7zip-qt.pro      qmake subdirs project (ordered): common, core, dialogs, fm, app_g, app_fm
├── Makefile         GNU make wrapper (7z.so + qmake + staging + install)
├── common/          lib7zqt_common.a – string, property-name and formatting helpers (namespace Z7Qt)
├── core/            lib7zqt_core.a   – engine wrapper over 7z.so (archives, filesystem, hash, benchmark, settings)
├── dialogs/         lib7zqt_dialogs.a – all modal dialogs and Options pages (namespace SevenZip::UI)
├── fm/              lib7zqt_fm.a     – File Manager main window and panels
├── app_g/           7zG executable
├── app_fm/          7zFM executable
├── resources/       icons.qrc and PNG assets converted from upstream BMP/ICO files
├── packaging/       .desktop files, MIME XML, install.sh
├── tests_core/      engine tests
└── tests_e2e/       end-to-end / GUI tests
```

Subprojects consume each other through `.pri` files (`common/common.pri`, `core/core.pri`, `dialogs/dialogs.pri`, `resources/resources.pri`).

## 3. Running

`7zFM` and `7zG` look for `7z.so` in their own directory first (`QCoreApplication::applicationDirPath()`), then fall back to the engine's search paths (see below).

```sh
bin/7zFM                      # open file manager (two panels, last used folders)
bin/7zFM /path/to/archive.7z  # open archive (or a directory) in the first panel

bin/7zG a -ad out.7z dir/     # compress with options dialog
bin/7zG a -y -mx=9 out.zip f  # compress silently (-y: assume yes)
bin/7zG x -ad archive.7z      # extract with dialog
bin/7zG x -y -o/tmp/out a.zip # extract silently
bin/7zG t archive.7z          # test
bin/7zG d -y archive.7z file  # delete entry from archive
bin/7zG rn -y archive.7z a b  # rename entry inside archive
bin/7zG b                     # benchmark dialog
bin/7zG h -scrcSHA256 file    # checksum dialog
```

Supported `7zG` switches include `-ad`, `-o{dir}`, `-p{pwd}`, `-t{type}`, `-m{param}`, `-v{size}`, `-ao{a|s|u|t}`, `-y`, `-sfx`, `-sdel`, `-scrc{method}`, `-spe`, `-spf`, `-i!{mask}`, `-i@{list}`, `-w{dir}`, `-smemx{size}`. Exit codes follow upstream (`0` ok, `1` warning, `2` fatal, `7` command line error, `8` out of memory, `255` user break).

### Qt run-time environment

* Headless / CI runs: `QT_QPA_PLATFORM=offscreen`.
* If your shell exports `QT_QPA_PLATFORMTHEME=gtk3` without a display, add `QT_QPA_PLATFORMTHEME=` for offscreen runs.
* Settings are stored with `QSettings` (INI) in `$XDG_CONFIG_HOME/7-Zip/7-Zip-Qt.ini` (default `~/.config/7-Zip/7-Zip-Qt.ini`).
* `7z.so` lookup order: explicit path, `$Z7QT_7Z_SO`, the executable's directory (and `../bin`, `../lib/7zip`, `../lib`), then `/usr/lib/7zip`, `/usr/local/lib/7zip`, `/usr/lib/p7zip`.

## 4. Feature mapping from the Windows GUI

| Windows feature | Linux/Qt implementation |
|-----------------|-------------------------|
| Registry (`HKCU\Software\7-Zip`) | `QSettings` INI via `SettingsService` |
| Shell file associations (SystemPage) | XDG MIME (`packaging/7zip-qt.xml`) + `.desktop` `MimeType=` |
| Drives list (Computer) | `/`, home, mounted filesystems (`listRootLocations`) |
| Recycle bin delete | Optional move to XDG trash |
| NTFS alternate streams / NT security | Not present on Linux; POSIX mode/user/group/links shown instead |
| `ShellExecute` open | `xdg-open` / default application |
| Windows attribute letters | Same letters (`RHSDA...`) plus POSIX mode (`drwxr-xr-x`) |
| Size column | Space-grouped digits (`1 234 567`) as upstream |
| Timestamp column | `YYYY-MM-DD HH:MM:SS` local time (optional UTC) as upstream |
| Property names | Identical English names as `PropertyName.rc` (`Packed Size`, `Modified`, `Mode`, ...) |
| Toolbar bitmaps | Converted losslessly to PNG, magenta (`#FF00FF`) mask → alpha |

## 5. Shared utilities (`common/`)

* `QtStringUtils.h` – wide/UTF-8/local-8bit conversions, strict UTF-8 validation, archive path normalization, path-traversal checks (`isSafeRelativeArchivePath`, `safeJoinUnderRoot`), upstream-compatible wildcard matching (`matchesWildcardMask`), quote-aware argument splitting, secure wiping of passwords.
* `PropertyNames.h` – `propertyName(kpid)` returning the English property names from `PropertyName.rc`, plus column helpers (`isSizeProperty`, `isRightAlignedProperty`, `defaultFsColumnVisible`, `defaultColumnWidth`).
* `FormatHelpers.h` – `formatSize`, `formatCompactSize` (progress window style), `formatWindowsFileTime`/`formatUnixTime`/`formatDateTime` (with precision levels), `formatDuration`, `formatSpeed`, `formatRatio`, `formatCrc32`, `formatAttributes`/`formatPosixMode`, `formatINode`, `formatMessage` (`{0}` placeholders), `sanitizeDisplayName`.

## 6. Resources

All icons are compiled into the executables through `resources/icons.qrc` (prefix `:/icons/`).

| Resource | Source |
|----------|--------|
| `7zip_16.png`, `7zip_32.png`, `7zip_48.png`, `7zip.ico` | `UI/FileManager/FM.ico` (identical to `UI/GUI/FM.ico`) |
| `7zip_logo.png` | `UI/FileManager/7zipLogo.ico` (About dialog) |
| `menu_logo.png` | `UI/Explorer/MenuLogo.bmp` |
| `{add,extract,test,copy,move,delete,info}_large.png` (48×36) | `Add.bmp`, `Extract.bmp`, … |
| `{add,extract,test,copy,move,delete,info}_small.png` (24×24) | `Add2.bmp`, `Extract2.bmp`, … |

## 7. Installation and Linux Distribution Packaging

### Universal Self-Extracting Installer (Any Linux Distro)

```sh
chmod +x 7zip-qt-26.06-linux-x86_64-installer.run

# Check Qt6 runtime libraries first:
./7zip-qt-26.06-linux-x86_64-installer.run --check

# Install for current user (~/.local, no root required):
./7zip-qt-26.06-linux-x86_64-installer.run --user

# Install system-wide (/usr/local):
sudo ./7zip-qt-26.06-linux-x86_64-installer.run --system

# Uninstall:
./7zip-qt-26.06-linux-x86_64-installer.run --uninstall --user
```

### Portable Tarball (Zero-Install)

```sh
tar -xzf 7zip-qt-26.06-linux-x86_64.tar.gz
cd 7zip-qt-26.06-linux-x86_64
./bin/7zFM                    # run directly
./install.sh --user           # or install to ~/.local
```

### Native Distro Packages & Recipes

Pre-built native packages for each distro are published on GitHub Releases via [`.github/workflows/linux-gui-release.yml`](../.github/workflows/linux-gui-release.yml) (triggered on `v*` tag push or `workflow_dispatch`). To build locally (`CPP/7zip/UI/Qt/dist/`):

```sh
make -C CPP/7zip/UI/Qt package
(cd CPP/7zip/UI/Qt/dist && sha256sum -c SHA256SUMS)
```

| Distribution | Install Binary Package / Build Native Recipe |
|--------------|----------------------------------------------|
| **Ubuntu 24.04 LTS** | `sudo apt install ./7zip-qt_26.06-1_ubuntu24.04_amd64.deb` (recipe in `packaging/debian/`) |
| **Debian 12 (Bookworm)** | `sudo apt install ./7zip-qt_26.06-1_debian12_amd64.deb` (`make package-deb DEB_DISTRO=debian12`) |
| **Fedora 41** | `sudo dnf install ./7zip-qt-26.06-1.fc41.x86_64.rpm` (spec in `packaging/rpm/7zip-qt.spec`) |
| **openSUSE Tumbleweed** | `sudo zypper install --allow-unsigned-rpm ./7zip-qt-26.06-1.opensuse.x86_64.rpm` |
| **Arch / CachyOS / Manjaro / EndeavourOS** | `sudo pacman -U ./7zip-qt-26.06-1-x86_64.pkg.tar.zst` (or `cd CPP/7zip/UI/Qt/packaging/arch && makepkg -si`) |
| **Alpine Linux (musl)** | `sudo apk add --allow-untrusted ./7zip-qt-26.06-r0-x86_64.apk` (recipe in `packaging/alpine/APKBUILD`) |
| **Nix / NixOS** | `nix build ./CPP/7zip/UI/Qt/packaging/nix` (`flake.nix` & `default.nix`) |
| **Gentoo** | Ebuild in `CPP/7zip/UI/Qt/packaging/gentoo/app-arch/7zip-qt/7zip-qt-26.06.ebuild` |
| **Flatpak** | `flatpak-builder build-dir CPP/7zip/UI/Qt/packaging/flatpak/io.github.ip7z.SevenZipQt.yml` |

### Manual Source Install (`install.sh` / `Makefile`)

```sh
./CPP/7zip/UI/Qt/packaging/install.sh --user           # ~/.local (no root)
sudo make -C CPP/7zip/UI/Qt install PREFIX=/usr        # system-wide
make -C CPP/7zip/UI/Qt install DESTDIR=/tmp/pkg PREFIX=/usr
sudo make -C CPP/7zip/UI/Qt uninstall PREFIX=/usr
```

Installed layout:

```
$PREFIX/lib/7zip-qt/{7zFM,7zG,7z.so}
$PREFIX/bin/{7zFM,7zG}                    -> symlinks into lib/7zip-qt
$PREFIX/share/applications/{7zFM,7zG}.desktop
$PREFIX/share/mime/packages/7zip-qt.xml
$PREFIX/share/icons/hicolor/{16x16,32x32,48x48}/apps/7zip.png
$PREFIX/share/doc/7zip-qt/
```

* `7zFM.desktop` registers 7-Zip File Manager as a handler for common archive MIME types (7z, zip, tar.*, gz, bz2, xz, zst, rar, cab, iso, wim, deb, rpm, cpio, ar, lzh, arj, squashfs, vhd, vmdk, xar, msi, …).
* `7zG.desktop` is hidden (`NoDisplay=true`) and provides extract (`7zG x -ad %f`), test (`7zG t %f`), and benchmark actions.
* `7zip-qt.xml` adds MIME definitions that shared-mime-info lacks (split `.7z.001` / `.001` volumes, `.swm`, LZH, ARJ, SquashFS, VHD, VMDK, XAR).
* `packaging/install.sh` checks Qt6 shared library dependencies via `ldd` (printing distro install hints on missing libraries) and refreshes the MIME, desktop, and icon caches unless `DESTDIR` is set or `--skip-db` / `SKIP_UPDATE_DB=1` is passed.

Because the symlinks in `$PREFIX/bin` resolve to `lib/7zip-qt`, the executables find `7z.so` next to themselves.

Validate integration files:

```sh
desktop-file-validate packaging/7zFM.desktop packaging/7zG.desktop
update-mime-database --help >/dev/null && echo ok
```

Set 7-Zip as default for a type: `xdg-mime default 7zFM.desktop application/x-7z-compressed`.

## 8. Tests

```sh
make check          # runs tests_core and tests_e2e under the offscreen Qt platform
```

Archives created by the GUI engine can be cross-checked with upstream `7zz` / `7z` (`7z t`, `7z l`, `7z x`).

## 9. Troubleshooting

| Symptom | Fix |
|---------|-----|
| `cannot open display` in tests | `export QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME=` |
| `Could not locate 7z.so shared library` | Place `7z.so` beside `7zFM`/`7zG`, run `make 7z.so`, or set `Z7QT_7Z_SO=/path/to/7z.so`; installed copies sit in `$PREFIX/lib/7zip-qt/` |
| `-Werror=array-bounds` while building `7z.so` | Use the provided Makefile (`FORMAT7Z_WARN=-Wno-array-bounds`) or pass `CFLAGS_WARN=-Wno-array-bounds` to `makefile.gcc` |
| `qmake6: command not found` | Install Qt6 base development package, or `make QMAKE=/path/to/qmake6` |
| Linker error `copy relocation ... QImage` in ad-hoc builds | Compile with `-fPIC` (all project `.pro` files already do) |
| Archive formats missing | Rebuild `7z.so` with the default makefile (RAR can be disabled with `DISABLE_RAR=1`) |

## 10. License

7-Zip is distributed under the GNU LGPL (with unRAR restriction and BSD 3-clause parts); see `DOC/License.txt`, `DOC/copying.txt` and `DOC/unRarLicense.txt`. The Qt port keeps the same license for its sources. Qt itself is used under LGPLv3.
