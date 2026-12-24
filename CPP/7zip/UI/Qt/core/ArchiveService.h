#pragma once

#include "CoreTypes.h"

#include <memory>

namespace SevenZip {
namespace Core {

class ArchiveService;

class ArchiveSession
{
public:
    ~ArchiveSession();

    bool isOpen() const;
    ArchiveInfo info() const;
    QString archivePath() const;
    int nestedDepth() const;
    QStringList nestedChain() const;
    bool canUpdate() const;

    QList<ArchiveItem> listAllItems() const;
    QList<ArchiveItem> listDirectory(const QString &dirPath, bool flatMode = false) const;
    bool getItemByIndex(quint32 index, ArchiveItem &outItem) const;
    QList<ArchiveProperty> itemProperties(quint32 itemIndex) const;
    QList<ArchiveProperty> archiveProperties() const;

    bool openNested(quint32 itemIndex,
                    const PasswordCallback &passwordCb = {},
                    QString *errorMessage = nullptr);
    bool openNestedByPath(const QString &itemPath,
                          const PasswordCallback &passwordCb = {},
                          QString *errorMessage = nullptr);
    bool closeNested(QString *errorMessage = nullptr);
    void close();

    OperationResult extract(const ExtractOptions &options,
                            const ProgressCallback &progressCb = {},
                            const PasswordCallback &passwordCb = {},
                            const OverwriteCallback &overwriteCb = {},
                            const CancelToken &cancel = {});

    OperationResult test(const ExtractOptions &options = {},
                         const ProgressCallback &progressCb = {},
                         const PasswordCallback &passwordCb = {},
                         const CancelToken &cancel = {});

    OperationResult addFiles(const QStringList &localPaths,
                             const CompressOptions &options,
                             const ProgressCallback &progressCb = {},
                             const PasswordCallback &passwordCb = {},
                             const CancelToken &cancel = {});

    OperationResult deleteItems(const QList<quint32> &itemIndices,
                                const QStringList &virtualDirPaths = {},
                                const ProgressCallback &progressCb = {},
                                const PasswordCallback &passwordCb = {},
                                const CancelToken &cancel = {});

    OperationResult renameItem(quint32 itemIndex,
                               const QString &oldPath,
                               const QString &newName,
                               const ProgressCallback &progressCb = {},
                               const PasswordCallback &passwordCb = {},
                               const CancelToken &cancel = {});

    OperationResult createDirectory(const QString &parentDirInArchive,
                                    const QString &newDirName,
                                    const ProgressCallback &progressCb = {},
                                    const PasswordCallback &passwordCb = {},
                                    const CancelToken &cancel = {});

    OperationResult updateItemFromFile(quint32 itemIndex,
                                       const QString &archiveItemPath,
                                       const QString &localFilePath,
                                       const ProgressCallback &progressCb = {},
                                       const PasswordCallback &passwordCb = {},
                                       const CancelToken &cancel = {});

private:
    friend class ArchiveService;
    struct Impl;
    explicit ArchiveSession(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> d;
};

class ArchiveService
{
public:
    ArchiveService();
    ~ArchiveService();

    static ArchiveService &instance();

    void setSevenZipLibraryPath(const QString &path);
    QString sevenZipLibraryPath() const;

    bool initialize(QString *errorMessage = nullptr);
    bool isLoaded() const;
    QString loadedLibraryPath() const;

    QString engineVersion() const;
    QString engineCopyright() const;

    QList<ArchiveFormatInfo> supportedFormats() const;
    QList<CodecMethodInfo> supportedCodecs() const;
    QStringList supportedHashMethods() const;

    FormatCapabilities formatCapabilities(const QString &formatName, bool sfxMode = false) const;
    QStringList availableCompressionMethods(const QString &formatName, bool sfxMode = false) const;
    QStringList availableEncryptionMethods(const QString &formatName) const;
    bool formatSupportsUpdate(const QString &formatName) const;
    QString detectFormatForPath(const QString &filePath) const;

    static bool estimateCompressionMemory(const CompressOptions &options,
                                          quint64 &compressMemBytes,
                                          quint64 &decompressMemBytes);

    std::shared_ptr<ArchiveSession> openArchive(const ArchiveOpenOptions &options,
                                                const ProgressCallback &progressCb = {},
                                                const PasswordCallback &passwordCb = {},
                                                const CancelToken &cancel = {},
                                                QString *errorMessage = nullptr);

    OperationResult listArchive(const ArchiveOpenOptions &options,
                                ArchiveInfo &outInfo,
                                QList<ArchiveItem> &outItems,
                                const PasswordCallback &passwordCb = {},
                                const CancelToken &cancel = {});

    OperationResult extract(const QString &archivePath,
                            const ExtractOptions &options,
                            const ProgressCallback &progressCb = {},
                            const PasswordCallback &passwordCb = {},
                            const OverwriteCallback &overwriteCb = {},
                            const CancelToken &cancel = {});

    OperationResult test(const QString &archivePath,
                         const ExtractOptions &options = {},
                         const ProgressCallback &progressCb = {},
                         const PasswordCallback &passwordCb = {},
                         const CancelToken &cancel = {});

    OperationResult compress(const CompressOptions &options,
                             const QStringList &inputPaths,
                             const ProgressCallback &progressCb = {},
                             const PasswordCallback &passwordCb = {},
                             const CancelToken &cancel = {});

    OperationResult deleteItems(const QString &archivePath,
                                const QList<quint32> &itemIndices,
                                const QStringList &virtualDirPaths = {},
                                const ProgressCallback &progressCb = {},
                                const PasswordCallback &passwordCb = {},
                                const CancelToken &cancel = {});

    OperationResult renameItem(const QString &archivePath,
                               quint32 itemIndex,
                               const QString &oldPath,
                               const QString &newName,
                               const ProgressCallback &progressCb = {},
                               const PasswordCallback &passwordCb = {},
                               const CancelToken &cancel = {});

    OperationResult createDirectory(const QString &archivePath,
                                    const QString &parentDirInArchive,
                                    const QString &newDirName,
                                    const ProgressCallback &progressCb = {},
                                    const PasswordCallback &passwordCb = {},
                                    const CancelToken &cancel = {});

    OperationResult updateItemFromFile(const QString &archivePath,
                                       quint32 itemIndex,
                                       const QString &archiveItemPath,
                                       const QString &localFilePath,
                                       const ProgressCallback &progressCb = {},
                                       const PasswordCallback &passwordCb = {},
                                       const CancelToken &cancel = {});

private:
    struct Impl;
    std::unique_ptr<Impl> d;
};

} // namespace Core
} // namespace SevenZip
