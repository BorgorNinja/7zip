#ifndef Z7QT_FORMAT_HELPERS_H
#define Z7QT_FORMAT_HELPERS_H

#include <QByteArray>
#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QtGlobal>

namespace Z7Qt {

/// Timestamp precision levels matching 7-Zip kTimestampPrintLevel_*.
enum class TimestampPrecision {
    Day = -3,         // YYYY-MM-DD
    Minute = -1,      // YYYY-MM-DD HH:MM
    Seconds = 0,      // YYYY-MM-DD HH:MM:SS (default)
    Subsec1 = 1,
    Subsec2 = 2,
    Subsec3 = 3,
    Subsec7 = 7,      // NTFS 100ns precision
    Nanoseconds = 9   // 1ns precision
};

/// Formats an unsigned size/count with space thousands grouping (e.g. "1 234 567"),
/// matching CPP/7zip/UI/FileManager/PanelListNotify.cpp ConvertSizeToString.
QString formatSize(quint64 bytes);

/// Formats an unsigned size in compact units (raw bytes < 100000, then KB / MB / GB),
/// matching CPP/7zip/UI/FileManager/ProgressDialog2.cpp ConvertSizeToString.
QString formatCompactSize(quint64 bytes);

/// Formats a byte count in human-readable binary units (B, KiB, MiB, GiB, TiB).
QString formatHumanSize(quint64 bytes, int decimals = 2);

/// Formats an unsigned integer without thousands grouping
/// (matching CPP/7zip/UI/FileManager/FormatUtils.cpp NumberToString).
QString formatNumber(quint64 value);

/// Replaces "{0}" placeholder in tmpl with arg0
/// (matching CPP/7zip/UI/FileManager/FormatUtils.cpp MyFormatNew).
QString formatMessage(const QString &tmpl, const QString &arg0);

/// Replaces "{0}", "{1}", ... placeholders in tmpl with corresponding arguments.
QString formatMessage(const QString &tmpl, const QStringList &args);

/// Formats a QDateTime using 7-Zip's "YYYY-MM-DD HH:MM:SS" convention.
/// Appends 'Z' when showUtc is true.
QString formatDateTime(const QDateTime &dt,
                       TimestampPrecision precision = TimestampPrecision::Seconds,
                       bool showUtc = false,
                       int sub100Ns = 0);

/// Formats a Windows FILETIME (100ns intervals since 1601-01-01 UTC).
/// Returns an empty QString if fileTime100ns == 0 and ns100Remainder == 0.
QString formatWindowsFileTime(quint64 fileTime100ns,
                              TimestampPrecision precision = TimestampPrecision::Seconds,
                              bool showUtc = false,
                              int ns100Remainder = 0);

/// Formats a Unix epoch timestamp (seconds + nanoseconds) using 7-Zip's formatting.
QString formatUnixTime(qint64 unixSeconds,
                       quint32 nanoseconds = 0,
                       TimestampPrecision precision = TimestampPrecision::Seconds,
                       bool showUtc = false);

/// Formats a duration in seconds as "HH:MM:SS" (matching ProgressDialog2.cpp GetTimeString).
QString formatDuration(quint64 totalSeconds);

/// Formats a duration in milliseconds as "HH:MM:SS".
QString formatDurationMs(quint64 elapsedMs);

/// Formats transfer speed as "X B/s", "X KB/s", or "X MB/s" (matching ProgressDialog2.cpp).
QString formatSpeed(quint64 bytesPerSecond);

/// Computes and formats transfer speed from bytesTransferred and elapsedMs.
QString formatSpeed(quint64 bytesTransferred, quint64 elapsedMs);

/// Formats compression ratio as "NN%" (returns empty string if unpackedSize == 0).
QString formatRatio(quint64 packedSize, quint64 unpackedSize);

/// Formats a 32-bit CRC as 8 uppercase hex digits (e.g. "0A1B2C3D").
QString formatCrc32(quint32 crc);

/// Formats raw bytes as hexadecimal (lowercase by default, uppercase optional).
QString formatHex(const QByteArray &data, bool uppercase = false);

/// Formats POSIX mode bits (st_mode) as "drwxr-xr-x"
/// (matching CPP/7zip/UI/Common/PropIDUtils.cpp ConvertPosixAttribToString).
QString formatPosixMode(quint32 mode);

/// Formats Windows attributes (and embedded POSIX attributes when bit 0x8000 is set),
/// matching CPP/7zip/UI/Common/PropIDUtils.cpp ConvertWinAttribToString.
QString formatAttributes(quint32 winAttrib);

/// Formats a 64-bit packed INode as "<high16>-<low48>"
/// (matching CPP/7zip/UI/Common/PropIDUtils.cpp kpidINode).
QString formatINode(quint64 inode);

/// Sanitizes an item name for display by replacing U+202E (RLO) with '_' and collapsing
/// runs of 4+ spaces with "... " (matching PanelListNotify.cpp).
QString sanitizeDisplayName(const QString &name);

} // namespace Z7Qt

#endif // Z7QT_FORMAT_HELPERS_H
