#ifndef Z7FM_TEMP_FILE_WATCHER_H
#define Z7FM_TEMP_FILE_WATCHER_H

#include "ArchiveService.h"

#include <QDateTime>
#include <QList>
#include <QObject>
#include <QString>

#include <memory>

class QFileSystemWatcher;
class QProcess;
class QTemporaryDir;
class QTimer;

namespace SevenZip {
namespace FM {

struct WatchedArchiveTempFile
{
    std::shared_ptr<Core::ArchiveSession> session;
    quint32 itemIndex = 0;
    QString archiveItemPath;
    QString localFilePath;
    std::shared_ptr<QTemporaryDir> tempDir;
    qint64 initialSize = 0;
    QDateTime initialMTime;
    bool readOnly = false;
    bool promptShown = false;
};

/// Tracks temporary files extracted from open archives for View/Edit/Open Outside,
/// watches for file modifications or external editor process completion,
/// prompts the user to update the archive, and cleans up temp directories on exit.
class TempFileWatcher : public QObject
{
    Q_OBJECT

public:
    explicit TempFileWatcher(QObject *parent = nullptr);
    ~TempFileWatcher() override;

    void trackTempFile(const WatchedArchiveTempFile &entry, QProcess *process = nullptr);
    void checkModifiedFiles();
    void cleanupAll();

signals:
    void updateArchiveItemRequested(const WatchedArchiveTempFile &entry);

private slots:
    void onFileChanged(const QString &path);
    void onPollTimer();

private:
    void checkEntry(WatchedArchiveTempFile &entry, bool forceCleanupIfUnchanged);

    QList<WatchedArchiveTempFile> m_entries;
    QFileSystemWatcher *m_watcher = nullptr;
    QTimer *m_pollTimer = nullptr;
    bool m_checking = false;
};

} // namespace FM
} // namespace SevenZip

#endif // Z7FM_TEMP_FILE_WATCHER_H
