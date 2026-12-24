#include "QtStringUtils.h"

#include <QDir>
#include <QFileInfo>

#include <cstring>

namespace Z7Qt {

QString fromWide(const wchar_t *str, int len)
{
    if (!str || len == 0)
        return QString();
    return QString::fromWCharArray(str, len);
}

QString fromStdWString(const std::wstring &str)
{
    return QString::fromStdWString(str);
}

std::wstring toStdWString(const QString &str)
{
    return str.toStdWString();
}

QString fromUtf8(const char *str, int len)
{
    if (!str || len == 0)
        return QString();
    return QString::fromUtf8(str, len);
}

QByteArray toUtf8(const QString &str)
{
    return str.toUtf8();
}

std::string toUtf8StdString(const QString &str)
{
    return str.toStdString();
}

QString fromLocal8Bit(const char *str, int len)
{
    if (!str || len == 0)
        return QString();
    return QString::fromLocal8Bit(str, len);
}

QByteArray toLocal8Bit(const QString &str)
{
    return str.toLocal8Bit();
}

bool isValidUtf8(const QByteArray &bytes)
{
    const unsigned char *p = reinterpret_cast<const unsigned char *>(bytes.constData());
    const int n = bytes.size();
    int i = 0;
    while (i < n) {
        const unsigned char b0 = p[i];
        if (b0 <= 0x7F) {
            ++i;
            continue;
        }
        quint32 cp = 0;
        int seqLen = 0;
        if ((b0 & 0xE0) == 0xC0) {
            if (b0 < 0xC2)
                return false; // overlong 2-byte sequence
            cp = b0 & 0x1F;
            seqLen = 2;
        } else if ((b0 & 0xF0) == 0xE0) {
            cp = b0 & 0x0F;
            seqLen = 3;
        } else if ((b0 & 0xF8) == 0xF0) {
            if (b0 > 0xF4)
                return false;
            cp = b0 & 0x07;
            seqLen = 4;
        } else {
            return false;
        }

        if (i + seqLen > n)
            return false;

        for (int k = 1; k < seqLen; ++k) {
            const unsigned char bk = p[i + k];
            if ((bk & 0xC0) != 0x80)
                return false;
            cp = (cp << 6) | (bk & 0x3F);
        }

        if (seqLen == 3 && (cp < 0x0800 || (cp >= 0xD800 && cp <= 0xDFFF)))
            return false;
        if (seqLen == 4 && (cp < 0x10000 || cp > 0x10FFFF))
            return false;

        i += seqLen;
    }
    return true;
}

QString normalizeArchivePath(const QString &path)
{
    if (path.isEmpty())
        return QString();

    QString p = path;
    p.replace(QLatin1Char('\\'), QLatin1Char('/'));

    QString out;
    out.reserve(p.size());
    bool prevSlash = true; // trims leading '/'
    for (const QChar ch : p) {
        if (ch == QLatin1Char('/')) {
            if (!prevSlash) {
                out.append(ch);
                prevSlash = true;
            }
        } else {
            out.append(ch);
            prevSlash = false;
        }
    }
    while (out.endsWith(QLatin1Char('/')))
        out.chop(1);
    return out;
}

bool isSafeRelativeArchivePath(const QString &path)
{
    if (path.isEmpty() || path.contains(QChar(u'\0')))
        return false;

    if (path.startsWith(QLatin1Char('/')) || path.startsWith(QLatin1Char('\\')))
        return false;

    // Reject Windows drive-letter paths (e.g. "C:foo" or "C:/foo")
    if (path.size() >= 2 && path.at(1) == QLatin1Char(':') && path.at(0).isLetter())
        return false;

    QString normalized = path;
    normalized.replace(QLatin1Char('\\'), QLatin1Char('/'));
    const QStringList parts = normalized.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    if (parts.isEmpty())
        return false;

    for (const QString &seg : parts) {
        if (seg == QLatin1String(".."))
            return false;
    }
    return true;
}

bool safeJoinUnderRoot(const QString &rootDir, const QString &relativeArchivePath, QString *resolvedOut)
{
    if (rootDir.isEmpty() || !isSafeRelativeArchivePath(relativeArchivePath))
        return false;

    QString rel = normalizeArchivePath(relativeArchivePath);
    const QStringList rawParts = rel.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    QStringList safeParts;
    safeParts.reserve(rawParts.size());
    for (const QString &part : rawParts) {
        if (part == QLatin1String("."))
            continue;
        if (part == QLatin1String(".."))
            return false;
        safeParts.append(part);
    }
    if (safeParts.isEmpty())
        return false;

    const QDir root(rootDir);
    const QString cleanRoot = QDir::cleanPath(root.absolutePath());
    const QString candidate = QDir::cleanPath(cleanRoot + QLatin1Char('/') + safeParts.join(QLatin1Char('/')));

    const QString prefix = cleanRoot.endsWith(QLatin1Char('/')) ? cleanRoot : (cleanRoot + QLatin1Char('/'));
    if (candidate != cleanRoot && !candidate.startsWith(prefix))
        return false;

    if (resolvedOut)
        *resolvedOut = candidate;
    return true;
}

void splitTwoStrings(const QString &src, QString &first, QString &second)
{
    first.clear();
    second.clear();
    bool quoteMode = false;
    for (int i = 0; i < src.size(); ++i) {
        const QChar c = src.at(i);
        if (c == QLatin1Char('"')) {
            quoteMode = !quoteMode;
        } else if (c == QLatin1Char(' ') && !quoteMode) {
            second = src.mid(i + 1);
            return;
        } else {
            first.append(c);
        }
    }
}

QStringList splitQuotedArgs(const QString &commandLine)
{
    QStringList args;
    QString current;
    bool inToken = false;
    QChar quoteChar;

    for (int i = 0; i < commandLine.size(); ++i) {
        const QChar c = commandLine.at(i);
        if (!quoteChar.isNull()) {
            if (c == quoteChar) {
                quoteChar = QChar();
            } else if (c == QLatin1Char('\\') && quoteChar == QLatin1Char('"') && i + 1 < commandLine.size()) {
                const QChar next = commandLine.at(i + 1);
                if (next == QLatin1Char('"') || next == QLatin1Char('\\')) {
                    current.append(next);
                    ++i;
                    continue;
                }
                current.append(c);
            } else {
                current.append(c);
            }
            inToken = true;
            continue;
        }

        if (c.isSpace()) {
            if (inToken) {
                args.append(current);
                current.clear();
                inToken = false;
            }
        } else if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
            quoteChar = c;
            inToken = true;
        } else if (c == QLatin1Char('\\') && i + 1 < commandLine.size()) {
            current.append(commandLine.at(++i));
            inToken = true;
        } else {
            current.append(c);
            inToken = true;
        }
    }

    if (inToken)
        args.append(current);
    return args;
}

bool matchesWildcardMask(const QString &mask, const QString &fileName, Qt::CaseSensitivity cs)
{
    int m = 0;
    int n = 0;
    int starIdx = -1;
    int matchIdx = 0;

    while (n < fileName.size()) {
        if (m < mask.size()) {
            const QChar mc = mask.at(m);
            const QChar nc = fileName.at(n);
            const bool charEq = (mc == QLatin1Char('?')) ||
                                (cs == Qt::CaseSensitive ? (mc == nc) : (mc.toCaseFolded() == nc.toCaseFolded()));
            if (charEq) {
                ++m;
                ++n;
                continue;
            }
            if (mc == QLatin1Char('*')) {
                starIdx = m++;
                matchIdx = n;
                continue;
            }
        }
        if (starIdx != -1) {
            m = starIdx + 1;
            n = ++matchIdx;
            continue;
        }
        return false;
    }

    while (m < mask.size() && mask.at(m) == QLatin1Char('*'))
        ++m;

    return m == mask.size();
}

void secureZero(QString &str)
{
    if (!str.isEmpty()) {
#if defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 25))
        explicit_bzero(str.data(), static_cast<size_t>(str.size()) * sizeof(QChar));
#else
        volatile quint16 *p = reinterpret_cast<volatile quint16 *>(str.data());
        const int len = str.size();
        for (int i = 0; i < len; ++i)
            p[i] = 0;
#endif
    }
    str.clear();
}

void secureZero(QByteArray &bytes)
{
    if (!bytes.isEmpty()) {
#if defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 25))
        explicit_bzero(bytes.data(), static_cast<size_t>(bytes.size()));
#else
        volatile char *p = bytes.data();
        const int len = bytes.size();
        for (int i = 0; i < len; ++i)
            p[i] = 0;
#endif
    }
    bytes.clear();
}

} // namespace Z7Qt
