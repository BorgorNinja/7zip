TEMPLATE = app
TARGET = 7zFM
QT *= core gui widgets
CONFIG *= c++17 warn_on

include(../fm/fm.pri)
include(../resources/resources.pri)

SOURCES += \
    main_fm.cpp
