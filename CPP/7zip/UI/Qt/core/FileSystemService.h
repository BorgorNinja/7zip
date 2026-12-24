#pragma once

#include "CoreTypes.h"

namespace SevenZip {
namespace Core {

class FileSystemService
{
public:
    FileSystemService() = default;
    ~FileSystemService() = default;

    static FileSystemService &instance();

    QList<DriveEntry> listRootLocations() const;

    QList<LocalFileEntry> listDirectory(const QString &dirPath,
                                        bool flatMode = false,
                                        bool showHidden = true,
                                        QString *errorMessage = nullptr,
                                        const CancelToken &cancel = {}) const;

    bool getEntryInfo(const QString &path,
                      LocalFileEntry &outEntry,
                      QString *errorMessage = nullptr) const;

    QList<ArchiveProperty> getFileProperties(const QString &path) const;

    OperationResult copyItems(const QStringList &sourcePaths,
                              const QString &destDir,
                              OverwriteMode overwriteMode = OverwriteMode::Ask,
                              const ProgressCallback &progressCb = {},
                              const OverwriteCallback &overwriteCb = {},
                              const CancelToken &cancel = {});

    OperationResult moveItems(const QStringList &sourcePaths,
                              const QString &destDir,
                              OverwriteMode overwriteMode = OverwriteMode::Ask,
                              const ProgressCallback &progressCb = {},
                              const OverwriteCallback &overwriteCb = {},
                              const CancelToken &cancel = {});

    OperationResult deleteItems(const QStringList &paths,
                                bool moveToTrash = false,
                                const ProgressCallback &progressCb = {},
                                const CancelToken &cancel = {});

    bool renameItem(const QString &oldPath,
                    const QString &newNameOrPath,
                    QString *errorMessage = nullptr);

    bool createDirectory(const QString &parentDir,
                         const QString &name,
                         QString *errorMessage = nullptr);

    bool createEmptyFile(const QString &parentDir,
                         const QString &name,
                         QString *errorMessage = nullptr);

    bool createLink(const QString &linkPath,
                    const QString &targetPath,
                    bool symbolic = true,
                    QString *errorMessage = nullptr);

    bool setPermissions(const QString &path,
                        quint32 posixMode,
                        QString *errorMessage = nullptr);

    QString mimeTypeForFile(const QString &path) const;

    bool openWithSystem(const QString &path, QString *errorMessage = nullptr);
    bool openWithEditor(const QString &filePath,
                        const QString &editorCommand,
                        QString *errorMessage = nullptr);
    bool launchDiff(const QString &path1,
                    const QString &path2,
                    const QString &diffCommand,
                    QString *errorMessage = nullptr);

    OperationResult splitFile(const SplitOptions &options,
                              const ProgressCallback &progressCb = {},
                              const CancelToken &cancel = {});

    OperationResult combineFiles(const CombineOptions &options,
                                 const ProgressCallback &progressCb = {},
                                 const CancelToken &cancel = {});

    static QList<quint64> parseVolumeSizes(const QString &spec, bool *ok = nullptr);
    static QStringList presetVolumeSizeStrings();
};

} // namespace Core
} // namespace SevenZip
