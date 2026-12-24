#pragma once

#include "CoreTypes.h"

namespace SevenZip {
namespace Core {

struct BenchmarkOptions
{
    quint64 dictionarySize = 32ULL * 1024ULL * 1024ULL;
    quint32 numThreads = 0; // 0 = auto (hardware threads)
    quint32 numPasses = 1;  // 0 = continuous until cancelled
    QString method = QStringLiteral("LZMA");
    QString testFilePath;
    quint32 timeLimitMs = 0;
};

using BenchmarkProgressCallback = std::function<void(const BenchStats &)>;

class BenchmarkService
{
public:
    BenchmarkService() = default;
    ~BenchmarkService() = default;

    static BenchmarkService &instance();

    OperationResult runBenchmark(const BenchmarkOptions &options,
                                 BenchStats &finalStats,
                                 const BenchmarkProgressCallback &progressCb = {},
                                 const CancelToken &cancel = {});

    static quint64 estimateMemoryUsageBytes(quint32 numThreads,
                                            quint64 dictionarySize,
                                            int level = 5);
    static QString cpuName();
    static QString systemInfo();
    static quint32 hardwareThreadCount();
    static quint64 totalRamBytes();
};

} // namespace Core
} // namespace SevenZip
