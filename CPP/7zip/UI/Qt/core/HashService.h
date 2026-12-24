#pragma once

#include "CoreTypes.h"

namespace SevenZip {
namespace Core {

class HashService
{
public:
    HashService() = default;
    ~HashService() = default;

    static HashService &instance();

    QStringList availableAlgorithms() const;

    HashSummary computeHashes(const QStringList &paths,
                              const QStringList &algorithms = {QStringLiteral("CRC32")},
                              const ProgressCallback &progressCb = {},
                              const CancelToken &cancel = {});

    HashResult computeDataHash(const QByteArray &data,
                               const QString &algorithm = QStringLiteral("CRC32"),
                               QString *errorMessage = nullptr);

    static QString formatHashReport(const HashSummary &summary);
};

} // namespace Core
} // namespace SevenZip
