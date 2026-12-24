#include "../../../../Common/MyInitGuid.h"

#include "../../../IStream.h"
#include "../../../IProgress.h"
#include "../../../ICoder.h"
#include "../../../IPassword.h"
#include "../../../Archive/IArchive.h"
#include "../../../UI/Common/IFileExtractCallback.h"
#include "../../../UI/Common/LoadCodecs.h"
#include "../../../UI/Common/OpenArchive.h"
#include "../../../UI/Common/Update.h"
#include "../../../UI/Common/HashCalc.h"
#include "../../../UI/Common/PropIDUtils.h"
#include "../../../UI/Common/WorkDir.h"

#include "CoreInternal.h"
#include "SettingsService.h"

#include "../../../../Common/StringConvert.h"
#include "../../../../Windows/DLL.h"
#include "../../../../Windows/ErrorMsg.h"
#include "../../../../Windows/FileDir.h"
#include "../../../../Windows/FileName.h"
#include "../../../../Windows/PropVariantConv.h"

#include "../../../PropID.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QStandardPaths>
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
#include <QTimeZone>
#endif

#include <unistd.h>

namespace {
QMutex g_moduleDirMutex;
QString g_moduleDirOverride;
} // namespace

namespace SevenZip {
namespace Core {
namespace Internal {

void setModuleDirOverride(const QString &dirPath)
{
    QMutexLocker locker(&g_moduleDirMutex);
    g_moduleDirOverride = dirPath;
    if (!g_moduleDirOverride.isEmpty() && !g_moduleDirOverride.endsWith(QLatin1Char('/')))
        g_moduleDirOverride.append(QLatin1Char('/'));
}

QString ustringToQString(const UString &s)
{
    if (s.IsEmpty())
        return QString();
    return QString::fromWCharArray(s.Ptr(), static_cast<int>(s.Len()));
}

UString qstringToUString(const QString &s)
{
    if (s.isEmpty())
        return UString();
    const std::wstring w = s.toStdWString();
    return UString(w.c_str());
}

QString astringToQString(const AString &s)
{
    if (s.IsEmpty())
        return QString();
    return QString::fromUtf8(s.Ptr(), static_cast<int>(s.Len()));
}

AString qstringToAString(const QString &s)
{
    if (s.isEmpty())
        return AString();
    const QByteArray utf8 = s.toUtf8();
    return AString(utf8.constData());
}

QString fstringToQString(const FString &s)
{
    if (s.IsEmpty())
        return QString();
    return QString::fromUtf8(s.Ptr(), static_cast<int>(s.Len()));
}

FString qstringToFString(const QString &s)
{
    if (s.isEmpty())
        return FString();
    const QByteArray utf8 = s.toUtf8();
    return FString(utf8.constData());
}

QDateTime fileTimeToQDateTime(const FILETIME &ft, quint16 reserved1, quint16 reserved2)
{
    const quint64 ticks = (static_cast<quint64>(ft.dwHighDateTime) << 32) |
                          static_cast<quint64>(ft.dwLowDateTime);
    if (ticks == 0)
        return QDateTime();
    static constexpr quint64 kEpochDiff100Ns = 116444736000000000ULL;
    if (ticks < kEpochDiff100Ns)
        return QDateTime();
    const quint64 unix100Ns = ticks - kEpochDiff100Ns + (reserved2 < 100 ? reserved2 : 0);
    const qint64 ms = static_cast<qint64>(unix100Ns / 10000ULL);
    Q_UNUSED(reserved1);
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    return QDateTime::fromMSecsSinceEpoch(ms, QTimeZone::utc()).toLocalTime();
#else
    return QDateTime::fromMSecsSinceEpoch(ms, Qt::UTC).toLocalTime();
#endif
}

QString propIdToDisplayName(PROPID propId, const wchar_t *rawName)
{
    switch (propId)
    {
    case kpidPath: return QStringLiteral("Path");
    case kpidName: return QStringLiteral("Name");
    case kpidExtension: return QStringLiteral("Extension");
    case kpidIsDir: return QStringLiteral("Folder");
    case kpidSize: return QStringLiteral("Size");
    case kpidPackSize: return QStringLiteral("Packed Size");
    case kpidAttrib: return QStringLiteral("Attributes");
    case kpidCTime: return QStringLiteral("Created");
    case kpidATime: return QStringLiteral("Accessed");
    case kpidMTime: return QStringLiteral("Modified");
    case kpidSolid: return QStringLiteral("Solid");
    case kpidCommented: return QStringLiteral("Commented");
    case kpidEncrypted: return QStringLiteral("Encrypted");
    case kpidSplitBefore: return QStringLiteral("Split Before");
    case kpidSplitAfter: return QStringLiteral("Split After");
    case kpidDictionarySize: return QStringLiteral("Dictionary Size");
    case kpidCRC: return QStringLiteral("CRC");
    case kpidType: return QStringLiteral("Type");
    case kpidIsAnti: return QStringLiteral("Anti");
    case kpidMethod: return QStringLiteral("Method");
    case kpidHostOS: return QStringLiteral("Host OS");
    case kpidFileSystem: return QStringLiteral("File System");
    case kpidUser: return QStringLiteral("User");
    case kpidGroup: return QStringLiteral("Group");
    case kpidBlock: return QStringLiteral("Block");
    case kpidComment: return QStringLiteral("Comment");
    case kpidPosition: return QStringLiteral("Position");
    case kpidPrefix: return QStringLiteral("Path Prefix");
    case kpidNumSubDirs: return QStringLiteral("Folders");
    case kpidNumSubFiles: return QStringLiteral("Files");
    case kpidUnpackVer: return QStringLiteral("Version");
    case kpidVolume: return QStringLiteral("Volume");
    case kpidIsVolume: return QStringLiteral("Multivolume");
    case kpidOffset: return QStringLiteral("Offset");
    case kpidLinks: return QStringLiteral("Links");
    case kpidNumBlocks: return QStringLiteral("Blocks");
    case kpidNumVolumes: return QStringLiteral("Volumes");
    case kpidTimeType: return QStringLiteral("Time Type");
    case kpidBit64: return QStringLiteral("64-bit");
    case kpidBigEndian: return QStringLiteral("Big-endian");
    case kpidCpu: return QStringLiteral("CPU");
    case kpidPhySize: return QStringLiteral("Physical Size");
    case kpidHeadersSize: return QStringLiteral("Headers Size");
    case kpidChecksum: return QStringLiteral("Checksum");
    case kpidCharacts: return QStringLiteral("Characteristics");
    case kpidVa: return QStringLiteral("Virtual Address");
    case kpidId: return QStringLiteral("ID");
    case kpidShortName: return QStringLiteral("Short Name");
    case kpidCreatorApp: return QStringLiteral("Creator Application");
    case kpidSectorSize: return QStringLiteral("Sector Size");
    case kpidPosixAttrib: return QStringLiteral("Mode");
    case kpidSymLink: return QStringLiteral("Symbolic Link");
    case kpidError: return QStringLiteral("Error");
    case kpidTotalSize: return QStringLiteral("Total Size");
    case kpidFreeSpace: return QStringLiteral("Free Space");
    case kpidClusterSize: return QStringLiteral("Cluster Size");
    case kpidVolumeName: return QStringLiteral("Label");
    case kpidLocalName: return QStringLiteral("Local Name");
    case kpidProvider: return QStringLiteral("Provider");
    case kpidNtSecure: return QStringLiteral("NT Security");
    case kpidIsAltStream: return QStringLiteral("Alternate Stream");
    case kpidIsAux: return QStringLiteral("Aux");
    case kpidIsDeleted: return QStringLiteral("Deleted");
    case kpidIsTree: return QStringLiteral("Is Tree");
    case kpidSha1: return QStringLiteral("SHA-1");
    case kpidSha256: return QStringLiteral("SHA-256");
    case kpidErrorType: return QStringLiteral("Error Type");
    case kpidNumErrors: return QStringLiteral("Errors");
    case kpidErrorFlags: return QStringLiteral("Errors");
    case kpidWarningFlags: return QStringLiteral("Warnings");
    case kpidWarning: return QStringLiteral("Warning");
    case kpidNumStreams: return QStringLiteral("Streams");
    case kpidNumAltStreams: return QStringLiteral("Alternate Streams");
    case kpidAltStreamsSize: return QStringLiteral("Alternate Streams Size");
    case kpidVirtualSize: return QStringLiteral("Virtual Size");
    case kpidUnpackSize: return QStringLiteral("Unpack Size");
    case kpidTotalPhySize: return QStringLiteral("Total Physical Size");
    case kpidVolumeIndex: return QStringLiteral("Volume Index");
    case kpidSubType: return QStringLiteral("SubType");
    case kpidShortComment: return QStringLiteral("Short Comment");
    case kpidCodePage: return QStringLiteral("Code Page");
    case kpidIsNotArcType: return QStringLiteral("Is Not Archive Type");
    case kpidPhySizeCantBeDetected: return QStringLiteral("Physical Size Unknown");
    case kpidZerosTailIsAllowed: return QStringLiteral("Zeros Tail Allowed");
    case kpidTailSize: return QStringLiteral("Tail Size");
    case kpidEmbeddedStubSize: return QStringLiteral("Embedded Stub Size");
    case kpidNtReparse: return QStringLiteral("Link");
    case kpidHardLink: return QStringLiteral("Hard Link");
    case kpidINode: return QStringLiteral("INode");
    case kpidStreamId: return QStringLiteral("Stream ID");
    case kpidReadOnly: return QStringLiteral("Read-only");
    case kpidOutName: return QStringLiteral("Out Name");
    case kpidCopyLink: return QStringLiteral("Copy Link");
    case kpidArcFileName: return QStringLiteral("Archive File Name");
    case kpidIsHash: return QStringLiteral("Is Hash");
    case kpidChangeTime: return QStringLiteral("Change Time");
    case kpidUserId: return QStringLiteral("UID");
    case kpidGroupId: return QStringLiteral("GID");
    case kpidDeviceMajor:
    case kpidDevMajor: return QStringLiteral("Device Major");
    case kpidDeviceMinor:
    case kpidDevMinor: return QStringLiteral("Device Minor");
    default:
        break;
    }
    if (rawName && *rawName)
        return QString::fromWCharArray(rawName);
    return QStringLiteral("Property %1").arg(static_cast<quint32>(propId));
}

QString propVariantToDisplayString(const PROPVARIANT &prop, PROPID propId)
{
    if (prop.vt == VT_EMPTY)
        return QString();
    if (prop.vt == VT_BOOL)
        return VARIANT_BOOLToBool(prop.boolVal) ? QStringLiteral("+") : QStringLiteral("-");
    if (prop.vt == VT_FILETIME)
    {
        const QDateTime dt = fileTimeToQDateTime(prop.filetime, prop.wReserved1, prop.wReserved2);
        if (dt.isValid())
            return dt.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
        return QString();
    }
    UString u;
    ConvertPropertyToString2(u, prop, propId);
    return ustringToQString(u);
}

QString hresultToQString(HRESULT hr)
{
    if (hr == S_OK)
        return QString();
    if (hr == E_ABORT)
        return QStringLiteral("Operation cancelled by user.");
    const UString msg = NWindows::NError::MyFormatMessage(hr);
    QString q = ustringToQString(msg).trimmed();
    if (q.isEmpty())
        q = QStringLiteral("7-Zip error (0x%1)").arg(static_cast<quint32>(hr), 8, 16, QLatin1Char('0'));
    return q;
}

QString normalizeArchiveSubPath(const QString &path)
{
    QString p = path;
    p.replace(QLatin1Char('\\'), QLatin1Char('/'));
    while (p.startsWith(QLatin1Char('/')))
        p.remove(0, 1);
    while (p.endsWith(QLatin1Char('/')))
        p.chop(1);
    return p;
}

} // namespace Internal
} // namespace Core
} // namespace SevenZip

// Provide NWindows::NDLL::GetModuleDirPrefix() required by LoadCodecs.cpp and Update.cpp on Linux
namespace NWindows {
namespace NDLL {

bool MyGetModuleFileName(FString &path)
{
    char buf[4096];
    const ssize_t len = ::readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (len > 0)
    {
        buf[len] = '\0';
        path = buf;
        return true;
    }
    if (QCoreApplication::instance())
    {
        const QByteArray exe = QCoreApplication::applicationFilePath().toUtf8();
        path = exe.constData();
        return !path.IsEmpty();
    }
    path.Empty();
    return false;
}

FString GetModuleDirPrefix()
{
    {
        QMutexLocker locker(&g_moduleDirMutex);
        if (!g_moduleDirOverride.isEmpty())
            return SevenZip::Core::Internal::qstringToFString(g_moduleDirOverride);
    }
    if (QCoreApplication::instance())
    {
        QString dir = QCoreApplication::applicationDirPath();
        if (!dir.endsWith(QLatin1Char('/')))
            dir.append(QLatin1Char('/'));
        if (QFileInfo::exists(dir + QStringLiteral("7z.so")))
            return SevenZip::Core::Internal::qstringToFString(dir);
    }
    FString exe;
    if (MyGetModuleFileName(exe))
    {
        const int pos = exe.ReverseFind_PathSepar();
        if (pos >= 0)
        {
            exe.DeleteFrom(static_cast<unsigned>(pos + 1));
            return exe;
        }
    }
    return FString("./");
}

} // namespace NDLL
} // namespace NWindows

// Provide WorkDir.h functions backed by SettingsService (replacing Win32 Registry ZipRegistry)
using namespace NWindows;
using namespace NFile;
using namespace NDir;

FString GetWorkDir(const NWorkDir::CInfo &workDirInfo, const FString &path, FString &fileName)
{
    const int pos = path.ReverseFind_PathSepar() + 1;
    fileName = path.Ptr(static_cast<unsigned>(pos));

    FString tempDir;
    switch (static_cast<int>(workDirInfo.Mode))
    {
    case NWorkDir::NMode::kCurrent:
        tempDir = path.Left(static_cast<unsigned>(pos));
        break;
    case NWorkDir::NMode::kSpecified:
        tempDir = workDirInfo.Path;
        break;
    default:
    {
        const QString sysTemp = QDir::tempPath();
        tempDir = SevenZip::Core::Internal::qstringToFString(sysTemp);
        break;
    }
    }
    if (tempDir.IsEmpty())
        tempDir = SevenZip::Core::Internal::qstringToFString(QDir::tempPath());
    NName::NormalizeDirPathPrefix(tempDir);
    return tempDir;
}

HRESULT CWorkDirTempFile::CreateTempFile(const FString &originalPath)
{
    const auto fsSettings = SevenZip::Core::SettingsService::instance().foldersSettings();
    NWorkDir::CInfo info;
    info.Mode = static_cast<NWorkDir::NMode::EEnum>(static_cast<int>(fsSettings.workDirMode));
    info.ForRemovableOnly = fsSettings.forRemovableOnly;
    info.Path = SevenZip::Core::Internal::qstringToFString(fsSettings.workDirPath);

    FString namePart;
    FString path = GetWorkDir(info, originalPath, namePart);
    CreateComplexDir(path);
    path += namePart;
    _outStreamSpec = new COutFileStream;
    OutStream = _outStreamSpec;
    if (!_tempFile.Create(path, &_outStreamSpec->File))
        return GetLastError_noZero_HRESULT();
    _originalPath = originalPath;
    return S_OK;
}

HRESULT CWorkDirTempFile::MoveToOriginal(bool deleteOriginal,
    NWindows::NFile::NDir::ICopyFileProgress *progress)
{
    OutStream.Release();
    if (!_tempFile.MoveTo(_originalPath, deleteOriginal, progress))
        return GetLastError_noZero_HRESULT();
    return S_OK;
}
