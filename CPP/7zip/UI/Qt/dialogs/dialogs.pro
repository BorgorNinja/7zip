# SPDX-License-Identifier: LGPL-2.1-or-later
# Modified 2026-12-24: Added AppTheme and ModernIcons sources and headers.

QT *= core gui widgets
CONFIG *= staticlib c++17 warn_on

TEMPLATE = lib
TARGET = 7zqt_dialogs

QMAKE_CXXFLAGS += -fPIC

INCLUDEPATH += $$PWD $$PWD/..
DEPENDPATH += $$PWD

include(../core/core.pri)
include(../common/common.pri)

HEADERS += \
    DialogUtils.h \
    PasswordDialog.h \
    OverwriteDialog.h \
    ComboDialog.h \
    EditDialog.h \
    MessagesDialog.h \
    ListViewDialog.h \
    PropertiesDialog.h \
    CopyDialog.h \
    SplitDialog.h \
    LinkDialog.h \
    MemDialog.h \
    AboutDialog.h \
    ExtractDialog.h \
    CompressDialog.h \
    BenchmarkDialog.h \
    HashDialog.h \
    ProgressDialog.h \
    OptionsDialog.h \
    AppTheme.h \
    ModernIcons.h

SOURCES += \
    DialogUtils.cpp \
    PasswordDialog.cpp \
    OverwriteDialog.cpp \
    ComboDialog.cpp \
    EditDialog.cpp \
    MessagesDialog.cpp \
    ListViewDialog.cpp \
    PropertiesDialog.cpp \
    CopyDialog.cpp \
    SplitDialog.cpp \
    LinkDialog.cpp \
    MemDialog.cpp \
    AboutDialog.cpp \
    ExtractDialog.cpp \
    CompressDialog.cpp \
    BenchmarkDialog.cpp \
    HashDialog.cpp \
    ProgressDialog.cpp \
    OptionsDialog.cpp \
    AppTheme.cpp \
    ModernIcons.cpp
