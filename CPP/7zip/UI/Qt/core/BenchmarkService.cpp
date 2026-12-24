#include "BenchmarkService.h"
#include "CoreInternal.h"

#include "../../../../Windows/System.h"
#include "../../../../Windows/SystemInfo.h"
#include "../../../UI/Common/Bench.h"

#include <QMutex>
#include <QMutexLocker>

namespace SevenZip {
namespace Core {

namespace {

class QtBenchCallback final :
    public IBenchCallback,
    public IBenchFreqCallback,
    public IBenchPrintCallback
{
public:
    QtBenchCallback(quint64 dictSize,
                    quint32 numThreads,
                    quint32 totalPasses,
                    const BenchmarkProgressCallback &progressCb,
                    const CancelToken &cancel)
        : m_dictSize(dictSize)
        , m_numThreads(numThreads)
        , m_totalPasses(totalPasses)
        , m_progressCb(progressCb)
        , m_cancel(cancel)
    {
        m_stats.dictionarySize = dictSize;
        m_stats.numThreads = numThreads;
        m_stats.totalPasses = totalPasses;
        m_stats.cpuName = BenchmarkService::cpuName();
        m_stats.sysInfo = BenchmarkService::systemInfo();
        m_stats.memoryUsageBytes = BenchmarkService::estimateMemoryUsageBytes(numThreads, dictSize, 5);
    }

    HRESULT SetEncodeResult(const CBenchInfo &info, bool final) override
    {
        m_cancel.waitIfPaused();
        if (m_cancel.isCancelled())
            return E_ABORT;

        QMutexLocker locker(&m_mutex);
        const double speedKB = static_cast<double>(info.GetUnpackSizeSpeed()) / 1024.0;
        const double usage = static_cast<double>(Benchmark_GetUsage_Percents(info.GetUsage()));
        const UInt64 ratingRaw = info.GetRating_LzmaEnc(m_dictSize);
        const UInt64 rpuRaw = info.GetRatingPerUsage(ratingRaw);
        const double ratingMips = static_cast<double>(ratingRaw) / 1000000.0;
        const double rpuMips = static_cast<double>(rpuRaw) / 1000000.0;

        if (final)
        {
            m_encSumSpeed += speedKB;
            m_encSumUsage += usage;
            m_encSumRpu += rpuMips;
            m_encSumRating += ratingMips;
            ++m_encPasses;
            m_stats.compSpeedKBps = m_encSumSpeed / m_encPasses;
            m_stats.compCpuUsagePercent = m_encSumUsage / m_encPasses;
            m_stats.compRpuMips = m_encSumRpu / m_encPasses;
            m_stats.compRatingMips = m_encSumRating / m_encPasses;
        }
        else if (m_encPasses == 0)
        {
            m_stats.compSpeedKBps = speedKB;
            m_stats.compCpuUsagePercent = usage;
            m_stats.compRpuMips = rpuMips;
            m_stats.compRatingMips = ratingMips;
        }
        updateTotalsLocked();
        const BenchStats copy = m_stats;
        locker.unlock();

        if (m_progressCb)
            m_progressCb(copy);
        return S_OK;
    }

    HRESULT SetDecodeResult(const CBenchInfo &info, bool final) override
    {
        m_cancel.waitIfPaused();
        if (m_cancel.isCancelled())
            return E_ABORT;

        QMutexLocker locker(&m_mutex);
        const double speedKB = static_cast<double>(info.GetUnpackSizeSpeed()) / 1024.0;
        const double usage = static_cast<double>(Benchmark_GetUsage_Percents(info.GetUsage()));
        const UInt64 ratingRaw = info.GetRating_LzmaDec();
        const UInt64 rpuRaw = info.GetRatingPerUsage(ratingRaw);
        const double ratingMips = static_cast<double>(ratingRaw) / 1000000.0;
        const double rpuMips = static_cast<double>(rpuRaw) / 1000000.0;

        if (final)
        {
            m_decSumSpeed += speedKB;
            m_decSumUsage += usage;
            m_decSumRpu += rpuMips;
            m_decSumRating += ratingMips;
            ++m_decPasses;
            m_stats.decompSpeedKBps = m_decSumSpeed / m_decPasses;
            m_stats.decompCpuUsagePercent = m_decSumUsage / m_decPasses;
            m_stats.decompRpuMips = m_decSumRpu / m_decPasses;
            m_stats.decompRatingMips = m_decSumRating / m_decPasses;
            m_stats.passesCompleted = m_decPasses;
        }
        else if (m_decPasses == 0)
        {
            m_stats.decompSpeedKBps = speedKB;
            m_stats.decompCpuUsagePercent = usage;
            m_stats.decompRpuMips = rpuMips;
            m_stats.decompRatingMips = ratingMips;
        }
        updateTotalsLocked();
        const BenchStats copy = m_stats;
        locker.unlock();

        if (m_progressCb)
            m_progressCb(copy);
        return S_OK;
    }

    HRESULT AddCpuFreq(unsigned numThreads, UInt64 freq, UInt64 usage) override
    {
        Q_UNUSED(usage);
        if (m_cancel.isCancelled())
            return E_ABORT;
        QMutexLocker locker(&m_mutex);
        if (numThreads == m_numThreads || m_stats.cpuFreqMHz == 0)
            m_stats.cpuFreqMHz = freq / 1000000ULL;
        return S_OK;
    }

    HRESULT FreqsFinished(unsigned numThreads) override
    {
        Q_UNUSED(numThreads);
        return S_OK;
    }

    void Print(const char *s) override
    {
        QMutexLocker locker(&m_mutex);
        m_stats.logText += QString::fromUtf8(s);
    }

    void NewLine() override
    {
        QMutexLocker locker(&m_mutex);
        m_stats.logText += QLatin1Char('\n');
        const BenchStats copy = m_stats;
        locker.unlock();
        if (m_progressCb)
            m_progressCb(copy);
    }

    HRESULT CheckBreak() override
    {
        m_cancel.waitIfPaused();
        return m_cancel.isCancelled() ? E_ABORT : S_OK;
    }

    BenchStats finalStats(bool finished)
    {
        QMutexLocker locker(&m_mutex);
        m_stats.finished = finished;
        return m_stats;
    }

private:
    void updateTotalsLocked()
    {
        int sides = 0;
        double ratingSum = 0.0;
        double rpuSum = 0.0;
        double usageSum = 0.0;
        if (m_stats.compRatingMips > 0.0)
        {
            ratingSum += m_stats.compRatingMips;
            rpuSum += m_stats.compRpuMips;
            usageSum += m_stats.compCpuUsagePercent;
            ++sides;
        }
        if (m_stats.decompRatingMips > 0.0)
        {
            ratingSum += m_stats.decompRatingMips;
            rpuSum += m_stats.decompRpuMips;
            usageSum += m_stats.decompCpuUsagePercent;
            ++sides;
        }
        if (sides > 0)
        {
            m_stats.totalRatingMips = ratingSum / sides;
            m_stats.totalRpuMips = rpuSum / sides;
            m_stats.totalCpuUsagePercent = usageSum / sides;
        }
    }

    QMutex m_mutex;
    quint64 m_dictSize;
    quint32 m_numThreads;
    quint32 m_totalPasses;
    BenchmarkProgressCallback m_progressCb;
    CancelToken m_cancel;
    BenchStats m_stats;
    quint32 m_encPasses = 0;
    quint32 m_decPasses = 0;
    double m_encSumSpeed = 0.0;
    double m_encSumUsage = 0.0;
    double m_encSumRpu = 0.0;
    double m_encSumRating = 0.0;
    double m_decSumSpeed = 0.0;
    double m_decSumUsage = 0.0;
    double m_decSumRpu = 0.0;
    double m_decSumRating = 0.0;
};

} // namespace

BenchmarkService &BenchmarkService::instance()
{
    static BenchmarkService inst;
    return inst;
}

OperationResult BenchmarkService::runBenchmark(const BenchmarkOptions &options,
                                             BenchStats &finalStats,
                                             const BenchmarkProgressCallback &progressCb,
                                             const CancelToken &cancel)
{
    OperationResult res;
    QString err;
    if (!Internal::ensureEngineInitialized(&err))
    {
        res.ok = false;
        res.exitCode = 1;
        res.errorMessage = err;
        return res;
    }

    const quint32 hwThreads = hardwareThreadCount();
    const quint32 numThreads = options.numThreads > 0 ? options.numThreads : hwThreads;
    const quint64 dictSize = options.dictionarySize > 0 ? options.dictionarySize : (32ULL * 1024ULL * 1024ULL);

    CObjectVector<CProperty> props;
    {
        CProperty p;
        p.Name = UString("mt");
        p.Value = Internal::qstringToUString(QString::number(numThreads));
        props.Add(p);
    }
    {
        CProperty p;
        p.Name = UString("d");
        p.Value = Internal::qstringToUString(QStringLiteral("%1b").arg(dictSize));
        props.Add(p);
    }
    if (!options.method.isEmpty() && options.method != QStringLiteral("*"))
    {
        CProperty p;
        p.Name = UString("m");
        p.Value = Internal::qstringToUString(options.method);
        props.Add(p);
    }
    else if (options.method == QStringLiteral("*"))
    {
        CProperty p;
        p.Name = UString("m");
        p.Value = UString("*");
        props.Add(p);
    }
    if (!options.testFilePath.isEmpty())
    {
        CProperty p;
        p.Name = UString("file");
        p.Value = Internal::qstringToUString(options.testFilePath);
        props.Add(p);
    }
    if (options.timeLimitMs > 0)
    {
        CProperty p;
        p.Name = UString("timems");
        p.Value = Internal::qstringToUString(QString::number(options.timeLimitMs));
        props.Add(p);
    }

    const CExternalCodecs *ext = Internal::sharedExternalCodecs();
    QtBenchCallback cb(dictSize, numThreads, options.numPasses, progressCb, cancel);

    if (options.method == QStringLiteral("*"))
    {
        const HRESULT hr = Bench(ext, &cb, nullptr, props, options.numPasses > 0 ? options.numPasses : 1, false, &cb);
        finalStats = cb.finalStats(true);
        if (hr == E_ABORT)
        {
            res.ok = false;
            res.cancelled = true;
            res.exitCode = 255;
        }
        else if (hr != S_OK)
        {
            res.ok = false;
            res.exitCode = 1;
            res.errorMessage = Internal::hresultToQString(hr);
        }
        if (progressCb)
            progressCb(finalStats);
        return res;
    }

    const quint32 targetPasses = options.numPasses; // 0 = continuous
    quint32 pass = 0;
    HRESULT lastHr = S_OK;
    while (!cancel.isCancelled() && (targetPasses == 0 || pass < targetPasses))
    {
        // Only run frequency calibration on first pass to save time on multi-pass benchmarks
        lastHr = Bench(ext, nullptr, &cb, props, 1, false, pass == 0 ? &cb : nullptr);
        if (lastHr != S_OK)
            break;
        ++pass;
    }

    finalStats = cb.finalStats(true);
    if (lastHr == E_ABORT || cancel.isCancelled())
    {
        res.ok = false;
        res.cancelled = true;
        res.exitCode = 255;
    }
    else if (lastHr != S_OK)
    {
        res.ok = false;
        res.exitCode = 1;
        res.errorMessage = Internal::hresultToQString(lastHr);
    }
    if (progressCb)
        progressCb(finalStats);
    return res;
}

quint64 BenchmarkService::estimateMemoryUsageBytes(quint32 numThreads,
                                                   quint64 dictionarySize,
                                                   int level)
{
    const quint32 threads = numThreads > 0 ? numThreads : hardwareThreadCount();
    return static_cast<quint64>(GetBenchMemoryUsage(threads, level, dictionarySize, false));
}

QString BenchmarkService::cpuName()
{
    AString s, registers;
    GetCpuName_MultiLine(s, registers);
    const QString cpu = Internal::astringToQString(s).trimmed();
    const int nl = cpu.indexOf(QLatin1Char('\n'));
    return nl >= 0 ? cpu.left(nl).trimmed() : cpu;
}

QString BenchmarkService::systemInfo()
{
    AString s;
    GetSystemInfoText(s);
    return Internal::astringToQString(s).trimmed();
}

quint32 BenchmarkService::hardwareThreadCount()
{
    const UInt32 n = NWindows::NSystem::GetNumberOfProcessors();
    return n > 0 ? static_cast<quint32>(n) : 1U;
}

quint64 BenchmarkService::totalRamBytes()
{
    size_t ram = 0;
    if (NWindows::NSystem::GetRamSize(ram))
        return static_cast<quint64>(ram);
    return 0ULL;
}

} // namespace Core
} // namespace SevenZip
