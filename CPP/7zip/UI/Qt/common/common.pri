QT *= core
CONFIG *= c++17

QMAKE_CXXFLAGS *= -fPIC

INCLUDEPATH *= $$PWD \
               $$PWD/.. \
               $$PWD/../../.. \
               $$PWD/../../../.. \
               $$PWD/../../../../..
DEPENDPATH *= $$PWD

equals(_PRO_FILE_PWD_, $$OUT_PWD) {
    COMMON_LIB_DIR = $$PWD
} else {
    COMMON_LIB_DIR = $$OUT_PWD/../common
    !exists($$COMMON_LIB_DIR): COMMON_LIB_DIR = $$PWD
}

LIBS *= -L$$COMMON_LIB_DIR
LIBS -= -l7zqt_common
LIBS += -l7zqt_common
POST_TARGETDEPS *= $$COMMON_LIB_DIR/lib7zqt_common.a
