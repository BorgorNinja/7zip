#include "FormatHelpers.h"

#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
#include <QTimeZone>
#endif

#include <algorithm>
#include <limits>

namespace Z7Qt {

namespace {

constexpr quint64 kWindowsEpochUnixDeltaSeconds = 11644473600ULL;
constexpr quint64 kTicksPerSecond = 10000000ULL;

constexpr char kWinAttribChars[] = "RHS8DAdNTsLCOIEVvX.PU.M......B";
constexpr int kNumWinAttribFlags = 30;
constexpr char kPosixTypes[16] = {
    '0', 'p', 'c', '3', 'd', '5', 'b', '7',
    '-', '9', 'l', 'B', 's', 'D', 'E', 'F'
};

QString formatDateTimeWithSubNs(const QDateTime &utcDt,
                                quint32 subSecTicks100Ns,
                                int extra1NsRemainder,
                                TimestampPrecision precision,
                                bool showUtc)
{
    if (!utcDt.isValid())
        return QString();

    const QDateTime dt = showUtc ? utcDt.toUTC() : utcDt.toLocalTime();
    const QDate d = dt.date();
    const QTime t = dt.time();

    QString out = QStringLiteral("%1-%2-%3")
                      .arg(d.year(), 4, 10, QLatin1Char('0'))
                      .arg(d.month(), 2, 10, QLatin1Char('0'))
                      .arg(d.day(), 2, 10, QLatin1Char('0'));

    const int level = static_cast<int>(precision);
    if (level > static_cast<int>(TimestampPrecision::Day)) {
        out += QStringLiteral(" %1:%2")
                   .arg(t.hour(), 2, 10, QLatin1Char('0'))
                   .arg(t.minute(), 2, 10, QLatin1Char('0'));

        if (level >= static_cast<int>(TimestampPrecision::Seconds)) {
            out += QStringLiteral(":%1").arg(t.second(), 2, 10, QLatin1Char('0'));

            if (level > static_cast<int>(TimestampPrecision::Seconds)) {
                out += QLatin1Char('.');
                const QString seven = QStringLiteral("%1").arg(subSecTicks100Ns % 10000000U, 7, 10, QLatin1Char('0'));
                const int digits7 = std::min(level, 7);
                out += seven.left(digits7);
                if (level >= 8) {
                    const int rem = qBound(0, extra1NsRemainder, 99);
                    out += QChar('0' + (rem / 10));
                    if (level >= 9)
                        out += QChar('0' + (rem % 10));
                }
            }
        }
    }

    if (showUtc)
        out += QLatin1Char('Z');
    return out;
}

} // namespace

QString formatSize(quint64 bytes)
{
    const QString raw = QString::number(bytes);
    const int n = raw.size();
    if (n <= 3)
        return raw;

    QString out;
    out.reserve(n + (n - 1) / 3);
    int firstGroup = n % 3;
    if (firstGroup == 0)
        firstGroup = 3;

    out.append(raw.constData(), firstGroup);
    for (int i = firstGroup; i < n; i += 3) {
        out.append(QLatin1Char(' '));
        out.append(raw.constData() + i, 3);
    }
    return out;
}

QString formatCompactSize(quint64 bytes)
{
    QChar unit;
    if (bytes >= (quint64(100000) << 20)) {
        bytes >>= 30;
        unit = QLatin1Char('G');
    } else if (bytes >= (quint64(100000) << 10)) {
        bytes >>= 20;
        unit = QLatin1Char('M');
    } else if (bytes >= quint64(100000)) {
        bytes >>= 10;
        unit = QLatin1Char('K');
    }

    QString out = QString::number(bytes);
    if (!unit.isNull()) {
        out.append(QLatin1Char(' '));
        out.append(unit);
        out.append(QLatin1Char('B'));
    }
    return out;
}

QString formatHumanSize(quint64 bytes, int decimals)
{
    static constexpr const char *kUnits[] = { "B", "KiB", "MiB", "GiB", "TiB", "PiB" };
    if (bytes < 1024)
        return QStringLiteral("%1 B").arg(bytes);

    double val = static_cast<double>(bytes);
    int unitIdx = 0;
    while (val >= 1024.0 && unitIdx < 5) {
        val /= 1024.0;
        ++unitIdx;
    }
    return QStringLiteral("%1 %2")
        .arg(QString::number(val, 'f', qBound(0, decimals, 4)),
             QLatin1String(kUnits[unitIdx]));
}

QString formatNumber(quint64 value)
{
    return QString::number(value);
}

QString formatMessage(const QString &tmpl, const QString &arg0)
{
    QString out = tmpl;
    out.replace(QLatin1String("{0}"), arg0);
    return out;
}

QString formatMessage(const QString &tmpl, const QStringList &args)
{
    QString out = tmpl;
    for (int i = 0; i < args.size(); ++i)
        out.replace(QStringLiteral("{%1}").arg(i), args.at(i));
    return out;
}

QString formatDateTime(const QDateTime &dt,
                       TimestampPrecision precision,
                       bool showUtc,
                       int sub100Ns)
{
    if (!dt.isValid())
        return QString();
    const quint32 ticks = static_cast<quint32>(dt.time().msec()) * 10000U +
                          static_cast<quint32>(qBound(0, sub100Ns, 9999));
    return formatDateTimeWithSubNs(dt.toUTC(), ticks, 0, precision, showUtc);
}

QString formatWindowsFileTime(quint64 fileTime100ns,
                              TimestampPrecision precision,
                              bool showUtc,
                              int ns100Remainder)
{
    if (fileTime100ns == 0 && ns100Remainder == 0)
        return QString();

    const quint64 wholeSeconds = fileTime100ns / kTicksPerSecond;
    const quint32 subTicks = static_cast<quint32>(fileTime100ns % kTicksPerSecond);

    // Perform signed subtraction safely relative to 1970-01-01
    qint64 unixSec = 0;
    if (wholeSeconds >= kWindowsEpochUnixDeltaSeconds) {
        const quint64 delta = wholeSeconds - kWindowsEpochUnixDeltaSeconds;
        if (delta > static_cast<quint64>(std::numeric_limits<qint64>::max()))
            return QString();
        unixSec = static_cast<qint64>(delta);
    } else {
        unixSec = -static_cast<qint64>(kWindowsEpochUnixDeltaSeconds - wholeSeconds);
    }

    const qint64 msecs = unixSec * 1000LL + static_cast<qint64>(subTicks / 10000U);
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    const QDateTime utcDt = QDateTime::fromMSecsSinceEpoch(msecs, QTimeZone::utc());
#else
    const QDateTime utcDt = QDateTime::fromMSecsSinceEpoch(msecs, Qt::UTC);
#endif
    return formatDateTimeWithSubNs(utcDt, subTicks, ns100Remainder, precision, showUtc);
}

QString formatUnixTime(qint64 unixSeconds,
                       quint32 nanoseconds,
                       TimestampPrecision precision,
                       bool showUtc)
{
    const qint64 extraSec = static_cast<qint64>(nanoseconds / 1000000000U);
    const quint32 normNs = nanoseconds % 1000000000U;
    const qint64 msecs = (unixSeconds + extraSec) * 1000LL + static_cast<qint64>(normNs / 1000000U);
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    const QDateTime utcDt = QDateTime::fromMSecsSinceEpoch(msecs, QTimeZone::utc());
#else
    const QDateTime utcDt = QDateTime::fromMSecsSinceEpoch(msecs, Qt::UTC);
#endif
    const quint32 subTicks = normNs / 100U;
    const int rem1Ns = static_cast<int>(normNs % 100U);
    return formatDateTimeWithSubNs(utcDt, subTicks, rem1Ns, precision, showUtc);
}

QString formatDuration(quint64 totalSeconds)
{
    const quint64 hours = totalSeconds / 3600ULL;
    const quint32 rem = static_cast<quint32>(totalSeconds % 3600ULL);
    const quint32 minutes = rem / 60U;
    const quint32 seconds = rem % 60U;
    return QStringLiteral("%1:%2:%3")
        .arg(hours, 2, 10, QLatin1Char('0'))
        .arg(minutes, 2, 10, QLatin1Char('0'))
        .arg(seconds, 2, 10, QLatin1Char('0'));
}

QString formatDurationMs(quint64 elapsedMs)
{
    return formatDuration(elapsedMs / 1000ULL);
}

QString formatSpeed(quint64 bytesPerSecond)
{
    if (bytesPerSecond >= (quint64(10000) << 10))
        return QStringLiteral("%1 MB/s").arg(bytesPerSecond >> 20);
    if (bytesPerSecond >= quint64(10000))
        return QStringLiteral("%1 KB/s").arg(bytesPerSecond >> 10);
    return QStringLiteral("%1 B/s").arg(bytesPerSecond);
}

QString formatSpeed(quint64 bytesTransferred, quint64 elapsedMs)
{
    const quint64 safeMs = (elapsedMs == 0) ? 1ULL : elapsedMs;
    const quint64 bps = (bytesTransferred <= (std::numeric_limits<quint64>::max() / 1000ULL))
                            ? (bytesTransferred * 1000ULL) / safeMs
                            : (bytesTransferred / safeMs) * 1000ULL;
    return formatSpeed(bps);
}

QString formatRatio(quint64 packedSize, quint64 unpackedSize)
{
    if (unpackedSize == 0)
        return QString();
    const quint64 pct = (packedSize <= (std::numeric_limits<quint64>::max() / 100ULL))
                            ? (packedSize * 100ULL) / unpackedSize
                            : (packedSize / unpackedSize) * 100ULL;
    return QStringLiteral("%1%").arg(pct);
}

QString formatCrc32(quint32 crc)
{
    return QStringLiteral("%1").arg(crc, 8, 16, QLatin1Char('0')).toUpper();
}

QString formatHex(const QByteArray &data, bool uppercase)
{
    const QByteArray hex = data.toHex();
    const QString s = QString::fromLatin1(hex);
    return uppercase ? s.toUpper() : s;
}

QString formatPosixMode(quint32 mode)
{
    QString out;
    out.reserve(20);
    out.append(QLatin1Char(kPosixTypes[(mode >> 12) & 0xFu]));

    for (unsigned mask = 1u << 8; mask != 0;) {
        out.append(QLatin1Char((mode & mask) ? 'r' : '-'));
        mask >>= 1;
        out.append(QLatin1Char((mode & mask) ? 'w' : '-'));
        mask >>= 1;
        out.append(QLatin1Char((mode & mask) ? 'x' : '-'));
        mask >>= 1;
    }

    if (mode & 0x800u)
        out[3] = QLatin1Char((mode & (1u << 6)) ? 's' : 'S');
    if (mode & 0x400u)
        out[6] = QLatin1Char((mode & (1u << 3)) ? 's' : 'S');
    if (mode & 0x200u)
        out[9] = QLatin1Char((mode & (1u << 0)) ? 't' : 'T');

    const quint32 extra = mode & ~0xFFFFu;
    if (extra != 0) {
        out.append(QLatin1Char(' '));
        out.append(QStringLiteral("%1").arg(extra, 8, 16, QLatin1Char('0')).toUpper());
    }
    return out;
}

QString formatAttributes(quint32 winAttrib)
{
    const bool isPosix = (winAttrib & 0x8000u) != 0;
    quint32 posix = 0;
    quint32 wa = winAttrib;
    if (isPosix) {
        posix = wa >> 16;
        if ((wa & 0xF0000000u) != 0)
            wa &= 0x3FFFu;
    }

    QString out;
    for (int i = 0; i < kNumWinAttribFlags; ++i) {
        const quint32 flag = quint32(1) << i;
        if (wa & flag) {
            const char c = kWinAttribChars[i];
            if (c != '.') {
                wa &= ~flag;
                out.append(QLatin1Char(c));
            }
        }
    }

    if (wa != 0) {
        out.append(QLatin1Char(' '));
        out.append(QStringLiteral("%1").arg(wa, 8, 16, QLatin1Char('0')).toUpper());
    }

    if (isPosix) {
        out.append(QLatin1Char(' '));
        out.append(formatPosixMode(posix));
    }
    return out;
}

QString formatINode(quint64 inode)
{
    const quint32 high = static_cast<quint32>(inode >> 48);
    const quint64 low = inode & ((quint64(1) << 48) - 1ULL);
    return QStringLiteral("%1-%2").arg(high).arg(low);
}

QString sanitizeDisplayName(const QString &name)
{
    if (name.isEmpty())
        return QStringLiteral("_");

    QString out;
    out.reserve(name.size());
    int i = 0;
    while (i < name.size()) {
        const QChar c = name.at(i++);
        if (c == QChar(0x202E)) {
            out.append(QLatin1Char('_'));
            continue;
        }
        out.append(c);
        if (c == QLatin1Char(' ') && i < name.size() && name.at(i) == QLatin1Char(' ')) {
            int run = 1;
            while (i + run < name.size() && name.at(i + run) == QLatin1Char(' '))
                ++run;
            if (run >= 4) {
                out.append(QLatin1String("... "));
                i += run;
            }
        }
    }
    return out.isEmpty() ? QStringLiteral("_") : out;
}

} // namespace Z7Qt
