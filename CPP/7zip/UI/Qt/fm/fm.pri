QT *= core gui widgets
CONFIG *= c++17

QMAKE_CXXFLAGS *= -fPIC

INCLUDEPATH *= $$PWD $$PWD/..
DEPENDPATH *= $$PWD

equals(_PRO_FILE_PWD_, $$OUT_PWD) {
    FM_LIB_DIR = $$PWD
} else {
    FM_LIB_DIR = $$OUT_PWD/../fm
    !exists($$FM_LIB_DIR): FM_LIB_DIR = $$PWD
}

LIBS *= -L$$FM_LIB_DIR
LIBS -= -l7zqt_fm
LIBS += -l7zqt_fm
POST_TARGETDEPS *= $$FM_LIB_DIR/lib7zqt_fm.a

include(../dialogs/dialogs.pri)
