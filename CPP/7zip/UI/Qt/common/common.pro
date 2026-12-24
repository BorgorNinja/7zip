QT -= gui
QT += core

TEMPLATE = lib
CONFIG += staticlib c++17 warn_on

TARGET = 7zqt_common

QMAKE_CXXFLAGS += -fPIC

INCLUDEPATH += $$PWD \
               $$PWD/../../.. \
               $$PWD/../../../.. \
               $$PWD/../../../../..

HEADERS += \
    QtStringUtils.h \
    PropertyNames.h \
    FormatHelpers.h

SOURCES += \
    QtStringUtils.cpp \
    PropertyNames.cpp \
    FormatHelpers.cpp
