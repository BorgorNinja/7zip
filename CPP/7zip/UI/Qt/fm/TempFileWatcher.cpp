#include "TempFileWatcher.h"

#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QProcess>
#include <QTemporaryDir>
#include <QTimer>

namespace SevenZip {
namespace FM {

TempFileWatcher::TempFileWatcher(QObject *parent)
    : QObject(parent)
    , m_watcher(new QFileSystemWatcher(this))
    , m_pollTimer(new QTimer(this))
{
    connect(m_watcher, &QFileSystemWatcher::fileChanged,
            this, &TempFileWatcher::onFileChanged);
    connect(m_pollTimer, &QTimer::timeout,
            this, &TempFileWatcher::onPollTimer);
    m_pollTimer->setInterval(1200);
}

TempFileWatcher::~TempFileWatcher()
{
    cleanupAll();
}

void TempFileWatcher::trackTempFile(const WatchedArchiveTempFile &entry, QProcess *process)
{
    WatchedArchiveTempFile tracked = entry;
    const QFileInfo fi(tracked.localFilePath);
    if (fi.exists())
    {
        tracked.initialSize = fi.size();
        tracked.initialMTime = fi.lastModified();
    }
    m_entries.append(tracked);

    if (fi.exists())
        m_watcher->addPath(tracked.localFilePath);

    if (!m_pollTimer->isActive())
        m_pollTimer->start();

    if (process)
    {
        const QString localPath = tracked.localFilePath;
        connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
                this, [this, localPath, process](int, QProcess::ExitStatus) {
                    for (int i = m_entries.size() - 1; i >= 0; --i)
                    {
                        if (m_entries.at(i).localFilePath == localPath)
                            checkEntry(m_entries[i], true);
                    }
                    process->deleteLater();
                });
    }
}

void TempFileWatcher::checkModifiedFiles()
{
    if (m_checking)
        return;
    m_checking = true;
    for (int i = m_entries.size() - 1; i >= 0; --i)
    {
        if (i < m_entries.size())
            checkEntry(m_entries[i], false);
    }
    m_checking = false;
}

void TempFileWatcher::cleanupAll()
{
    m_pollTimer->stop();
    if (!m_watcher->files().isEmpty())
        m_watcher->removePaths(m_watcher->files());
    m_entries.clear();
}

void TempFileWatcher::onFileChanged(const QString &path)
{
    if (m_checking)
        return;
    m_checking = true;
    for (int i = m_entries.size() - 1; i >= 0; --i)
    {
        if (i < m_entries.size() && m_entries.at(i).localFilePath == path)
        {
            checkEntry(m_entries[i], false);
            // QFileSystemWatcher drops watched path if file was replaced atomically (rename/save)
            if (QFileInfo::exists(path) && !m_watcher->files().contains(path))
                m_watcher->addPath(path);
        }
    }
    m_checking = false;
}

void TempFileWatcher::onPollTimer()
{
    checkModifiedFiles();
    if (m_entries.isEmpty())
        m_pollTimer->stop();
}

void TempFileWatcher::checkEntry(WatchedArchiveTempFile &entry, bool forceCleanupIfUnchanged)
{
    const QFileInfo fi(entry.localFilePath);
    if (!fi.exists())
        return;

    const bool changed = (fi.size() != entry.initialSize ||
                          fi.lastModified() != entry.initialMTime);
    if (changed)
    {
        entry.initialSize = fi.size();
        entry.initialMTime = fi.lastModified();
        const WatchedArchiveTempFile copy = entry;
        emit updateArchiveItemRequested(copy);
        return;
    }

    if (forceCleanupIfUnchanged)
    {
        const QString path = entry.localFilePath;
        m_watcher->removePath(path);
        for (int i = 0; i < m_entries.size(); ++i)
        {
            if (m_entries.at(i).localFilePath == path)
            {
                m_entries.removeAt(i);
                break;
            }
        }
    }
}

} // namespace FM
} // namespace SevenZip
