# Copyright 2026 Gentoo Authors
# Distributed under the terms of the GNU General Public License v2

EAPI=8

inherit qmake-utils xdg

DESCRIPTION="7-Zip File Manager and GUI for Linux (Qt6 Widgets port)"
HOMEPAGE="https://www.7-zip.org/"
SRC_URI="https://github.com/ip7z/7zip/archive/refs/tags/${PV}.tar.gz -> 7zip-${PV}.tar.gz"
S="${WORKDIR}/7zip-${PV}"

LICENSE="LGPL-2.1+ BSD unRAR"
SLOT="0"
KEYWORDS="~amd64 ~arm64"
IUSE="test"
RESTRICT="!test? ( test )"

RDEPEND="
	dev-qt/qtbase:6[gui,widgets]
	x11-libs/libglvnd
	x11-misc/shared-mime-info
	x11-themes/hicolor-icon-theme
	x11-misc/xdg-utils
"
DEPEND="${RDEPEND}"
BDEPEND="
	virtual/pkgconfig
	test? ( dev-qt/qtbase:6[test] )
"

src_compile() {
	emake -C CPP/7zip/UI/Qt \
		QMAKE="$(qt6_get_bindir)/qmake" \
		all
}

src_test() {
	QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME= \
		emake -C CPP/7zip/UI/Qt \
		QMAKE="$(qt6_get_bindir)/qmake" \
		check
}

src_install() {
	DESTDIR="${ED}" PREFIX=/usr SKIP_UPDATE_DB=1 \
		emake -C CPP/7zip/UI/Qt \
		QMAKE="$(qt6_get_bindir)/qmake" \
		install
}
