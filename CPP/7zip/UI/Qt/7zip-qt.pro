TEMPLATE = subdirs
CONFIG += ordered

# Keep qmake's generated root makefile separate from the hand-written GNU Makefile
MAKEFILE = Makefile.qmake

# Ordered build across all Qt6 modules.
# exists() guards allow partial builds while independent modules are added.
SUBDIRS = common
exists(core/core.pro): SUBDIRS += core
exists(dialogs/dialogs.pro): SUBDIRS += dialogs
exists(fm/fm.pro): SUBDIRS += fm
exists(app_g/app_g.pro): SUBDIRS += app_g
exists(app_fm/app_fm.pro): SUBDIRS += app_fm

with_tests {
    exists(tests_core/tests_core.pro): SUBDIRS += tests_core
    exists(tests_e2e/tests_e2e.pro): SUBDIRS += tests_e2e
}
