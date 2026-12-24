#include "FileSystemService.h"
#include "CoreInternal.h"

#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QMimeDatabase>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QStorageInfo>

#include <cerrno>
#include <cstring>
#include <grp.h>
#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utime.h>

namespace SevenZip {
namespace Core {

namespace {

QString formatPosixMode(mode_t m)
{
    QString s(10, QLatin1Char('-'));
    if (S_ISDIR(m)) s[0] = QLatin1Char('d');
    else if (S_ISLNK(m)) s[0] = QLatin1Char('l');
    else if (S_ISCHR(m)) s[0] = QLatin1Char('c');
    else if (S_ISBLK(m)) s[0] = QLatin1Char('b');
    else if (S_ISFIFO(m)) s[0] = QLatin1Char('p');
    else if (S_ISSOCK(m)) s[0] = QLatin1Char('s');

    if (m & S_IRUSR) s[1] = QLatin1Char('r');
    if (m & S_IWUSR) s[2] = QLatin1Char('w');
    if (m & S_IXUSR) s[3] = (m & S_ISUID) ? QLatin1Char('s') : QLatin1Char('x');
    else if (m & S_ISUID) s[3] = QLatin1Char('S');

    if (m & S_IRGRP) s[4] = QLatin1Char('r');
    if (m & S_IWGRP) s[5] = QLatin1Char('w');
    if (m & S_IXGRP) s[6] = (m & S_ISGID) ? QLatin1Char('s') : QLatin1Char('x');
    else if (m & S_ISGID) s[6] = QLatin1Char('S');

    if (m & S_IROTH) s[7] = QLatin1Char('r');
    if (m & S_IWOTH) s[8] = QLatin1Char('w');
    if (m & S_IXOTH) s[9] = (m & S_ISVTX) ? QLatin1Char('t') : QLatin1Char('x');
    else if (m & S_ISVTX) s[9] = QLatin1Char('T');
    return s;
}

bool isPseudoFileSystem(const QString &fsType, const QString &mountPath)
{
    static const QSet<QString> kIgnoredFs = {
        QStringLiteral("proc"), QStringLiteral("sysfs"), QStringLiteral("devtmpfs"),
        QStringLiteral("devpts"), QStringLiteral("cgroup"), QStringLiteral("cgroup2"),
        QStringLiteral("pstore"), QStringLiteral("bpf"), QStringLiteral("tracefs"),
        QStringLiteral("securityfs"), QStringLiteral("debugfs"), QStringLiteral("hugetlbfs"),
        QStringLiteral("mqueue"), QStringLiteral("configfs"), QStringLiteral("fusectl"),
        QStringLiteral("autofs"), QStringLiteral("nsfs"), QStringLiteral("ramfs"),
        QStringLiteral("efivarfs"), QStringLiteral("binfmt_misc"), QStringLiteral("rpc_pipefs")
    };
    if (kIgnoredFs.contains(fsType.toLower()))
        return true;
    if (mountPath.startsWith(QStringLiteral("/sys")) ||
        mountPath.startsWith(QStringLiteral("/proc")) ||
        mountPath == QStringLiteral("/dev") ||
        mountPath.startsWith(QStringLiteral("/dev/")))
        return true;
    return false;
}

bool fillEntryFromPath(const QString &fullPath,
                       const QString &baseDir,
                       LocalFileEntry &out,
                       bool fullMimeDetect,
                       QString *errorMessage)
{
    const QByteArray nativePath = QFile::encodeName(fullPath);
    struct stat st{};
    if (::lstat(nativePath.constData(), &st) != 0)
    {
        if (errorMessage)
            *errorMessage = QString::fromLocal8Bit(std::strerror(errno));
        return false;
    }

    QFileInfo fi(fullPath);
    out = LocalFileEntry{};
    out.fullPath = fullPath;
    out.name = fi.fileName();
    if (out.name.isEmpty() && fullPath == QStringLiteral("/"))
        out.name = QStringLiteral("/");
    if (!baseDir.isEmpty())
        out.relativePath = QDir(baseDir).relativeFilePath(fullPath);
    else
        out.relativePath = out.name;

    out.isSymLink = S_ISLNK(st.st_mode);
    out.isDir = out.isSymLink ? fi.isDir() : S_ISDIR(st.st_mode);
    out.isHidden = out.name.startsWith(QLatin1Char('.')) &&
                   out.name != QStringLiteral(".") &&
                   out.name != QStringLiteral("..");
    out.posixMode = static_cast<quint32>(st.st_mode);
    out.permissionsString = formatPosixMode(st.st_mode);
    out.isExecutable = !out.isDir && ((st.st_mode & (S_IXUSR | S_IXGRP | S_IXOTH)) != 0);
    out.isReadable = (::access(nativePath.constData(), R_OK) == 0);
    out.isWritable = (::access(nativePath.constData(), W_OK) == 0);

    if (out.isSymLink)
    {
        char linkBuf[4096];
        const ssize_t len = ::readlink(nativePath.constData(), linkBuf, sizeof(linkBuf) - 1);
        if (len >= 0)
        {
            linkBuf[len] = '\0';
            out.symLinkTarget = QFile::decodeName(linkBuf);
        }
    }

    out.size = out.isDir ? 0ULL : static_cast<quint64>(st.st_size);
    out.allocatedSize = static_cast<quint64>(st.st_blocks) * 512ULL;
    out.extension = out.isDir ? QString() : fi.suffix();

#if defined(_GNU_SOURCE) || defined(__USE_XOPEN2K8) || (defined(_POSIX_C_SOURCE) && _POSIX_C_SOURCE >= 200809L)
    out.mTime = QDateTime::fromMSecsSinceEpoch(
        static_cast<qint64>(st.st_mtim.tv_sec) * 1000LL + st.st_mtim.tv_nsec / 1000000LL);
    out.cTime = QDateTime::fromMSecsSinceEpoch(
        static_cast<qint64>(st.st_ctim.tv_sec) * 1000LL + st.st_ctim.tv_nsec / 1000000LL);
    out.aTime = QDateTime::fromMSecsSinceEpoch(
        static_cast<qint64>(st.st_atim.tv_sec) * 1000LL + st.st_atim.tv_nsec / 1000000LL);
#else
    out.mTime = QDateTime::fromSecsSinceEpoch(static_cast<qint64>(st.st_mtime));
    out.cTime = QDateTime::fromSecsSinceEpoch(static_cast<qint64>(st.st_ctime));
    out.aTime = QDateTime::fromSecsSinceEpoch(static_cast<qint64>(st.st_atime));
#endif

    out.ownerId = static_cast<quint32>(st.st_uid);
    out.groupId = static_cast<quint32>(st.st_gid);
    if (const struct passwd *pw = ::getpwuid(st.st_uid))
        out.ownerName = QString::fromLocal8Bit(pw->pw_name);
    else
        out.ownerName = QString::number(out.ownerId);

    if (const struct group *gr = ::getgrgid(st.st_gid))
        out.groupName = QString::fromLocal8Bit(gr->gr_name);
    else
        out.groupName = QString::number(out.groupId);

    out.inode = static_cast<quint64>(st.st_ino);
    out.numLinks = static_cast<quint64>(st.st_nlink);

    static QMimeDatabase mimeDb;
    if (out.isDir)
    {
        out.mimeType = QStringLiteral("inode/directory");
    }
    else if (fullMimeDetect)
    {
        out.mimeType = mimeDb.mimeTypeForFile(fullPath).name();
    }
    else
    {
        out.mimeType = mimeDb.mimeTypeForFile(fullPath, QMimeDatabase::MatchExtension).name();
    }
    return true;
}

QString generateUniqueAutoRenamePath(const QString &path)
{
    const QFileInfo fi(path);
    const QString dir = fi.absolutePath();
    const QString base = fi.completeBaseName();
    const QString ext = fi.suffix();
    for (int idx = 1; idx < 100000; ++idx)
    {
        const QString candidateName = ext.isEmpty()
            ? QStringLiteral("%1_%2").arg(base).arg(idx)
            : QStringLiteral("%1_%2.%3").arg(base).arg(idx).arg(ext);
        const QString candidate = QDir(dir).filePath(candidateName);
        if (!QFileInfo::exists(candidate) && !QFileInfo(candidate).isSymLink())
            return candidate;
    }
    return path;
}

bool removePathSafely(const QString &path, QString *errorMessage)
{
    const QByteArray native = QFile::encodeName(path);
    struct stat st{};
    if (::lstat(native.constData(), &st) != 0)
    {
        if (errorMessage)
            *errorMessage = QString::fromLocal8Bit(std::strerror(errno));
        return false;
    }
    if (S_ISLNK(st.st_mode) || !S_ISDIR(st.st_mode))
    {
        if (::unlink(native.constData()) != 0)
        {
            if (errorMessage)
                *errorMessage = QString::fromLocal8Bit(std::strerror(errno));
            return false;
        }
        return true;
    }

    QDir dir(path);
    const QFileInfoList entries = dir.entryInfoList(
        QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
    for (const QFileInfo &entry : entries)
    {
        if (!removePathSafely(entry.filePath(), errorMessage))
            return false;
    }
    if (::rmdir(native.constData()) != 0)
    {
        if (errorMessage)
            *errorMessage = QString::fromLocal8Bit(std::strerror(errno));
        return false;
    }
    return true;
}

struct CopyItemTask
{
    QString srcPath;
    QString relPath;
    bool isDir = false;
    bool isSymLink = false;
    quint64 size = 0;
};

void collectCopyTasks(const QString &srcPath,
                      const QString &relBase,
                      QList<CopyItemTask> &tasks,
                      quint64 &totalBytes,
                      const CancelToken &cancel)
{
    if (cancel.isCancelled())
        return;
    const QByteArray native = QFile::encodeName(srcPath);
    struct stat st{};
    if (::lstat(native.constData(), &st) != 0)
        return;

    CopyItemTask t;
    t.srcPath = srcPath;
    t.relPath = relBase;
    t.isSymLink = S_ISLNK(st.st_mode);
    t.isDir = !t.isSymLink && S_ISDIR(st.st_mode);
    t.size = (t.isDir || t.isSymLink) ? 0ULL : static_cast<quint64>(st.st_size);
    tasks.append(t);
    totalBytes += t.size;

    if (t.isDir)
    {
        QDir dir(srcPath);
        const QFileInfoList entries = dir.entryInfoList(
            QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        for (const QFileInfo &fi : entries)
        {
            if (cancel.isCancelled())
                return;
            collectCopyTasks(fi.filePath(), relBase + QLatin1Char('/') + fi.fileName(),
                             tasks, totalBytes, cancel);
        }
    }
}

OperationResult copyOrMoveImpl(const QStringList &sourcePaths,
                               const QString &destDir,
                               bool moveMode,
                               OverwriteMode initialOverwriteMode,
                               const ProgressCallback &progressCb,
                               const OverwriteCallback &overwriteCb,
                               const CancelToken &cancel)
{
    OperationResult result;
    QDir destQDir(destDir);
    if (!destQDir.exists() && !QDir().mkpath(destDir))
    {
        result.ok = false;
        result.exitCode = 2;
        result.errorMessage = QStringLiteral("Cannot create destination directory: %1").arg(destDir);
        return result;
    }

    QList<CopyItemTask> tasks;
    quint64 totalBytes = 0;
    for (const QString &src : sourcePaths)
    {
        if (cancel.isCancelled())
        {
            result.ok = false;
            result.cancelled = true;
            return result;
        }
        const QFileInfo srcFi(src);
        const QString cleanSrc = QDir::cleanPath(src);
        const QString targetRoot = QDir::cleanPath(destQDir.filePath(srcFi.fileName()));
        if (cleanSrc == targetRoot)
        {
            result.warnings.append(QStringLiteral("Source and destination are identical: %1").arg(src));
            continue;
        }
        if (srcFi.isDir() && !srcFi.isSymLink())
        {
            const QString absSrc = QDir(cleanSrc).absolutePath();
            const QString absDst = QDir(destDir).absolutePath();
            if (absDst == absSrc || absDst.startsWith(absSrc + QLatin1Char('/')))
            {
                result.ok = false;
                result.exitCode = 2;
                result.errorMessage = QStringLiteral("Cannot copy/move a folder into itself: %1").arg(src);
                return result;
            }
        }
        collectCopyTasks(cleanSrc, srcFi.fileName(), tasks, totalBytes, cancel);
    }

    QElapsedTimer timer;
    timer.start();
    quint64 completedBytes = 0;
    quint64 completedFiles = 0;
    OverwriteMode effectiveOverwrite = initialOverwriteMode;
    QStringList dirsToRemoveAfterMove;

    auto emitProgress = [&](const QString &curFile, bool finished) -> bool {
        if (!progressCb)
            return !cancel.isCancelled();
        ProgressSnapshot snap;
        snap.totalBytes = totalBytes;
        snap.completedBytes = completedBytes;
        snap.unpackedBytes = completedBytes;
        snap.packedBytes = completedBytes;
        snap.totalFiles = static_cast<quint64>(tasks.size());
        snap.completedFiles = completedFiles;
        snap.errorsCount = static_cast<quint64>(result.failedFiles.size());
        snap.currentFile = curFile;
        snap.currentOperation = moveMode ? QStringLiteral("Moving") : QStringLiteral("Copying");
        snap.percent = totalBytes > 0 ? (static_cast<double>(completedBytes) * 100.0 / static_cast<double>(totalBytes)) : (finished ? 100.0 : 0.0);
        snap.elapsedMs = static_cast<quint64>(timer.elapsed());
        if (snap.elapsedMs > 0)
            snap.speedBytesPerSec = (completedBytes * 1000ULL) / snap.elapsedMs;
        if (snap.speedBytesPerSec > 0 && totalBytes > completedBytes)
            snap.etaMs = ((totalBytes - completedBytes) * 1000ULL) / snap.speedBytesPerSec;
        snap.paused = cancel.isPaused();
        snap.finished = finished;
        if (!progressCb(snap))
        {
            const_cast<CancelToken &>(cancel).cancel();
            return false;
        }
        return !cancel.isCancelled();
    };

    // Fast path for same-filesystem move of top-level items when destination doesn't exist
    if (moveMode)
    {
        bool allMovedFast = true;
        QStringList remainingSources;
        for (const QString &src : sourcePaths)
        {
            const QString cleanSrc = QDir::cleanPath(src);
            const QFileInfo srcFi(cleanSrc);
            QString target = destQDir.filePath(srcFi.fileName());
            if (QDir::cleanPath(cleanSrc) == QDir::cleanPath(target))
                continue;
            if (!QFileInfo::exists(target) && !QFileInfo(target).isSymLink())
            {
                const QByteArray sNat = QFile::encodeName(cleanSrc);
                const QByteArray dNat = QFile::encodeName(target);
                if (::rename(sNat.constData(), dNat.constData()) == 0)
                {
                    ++result.processedFiles;
                    continue;
                }
            }
            allMovedFast = false;
            remainingSources.append(src);
        }
        if (allMovedFast)
        {
            completedBytes = totalBytes;
            completedFiles = static_cast<quint64>(tasks.size());
            result.processedBytes = totalBytes;
            emitProgress(QString(), true);
            return result;
        }
        if (remainingSources.size() < sourcePaths.size())
        {
            tasks.clear();
            totalBytes = 0;
            for (const QString &src : remainingSources)
                collectCopyTasks(QDir::cleanPath(src), QFileInfo(src).fileName(), tasks, totalBytes, cancel);
        }
    }

    static constexpr qint64 kChunkSize = 256 * 1024;
    QByteArray buffer(kChunkSize, Qt::Uninitialized);

    for (const CopyItemTask &task : tasks)
    {
        cancel.waitIfPaused();
        if (cancel.isCancelled())
        {
            result.ok = false;
            result.cancelled = true;
            return result;
        }

        QString destPath = destQDir.filePath(task.relPath);
        if (!emitProgress(task.srcPath, false))
        {
            result.ok = false;
            result.cancelled = true;
            return result;
        }

        if (task.isDir)
        {
            if (!QDir().mkpath(destPath))
            {
                result.failedFiles.append(task.srcPath);
                result.ok = false;
                result.errorMessage = QStringLiteral("Failed to create directory: %1").arg(destPath);
            }
            else if (moveMode)
            {
                dirsToRemoveAfterMove.prepend(task.srcPath);
            }
            ++completedFiles;
            continue;
        }

        const QFileInfo destParent(destPath);
        if (!destParent.dir().exists())
            QDir().mkpath(destParent.absolutePath());

        struct stat destSt{};
        const QByteArray destNative = QFile::encodeName(destPath);
        const bool exists = (::lstat(destNative.constData(), &destSt) == 0);
        if (exists)
        {
            OverwriteMode action = effectiveOverwrite;
            if (action == OverwriteMode::Ask)
            {
                if (overwriteCb)
                {
                    LocalFileEntry srcEntry, dstEntry;
                    QString tmpErr;
                    fillEntryFromPath(task.srcPath, QString(), srcEntry, false, &tmpErr);
                    fillEntryFromPath(destPath, QString(), dstEntry, false, &tmpErr);
                    OverwriteRequest req;
                    req.existingPath = destPath;
                    req.existingSize = dstEntry.size;
                    req.existingSizeDefined = true;
                    req.existingMTime = dstEntry.mTime;
                    req.existingMTimeDefined = dstEntry.mTime.isValid();
                    req.newPath = task.srcPath;
                    req.newSize = srcEntry.size;
                    req.newSizeDefined = true;
                    req.newMTime = srcEntry.mTime;
                    req.newMTimeDefined = srcEntry.mTime.isValid();
                    req.isFolder = false;

                    const OverwriteResponse resp = overwriteCb(req);
                    switch (resp.decision)
                    {
                    case OverwriteDecision::Yes:
                        action = OverwriteMode::Overwrite;
                        break;
                    case OverwriteDecision::YesToAll:
                        effectiveOverwrite = OverwriteMode::Overwrite;
                        action = OverwriteMode::Overwrite;
                        break;
                    case OverwriteDecision::No:
                        action = OverwriteMode::Skip;
                        break;
                    case OverwriteDecision::NoToAll:
                        effectiveOverwrite = OverwriteMode::Skip;
                        action = OverwriteMode::Skip;
                        break;
                    case OverwriteDecision::AutoRename:
                        action = OverwriteMode::Rename;
                        if (!resp.renamedPath.isEmpty())
                            destPath = resp.renamedPath;
                        break;
                    case OverwriteDecision::AutoRenameExisting:
                        action = OverwriteMode::RenameExisting;
                        break;
                    case OverwriteDecision::Cancel:
                        result.ok = false;
                        result.cancelled = true;
                        return result;
                    }
                }
                else
                {
                    action = OverwriteMode::Overwrite;
                }
            }

            if (action == OverwriteMode::Skip)
            {
                completedBytes += task.size;
                ++completedFiles;
                continue;
            }
            if (action == OverwriteMode::Rename)
            {
                if (destPath == destQDir.filePath(task.relPath))
                    destPath = generateUniqueAutoRenamePath(destPath);
            }
            else if (action == OverwriteMode::RenameExisting)
            {
                const QString renamedExisting = generateUniqueAutoRenamePath(destPath);
                if (::rename(destNative.constData(), QFile::encodeName(renamedExisting).constData()) != 0)
                {
                    result.failedFiles.append(destPath);
                    result.ok = false;
                    result.errorMessage = QStringLiteral("Cannot rename existing file: %1").arg(destPath);
                    continue;
                }
            }
            else if (action == OverwriteMode::Overwrite)
            {
                ::unlink(destNative.constData());
            }
        }

        if (task.isSymLink)
        {
            char linkBuf[4096];
            const ssize_t len = ::readlink(QFile::encodeName(task.srcPath).constData(),
                                           linkBuf, sizeof(linkBuf) - 1);
            if (len < 0)
            {
                result.failedFiles.append(task.srcPath);
                result.ok = false;
                result.errorMessage = QString::fromLocal8Bit(std::strerror(errno));
                continue;
            }
            linkBuf[len] = '\0';
            if (::symlink(linkBuf, QFile::encodeName(destPath).constData()) != 0)
            {
                result.failedFiles.append(task.srcPath);
                result.ok = false;
                result.errorMessage = QString::fromLocal8Bit(std::strerror(errno));
                continue;
            }
            if (moveMode)
                ::unlink(QFile::encodeName(task.srcPath).constData());
            ++completedFiles;
            ++result.processedFiles;
            continue;
        }

        QFile inFile(task.srcPath);
        if (!inFile.open(QIODevice::ReadOnly))
        {
            result.failedFiles.append(task.srcPath);
            result.ok = false;
            result.errorMessage = inFile.errorString();
            continue;
        }
        QFile outFile(destPath);
        if (!outFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
        {
            result.failedFiles.append(destPath);
            result.ok = false;
            result.errorMessage = outFile.errorString();
            continue;
        }

        bool copyOk = true;
        while (!inFile.atEnd())
        {
            cancel.waitIfPaused();
            if (cancel.isCancelled())
            {
                outFile.close();
                outFile.remove();
                result.ok = false;
                result.cancelled = true;
                return result;
            }
            const qint64 n = inFile.read(buffer.data(), kChunkSize);
            if (n < 0)
            {
                copyOk = false;
                result.errorMessage = inFile.errorString();
                break;
            }
            if (n > 0)
            {
                qint64 written = 0;
                while (written < n)
                {
                    const qint64 w = outFile.write(buffer.constData() + written, n - written);
                    if (w < 0)
                    {
                        copyOk = false;
                        result.errorMessage = outFile.errorString();
                        break;
                    }
                    written += w;
                }
                if (!copyOk)
                    break;
                completedBytes += static_cast<quint64>(n);
                result.processedBytes += static_cast<quint64>(n);
                if (!emitProgress(task.srcPath, false))
                {
                    outFile.close();
                    outFile.remove();
                    result.ok = false;
                    result.cancelled = true;
                    return result;
                }
            }
        }
        inFile.close();
        outFile.close();

        if (!copyOk)
        {
            QFile::remove(destPath);
            result.failedFiles.append(task.srcPath);
            result.ok = false;
            continue;
        }

        struct stat srcSt{};
        if (::stat(QFile::encodeName(task.srcPath).constData(), &srcSt) == 0)
        {
            ::chmod(QFile::encodeName(destPath).constData(), srcSt.st_mode & 07777);
            struct utimbuf ut{};
            ut.actime = srcSt.st_atime;
            ut.modtime = srcSt.st_mtime;
            ::utime(QFile::encodeName(destPath).constData(), &ut);
        }

        if (moveMode)
        {
            if (!QFile::remove(task.srcPath))
            {
                result.warnings.append(QStringLiteral("Copied but failed to remove source: %1").arg(task.srcPath));
            }
        }
        ++completedFiles;
        ++result.processedFiles;
    }

    if (moveMode)
    {
        for (const QString &srcDir : dirsToRemoveAfterMove)
        {
            QString rmErr;
            if (!removePathSafely(srcDir, &rmErr))
                result.warnings.append(QStringLiteral("Could not remove source folder %1: %2").arg(srcDir, rmErr));
        }
    }

    emitProgress(QString(), true);
    if (!result.ok && result.exitCode == 0)
        result.exitCode = 1;
    return result;
}

} // namespace

FileSystemService &FileSystemService::instance()
{
    static FileSystemService inst;
    return inst;
}

QList<DriveEntry> FileSystemService::listRootLocations() const
{
    QList<DriveEntry> list;

    DriveEntry root;
    root.name = QStringLiteral("Computer (/)");
    root.path = QStringLiteral("/");
    root.isRoot = true;
    {
        const QStorageInfo si(QStringLiteral("/"));
        root.device = QString::fromUtf8(si.device());
        root.fileSystemType = QString::fromUtf8(si.fileSystemType());
        root.volumeLabel = si.name();
        root.totalBytes = static_cast<quint64>(si.bytesTotal());
        root.freeBytes = static_cast<quint64>(si.bytesFree());
        root.availableBytes = static_cast<quint64>(si.bytesAvailable());
        root.isReadOnly = si.isReadOnly();
    }
    list.append(root);

    const QString homePath = QDir::homePath();
    if (!homePath.isEmpty() && homePath != QStringLiteral("/"))
    {
        DriveEntry home;
        home.name = QStringLiteral("Home (%1)").arg(QFileInfo(homePath).fileName());
        home.path = homePath;
        const QStorageInfo si(homePath);
        home.device = QString::fromUtf8(si.device());
        home.fileSystemType = QString::fromUtf8(si.fileSystemType());
        home.volumeLabel = si.name();
        home.totalBytes = static_cast<quint64>(si.bytesTotal());
        home.freeBytes = static_cast<quint64>(si.bytesFree());
        home.availableBytes = static_cast<quint64>(si.bytesAvailable());
        home.isReadOnly = si.isReadOnly();
        list.append(home);
    }

    QSet<QString> seenPaths;
    seenPaths.insert(QStringLiteral("/"));

    const QList<QStorageInfo> volumes = QStorageInfo::mountedVolumes();
    for (const QStorageInfo &si : volumes)
    {
        if (!si.isValid() || !si.isReady())
            continue;
        const QString mountPath = si.rootPath();
        if (seenPaths.contains(mountPath))
            continue;
        const QString fsType = QString::fromUtf8(si.fileSystemType());
        if (isPseudoFileSystem(fsType, mountPath))
            continue;

        seenPaths.insert(mountPath);
        DriveEntry d;
        d.path = mountPath;
        d.device = QString::fromUtf8(si.device());
        d.fileSystemType = fsType;
        d.volumeLabel = si.name();
        d.name = si.displayName();
        if (d.name.isEmpty())
            d.name = mountPath;
        d.totalBytes = static_cast<quint64>(si.bytesTotal());
        d.freeBytes = static_cast<quint64>(si.bytesFree());
        d.availableBytes = static_cast<quint64>(si.bytesAvailable());
        d.isReadOnly = si.isReadOnly();
        d.isRemovable = mountPath.startsWith(QStringLiteral("/media")) ||
                        mountPath.startsWith(QStringLiteral("/run/media")) ||
                        mountPath.startsWith(QStringLiteral("/mnt"));
        list.append(d);
    }
    return list;
}

QList<LocalFileEntry> FileSystemService::listDirectory(const QString &dirPath,
                                                       bool flatMode,
                                                       bool showHidden,
                                                       QString *errorMessage,
                                                       const CancelToken &cancel) const
{
    QList<LocalFileEntry> results;
    QFileInfo dirFi(dirPath);
    if (!dirFi.exists() || !dirFi.isDir())
    {
        if (errorMessage)
            *errorMessage = QStringLiteral("Directory does not exist: %1").arg(dirPath);
        return results;
    }

    QDir::Filters filters = QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System;
    if (showHidden)
        filters |= QDir::Hidden;

    if (!flatMode)
    {
        QDir dir(dirPath);
        const QFileInfoList entries = dir.entryInfoList(filters, QDir::DirsFirst | QDir::Name | QDir::IgnoreCase);
        results.reserve(entries.size());
        for (const QFileInfo &fi : entries)
        {
            if (cancel.isCancelled())
                break;
            LocalFileEntry entry;
            if (fillEntryFromPath(fi.filePath(), dirPath, entry, false, nullptr))
                results.append(entry);
        }
        return results;
    }

    QDirIterator it(dirPath, filters, QDirIterator::Subdirectories);
    while (it.hasNext())
    {
        if (cancel.isCancelled())
            break;
        const QString path = it.next();
        LocalFileEntry entry;
        if (fillEntryFromPath(path, dirPath, entry, false, nullptr))
            results.append(entry);
    }
    return results;
}

bool FileSystemService::getEntryInfo(const QString &path,
                                     LocalFileEntry &outEntry,
                                     QString *errorMessage) const
{
    return fillEntryFromPath(path, QString(), outEntry, true, errorMessage);
}

QList<ArchiveProperty> FileSystemService::getFileProperties(const QString &path) const
{
    QList<ArchiveProperty> props;
    LocalFileEntry e;
    QString err;
    if (!fillEntryFromPath(path, QString(), e, true, &err))
    {
        props.append({0, QStringLiteral("Error"), err, false});
        return props;
    }
    props.append({0, QStringLiteral("Name"), e.name, false});
    props.append({0, QStringLiteral("Path"), e.fullPath, false});
    props.append({0, QStringLiteral("Type"), e.mimeType, false});
    props.append({0, QStringLiteral("Folder"), e.isDir ? QStringLiteral("+") : QStringLiteral("-"), false});
    if (!e.isDir)
        props.append({0, QStringLiteral("Size"), QString::number(e.size), false});
    props.append({0, QStringLiteral("Allocated Size"), QString::number(e.allocatedSize), false});
    if (e.mTime.isValid())
        props.append({0, QStringLiteral("Modified"), e.mTime.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")), false});
    if (e.cTime.isValid())
        props.append({0, QStringLiteral("Changed"), e.cTime.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")), false});
    if (e.aTime.isValid())
        props.append({0, QStringLiteral("Accessed"), e.aTime.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")), false});
    props.append({0, QStringLiteral("Mode"), QStringLiteral("%1 (%2)").arg(e.permissionsString).arg(e.posixMode & 07777, 4, 8, QLatin1Char('0')), false});
    props.append({0, QStringLiteral("Owner"), QStringLiteral("%1 (%2)").arg(e.ownerName).arg(e.ownerId), false});
    props.append({0, QStringLiteral("Group"), QStringLiteral("%1 (%2)").arg(e.groupName).arg(e.groupId), false});
    props.append({0, QStringLiteral("Links"), QString::number(e.numLinks), false});
    props.append({0, QStringLiteral("INode"), QString::number(e.inode), false});
    if (e.isSymLink)
        props.append({0, QStringLiteral("Symbolic Link"), e.symLinkTarget, false});
    return props;
}

OperationResult FileSystemService::copyItems(const QStringList &sourcePaths,
                                             const QString &destDir,
                                             OverwriteMode overwriteMode,
                                             const ProgressCallback &progressCb,
                                             const OverwriteCallback &overwriteCb,
                                             const CancelToken &cancel)
{
    return copyOrMoveImpl(sourcePaths, destDir, false, overwriteMode, progressCb, overwriteCb, cancel);
}

OperationResult FileSystemService::moveItems(const QStringList &sourcePaths,
                                             const QString &destDir,
                                             OverwriteMode overwriteMode,
                                             const ProgressCallback &progressCb,
                                             const OverwriteCallback &overwriteCb,
                                             const CancelToken &cancel)
{
    return copyOrMoveImpl(sourcePaths, destDir, true, overwriteMode, progressCb, overwriteCb, cancel);
}

OperationResult FileSystemService::deleteItems(const QStringList &paths,
                                               bool moveToTrash,
                                               const ProgressCallback &progressCb,
                                               const CancelToken &cancel)
{
    OperationResult res;
    QElapsedTimer timer;
    timer.start();
    const quint64 total = static_cast<quint64>(paths.size());

    for (int i = 0; i < paths.size(); ++i)
    {
        cancel.waitIfPaused();
        if (cancel.isCancelled())
        {
            res.ok = false;
            res.cancelled = true;
            return res;
        }
        const QString &path = paths.at(i);
        if (progressCb)
        {
            ProgressSnapshot snap;
            snap.totalFiles = total;
            snap.completedFiles = static_cast<quint64>(i);
            snap.currentFile = path;
            snap.currentOperation = moveToTrash ? QStringLiteral("Moving to Trash") : QStringLiteral("Deleting");
            snap.percent = total > 0 ? (static_cast<double>(i) * 100.0 / static_cast<double>(total)) : 0.0;
            snap.elapsedMs = static_cast<quint64>(timer.elapsed());
            if (!progressCb(snap))
            {
                const_cast<CancelToken &>(cancel).cancel();
                res.ok = false;
                res.cancelled = true;
                return res;
            }
        }

        if (moveToTrash)
        {
            QString trashPath;
            if (!QFile::moveToTrash(path, &trashPath))
            {
                res.ok = false;
                res.failedFiles.append(path);
                res.errorMessage = QStringLiteral("Failed to move to trash: %1").arg(path);
            }
            else
            {
                ++res.processedFiles;
            }
        }
        else
        {
            QString err;
            if (!removePathSafely(path, &err))
            {
                res.ok = false;
                res.failedFiles.append(path);
                res.errorMessage = err;
            }
            else
            {
                ++res.processedFiles;
            }
        }
    }

    if (progressCb)
    {
        ProgressSnapshot snap;
        snap.totalFiles = total;
        snap.completedFiles = total;
        snap.percent = 100.0;
        snap.elapsedMs = static_cast<quint64>(timer.elapsed());
        snap.finished = true;
        progressCb(snap);
    }
    if (!res.ok && res.exitCode == 0)
        res.exitCode = 1;
    return res;
}

bool FileSystemService::renameItem(const QString &oldPath,
                                   const QString &newNameOrPath,
                                   QString *errorMessage)
{
    QString cleanOld = oldPath;
    while (cleanOld.size() > 1 && cleanOld.endsWith(QLatin1Char('/')))
        cleanOld.chop(1);

    const QFileInfo oldFi(cleanOld);
    QString targetPath = newNameOrPath;
    if (!newNameOrPath.contains(QLatin1Char('/')))
        targetPath = QDir(oldFi.absolutePath()).filePath(newNameOrPath);

    if (::rename(QFile::encodeName(cleanOld).constData(),
                 QFile::encodeName(targetPath).constData()) != 0)
    {
        if (errorMessage)
            *errorMessage = QString::fromLocal8Bit(std::strerror(errno));
        return false;
    }
    return true;
}

bool FileSystemService::createDirectory(const QString &parentDir,
                                        const QString &name,
                                        QString *errorMessage)
{
    const QString target = QDir(parentDir).filePath(name);
    if (!QDir().mkpath(target))
    {
        if (errorMessage)
            *errorMessage = QStringLiteral("Failed to create directory: %1").arg(target);
        return false;
    }
    return true;
}

bool FileSystemService::createEmptyFile(const QString &parentDir,
                                        const QString &name,
                                        QString *errorMessage)
{
    const QString target = QDir(parentDir).filePath(name);
    if (QFileInfo::exists(target))
    {
        if (errorMessage)
            *errorMessage = QStringLiteral("File already exists: %1").arg(target);
        return false;
    }
    QFile f(target);
    if (!f.open(QIODevice::WriteOnly))
    {
        if (errorMessage)
            *errorMessage = f.errorString();
        return false;
    }
    f.close();
    return true;
}

bool FileSystemService::createLink(const QString &linkPath,
                                   const QString &targetPath,
                                   bool symbolic,
                                   QString *errorMessage)
{
    const QByteArray linkNative = QFile::encodeName(linkPath);
    const QByteArray targetNative = QFile::encodeName(targetPath);
    const int rc = symbolic
        ? ::symlink(targetNative.constData(), linkNative.constData())
        : ::link(targetNative.constData(), linkNative.constData());
    if (rc != 0)
    {
        if (errorMessage)
            *errorMessage = QString::fromLocal8Bit(std::strerror(errno));
        return false;
    }
    return true;
}

bool FileSystemService::setPermissions(const QString &path,
                                       quint32 posixMode,
                                       QString *errorMessage)
{
    if (::chmod(QFile::encodeName(path).constData(), static_cast<mode_t>(posixMode)) != 0)
    {
        if (errorMessage)
            *errorMessage = QString::fromLocal8Bit(std::strerror(errno));
        return false;
    }
    return true;
}

QString FileSystemService::mimeTypeForFile(const QString &path) const
{
    QMimeDatabase db;
    return db.mimeTypeForFile(path).name();
}

bool FileSystemService::openWithSystem(const QString &path, QString *errorMessage)
{
    if (QProcess::startDetached(QStringLiteral("xdg-open"), {path}))
        return true;
    if (QProcess::startDetached(QStringLiteral("gio"), {QStringLiteral("open"), path}))
        return true;
    if (errorMessage)
        *errorMessage = QStringLiteral("Failed to launch xdg-open for %1").arg(path);
    return false;
}

bool FileSystemService::openWithEditor(const QString &filePath,
                                       const QString &editorCommand,
                                       QString *errorMessage)
{
    if (editorCommand.trimmed().isEmpty())
        return openWithSystem(filePath, errorMessage);
    QStringList args = QProcess::splitCommand(editorCommand);
    if (args.isEmpty())
        return openWithSystem(filePath, errorMessage);
    const QString prog = args.takeFirst();
    args.append(filePath);
    if (!QProcess::startDetached(prog, args))
    {
        if (errorMessage)
            *errorMessage = QStringLiteral("Failed to launch editor: %1").arg(prog);
        return false;
    }
    return true;
}

bool FileSystemService::launchDiff(const QString &path1,
                                   const QString &path2,
                                   const QString &diffCommand,
                                   QString *errorMessage)
{
    QString cmd = diffCommand.trimmed();
    if (cmd.isEmpty())
    {
        if (errorMessage)
            *errorMessage = QStringLiteral("No diff program configured.");
        return false;
    }
    QStringList args = QProcess::splitCommand(cmd);
    if (args.isEmpty())
    {
        if (errorMessage)
            *errorMessage = QStringLiteral("Invalid diff command.");
        return false;
    }
    const QString prog = args.takeFirst();
    args.append(path1);
    args.append(path2);
    if (!QProcess::startDetached(prog, args))
    {
        if (errorMessage)
            *errorMessage = QStringLiteral("Failed to launch diff tool: %1").arg(prog);
        return false;
    }
    return true;
}

OperationResult FileSystemService::splitFile(const SplitOptions &options,
                                             const ProgressCallback &progressCb,
                                             const CancelToken &cancel)
{
    OperationResult res;
    if (options.volumeSizes.isEmpty())
    {
        res.ok = false;
        res.exitCode = 1;
        res.errorMessage = QStringLiteral("No volume size specified.");
        return res;
    }
    for (quint64 sz : options.volumeSizes)
    {
        if (sz == 0)
        {
            res.ok = false;
            res.exitCode = 1;
            res.errorMessage = QStringLiteral("Volume size must be positive.");
            return res;
        }
    }

    QFile inFile(options.inputFilePath);
    if (!inFile.open(QIODevice::ReadOnly))
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = inFile.errorString();
        return res;
    }

    const quint64 totalSize = static_cast<quint64>(inFile.size());
    const QFileInfo srcFi(options.inputFilePath);
    const QString outDir = options.outputDir.isEmpty() ? srcFi.absolutePath() : options.outputDir;
    if (!QDir().mkpath(outDir))
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = QStringLiteral("Cannot create output directory: %1").arg(outDir);
        return res;
    }

    QElapsedTimer timer;
    timer.start();
    quint64 completedBytes = 0;
    int volIdx = 1;
    static constexpr qint64 kChunk = 256 * 1024;
    QByteArray buf(kChunk, Qt::Uninitialized);
    QStringList createdVolumes;

    auto makeVolumePath = [&](int index) {
        const QString suffix = QStringLiteral(".%1").arg(index, 3, 10, QLatin1Char('0'));
        return QDir(outDir).filePath(srcFi.fileName() + suffix);
    };

    if (totalSize == 0)
    {
        const QString volPath = makeVolumePath(1);
        QFile out(volPath);
        if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
        {
            res.ok = false;
            res.exitCode = 2;
            res.errorMessage = out.errorString();
            return res;
        }
        out.close();
        res.processedFiles = 1;
    }
    else
    {
        while (!inFile.atEnd())
        {
            const quint64 volCap = (volIdx - 1 < options.volumeSizes.size())
                ? options.volumeSizes.at(volIdx - 1)
                : options.volumeSizes.last();

            const QString volPath = makeVolumePath(volIdx);
            QFile out(volPath);
            if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
            {
                for (const QString &v : createdVolumes)
                    QFile::remove(v);
                res.ok = false;
                res.exitCode = 2;
                res.errorMessage = out.errorString();
                return res;
            }
            createdVolumes.append(volPath);

            quint64 remainingInVol = volCap;
            while (remainingInVol > 0 && !inFile.atEnd())
            {
                cancel.waitIfPaused();
                if (cancel.isCancelled())
                {
                    out.close();
                    for (const QString &v : createdVolumes)
                        QFile::remove(v);
                    res.ok = false;
                    res.cancelled = true;
                    return res;
                }
                const qint64 toRead = static_cast<qint64>(qMin<quint64>(remainingInVol, static_cast<quint64>(kChunk)));
                const qint64 n = inFile.read(buf.data(), toRead);
                if (n <= 0)
                {
                    if (n < 0)
                    {
                        out.close();
                        for (const QString &v : createdVolumes)
                            QFile::remove(v);
                        res.ok = false;
                        res.exitCode = 2;
                        res.errorMessage = inFile.errorString();
                        return res;
                    }
                    break;
                }
                qint64 written = 0;
                while (written < n)
                {
                    const qint64 w = out.write(buf.constData() + written, n - written);
                    if (w < 0)
                    {
                        out.close();
                        for (const QString &v : createdVolumes)
                            QFile::remove(v);
                        res.ok = false;
                        res.exitCode = 2;
                        res.errorMessage = out.errorString();
                        return res;
                    }
                    written += w;
                }
                remainingInVol -= static_cast<quint64>(n);
                completedBytes += static_cast<quint64>(n);
                if (progressCb)
                {
                    ProgressSnapshot snap;
                    snap.totalBytes = totalSize;
                    snap.completedBytes = completedBytes;
                    snap.currentFile = volPath;
                    snap.currentOperation = QStringLiteral("Splitting");
                    snap.percent = totalSize > 0 ? (static_cast<double>(completedBytes) * 100.0 / static_cast<double>(totalSize)) : 100.0;
                    snap.elapsedMs = static_cast<quint64>(timer.elapsed());
                    if (snap.elapsedMs > 0)
                        snap.speedBytesPerSec = (completedBytes * 1000ULL) / snap.elapsedMs;
                    if (!progressCb(snap))
                    {
                        const_cast<CancelToken &>(cancel).cancel();
                        out.close();
                        for (const QString &v : createdVolumes)
                            QFile::remove(v);
                        res.ok = false;
                        res.cancelled = true;
                        return res;
                    }
                }
            }
            out.close();
            ++res.processedFiles;
            ++volIdx;
        }
    }

    inFile.close();
    res.processedBytes = completedBytes;
    if (options.deleteSource)
        QFile::remove(options.inputFilePath);

    if (progressCb)
    {
        ProgressSnapshot snap;
        snap.totalBytes = totalSize;
        snap.completedBytes = completedBytes;
        snap.percent = 100.0;
        snap.elapsedMs = static_cast<quint64>(timer.elapsed());
        snap.finished = true;
        progressCb(snap);
    }
    return res;
}

OperationResult FileSystemService::combineFiles(const CombineOptions &options,
                                                const ProgressCallback &progressCb,
                                                const CancelToken &cancel)
{
    OperationResult res;
    const QFileInfo firstFi(options.firstVolumePath);
    if (!firstFi.exists())
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = QStringLiteral("First volume does not exist: %1").arg(options.firstVolumePath);
        return res;
    }

    const QRegularExpression re(QStringLiteral("^(.*)\\.(\\d+)$"));
    const QRegularExpressionMatch m = re.match(options.firstVolumePath);
    QStringList volumePaths;
    QString defaultOutPath;
    if (m.hasMatch())
    {
        const QString base = m.captured(1);
        const int digits = m.captured(2).length();
        const int startNum = m.captured(2).toInt();
        defaultOutPath = base;
        for (int num = startNum;; ++num)
        {
            const QString candidate = QStringLiteral("%1.%2").arg(base).arg(num, digits, 10, QLatin1Char('0'));
            if (!QFileInfo::exists(candidate))
                break;
            volumePaths.append(candidate);
        }
    }
    else
    {
        volumePaths.append(options.firstVolumePath);
        defaultOutPath = options.firstVolumePath + QStringLiteral(".combined");
    }

    if (volumePaths.isEmpty())
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = QStringLiteral("No volumes found starting at %1").arg(options.firstVolumePath);
        return res;
    }

    const QString outPath = options.outputFilePath.isEmpty() ? defaultOutPath : options.outputFilePath;
    const QFileInfo outFi(outPath);
    if (!outFi.dir().exists())
        QDir().mkpath(outFi.absolutePath());

    quint64 totalBytes = 0;
    for (const QString &vp : volumePaths)
        totalBytes += static_cast<quint64>(QFileInfo(vp).size());

    QFile outFile(outPath);
    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = outFile.errorString();
        return res;
    }

    QElapsedTimer timer;
    timer.start();
    quint64 completedBytes = 0;
    static constexpr qint64 kChunk = 256 * 1024;
    QByteArray buf(kChunk, Qt::Uninitialized);

    for (int i = 0; i < volumePaths.size(); ++i)
    {
        const QString &vp = volumePaths.at(i);
        QFile inFile(vp);
        if (!inFile.open(QIODevice::ReadOnly))
        {
            outFile.close();
            QFile::remove(outPath);
            res.ok = false;
            res.exitCode = 2;
            res.errorMessage = inFile.errorString();
            return res;
        }
        while (!inFile.atEnd())
        {
            cancel.waitIfPaused();
            if (cancel.isCancelled())
            {
                inFile.close();
                outFile.close();
                QFile::remove(outPath);
                res.ok = false;
                res.cancelled = true;
                return res;
            }
            const qint64 n = inFile.read(buf.data(), kChunk);
            if (n < 0)
            {
                inFile.close();
                outFile.close();
                QFile::remove(outPath);
                res.ok = false;
                res.exitCode = 2;
                res.errorMessage = inFile.errorString();
                return res;
            }
            if (n > 0)
            {
                qint64 written = 0;
                while (written < n)
                {
                    const qint64 w = outFile.write(buf.constData() + written, n - written);
                    if (w < 0)
                    {
                        inFile.close();
                        outFile.close();
                        QFile::remove(outPath);
                        res.ok = false;
                        res.exitCode = 2;
                        res.errorMessage = outFile.errorString();
                        return res;
                    }
                    written += w;
                }
                completedBytes += static_cast<quint64>(n);
                if (progressCb)
                {
                    ProgressSnapshot snap;
                    snap.totalBytes = totalBytes;
                    snap.completedBytes = completedBytes;
                    snap.totalFiles = static_cast<quint64>(volumePaths.size());
                    snap.completedFiles = static_cast<quint64>(i);
                    snap.currentFile = vp;
                    snap.currentOperation = QStringLiteral("Combining");
                    snap.percent = totalBytes > 0 ? (static_cast<double>(completedBytes) * 100.0 / static_cast<double>(totalBytes)) : 100.0;
                    snap.elapsedMs = static_cast<quint64>(timer.elapsed());
                    if (snap.elapsedMs > 0)
                        snap.speedBytesPerSec = (completedBytes * 1000ULL) / snap.elapsedMs;
                    if (!progressCb(snap))
                    {
                        const_cast<CancelToken &>(cancel).cancel();
                        inFile.close();
                        outFile.close();
                        QFile::remove(outPath);
                        res.ok = false;
                        res.cancelled = true;
                        return res;
                    }
                }
            }
        }
        ++res.processedFiles;
    }

    outFile.close();
    res.processedBytes = completedBytes;

    if (options.deleteVolumes)
    {
        for (const QString &vp : volumePaths)
            QFile::remove(vp);
    }

    if (progressCb)
    {
        ProgressSnapshot snap;
        snap.totalBytes = totalBytes;
        snap.completedBytes = completedBytes;
        snap.totalFiles = static_cast<quint64>(volumePaths.size());
        snap.completedFiles = static_cast<quint64>(volumePaths.size());
        snap.percent = 100.0;
        snap.elapsedMs = static_cast<quint64>(timer.elapsed());
        snap.finished = true;
        progressCb(snap);
    }
    return res;
}

QList<quint64> FileSystemService::parseVolumeSizes(const QString &spec, bool *ok)
{
    QList<quint64> values;
    if (ok)
        *ok = false;

    const QString s = spec;
    bool prevIsNumber = false;
    int i = 0;
    while (i < s.size())
    {
        const QChar c = s.at(i++);
        if (c == QLatin1Char(' ') || c == QLatin1Char('\t'))
            continue;
        if (c == QLatin1Char('-'))
            break;
        if (prevIsNumber)
        {
            prevIsNumber = false;
            int shift = 0;
            const QChar lc = c.toLower();
            if (lc == QLatin1Char('b'))
            {
                while (i < s.size() && s.at(i) != QLatin1Char(' '))
                    ++i;
                continue;
            }
            if (lc == QLatin1Char('k')) shift = 10;
            else if (lc == QLatin1Char('m')) shift = 20;
            else if (lc == QLatin1Char('g')) shift = 30;
            else if (lc == QLatin1Char('t')) shift = 40;

            if (shift != 0)
            {
                quint64 &val = values.last();
                if (val >= (1ULL << (64 - shift)))
                    return {};
                val <<= shift;
                while (i < s.size() && s.at(i) != QLatin1Char(' '))
                    ++i;
                continue;
            }
        }
        --i;
        int start = i;
        while (i < s.size() && s.at(i).isDigit())
            ++i;
        if (i == start)
            return {};
        bool numOk = false;
        const quint64 val = s.mid(start, i - start).toULongLong(&numOk);
        if (!numOk || val == 0)
            return {};
        values.append(val);
        prevIsNumber = true;
    }

    if (values.isEmpty())
        return {};
    if (ok)
        *ok = true;
    return values;
}

QStringList FileSystemService::presetVolumeSizeStrings()
{
    return {
        QStringLiteral("10M"),
        QStringLiteral("100M"),
        QStringLiteral("1000M"),
        QStringLiteral("650M - CD"),
        QStringLiteral("700M - CD"),
        QStringLiteral("4092M - FAT"),
        QStringLiteral("4480M - DVD"),
        QStringLiteral("8128M - DVD DL"),
        QStringLiteral("23040M - BD")
    };
}

} // namespace Core
} // namespace SevenZip
