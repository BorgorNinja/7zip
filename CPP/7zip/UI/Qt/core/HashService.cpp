#include "HashService.h"
#include "CoreInternal.h"

#include "../../../UI/Common/HashCalc.h"

#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>

namespace SevenZip {
namespace Core {

namespace {

QString digestToHexString(const Byte *data, UInt32 size)
{
    char buf[k_HashCalc_DigestSize_Max * 2 + 16];
    HashHexToString(buf, data, size);
    return QString::fromLatin1(buf);
}

QString formatDigestSum(const CHasherState &hs, unsigned groupIndex)
{
    char buf[k_HashCalc_DigestSize_Max * 2 + 32];
    hs.WriteToString(groupIndex, buf);
    return QString::fromLatin1(buf);
}

struct HashTargetItem
{
    QString fullPath;
    QString relPath;
    bool isDir = false;
    quint64 size = 0;
};

void collectHashTargets(const QStringList &paths,
                        QList<HashTargetItem> &items,
                        quint64 &totalBytes,
                        QStringList &errors,
                        const CancelToken &cancel)
{
    for (const QString &input : paths)
    {
        if (cancel.isCancelled())
            return;
        const QFileInfo fi(input);
        if (!fi.exists())
        {
            errors.append(QStringLiteral("Path does not exist: %1").arg(input));
            continue;
        }
        if (!fi.isDir())
        {
            HashTargetItem item;
            item.fullPath = fi.absoluteFilePath();
            item.relPath = fi.fileName();
            item.isDir = false;
            item.size = static_cast<quint64>(fi.size());
            items.append(item);
            totalBytes += item.size;
            continue;
        }

        const QString baseParent = fi.absolutePath();
        const QString rootName = fi.fileName();
        {
            HashTargetItem dirItem;
            dirItem.fullPath = fi.absoluteFilePath();
            dirItem.relPath = rootName;
            dirItem.isDir = true;
            items.append(dirItem);
        }

        QDirIterator it(fi.absoluteFilePath(),
                        QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System,
                        QDirIterator::Subdirectories);
        while (it.hasNext())
        {
            if (cancel.isCancelled())
                return;
            const QString p = it.next();
            const QFileInfo subFi(p);
            if (subFi.isSymLink())
                continue;
            HashTargetItem item;
            item.fullPath = subFi.absoluteFilePath();
            item.relPath = QDir(baseParent).relativeFilePath(p);
            item.isDir = subFi.isDir();
            item.size = item.isDir ? 0ULL : static_cast<quint64>(subFi.size());
            items.append(item);
            totalBytes += item.size;
        }
    }
}

} // namespace

HashService &HashService::instance()
{
    static HashService inst;
    return inst;
}

QStringList HashService::availableAlgorithms() const
{
    QString err;
    if (!Internal::ensureEngineInitialized(&err))
        return {};

    const CExternalCodecs *ext = Internal::sharedExternalCodecs();
    CRecordVector<CMethodId> ids;
    GetHashMethods(ext, ids);

    QStringList names;
    for (unsigned i = 0; i < ids.Size(); ++i)
    {
        CMyComPtr<IHasher> hasher;
        AString name;
        if (CreateHasher(ext, ids[i], name, hasher) == S_OK && hasher)
            names.append(Internal::astringToQString(name));
    }
    return names;
}

HashSummary HashService::computeHashes(const QStringList &paths,
                                       const QStringList &algorithms,
                                       const ProgressCallback &progressCb,
                                       const CancelToken &cancel)
{
    HashSummary summary;
    QString initErr;
    if (!Internal::ensureEngineInitialized(&initErr))
    {
        summary.numErrors = 1;
        summary.errors.append(initErr);
        return summary;
    }

    UStringVector methods;
    if (algorithms.isEmpty())
    {
        methods.Add(UString("CRC32"));
    }
    else
    {
        for (const QString &alg : algorithms)
        {
            const QString trimmed = alg.trimmed();
            if (!trimmed.isEmpty())
                methods.Add(Internal::qstringToUString(trimmed));
        }
    }

    const CExternalCodecs *ext = Internal::sharedExternalCodecs();
    CHashBundle hb;
    const HRESULT hr = hb.SetMethods(ext, methods);
    if (hr != S_OK)
    {
        summary.numErrors = 1;
        summary.errors.append(QStringLiteral("Unsupported hash algorithm: %1").arg(Internal::hresultToQString(hr)));
        return summary;
    }

    QList<HashTargetItem> items;
    quint64 totalBytes = 0;
    collectHashTargets(paths, items, totalBytes, summary.errors, cancel);
    summary.numErrors += static_cast<quint64>(summary.errors.size());

    QElapsedTimer timer;
    timer.start();
    quint64 completedBytes = 0;
    static constexpr qint64 kChunkSize = 1024 * 1024;
    QByteArray buf(kChunkSize, Qt::Uninitialized);

    auto emitProgress = [&](const QString &curFile, int doneCount, bool finished) -> bool {
        if (!progressCb)
            return !cancel.isCancelled();
        ProgressSnapshot snap;
        snap.totalBytes = totalBytes;
        snap.completedBytes = completedBytes;
        snap.totalFiles = static_cast<quint64>(items.size());
        snap.completedFiles = static_cast<quint64>(doneCount);
        snap.errorsCount = summary.numErrors;
        snap.currentFile = curFile;
        snap.currentOperation = QStringLiteral("Calculating checksum");
        snap.percent = totalBytes > 0 ? (static_cast<double>(completedBytes) * 100.0 / static_cast<double>(totalBytes)) : (finished ? 100.0 : 0.0);
        snap.elapsedMs = static_cast<quint64>(timer.elapsed());
        if (snap.elapsedMs > 0)
            snap.speedBytesPerSec = (completedBytes * 1000ULL) / snap.elapsedMs;
        snap.paused = cancel.isPaused();
        snap.finished = finished;
        if (!progressCb(snap))
        {
            const_cast<CancelToken &>(cancel).cancel();
            return false;
        }
        return !cancel.isCancelled();
    };

    for (int i = 0; i < items.size(); ++i)
    {
        cancel.waitIfPaused();
        if (cancel.isCancelled())
            break;

        const HashTargetItem &item = items.at(i);
        if (!emitProgress(item.fullPath, i, false))
            break;

        hb.InitForNewFile();
        FileHashReport report;
        report.filePath = item.relPath;
        report.isDir = item.isDir;
        report.fileSize = item.size;

        if (!item.isDir)
        {
            QFile f(item.fullPath);
            if (!f.open(QIODevice::ReadOnly))
            {
                ++summary.numErrors;
                summary.errors.append(QStringLiteral("%1: %2").arg(item.fullPath, f.errorString()));
                continue;
            }
            bool readErr = false;
            while (!f.atEnd())
            {
                cancel.waitIfPaused();
                if (cancel.isCancelled())
                {
                    readErr = true;
                    break;
                }
                const qint64 n = f.read(buf.data(), kChunkSize);
                if (n < 0)
                {
                    ++summary.numErrors;
                    summary.errors.append(QStringLiteral("%1: %2").arg(item.fullPath, f.errorString()));
                    readErr = true;
                    break;
                }
                if (n > 0)
                {
                    hb.Update(buf.constData(), static_cast<UInt32>(n));
                    completedBytes += static_cast<quint64>(n);
                    if (!emitProgress(item.fullPath, i, false))
                    {
                        readErr = true;
                        break;
                    }
                }
            }
            if (readErr)
                continue;
        }

        hb.Final(item.isDir, false, Internal::qstringToUString(item.relPath));

        for (unsigned hi = 0; hi < hb.Hashers.Size(); ++hi)
        {
            const CHasherState &hs = hb.Hashers[hi];
            HashResult hrItem;
            hrItem.algorithm = Internal::astringToQString(hs.Name);
            hrItem.rawDigest = QByteArray(reinterpret_cast<const char *>(hs.Digests[k_HashCalc_Index_Current]),
                                          static_cast<qsizetype>(hs.DigestSize));
            hrItem.hexDigest = digestToHexString(hs.Digests[k_HashCalc_Index_Current], hs.DigestSize);
            report.hashes.append(hrItem);
        }
        summary.files.append(report);
    }

    summary.numFiles = hb.NumFiles;
    summary.numDirs = hb.NumDirs;
    summary.totalBytes = hb.FilesSize;

    for (unsigned hi = 0; hi < hb.Hashers.Size(); ++hi)
    {
        const CHasherState &hs = hb.Hashers[hi];
        const QString algName = Internal::astringToQString(hs.Name);

        HashResult dataSum;
        dataSum.algorithm = algName;
        dataSum.hexDigest = formatDigestSum(hs, k_HashCalc_Index_DataSum);
        dataSum.rawDigest = QByteArray(reinterpret_cast<const char *>(hs.Digests[k_HashCalc_Index_DataSum]),
                                       static_cast<qsizetype>(hs.DigestSize));
        summary.dataSums.append(dataSum);

        HashResult namesSum;
        namesSum.algorithm = algName;
        namesSum.hexDigest = formatDigestSum(hs, k_HashCalc_Index_NamesSum);
        namesSum.rawDigest = QByteArray(reinterpret_cast<const char *>(hs.Digests[k_HashCalc_Index_NamesSum]),
                                        static_cast<qsizetype>(hs.DigestSize));
        summary.dataAndNamesSums.append(namesSum);
    }

    summary.formattedReport = formatHashReport(summary);
    emitProgress(QString(), items.size(), true);
    return summary;
}

HashResult HashService::computeDataHash(const QByteArray &data,
                                        const QString &algorithm,
                                        QString *errorMessage)
{
    HashResult res;
    QString err;
    if (!Internal::ensureEngineInitialized(&err))
    {
        if (errorMessage)
            *errorMessage = err;
        return res;
    }

    UStringVector methods;
    methods.Add(Internal::qstringToUString(algorithm.isEmpty() ? QStringLiteral("CRC32") : algorithm));

    const CExternalCodecs *ext = Internal::sharedExternalCodecs();
    CHashBundle hb;
    const HRESULT hr = hb.SetMethods(ext, methods);
    if (hr != S_OK || hb.Hashers.IsEmpty())
    {
        if (errorMessage)
            *errorMessage = QStringLiteral("Unsupported hash algorithm: %1").arg(algorithm);
        return res;
    }

    hb.InitForNewFile();
    if (!data.isEmpty())
        hb.Update(data.constData(), static_cast<UInt32>(data.size()));
    hb.Final(false, false, UString());

    const CHasherState &hs = hb.Hashers[0];
    res.algorithm = Internal::astringToQString(hs.Name);
    res.rawDigest = QByteArray(reinterpret_cast<const char *>(hs.Digests[k_HashCalc_Index_Current]),
                               static_cast<qsizetype>(hs.DigestSize));
    res.hexDigest = digestToHexString(hs.Digests[k_HashCalc_Index_Current], hs.DigestSize);
    return res;
}

QString HashService::formatHashReport(const HashSummary &summary)
{
    QStringList lines;
    for (const FileHashReport &fr : summary.files)
    {
        if (fr.isDir && fr.hashes.isEmpty())
            continue;
        for (const HashResult &hr : fr.hashes)
        {
            lines.append(QStringLiteral("%1  %2  (%3)")
                             .arg(hr.algorithm.leftJustified(10),
                                  hr.hexDigest,
                                  fr.filePath));
        }
    }
    if (!lines.isEmpty())
        lines.append(QString());

    lines.append(QStringLiteral("Files: %1, Folders: %2, Size: %3 bytes")
                     .arg(summary.numFiles)
                     .arg(summary.numDirs)
                     .arg(summary.totalBytes));
    for (int i = 0; i < summary.dataSums.size(); ++i)
    {
        const HashResult &ds = summary.dataSums.at(i);
        lines.append(QStringLiteral("%1 for data:              %2").arg(ds.algorithm, ds.hexDigest));
        if (i < summary.dataAndNamesSums.size())
        {
            const HashResult &ns = summary.dataAndNamesSums.at(i);
            lines.append(QStringLiteral("%1 for data and names:    %2").arg(ns.algorithm, ns.hexDigest));
        }
    }
    if (!summary.errors.isEmpty())
    {
        lines.append(QString());
        lines.append(QStringLiteral("Errors (%1):").arg(summary.numErrors));
        for (const QString &e : summary.errors)
            lines.append(e);
    }
    return lines.join(QLatin1Char('\n'));
}

} // namespace Core
} // namespace SevenZip
