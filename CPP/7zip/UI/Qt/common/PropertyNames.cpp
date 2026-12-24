#include "PropertyNames.h"
#include "QtStringUtils.h"

#include "Common/MyWindows.h"
#include "PropID.h"

namespace Z7Qt {

namespace {

struct PropNameEntry {
    quint32 id;
    const char *name;
};

// Exact mapping from CPP/7zip/PropID.h and CPP/7zip/UI/FileManager/PropertyName.rc
// (where IDS_PROP_* == 1000 + propID).
constexpr PropNameEntry kPropNames[] = {
    { kpidPath,                    "Path" },
    { kpidName,                    "Name" },
    { kpidExtension,               "Extension" },
    { kpidIsDir,                   "Folder" },
    { kpidSize,                    "Size" },
    { kpidPackSize,                "Packed Size" },
    { kpidAttrib,                  "Attributes" },
    { kpidCTime,                   "Created" },
    { kpidATime,                   "Accessed" },
    { kpidMTime,                   "Modified" },
    { kpidSolid,                   "Solid" },
    { kpidCommented,               "Commented" },
    { kpidEncrypted,               "Encrypted" },
    { kpidSplitBefore,             "Split Before" },
    { kpidSplitAfter,              "Split After" },
    { kpidDictionarySize,          "Dictionary" },
    { kpidCRC,                     "CRC" },
    { kpidType,                    "Type" },
    { kpidIsAnti,                  "Anti" },
    { kpidMethod,                  "Method" },
    { kpidHostOS,                  "Host OS" },
    { kpidFileSystem,              "File System" },
    { kpidUser,                    "User" },
    { kpidGroup,                   "Group" },
    { kpidBlock,                   "Block" },
    { kpidComment,                 "Comment" },
    { kpidPosition,                "Position" },
    { kpidPrefix,                  "Path Prefix" },
    { kpidNumSubDirs,              "Folders" },
    { kpidNumSubFiles,             "Files" },
    { kpidUnpackVer,               "Version" },
    { kpidVolume,                  "Volume" },
    { kpidIsVolume,                "Multivolume" },
    { kpidOffset,                  "Offset" },
    { kpidLinks,                   "Links" },
    { kpidNumBlocks,               "Blocks" },
    { kpidNumVolumes,              "Volumes" },
    { kpidBit64,                   "64-bit" },
    { kpidBigEndian,               "Big-endian" },
    { kpidCpu,                     "CPU" },
    { kpidPhySize,                 "Physical Size" },
    { kpidHeadersSize,             "Headers Size" },
    { kpidChecksum,                "Checksum" },
    { kpidCharacts,                "Characteristics" },
    { kpidVa,                      "Virtual Address" },
    { kpidId,                      "ID" },
    { kpidShortName,               "Short Name" },
    { kpidCreatorApp,              "Creator Application" },
    { kpidSectorSize,              "Sector Size" },
    { kpidPosixAttrib,             "Mode" },
    { kpidSymLink,                 "Symbolic Link" },
    { kpidError,                   "Error" },
    { kpidTotalSize,               "Total Size" },
    { kpidFreeSpace,               "Free Space" },
    { kpidClusterSize,             "Cluster Size" },
    { kpidVolumeName,              "Label" },
    { kpidLocalName,               "Local Name" },
    { kpidProvider,                "Provider" },
    { kpidNtSecure,                "NT Security" },
    { kpidIsAltStream,             "Alternate Stream" },
    { kpidIsAux,                   "Aux" },
    { kpidIsDeleted,               "Deleted" },
    { kpidIsTree,                  "Is Tree" },
    { kpidSha1,                    "SHA-1" },
    { kpidSha256,                  "SHA-256" },
    { kpidErrorType,               "Error Type" },
    { kpidNumErrors,               "Errors" },
    { kpidErrorFlags,              "Errors" },
    { kpidWarningFlags,            "Warnings" },
    { kpidWarning,                 "Warning" },
    { kpidNumStreams,              "Streams" },
    { kpidNumAltStreams,           "Alternate Streams" },
    { kpidAltStreamsSize,          "Alternate Streams Size" },
    { kpidVirtualSize,             "Virtual Size" },
    { kpidUnpackSize,              "Unpack Size" },
    { kpidTotalPhySize,            "Total Physical Size" },
    { kpidVolumeIndex,             "Volume Index" },
    { kpidSubType,                 "SubType" },
    { kpidShortComment,            "Short Comment" },
    { kpidCodePage,                "Code Page" },
    { kpidIsNotArcType,            "Is not archive type" },
    { kpidPhySizeCantBeDetected,   "Physical Size can't be detected" },
    { kpidZerosTailIsAllowed,      "Zeros Tail Is Allowed" },
    { kpidTailSize,                "Tail Size" },
    { kpidEmbeddedStubSize,        "Embedded Stub Size" },
    { kpidNtReparse,               "Link" },
    { kpidHardLink,                "Hard Link" },
    { kpidINode,                   "iNode" },
    { kpidStreamId,                "Stream ID" },
    { kpidReadOnly,                "Read-only" },
    { kpidOutName,                 "Out Name" },
    { kpidCopyLink,                "Copy Link" },
    { kpidArcFileName,             "ArcFileName" },
    { kpidIsHash,                  "IsHash" },
    { kpidChangeTime,              "Metadata Changed" },
    { kpidUserId,                  "User ID" },
    { kpidGroupId,                 "Group ID" },
    { kpidDeviceMajor,             "Device Major" },
    { kpidDeviceMinor,             "Device Minor" },
    { kpidDevMajor,                "Dev Major" },
    { kpidDevMinor,                "Dev Minor" }
};

} // namespace

QString propertyName(quint32 propId, const QString &fallbackName)
{
    for (const auto &entry : kPropNames) {
        if (entry.id == propId)
            return QString::fromLatin1(entry.name);
    }
    if (!fallbackName.isEmpty())
        return fallbackName;
    return QString::number(propId);
}

QString propertyName(quint32 propId, const wchar_t *fallbackName)
{
    return propertyName(propId, fromWide(fallbackName));
}

bool isSizeProperty(quint32 propId)
{
    switch (propId) {
        case kpidSize:
        case kpidPackSize:
        case kpidNumSubDirs:
        case kpidNumSubFiles:
        case kpidOffset:
        case kpidLinks:
        case kpidNumBlocks:
        case kpidNumVolumes:
        case kpidPhySize:
        case kpidHeadersSize:
        case kpidTotalSize:
        case kpidFreeSpace:
        case kpidClusterSize:
        case kpidNumErrors:
        case kpidNumStreams:
        case kpidNumAltStreams:
        case kpidAltStreamsSize:
        case kpidVirtualSize:
        case kpidUnpackSize:
        case kpidTotalPhySize:
        case kpidTailSize:
        case kpidEmbeddedStubSize:
            return true;
        default:
            return false;
    }
}

bool isTimeProperty(quint32 propId)
{
    switch (propId) {
        case kpidCTime:
        case kpidATime:
        case kpidMTime:
        case kpidChangeTime:
            return true;
        default:
            return false;
    }
}

bool isRightAlignedProperty(quint32 propId, quint16 varType)
{
    if (isTimeProperty(propId))
        return false;

    if (varType != 0) {
        switch (varType) {
            case VT_UI1:
            case VT_I2:
            case VT_UI2:
            case VT_I4:
            case VT_INT:
            case VT_UI4:
            case VT_UINT:
            case VT_I8:
            case VT_UI8:
            case VT_BOOL:
                return true;
            default:
                return false;
        }
    }

    if (isSizeProperty(propId))
        return true;

    switch (propId) {
        case kpidCRC:
        case kpidChecksum:
        case kpidDictionarySize:
        case kpidVolume:
        case kpidVolumeIndex:
        case kpidBlock:
        case kpidSectorSize:
        case kpidUserId:
        case kpidGroupId:
        case kpidDeviceMajor:
        case kpidDeviceMinor:
        case kpidDevMajor:
        case kpidDevMinor:
        case kpidSolid:
        case kpidEncrypted:
        case kpidSplitBefore:
        case kpidSplitAfter:
        case kpidIsAnti:
        case kpidIsVolume:
        case kpidBit64:
        case kpidBigEndian:
        case kpidIsDeleted:
        case kpidReadOnly:
            return true;
        default:
            return false;
    }
}

bool defaultFsColumnVisible(quint32 propId)
{
    switch (propId) {
        case kpidATime:
        case kpidChangeTime:
        case kpidAttrib:
        case kpidPackSize:
        case kpidINode:
        case kpidLinks:
        case kpidNtReparse:
            return false;
        default:
            return true;
    }
}

int defaultColumnWidth(quint32 propId)
{
    return (propId == kpidName) ? 160 : 100;
}

} // namespace Z7Qt
