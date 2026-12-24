# Top-level GNU Makefile for 7-Zip Qt6 Linux port (7zFM, 7zG, 7z.so)

# Auto-detect qmake6 across Debian/Ubuntu, Fedora/RHEL, openSUSE, Arch, Alpine
QMAKE         ?= $(firstword $(foreach c,qmake6 qmake-qt6 /usr/lib64/qt6/bin/qmake /usr/lib/qt6/bin/qmake /usr/lib/qt6/bin/qmake6,$(shell command -v $(c) 2>/dev/null)) qmake6)
QMAKE_FLAGS   ?=
NPROC         ?= $(shell nproc 2>/dev/null || echo 4)
VERSION       ?= 26.06
ARCH          ?= $(shell uname -m)
DEB_ARCH      ?= $(if $(filter x86_64,$(ARCH)),amd64,$(if $(filter aarch64,$(ARCH)),arm64,$(ARCH)))
DEB_DISTRO    ?=

FORMAT7ZF_DIR := ../../Bundles/Format7zF
FORMAT7Z_SO   := $(FORMAT7ZF_DIR)/_o/7z.so
FORMAT7Z_WARN ?= -Wno-array-bounds
QMAKE_MAKEFILE := Makefile.qmake
BIN_DIR       := bin
DIST_DIR      := dist
PREFIX        ?= /usr/local

PRO_DEPS := 7zip-qt.pro \
            $(wildcard */*.pro) \
            $(wildcard */*.pri)

.PHONY: all 7z.so rebuild-7zso qmake qt_build stage_bin \
        tests_core tests_e2e test check \
        package dist package-universal package-deb package-rpm package-arch \
        clean clean-dist clean-7zso distclean install uninstall

all: 7z.so qt_build stage_bin tests_core

7z.so: $(FORMAT7Z_SO)
	@mkdir -p $(BIN_DIR)
	@cp -u $(FORMAT7Z_SO) $(BIN_DIR)/7z.so

$(FORMAT7Z_SO):
	$(MAKE) -j$(NPROC) -C $(FORMAT7ZF_DIR) -f makefile.gcc CFLAGS_WARN="$(FORMAT7Z_WARN)"

rebuild-7zso:
	$(MAKE) -C $(FORMAT7ZF_DIR) -f makefile.gcc clean
	$(MAKE) -j$(NPROC) -C $(FORMAT7ZF_DIR) -f makefile.gcc CFLAGS_WARN="$(FORMAT7Z_WARN)"
	@mkdir -p $(BIN_DIR)
	@cp -f $(FORMAT7Z_SO) $(BIN_DIR)/7z.so

$(QMAKE_MAKEFILE): $(PRO_DEPS)
	$(QMAKE) $(QMAKE_FLAGS) -o $(QMAKE_MAKEFILE) 7zip-qt.pro

qmake:
	$(QMAKE) $(QMAKE_FLAGS) -o $(QMAKE_MAKEFILE) 7zip-qt.pro

qt_build: $(QMAKE_MAKEFILE)
	$(MAKE) -j$(NPROC) -f $(QMAKE_MAKEFILE)

stage_bin: $(FORMAT7Z_SO)
	@mkdir -p $(BIN_DIR)
	@cp -u $(FORMAT7Z_SO) $(BIN_DIR)/7z.so
	@if [ -f app_fm/7zFM ] && [ ! app_fm/7zFM -ef $(BIN_DIR)/7zFM ]; then \
		cp -u app_fm/7zFM $(BIN_DIR)/7zFM; \
	fi
	@if [ -f app_g/7zG ] && [ ! app_g/7zG -ef $(BIN_DIR)/7zG ]; then \
		cp -u app_g/7zG $(BIN_DIR)/7zG; \
	fi

tests_core: 7z.so qt_build
	@if [ -f tests_core/tests_core.pro ]; then \
		cd tests_core && $(QMAKE) $(QMAKE_FLAGS) -o Makefile tests_core.pro && $(MAKE) -j$(NPROC); \
	fi

tests_e2e: 7z.so qt_build stage_bin
	@if [ -f tests_e2e/tests_e2e.pro ]; then \
		cd tests_e2e && $(QMAKE) $(QMAKE_FLAGS) -o Makefile tests_e2e.pro && $(MAKE) -j$(NPROC); \
	fi

test: check
check: tests_core tests_e2e
	@if [ -f tests_core/tests_core.pro ]; then \
		for exe in $$(find tests_core -maxdepth 1 -type f -executable); do \
			echo "Running $$exe ..."; \
			QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME= "$$exe" || exit 1; \
		done; \
	fi
	@if [ -f tests_e2e/tests_e2e.pro ]; then \
		for exe in $$(find tests_e2e -maxdepth 1 -type f -executable); do \
			echo "Running $$exe ..."; \
			QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME= "$$exe" || exit 1; \
		done; \
	fi

package-universal: all
	@mkdir -p $(DIST_DIR)
	python3 -B packaging/scripts/build_universal.py \
		--qt-dir "$(CURDIR)" --bin-dir "$(CURDIR)/$(BIN_DIR)" --out-dir "$(CURDIR)/$(DIST_DIR)" \
		--version "$(VERSION)" --arch "$(ARCH)"

package-deb: all
	@mkdir -p $(DIST_DIR)
	python3 -B packaging/scripts/build_deb.py \
		--qt-dir "$(CURDIR)" --bin-dir "$(CURDIR)/$(BIN_DIR)" --out-dir "$(CURDIR)/$(DIST_DIR)" \
		--version "$(VERSION)-1" --arch "$(DEB_ARCH)" \
		$(if $(DEB_DISTRO),--distro-tag "$(DEB_DISTRO)")

package-rpm: all
	@mkdir -p $(DIST_DIR)
	python3 -B packaging/scripts/build_rpm.py \
		--qt-dir "$(CURDIR)" --bin-dir "$(CURDIR)/$(BIN_DIR)" --out-dir "$(CURDIR)/$(DIST_DIR)" \
		--version "$(VERSION)" --release 1 --arch "$(ARCH)"

package-arch: all
	@mkdir -p $(DIST_DIR)
	@if command -v makepkg >/dev/null 2>&1; then \
		rm -rf /tmp/7zip-qt-arch-build; \
		cd packaging/arch && \
		makepkg --printsrcinfo > .SRCINFO && \
		PKGDEST="$(CURDIR)/$(DIST_DIR)" BUILDDIR="/tmp/7zip-qt-arch-build" \
			makepkg -f --noconfirm --noprogressbar && \
		rm -rf /tmp/7zip-qt-arch-build pkg src; \
	else \
		echo "Skipping Arch .pkg.tar.zst (makepkg not installed)" >&2; \
	fi

dist: package
package: clean-dist all package-universal package-deb package-rpm package-arch
	@cd $(DIST_DIR) && rm -f SHA256SUMS && \
		sha256sum 7zip-qt* > SHA256SUMS
	@echo "=== Generated packages in $(CURDIR)/$(DIST_DIR) ==="
	@ls -lh $(DIST_DIR)

clean-dist:
	@rm -rf $(DIST_DIR)

clean:
	@if [ -f $(QMAKE_MAKEFILE) ]; then $(MAKE) -f $(QMAKE_MAKEFILE) clean || true; fi
	@if [ -f tests_core/Makefile ]; then $(MAKE) -C tests_core clean || true; fi
	@if [ -f tests_e2e/Makefile ]; then $(MAKE) -C tests_e2e clean || true; fi
	@rm -rf $(BIN_DIR)

clean-7zso:
	$(MAKE) -C $(FORMAT7ZF_DIR) -f makefile.gcc clean

distclean: clean clean-dist
	@if [ -f $(QMAKE_MAKEFILE) ]; then $(MAKE) -f $(QMAKE_MAKEFILE) distclean || true; fi
	@if [ -f tests_core/Makefile ]; then $(MAKE) -C tests_core distclean || true; fi
	@if [ -f tests_e2e/Makefile ]; then $(MAKE) -C tests_e2e distclean || true; fi
	@rm -f $(QMAKE_MAKEFILE) .qmake.stash */Makefile */.qmake.stash
	@rm -rf packaging/arch/pkg packaging/arch/src

install: all
	@if [ -x packaging/install.sh ]; then \
		BIN_SRC="$(CURDIR)/$(BIN_DIR)" PREFIX="$(PREFIX)" DESTDIR="$(DESTDIR)" ./packaging/install.sh install; \
	else \
		echo "packaging/install.sh not available yet" >&2; exit 1; \
	fi

uninstall:
	@PREFIX="$(PREFIX)" DESTDIR="$(DESTDIR)" ./packaging/install.sh uninstall
