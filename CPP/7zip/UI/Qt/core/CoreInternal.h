#pragma once

#include "CoreTypes.h"

#include "../../../../Common/Common.h"
#include "../../../../Common/MyString.h"
#include "../../../../Windows/PropVariant.h"

#include "../../../Common/CreateCoder.h"
#include "../../../UI/Common/LoadCodecs.h"

namespace SevenZip {
namespace Core {
namespace Internal {

QString ustringToQString(const UString &s);
UString qstringToUString(const QString &s);
QString astringToQString(const AString &s);
AString qstringToAString(const QString &s);
QString fstringToQString(const FString &s);
FString qstringToFString(const QString &s);

QDateTime fileTimeToQDateTime(const FILETIME &ft, quint16 reserved1 = 0, quint16 reserved2 = 0);
QString propIdToDisplayName(PROPID propId, const wchar_t *rawName = nullptr);
QString propVariantToDisplayString(const PROPVARIANT &prop, PROPID propId);
QString hresultToQString(HRESULT hr);
QString normalizeArchiveSubPath(const QString &path);
bool matchesWildcardMask(const QString &mask,
                         const QString &fileName,
                         Qt::CaseSensitivity cs = Qt::CaseSensitive);

void setModuleDirOverride(const QString &dirPath);

// Shared codecs accessors implemented in ArchiveService.cpp
bool ensureEngineInitialized(QString *errorMessage = nullptr);
CCodecs *sharedCodecs();
const CExternalCodecs *sharedExternalCodecs();

} // namespace Internal
} // namespace Core
} // namespace SevenZip
