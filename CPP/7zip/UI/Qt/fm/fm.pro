QT *= core gui widgets
CONFIG *= staticlib c++17 warn_on

TEMPLATE = lib
TARGET = 7zqt_fm

QMAKE_CXXFLAGS += -fPIC

INCLUDEPATH += $$PWD $$PWD/..
DEPENDPATH += $$PWD

include(../dialogs/dialogs.pri)

HEADERS += \
    PanelModel.h \
    PanelWidget.h \
    TextViewerEditorDialog.h \
    TempFileWatcher.h \
    MainWindow.h

SOURCES += \
    PanelModel.cpp \
    PanelWidget.cpp \
    TextViewerEditorDialog.cpp \
    TempFileWatcher.cpp \
    MainWindow.cpp
