TEMPLATE = app
TARGET = 7zG
QT *= core gui widgets
CONFIG *= c++17 warn_on

include(../dialogs/dialogs.pri)
include(../resources/resources.pri)

SOURCES += \
    main_g.cpp
