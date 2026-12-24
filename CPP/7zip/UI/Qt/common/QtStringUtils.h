#ifndef Z7QT_QT_STRING_UTILS_H
#define Z7QT_QT_STRING_UTILS_H

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <Qt>

#include <string>

namespace Z7Qt {

/// Converts a null-terminated or length-bounded wide string (UTF-32 on Linux, UTF-16 on Windows) to QString.
QString fromWide(const wchar_t *str, int len = -1);

/// Converts std::wstring to QString.
QString fromStdWString(const std::wstring &str);

/// Converts QString to std::wstring.
std::wstring toStdWString(const QString &str);

/// Converts a UTF-8 C string to QString.
QString fromUtf8(const char *str, int len = -1);

/// Converts QString to a UTF-8 QByteArray.
QByteArray toUtf8(const QString &str);

/// Converts QString to a UTF-8 std::string.
std::string toUtf8StdString(const QString &str);

/// Converts a local 8-bit C string to QString.
QString fromLocal8Bit(const char *str, int len = -1);

/// Converts QString to local 8-bit QByteArray.
QByteArray toLocal8Bit(const QString &str);

/// Validates strict UTF-8 encoding (rejects invalid sequences, overlong encodings, surrogates, and > U+10FFFF).
bool isValidUtf8(const QByteArray &bytes);

/// Normalizes an archive-internal path: replaces '\' with '/', collapses duplicate '/',
/// and trims leading and trailing '/'. Does not resolve or strip ".." segments.
QString normalizeArchivePath(const QString &path);

/// Returns true if path is a safe relative archive entry path (non-empty, no NUL bytes,
/// not absolute, no Windows drive prefix, and no ".." path traversal segments).
bool isSafeRelativeArchivePath(const QString &path);

/// Safely joins relativeArchivePath under rootDir, returning true and storing the
/// canonical/cleaned destination path in resolvedOut when it does not escape rootDir.
bool safeJoinUnderRoot(const QString &rootDir, const QString &relativeArchivePath, QString *resolvedOut);

/// Splits src into two strings at the first unquoted space, stripping double quotes in the first part
/// (matching upstream CPP/7zip/UI/FileManager/StringUtils.cpp SplitStringToTwoStrings).
void splitTwoStrings(const QString &src, QString &first, QString &second);

/// Splits a command line into arguments respecting single/double quotes and backslash escapes.
QStringList splitQuotedArgs(const QString &commandLine);

/// Matches fileName against a 7-Zip wildcard mask supporting '*' and '?'
/// (matching upstream Common/Wildcard.cpp EnhancedMaskTest semantics).
bool matchesWildcardMask(const QString &mask,
                         const QString &fileName,
                         Qt::CaseSensitivity cs = Qt::CaseSensitive);

/// Securely overwrites sensitive string contents in memory before clearing.
void secureZero(QString &str);

/// Securely overwrites sensitive byte array contents in memory before clearing.
void secureZero(QByteArray &bytes);

#ifdef ZIP7_INC_COMMON_MY_STRING_H
/// Converts 7-Zip UString to QString.
inline QString toQString(const UString &str)
{
    return fromWide(str.Ptr(), static_cast<int>(str.Len()));
}

/// Converts 7-Zip AString (UTF-8 / system encoding) to QString.
inline QString toQString(const AString &str)
{
    return fromUtf8(str.Ptr(), static_cast<int>(str.Len()));
}

/// Converts QString to 7-Zip UString.
inline UString toUString(const QString &str)
{
    const std::wstring w = toStdWString(str);
    UString out;
    out.SetFrom(w.c_str(), static_cast<unsigned>(w.size()));
    return out;
}

/// Converts QString to UTF-8 7-Zip AString.
inline AString toAString(const QString &str)
{
    const QByteArray utf8 = str.toUtf8();
    AString out;
    out.SetFrom(utf8.constData(), static_cast<unsigned>(utf8.size()));
    return out;
}
#endif // ZIP7_INC_COMMON_MY_STRING_H

} // namespace Z7Qt

#endif // Z7QT_QT_STRING_UTILS_H
