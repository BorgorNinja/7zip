QT *= core gui widgets
CONFIG *= c++17

QMAKE_CXXFLAGS *= -fPIC

INCLUDEPATH *= $$PWD $$PWD/..
DEPENDPATH *= $$PWD

equals(_PRO_FILE_PWD_, $$OUT_PWD) {
    DIALOGS_LIB_DIR = $$PWD
} else {
    DIALOGS_LIB_DIR = $$OUT_PWD/../dialogs
    !exists($$DIALOGS_LIB_DIR): DIALOGS_LIB_DIR = $$PWD
}

LIBS *= -L$$DIALOGS_LIB_DIR
LIBS -= -l7zqt_dialogs
LIBS += -l7zqt_dialogs
POST_TARGETDEPS *= $$DIALOGS_LIB_DIR/lib7zqt_dialogs.a

include(../core/core.pri)
LIBS -= -l7zqt_core -ldl -lpthread
LIBS += -l7zqt_core -ldl -lpthread

include(../common/common.pri)
