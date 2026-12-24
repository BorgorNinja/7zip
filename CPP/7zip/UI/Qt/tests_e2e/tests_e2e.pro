TEMPLATE = app
CONFIG += console c++17
CONFIG -= app_bundle
TARGET = test_e2e

QT += core gui widgets testlib
QMAKE_CXXFLAGS += -fPIC

include(../fm/fm.pri)
include(../resources/resources.pri)

DEFINES += Z7QT_ROOT_DIR=\\\"$$clean_path($$PWD/..)\\\"

SOURCES += $$PWD/test_e2e.cpp
