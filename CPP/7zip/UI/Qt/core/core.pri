INCLUDEPATH *= $$PWD $$PWD/..
DEPENDPATH *= $$PWD
QT *= core
CONFIG *= c++17

equals(_PRO_FILE_PWD_, $$OUT_PWD) {
    CORE_LIB_DIR = $$PWD
} else {
    CORE_LIB_DIR = $$OUT_PWD/../core
    !exists($$CORE_LIB_DIR): CORE_LIB_DIR = $$PWD
}

LIBS += -L$$CORE_LIB_DIR -l7zqt_core -ldl -lpthread
POST_TARGETDEPS += $$CORE_LIB_DIR/lib7zqt_core.a
