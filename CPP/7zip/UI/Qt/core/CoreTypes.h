#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QMap>
#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QVariant>

#include <cstdint>
#include <functional>
#include <memory>

namespace SevenZip {
namespace Core {

enum class OverwriteMode
{
    Ask = 0,
    Overwrite,
    Skip,
    Rename,
    RenameExisting
};

enum class ExtractPathMode
{
    FullPaths = 0,
    CurPaths,
    NoPaths,
    AbsPaths
};

enum class ExtractOutDirMode
{
    Direct = 0,
    AddArchiveName,
    ReplaceAsterisk
};

enum class UpdateMode
{
    Add = 0,
    Update,
    Fresh,
    Sync
};

enum class CompressPathMode
{
    Relative = 0,
    Full,
    Absolute
};

enum class OverwriteDecision
{
    Yes = 0,
    YesToAll,
    No,
    NoToAll,
    AutoRename,
    AutoRenameExisting,
    Cancel
};

struct ArchiveProperty
{
    quint32 propId = 0;
    QString name;
    QString value;
    bool isRaw = false;
};

struct ArchiveFormatInfo
{
    int formatIndex = -1;
    QString name;
    QString primaryExtension;
    QStringList extensions;
    QStringList addExtensions;
    bool updateEnabled = false;
    bool keepName = false;
    bool supportsAltStreams = false;
    bool supportsNtSecurity = false;
    bool supportsSymLinks = false;
    bool supportsHardLinks = false;
    bool isHashHandler = false;
    quint32 flags = 0;
    quint32 timeFlags = 0;
    QByteArray classId;
};

struct FormatCapabilities
{
    QString formatName;
    bool canCreate = false;
    bool supportsSolid = false;
    bool supportsMultiThread = false;
    bool supportsEncrypt = false;
    bool supportsEncryptFileNames = false;
    bool supportsSfx = false;
    bool supportsMemUse = false;
    bool supportsFilter = false;
    bool supportsSymLinks = false;
    bool supportsHardLinks = false;
    bool supportsAltStreams = false;
    bool supportsNtSecurity = false;
    QString defaultMethod;
    QStringList compressionMethods;
    QStringList encryptionMethods;
    QList<int> supportedLevels;
};

struct CodecMethodInfo
{
    int codecIndex = -1;
    quint64 id = 0;
    QString name;
    QString description;
    bool encoderAssigned = false;
    bool decoderAssigned = false;
    bool isFilter = false;
    quint32 numPackStreams = 1;
    quint32 numUnpackStreams = 1;
};

struct ArchiveItem
{
    quint32 index = 0;
    QString name;
    QString path;
    QString extension;
    bool isDir = false;
    bool isVirtualDir = false;
    bool isEncrypted = false;
    bool isSymLink = false;
    bool isHardLink = false;
    bool isAltStream = false;
    bool isAnti = false;
    bool isDeleted = false;
    quint64 size = 0;
    bool sizeDefined = false;
    quint64 packedSize = 0;
    bool packedSizeDefined = false;
    quint32 crc = 0;
    bool crcDefined = false;
    QDateTime mTime;
    bool mTimeDefined = false;
    QDateTime cTime;
    bool cTimeDefined = false;
    QDateTime aTime;
    bool aTimeDefined = false;
    quint32 attributes = 0;
    bool attributesDefined = false;
    quint32 posixAttributes = 0;
    bool posixAttributesDefined = false;
    QString method;
    QString hostOS;
    QString user;
    QString group;
    QString comment;
    QString symLinkTarget;
    QString hardLinkTarget;
    quint64 offset = 0;
    quint64 blockIndex = 0;
    quint32 volumeIndex = 0;
    quint32 numSubDirs = 0;
    quint32 numSubFiles = 0;
};

struct ArchiveInfo
{
    QString filePath;
    QString formatName;
    quint64 physicalSize = 0;
    quint64 unpackedSize = 0;
    quint64 packedSize = 0;
    quint64 headersSize = 0;
    quint64 offset = 0;
    quint32 numItems = 0;
    quint32 numVolumes = 1;
    bool isSolid = false;
    bool isMultiVolume = false;
    bool hasEncryptedHeaders = false;
    bool canUpdate = false;
    int nestingDepth = 0;
    QStringList nestedChain;
    QString method;
    QString warningMessage;
    QString errorMessage;
    QList<ArchiveProperty> properties;
    QList<QList<ArchiveProperty>> levelProperties;
};

struct ArchiveOpenOptions
{
    QString archivePath;
    QString formatOverride;
    QString password;
    QStringList subArchivePath;
    bool allowSfxSearch = true;
};

struct ExtractOptions
{
    QString outputDir;
    ExtractPathMode pathMode = ExtractPathMode::FullPaths;
    OverwriteMode overwriteMode = OverwriteMode::Ask;
    ExtractOutDirMode outDirMode = ExtractOutDirMode::Direct;
    bool elimDup = true;
    bool extractAltStreams = false;
    bool extractNtSecurity = false;
    bool preservePermissions = true;
    bool preserveSymLinks = true;
    bool preserveHardLinks = true;
    bool preserveATime = false;
    bool assumeYes = false;
    bool testMode = false;
    QString password;
    QStringList includeWildcards;
    QList<quint32> itemIndices;
    QString currentArchiveDirPrefix;
    quint64 memLimitBytes = 0;
};

struct CompressOptions
{
    QString archivePath;
    QString formatName = QStringLiteral("7z");
    int level = 5;
    QString method;
    quint64 dictionarySize = 0;
    quint32 wordSize = 0;
    quint64 solidBlockSize = 0;
    bool solidSpecified = false;
    quint32 numThreads = 0;
    QString memUsage;
    QString customParameters;
    QString password;
    QString encryptionMethod;
    bool encryptHeaders = false;
    bool sfxMode = false;
    QString sfxModulePath;
    bool openShareForWrite = false;
    bool deleteAfterCompression = false;
    bool storeSymLinks = false;
    bool storeHardLinks = false;
    bool storeAltStreams = false;
    bool storeNtSecurity = false;
    bool preserveATime = false;
    bool storeOwnerId = false;
    bool storeOwnerName = false;
    bool setArchiveMTime = false;
    int timePrecision = -1;
    bool saveMTime = true;
    bool saveCTime = false;
    bool saveATime = false;
    UpdateMode updateMode = UpdateMode::Add;
    CompressPathMode pathMode = CompressPathMode::Relative;
    QList<quint64> volumeSizes;
    QString workingDir;
    QString baseDir;
    QString archiveSubDir;
};

struct ProgressSnapshot
{
    quint64 totalBytes = 0;
    quint64 completedBytes = 0;
    quint64 packedBytes = 0;
    quint64 unpackedBytes = 0;
    quint64 totalFiles = 0;
    quint64 completedFiles = 0;
    quint64 errorsCount = 0;
    QString currentFile;
    QString currentOperation;
    double percent = 0.0;
    quint64 elapsedMs = 0;
    quint64 speedBytesPerSec = 0;
    quint64 etaMs = 0;
    double compressionRatio = 0.0;
    bool paused = false;
    bool finished = false;
};

struct PasswordRequest
{
    QString archivePath;
    QString itemPath;
    bool isForEncryption = false;
    QString password;
    bool cancelled = false;
};

struct OverwriteRequest
{
    QString existingPath;
    quint64 existingSize = 0;
    bool existingSizeDefined = false;
    QDateTime existingMTime;
    bool existingMTimeDefined = false;
    QString newPath;
    quint64 newSize = 0;
    bool newSizeDefined = false;
    QDateTime newMTime;
    bool newMTimeDefined = false;
    bool isFolder = false;
};

struct OverwriteResponse
{
    OverwriteDecision decision = OverwriteDecision::Cancel;
    QString renamedPath;
};

struct HashResult
{
    QString algorithm;
    QString hexDigest;
    QByteArray rawDigest;
};

struct FileHashReport
{
    QString filePath;
    quint64 fileSize = 0;
    bool isDir = false;
    QList<HashResult> hashes;
};

struct HashSummary
{
    quint64 numFiles = 0;
    quint64 numDirs = 0;
    quint64 totalBytes = 0;
    quint64 numErrors = 0;
    QList<FileHashReport> files;
    QList<HashResult> dataSums;
    QList<HashResult> dataAndNamesSums;
    QString formattedReport;
    QStringList errors;
};

struct BenchStats
{
    quint32 numThreads = 0;
    quint64 dictionarySize = 0;
    quint32 passesCompleted = 0;
    quint32 totalPasses = 0;
    double compSpeedKBps = 0.0;
    double decompSpeedKBps = 0.0;
    double compCpuUsagePercent = 0.0;
    double decompCpuUsagePercent = 0.0;
    double compRpuMips = 0.0;
    double decompRpuMips = 0.0;
    double compRatingMips = 0.0;
    double decompRatingMips = 0.0;
    double totalRatingMips = 0.0;
    double totalRpuMips = 0.0;
    double totalCpuUsagePercent = 0.0;
    quint64 cpuFreqMHz = 0;
    quint64 memoryUsageBytes = 0;
    QString cpuName;
    QString sysInfo;
    QString compilerInfo;
    QString logText;
    bool finished = false;
};

struct SplitOptions
{
    QString inputFilePath;
    QString outputDir;
    QList<quint64> volumeSizes;
    bool deleteSource = false;
};

struct CombineOptions
{
    QString firstVolumePath;
    QString outputFilePath;
    bool deleteVolumes = false;
};

struct OperationResult
{
    bool ok = true;
    bool cancelled = false;
    int exitCode = 0;
    QString errorMessage;
    QStringList warnings;
    QStringList failedFiles;
    quint64 processedFiles = 0;
    quint64 processedBytes = 0;
};

struct DriveEntry
{
    QString name;
    QString path;
    QString device;
    QString fileSystemType;
    QString volumeLabel;
    quint64 totalBytes = 0;
    quint64 freeBytes = 0;
    quint64 availableBytes = 0;
    bool isReadOnly = false;
    bool isRemovable = false;
    bool isRoot = false;
};

struct LocalFileEntry
{
    QString name;
    QString fullPath;
    QString relativePath;
    QString extension;
    QString mimeType;
    bool isDir = false;
    bool isSymLink = false;
    bool isHidden = false;
    bool isExecutable = false;
    bool isReadable = true;
    bool isWritable = true;
    QString symLinkTarget;
    quint64 size = 0;
    quint64 allocatedSize = 0;
    QDateTime mTime;
    QDateTime cTime;
    QDateTime aTime;
    quint32 posixMode = 0;
    QString permissionsString;
    QString ownerName;
    QString groupName;
    quint32 ownerId = 0;
    quint32 groupId = 0;
    quint64 inode = 0;
    quint64 numLinks = 1;
};

class CancelToken
{
public:
    CancelToken();
    CancelToken(const CancelToken &) = default;
    CancelToken &operator=(const CancelToken &) = default;
    ~CancelToken() = default;

    void cancel();
    bool isCancelled() const;
    void setPaused(bool paused);
    bool isPaused() const;
    void waitIfPaused() const;
    void reset();

private:
    struct State;
    std::shared_ptr<State> d;
};

using ProgressCallback = std::function<bool(const ProgressSnapshot &)>;
using PasswordCallback = std::function<bool(PasswordRequest &)>;
using OverwriteCallback = std::function<OverwriteResponse(const OverwriteRequest &)>;

} // namespace Core
} // namespace SevenZip

Q_DECLARE_METATYPE(SevenZip::Core::OverwriteMode)
Q_DECLARE_METATYPE(SevenZip::Core::ExtractPathMode)
Q_DECLARE_METATYPE(SevenZip::Core::UpdateMode)
Q_DECLARE_METATYPE(SevenZip::Core::CompressPathMode)
Q_DECLARE_METATYPE(SevenZip::Core::ArchiveFormatInfo)
Q_DECLARE_METATYPE(SevenZip::Core::CodecMethodInfo)
Q_DECLARE_METATYPE(SevenZip::Core::ArchiveItem)
Q_DECLARE_METATYPE(SevenZip::Core::ArchiveInfo)
Q_DECLARE_METATYPE(SevenZip::Core::ExtractOptions)
Q_DECLARE_METATYPE(SevenZip::Core::CompressOptions)
Q_DECLARE_METATYPE(SevenZip::Core::ProgressSnapshot)
Q_DECLARE_METATYPE(SevenZip::Core::PasswordRequest)
Q_DECLARE_METATYPE(SevenZip::Core::OverwriteRequest)
Q_DECLARE_METATYPE(SevenZip::Core::OverwriteResponse)
Q_DECLARE_METATYPE(SevenZip::Core::HashResult)
Q_DECLARE_METATYPE(SevenZip::Core::HashSummary)
Q_DECLARE_METATYPE(SevenZip::Core::BenchStats)
Q_DECLARE_METATYPE(SevenZip::Core::SplitOptions)
Q_DECLARE_METATYPE(SevenZip::Core::OperationResult)
Q_DECLARE_METATYPE(SevenZip::Core::DriveEntry)
Q_DECLARE_METATYPE(SevenZip::Core::LocalFileEntry)
