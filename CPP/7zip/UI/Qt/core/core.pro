TEMPLATE = lib
CONFIG += staticlib c++17
TARGET = 7zqt_core
QT = core

DEFINES += Z7_EXTERNAL_CODECS _REENTRANT _FILE_OFFSET_BITS=64 _LARGEFILE_SOURCE
DEFINES += Z7QT_DEFAULT_7Z_SO_PATH=\\\"$$clean_path($$PWD/../../../Bundles/Format7zF/_o/7z.so)\\\"

QMAKE_CXXFLAGS += -Wno-array-bounds -Wno-unused-parameter -Wno-sign-compare -Wno-missing-field-initializers -Wno-cast-function-type
QMAKE_CFLAGS += -Wno-unused-parameter -Wno-sign-compare -Wno-missing-field-initializers

INCLUDEPATH += \
    $$PWD \
    $$PWD/.. \
    $$PWD/../../../.. \
    $$PWD/../../../../../C

LIBS += -ldl -lpthread

HEADERS += \
    $$PWD/CoreTypes.h \
    $$PWD/CoreInternal.h \
    $$PWD/ArchiveService.h \
    $$PWD/FileSystemService.h \
    $$PWD/HashService.h \
    $$PWD/BenchmarkService.h \
    $$PWD/SettingsService.h

SOURCES += \
    $$PWD/CoreTypes.cpp \
    $$PWD/EngineCompat.cpp \
    $$PWD/SettingsService.cpp \
    $$PWD/FileSystemService.cpp \
    $$PWD/HashService.cpp \
    $$PWD/BenchmarkService.cpp \
    $$PWD/ArchiveService.cpp \
    $$PWD/../../../../../C/7zCrc.c \
    $$PWD/../../../../../C/7zCrcOpt.c \
    $$PWD/../../../../../C/Alloc.c \
    $$PWD/../../../../../C/CpuArch.c \
    $$PWD/../../../../../C/Sort.c \
    $$PWD/../../../../../C/Threads.c \
    $$PWD/../../../../Common/CRC.cpp \
    $$PWD/../../../../Common/CrcReg.cpp \
    $$PWD/../../../../Common/DynLimBuf.cpp \
    $$PWD/../../../../Common/IntToString.cpp \
    $$PWD/../../../../Common/ListFileUtils.cpp \
    $$PWD/../../../../Common/MyMap.cpp \
    $$PWD/../../../../Common/MyString.cpp \
    $$PWD/../../../../Common/MyVector.cpp \
    $$PWD/../../../../Common/MyWindows.cpp \
    $$PWD/../../../../Common/NewHandler.cpp \
    $$PWD/../../../../Common/StringConvert.cpp \
    $$PWD/../../../../Common/StringToInt.cpp \
    $$PWD/../../../../Common/UTFConvert.cpp \
    $$PWD/../../../../Common/Wildcard.cpp \
    $$PWD/../../../../Windows/DLL.cpp \
    $$PWD/../../../../Windows/ErrorMsg.cpp \
    $$PWD/../../../../Windows/FileDir.cpp \
    $$PWD/../../../../Windows/FileFind.cpp \
    $$PWD/../../../../Windows/FileIO.cpp \
    $$PWD/../../../../Windows/FileLink.cpp \
    $$PWD/../../../../Windows/FileName.cpp \
    $$PWD/../../../../Windows/PropVariant.cpp \
    $$PWD/../../../../Windows/PropVariantConv.cpp \
    $$PWD/../../../../Windows/PropVariantUtils.cpp \
    $$PWD/../../../../Windows/Synchronization.cpp \
    $$PWD/../../../../Windows/System.cpp \
    $$PWD/../../../../Windows/SystemInfo.cpp \
    $$PWD/../../../../Windows/TimeUtils.cpp \
    $$PWD/../../../Common/CreateCoder.cpp \
    $$PWD/../../../Common/CWrappers.cpp \
    $$PWD/../../../Common/FilePathAutoRename.cpp \
    $$PWD/../../../Common/FileStreams.cpp \
    $$PWD/../../../Common/FilterCoder.cpp \
    $$PWD/../../../Common/InBuffer.cpp \
    $$PWD/../../../Common/LimitedStreams.cpp \
    $$PWD/../../../Common/MethodId.cpp \
    $$PWD/../../../Common/MethodProps.cpp \
    $$PWD/../../../Common/MultiOutStream.cpp \
    $$PWD/../../../Common/OutBuffer.cpp \
    $$PWD/../../../Common/ProgressUtils.cpp \
    $$PWD/../../../Common/PropId.cpp \
    $$PWD/../../../Common/StreamObjects.cpp \
    $$PWD/../../../Common/StreamUtils.cpp \
    $$PWD/../../../Compress/CopyCoder.cpp \
    $$PWD/../../../Archive/Common/ItemNameUtils.cpp \
    $$PWD/../../../UI/Common/ArchiveExtractCallback.cpp \
    $$PWD/../../../UI/Common/ArchiveOpenCallback.cpp \
    $$PWD/../../../UI/Common/Bench.cpp \
    $$PWD/../../../UI/Common/DefaultName.cpp \
    $$PWD/../../../UI/Common/EnumDirItems.cpp \
    $$PWD/../../../UI/Common/Extract.cpp \
    $$PWD/../../../UI/Common/ExtractingFilePath.cpp \
    $$PWD/../../../UI/Common/HashCalc.cpp \
    $$PWD/../../../UI/Common/LoadCodecs.cpp \
    $$PWD/../../../UI/Common/OpenArchive.cpp \
    $$PWD/../../../UI/Common/PropIDUtils.cpp \
    $$PWD/../../../UI/Common/SetProperties.cpp \
    $$PWD/../../../UI/Common/SortUtils.cpp \
    $$PWD/../../../UI/Common/TempFiles.cpp \
    $$PWD/../../../UI/Common/Update.cpp \
    $$PWD/../../../UI/Common/UpdateAction.cpp \
    $$PWD/../../../UI/Common/UpdateCallback.cpp \
    $$PWD/../../../UI/Common/UpdatePair.cpp \
    $$PWD/../../../UI/Common/UpdateProduce.cpp
