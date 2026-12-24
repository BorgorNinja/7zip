TEMPLATE = app
CONFIG += console c++17
CONFIG -= app_bundle
TARGET = test_core
QT = core testlib

include(../core/core.pri)

SOURCES += $$PWD/test_core.cpp
