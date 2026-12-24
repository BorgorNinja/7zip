#include "ArchiveService.h"
#include "CoreInternal.h"
#include "HashService.h"
#include "SettingsService.h"

#include "../../../../../C/7zCrc.h"
#include "../../../../../C/7zVersion.h"

#include "../../../../Common/StringToInt.h"
#include "../../../../Common/Wildcard.h"
#include "../../../../Windows/FileDir.h"
#include "../../../../Windows/FileFind.h"
#include "../../../../Windows/FileName.h"
#include "../../../../Windows/PropVariant.h"
#include "../../../../Windows/PropVariantConv.h"
#include "../../../../Windows/System.h"
#include "../../../../Windows/TimeUtils.h"

#include "../../../Archive/Common/ItemNameUtils.h"
#include "../../../Common/FileStreams.h"
#include "../../../Common/ProgressUtils.h"
#include "../../../Common/StreamObjects.h"
#include "../../../Common/StreamUtils.h"
#include "../../../IPassword.h"
#include "../../../PropID.h"
#include "../../../UI/Common/ArchiveExtractCallback.h"
#include "../../../UI/Common/ArchiveOpenCallback.h"
#include "../../../UI/Common/EnumDirItems.h"
#include "../../../UI/Common/Extract.h"
#include "../../../UI/Common/OpenArchive.h"
#include "../../../UI/Common/PropIDUtils.h"
#include "../../../UI/Common/SetProperties.h"
#include "../../../UI/Common/Update.h"
#include "../../../UI/Common/UpdateCallback.h"
#include "../../../UI/Common/WorkDir.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QRecursiveMutex>
#include <QRegularExpression>
#include <QSet>
#include <QTemporaryFile>

#include <algorithm>
#include <ctime>
#include <cstring>

using namespace NWindows;
using namespace NFile;
using namespace NDir;
using namespace NCOM;

// Defined in CreateCoder.h and referenced by UI/Common/HashCalc.cpp & Bench.cpp
CExternalCodecs g_ExternalCodecs;
const CExternalCodecs *g_ExternalCodecs_Ptr = nullptr;

namespace SevenZip {
namespace Core {

namespace {

QRecursiveMutex g_engineMutex;
CCodecs *g_codecs = nullptr;
CCodecs::CReleaser g_codecsReleaser;
QString g_customLibraryPath;
QString g_loadedLibraryPath;

QString resolveSevenZipSoPath(const QString &explicitPath)
{
    QStringList candidates;
    if (!explicitPath.isEmpty())
        candidates.append(explicitPath);

    const QString envPath = qEnvironmentVariable("Z7QT_7Z_SO");
    if (!envPath.isEmpty())
        candidates.append(envPath);

    if (QCoreApplication::instance())
    {
        const QString appDir = QCoreApplication::applicationDirPath();
        candidates.append(appDir + QStringLiteral("/7z.so"));
        candidates.append(appDir + QStringLiteral("/../bin/7z.so"));
        candidates.append(appDir + QStringLiteral("/../../bin/7z.so"));
        candidates.append(appDir + QStringLiteral("/../lib/7zip/7z.so"));
        candidates.append(appDir + QStringLiteral("/../lib/7z.so"));
    }

#ifdef Z7QT_DEFAULT_7Z_SO_PATH
    candidates.append(QStringLiteral(Z7QT_DEFAULT_7Z_SO_PATH));
#endif

    candidates.append(QStringLiteral("/usr/lib/7zip/7z.so"));
    candidates.append(QStringLiteral("/usr/local/lib/7zip/7z.so"));
    candidates.append(QStringLiteral("/usr/lib/p7zip/7z.so"));
    candidates.append(QStringLiteral("/usr/lib/x86_64-linux-gnu/7zip/7z.so"));

    for (const QString &c : candidates)
    {
        const QFileInfo fi(c);
        if (fi.exists() && fi.isFile())
            return fi.canonicalFilePath().isEmpty() ? fi.absoluteFilePath() : fi.canonicalFilePath();
    }
    return explicitPath;
}

void shutdownEngineLocked()
{
    if (g_codecs)
    {
        g_codecs->CloseLibs();
        g_codecsReleaser.Set(nullptr);
        g_codecs = nullptr;
    }
    g_ExternalCodecs.ClearAndRelease();
    g_ExternalCodecs_Ptr = nullptr;
    g_loadedLibraryPath.clear();
}

struct EngineCleanupGuard
{
    ~EngineCleanupGuard()
    {
        QMutexLocker locker(&g_engineMutex);
        shutdownEngineLocked();
    }
};
EngineCleanupGuard g_cleanupGuard;

class QtArchiveCallbacks final :
    public IOpenCallbackUI,
    public IExtractCallbackUI,
    public IUpdateCallbackUI2
{
public:
    QtArchiveCallbacks(QString archivePath,
                       QString initialPassword,
                       bool encryptedMode,
                       ProgressCallback progressCb,
                       PasswordCallback passwordCb,
                       OverwriteCallback overwriteCb,
                       CancelToken cancel)
        : m_archivePath(std::move(archivePath))
        , m_password(std::move(initialPassword))
        , m_passwordDefined(!m_password.isEmpty())
        , m_encryptedMode(encryptedMode || !m_password.isEmpty())
        , m_progressCb(std::move(progressCb))
        , m_passwordCb(std::move(passwordCb))
        , m_overwriteCb(std::move(overwriteCb))
        , m_cancel(std::move(cancel))
    {
        m_timer.start();
    }

    bool passwordWasAsked() const { return m_passwordAsked; }
    QString password() const { return m_password; }
    QString lastError() const { return m_errorMessage; }
    const QStringList &warnings() const { return m_warnings; }
    const QStringList &failedFiles() const { return m_failedFiles; }
    quint64 processedFiles() const { return m_processedFiles; }
    quint64 totalBytes() const { return m_totalBytes; }
    quint64 completedBytes() const { return m_completedBytes; }

    void setOperationName(const QString &op) { m_operationName = op; }

    // IOpenCallbackUI
    HRESULT Open_CheckBreak() override
    {
        m_cancel.waitIfPaused();
        return m_cancel.isCancelled() ? E_ABORT : S_OK;
    }

    HRESULT Open_SetTotal(const UInt64 *files, const UInt64 *bytes) override
    {
        if (files) m_totalFiles = *files;
        if (bytes) m_totalBytes = *bytes;
        return emitProgress(false) ? S_OK : E_ABORT;
    }

    HRESULT Open_SetCompleted(const UInt64 *files, const UInt64 *bytes) override
    {
        if (files) m_completedFiles = *files;
        if (bytes) m_completedBytes = *bytes;
        return emitProgress(false) ? S_OK : E_ABORT;
    }

    HRESULT Open_Finished() override
    {
        return S_OK;
    }

    HRESULT Open_CryptoGetTextPassword(BSTR *password) override
    {
        return getPasswordImpl(false, QString(), password);
    }

    // IExtractCallbackUI
    HRESULT BeforeOpen(const wchar_t *name, bool testMode) override
    {
        m_operationName = testMode ? QStringLiteral("Testing") : QStringLiteral("Extracting");
        if (name)
            m_currentFile = QString::fromWCharArray(name);
        return S_OK;
    }

    HRESULT OpenResult(const CCodecs *, const CArchiveLink &arcLink, const wchar_t *name, HRESULT result) override
    {
        Q_UNUSED(name);
        if (result == S_FALSE)
        {
            if (!arcLink.NonOpen_ErrorInfo.ErrorMessage.IsEmpty())
                m_errorMessage = Internal::ustringToQString(arcLink.NonOpen_ErrorInfo.ErrorMessage);
            else if (m_errorMessage.isEmpty())
                m_errorMessage = QStringLiteral("Cannot open file as archive.");
        }
        return S_OK;
    }

    HRESULT ThereAreNoFiles() override { return S_OK; }

    HRESULT ExtractResult(HRESULT result) override
    {
        if (result != S_OK && m_errorMessage.isEmpty() && result != E_ABORT)
            m_errorMessage = Internal::hresultToQString(result);
        return result;
    }

    HRESULT SetPassword(const UString &password) override
    {
        m_password = Internal::ustringToQString(password);
        m_passwordDefined = !m_password.isEmpty();
        return S_OK;
    }

    // IUpdateCallbackUI
    HRESULT WriteSfx(const wchar_t *, UInt64) override { return S_OK; }

    HRESULT SetTotal(UInt64 size) override
    {
        m_totalBytes = size;
        return emitProgress(false) ? S_OK : E_ABORT;
    }

    HRESULT SetCompleted(const UInt64 *completeValue) override
    {
        if (completeValue)
            m_completedBytes = *completeValue;
        return emitProgress(false) ? S_OK : E_ABORT;
    }

    HRESULT SetRatioInfo(const UInt64 *inSize, const UInt64 *outSize) override
    {
        if (m_operationName == QStringLiteral("Compressing") ||
            m_operationName == QStringLiteral("Updating"))
        {
            if (inSize) m_unpackedBytes = *inSize;
            if (outSize) m_packedBytes = *outSize;
        }
        else
        {
            if (inSize) m_packedBytes = *inSize;
            if (outSize) m_unpackedBytes = *outSize;
        }
        return emitProgress(false) ? S_OK : E_ABORT;
    }

    HRESULT CheckBreak() override
    {
        m_cancel.waitIfPaused();
        return m_cancel.isCancelled() ? E_ABORT : S_OK;
    }

    HRESULT SetNumItems(const CArcToDoStat &stat) override
    {
        m_totalFiles = stat.Get_NumDataItems_Total();
        return S_OK;
    }

    HRESULT GetStream(const wchar_t *name, bool isDir, bool isAnti, UInt32 mode) override
    {
        Q_UNUSED(isDir);
        Q_UNUSED(isAnti);
        Q_UNUSED(mode);
        if (name)
            m_currentFile = QString::fromWCharArray(name);
        return emitProgress(false) ? S_OK : E_ABORT;
    }

    HRESULT OpenFileError(const FString &path, DWORD systemError) override
    {
        const QString msg = QStringLiteral("%1: %2")
                                .arg(Internal::fstringToQString(path),
                                     Internal::hresultToQString(HRESULT_FROM_WIN32(systemError)));
        m_warnings.append(msg);
        return S_FALSE;
    }

    HRESULT ReadingFileError(const FString &path, DWORD systemError) override
    {
        const QString msg = QStringLiteral("%1: %2")
                                .arg(Internal::fstringToQString(path),
                                     Internal::hresultToQString(HRESULT_FROM_WIN32(systemError)));
        m_failedFiles.append(Internal::fstringToQString(path));
        if (m_errorMessage.isEmpty())
            m_errorMessage = msg;
        return HRESULT_FROM_WIN32(systemError);
    }

    HRESULT SetOperationResult(Int32 opRes) override
    {
        ++m_completedFiles;
        ++m_processedFiles;
        if (opRes != NArchive::NUpdate::NOperationResult::kOK)
        {
            if (m_errorMessage.isEmpty())
                m_errorMessage = QStringLiteral("Update operation failed (%1)").arg(opRes);
        }
        return S_OK;
    }

    HRESULT ReportExtractResult(Int32 opRes, Int32 isEncrypted, const wchar_t *name) override
    {
        Q_UNUSED(isEncrypted);
        if (opRes != NArchive::NExtract::NOperationResult::kOK)
        {
            const QString file = name ? QString::fromWCharArray(name) : m_currentFile;
            m_failedFiles.append(file);
            QString msg;
            switch (opRes)
            {
            case NArchive::NExtract::NOperationResult::kWrongPassword:
                msg = QStringLiteral("Wrong password: %1").arg(file);
                break;
            case NArchive::NExtract::NOperationResult::kCRCError:
                msg = isEncrypted
                    ? QStringLiteral("CRC failed (wrong password?): %1").arg(file)
                    : QStringLiteral("CRC failed: %1").arg(file);
                break;
            case NArchive::NExtract::NOperationResult::kDataError:
                msg = isEncrypted
                    ? QStringLiteral("Data error (wrong password?): %1").arg(file)
                    : QStringLiteral("Data error: %1").arg(file);
                break;
            case NArchive::NExtract::NOperationResult::kUnsupportedMethod:
                msg = QStringLiteral("Unsupported method: %1").arg(file);
                break;
            case NArchive::NExtract::NOperationResult::kUnexpectedEnd:
                msg = QStringLiteral("Unexpected end of data: %1").arg(file);
                break;
            default:
                msg = QStringLiteral("Error (%1): %2").arg(opRes).arg(file);
                break;
            }
            if (m_errorMessage.isEmpty())
                m_errorMessage = msg;
        }
        return S_OK;
    }

    HRESULT ReportUpdateOperation(UInt32 op, const wchar_t *name, bool isDir) override
    {
        Q_UNUSED(isDir);
        if (name)
            m_currentFile = QString::fromWCharArray(name);
        switch (op)
        {
        case NUpdateNotifyOp::kAdd: m_operationName = QStringLiteral("Adding"); break;
        case NUpdateNotifyOp::kUpdate: m_operationName = QStringLiteral("Updating"); break;
        case NUpdateNotifyOp::kAnalyze: m_operationName = QStringLiteral("Analyzing"); break;
        case NUpdateNotifyOp::kReplicate: m_operationName = QStringLiteral("Copying"); break;
        case NUpdateNotifyOp::kRepack: m_operationName = QStringLiteral("Repacking"); break;
        case NUpdateNotifyOp::kDelete: m_operationName = QStringLiteral("Deleting"); break;
        case NUpdateNotifyOp::kHeader: m_operationName = QStringLiteral("Writing header"); break;
        default: break;
        }
        return emitProgress(false) ? S_OK : E_ABORT;
    }

    HRESULT CryptoGetTextPassword2(Int32 *passwordIsDefined, BSTR *password) override
    {
        *password = nullptr;
        if (!m_encryptedMode && !m_passwordDefined)
        {
            *passwordIsDefined = 0;
            return S_OK;
        }
        if (!m_passwordDefined && m_passwordCb)
        {
            const HRESULT hr = getPasswordImpl(true, m_currentFile, password);
            *passwordIsDefined = (hr == S_OK && m_passwordDefined) ? 1 : 0;
            return hr;
        }
        *passwordIsDefined = BoolToInt(m_passwordDefined);
        if (!m_passwordDefined)
            return S_OK;
        return StringToBstr(Internal::qstringToUString(m_password), password);
    }

    HRESULT CryptoGetTextPassword(BSTR *password) override
    {
        return getPasswordImpl(false, m_currentFile, password);
    }

    HRESULT ShowDeleteFile(const wchar_t *name, bool isDir) override
    {
        Q_UNUSED(isDir);
        if (name)
            m_currentFile = QString::fromWCharArray(name);
        m_operationName = QStringLiteral("Deleting");
        return emitProgress(false) ? S_OK : E_ABORT;
    }

    // IUpdateCallbackUI2
    HRESULT StartScanning() override
    {
        m_operationName = QStringLiteral("Scanning");
        return emitProgress(false) ? S_OK : E_ABORT;
    }

    HRESULT FinishScanning(const CDirItemsStat &st) override
    {
        m_totalFiles = st.NumFiles + st.NumDirs;
        m_totalBytes = st.GetTotalBytes();
        return S_OK;
    }

    HRESULT StartOpenArchive(const wchar_t *) override
    {
        m_operationName = QStringLiteral("Opening");
        return S_OK;
    }

    HRESULT StartArchive(const wchar_t *name, bool updating) override
    {
        m_operationName = updating ? QStringLiteral("Updating") : QStringLiteral("Compressing");
        if (name)
            m_currentFile = QString::fromWCharArray(name);
        return emitProgress(false) ? S_OK : E_ABORT;
    }

    HRESULT FinishArchive(const CFinishArchiveStat &) override
    {
        return S_OK;
    }

    HRESULT DeletingAfterArchiving(const FString &path, bool) override
    {
        m_currentFile = Internal::fstringToQString(path);
        return S_OK;
    }

    HRESULT FinishDeletingAfterArchiving() override { return S_OK; }

    HRESULT MoveArc_Start(const wchar_t *, const wchar_t *, UInt64, Int32) override { return S_OK; }
    HRESULT MoveArc_Progress(UInt64, UInt64) override { return S_OK; }
    HRESULT MoveArc_Finish() override { return S_OK; }

    // IDirItemsCallback
    HRESULT ScanError(const FString &path, DWORD systemError) override
    {
        m_warnings.append(QStringLiteral("Scan error %1: %2")
                              .arg(Internal::fstringToQString(path),
                                   Internal::hresultToQString(HRESULT_FROM_WIN32(systemError))));
        return S_OK;
    }

    HRESULT ScanProgress(const CDirItemsStat &st, const FString &path, bool) override
    {
        m_totalFiles = st.NumFiles + st.NumDirs;
        m_totalBytes = st.GetTotalBytes();
        m_currentFile = Internal::fstringToQString(path);
        return emitProgress(false) ? S_OK : E_ABORT;
    }

    // Extract helper hooks invoked by QtFolderExtractCallback
    HRESULT onAskOverwrite(const wchar_t *existName,
                           const FILETIME *existTime,
                           const UInt64 *existSize,
                           const wchar_t *newName,
                           const FILETIME *newTime,
                           const UInt64 *newSize,
                           Int32 *answer)
    {
        if (!m_overwriteCb)
        {
            *answer = NOverwriteAnswer::kYes;
            return S_OK;
        }
        OverwriteRequest req;
        req.existingPath = existName ? QString::fromWCharArray(existName) : QString();
        if (existSize)
        {
            req.existingSize = *existSize;
            req.existingSizeDefined = true;
        }
        if (existTime)
        {
            req.existingMTime = Internal::fileTimeToQDateTime(*existTime);
            req.existingMTimeDefined = req.existingMTime.isValid();
        }
        req.newPath = newName ? QString::fromWCharArray(newName) : QString();
        if (newSize)
        {
            req.newSize = *newSize;
            req.newSizeDefined = true;
        }
        if (newTime)
        {
            req.newMTime = Internal::fileTimeToQDateTime(*newTime);
            req.newMTimeDefined = req.newMTime.isValid();
        }

        const OverwriteResponse resp = m_overwriteCb(req);
        switch (resp.decision)
        {
        case OverwriteDecision::Yes: *answer = NOverwriteAnswer::kYes; break;
        case OverwriteDecision::YesToAll: *answer = NOverwriteAnswer::kYesToAll; break;
        case OverwriteDecision::No: *answer = NOverwriteAnswer::kNo; break;
        case OverwriteDecision::NoToAll: *answer = NOverwriteAnswer::kNoToAll; break;
        case OverwriteDecision::AutoRename:
        case OverwriteDecision::AutoRenameExisting:
            *answer = NOverwriteAnswer::kAutoRename;
            break;
        case OverwriteDecision::Cancel:
        default:
            *answer = NOverwriteAnswer::kCancel;
            return E_ABORT;
        }
        return S_OK;
    }

    HRESULT onPrepareExtractOp(const wchar_t *name, Int32 isFolder, Int32 askMode)
    {
        Q_UNUSED(isFolder);
        if (name)
            m_currentFile = QString::fromWCharArray(name);
        if (askMode == NArchive::NExtract::NAskMode::kTest)
            m_operationName = QStringLiteral("Testing");
        else if (askMode == NArchive::NExtract::NAskMode::kExtract)
            m_operationName = QStringLiteral("Extracting");
        return emitProgress(false) ? S_OK : E_ABORT;
    }

    HRESULT onMessageError(const wchar_t *message)
    {
        if (message && *message)
        {
            const QString s = QString::fromWCharArray(message);
            m_warnings.append(s);
            if (m_errorMessage.isEmpty())
                m_errorMessage = s;
        }
        return S_OK;
    }

    void finishProgress()
    {
        emitProgress(true);
    }

private:
    HRESULT getPasswordImpl(bool forEncryption, const QString &itemPath, BSTR *password)
    {
        *password = nullptr;
        m_passwordAsked = true;
        if (!m_passwordDefined)
        {
            if (!m_passwordCb)
                return E_ABORT;
            PasswordRequest req;
            req.archivePath = m_archivePath;
            req.itemPath = itemPath;
            req.isForEncryption = forEncryption;
            if (!m_passwordCb(req) || req.cancelled)
                return E_ABORT;
            m_password = req.password;
            m_passwordDefined = true;
        }
        return StringToBstr(Internal::qstringToUString(m_password), password);
    }

    bool emitProgress(bool finished)
    {
        if (!m_progressCb)
            return !m_cancel.isCancelled();
        ProgressSnapshot snap;
        snap.totalBytes = m_totalBytes;
        snap.completedBytes = m_completedBytes;
        snap.packedBytes = m_packedBytes;
        snap.unpackedBytes = m_unpackedBytes;
        snap.totalFiles = m_totalFiles;
        snap.completedFiles = m_completedFiles;
        snap.errorsCount = static_cast<quint64>(m_failedFiles.size());
        snap.currentFile = m_currentFile;
        snap.currentOperation = m_operationName;
        if (m_totalBytes > 0)
            snap.percent = qMin(100.0, static_cast<double>(m_completedBytes) * 100.0 / static_cast<double>(m_totalBytes));
        else
            snap.percent = finished ? 100.0 : 0.0;
        snap.elapsedMs = static_cast<quint64>(m_timer.elapsed());
        if (snap.elapsedMs > 0)
            snap.speedBytesPerSec = (m_completedBytes * 1000ULL) / snap.elapsedMs;
        if (snap.speedBytesPerSec > 0 && m_totalBytes > m_completedBytes)
            snap.etaMs = ((m_totalBytes - m_completedBytes) * 1000ULL) / snap.speedBytesPerSec;
        if (m_unpackedBytes > 0 && m_packedBytes > 0)
            snap.compressionRatio = static_cast<double>(m_packedBytes) * 100.0 / static_cast<double>(m_unpackedBytes);
        snap.paused = m_cancel.isPaused();
        snap.finished = finished;
        if (!m_progressCb(snap))
        {
            m_cancel.cancel();
            return false;
        }
        return !m_cancel.isCancelled();
    }

    QString m_archivePath;
    QString m_password;
    bool m_passwordDefined = false;
    bool m_passwordAsked = false;
    bool m_encryptedMode = false;
    ProgressCallback m_progressCb;
    PasswordCallback m_passwordCb;
    OverwriteCallback m_overwriteCb;
    CancelToken m_cancel;
    QElapsedTimer m_timer;

    QString m_operationName;
    QString m_currentFile;
    QString m_errorMessage;
    QStringList m_warnings;
    QStringList m_failedFiles;
    quint64 m_totalBytes = 0;
    quint64 m_completedBytes = 0;
    quint64 m_packedBytes = 0;
    quint64 m_unpackedBytes = 0;
    quint64 m_totalFiles = 0;
    quint64 m_completedFiles = 0;
    quint64 m_processedFiles = 0;
};

class QtFolderExtractCallback final :
    public IFolderArchiveExtractCallback,
    public IFolderArchiveExtractCallback2,
    public ICompressProgressInfo,
    public ICryptoGetTextPassword,
    public CMyUnknownImp
{
    Z7_COM_QI_BEGIN2(IFolderArchiveExtractCallback)
    Z7_COM_QI_ENTRY(IFolderArchiveExtractCallback2)
    Z7_COM_QI_ENTRY(ICompressProgressInfo)
    Z7_COM_QI_ENTRY(ICryptoGetTextPassword)
    Z7_COM_QI_END
    Z7_COM_ADDREF_RELEASE

public:
    explicit QtFolderExtractCallback(QtArchiveCallbacks *owner)
        : m_owner(owner)
    {
    }

    Z7_COM7F_IMF(SetTotal(UInt64 total)) override
    {
        return m_owner->SetTotal(total);
    }

    Z7_COM7F_IMF(SetCompleted(const UInt64 *completeValue)) override
    {
        return m_owner->SetCompleted(completeValue);
    }

    Z7_COM7F_IMF(SetRatioInfo(const UInt64 *inSize, const UInt64 *outSize)) override
    {
        return m_owner->SetRatioInfo(inSize, outSize);
    }

    Z7_COM7F_IMF(AskOverwrite(const wchar_t *existName,
                              const FILETIME *existTime,
                              const UInt64 *existSize,
                              const wchar_t *newName,
                              const FILETIME *newTime,
                              const UInt64 *newSize,
                              Int32 *answer)) override
    {
        return m_owner->onAskOverwrite(existName, existTime, existSize, newName, newTime, newSize, answer);
    }

    Z7_COM7F_IMF(PrepareOperation(const wchar_t *name,
                                  Int32 isFolder,
                                  Int32 askExtractMode,
                                  const UInt64 *position)) override
    {
        Q_UNUSED(position);
        return m_owner->onPrepareExtractOp(name, isFolder, askExtractMode);
    }

    Z7_COM7F_IMF(MessageError(const wchar_t *message)) override
    {
        return m_owner->onMessageError(message);
    }

    Z7_COM7F_IMF(SetOperationResult(Int32 opRes, Int32 encrypted)) override
    {
        Q_UNUSED(encrypted);
        if (opRes == NArchive::NExtract::NOperationResult::kOK)
            return m_owner->SetOperationResult(NArchive::NUpdate::NOperationResult::kOK);
        return m_owner->ReportExtractResult(opRes, encrypted, nullptr);
    }

    Z7_COM7F_IMF(ReportExtractResult(Int32 opRes, Int32 encrypted, const wchar_t *name)) override
    {
        return m_owner->ReportExtractResult(opRes, encrypted, name);
    }

    Z7_COM7F_IMF(CryptoGetTextPassword(BSTR *password)) override
    {
        return m_owner->CryptoGetTextPassword(password);
    }

private:
    QtArchiveCallbacks *m_owner;
};

// Minimal single-item extract callback used to extract a nested archive into a QTemporaryFile
class SingleFileExtractCallback final :
    public IArchiveExtractCallback,
    public ICryptoGetTextPassword,
    public CMyUnknownImp
{
    Z7_COM_QI_BEGIN2(IArchiveExtractCallback)
    Z7_COM_QI_ENTRY(ICryptoGetTextPassword)
    Z7_COM_QI_END
    Z7_COM_ADDREF_RELEASE

public:
    SingleFileExtractCallback(UInt32 targetIndex,
                              const QString &tempPath,
                              QtArchiveCallbacks *cb)
        : m_targetIndex(targetIndex)
        , m_tempPath(tempPath)
        , m_cb(cb)
    {
    }

    Int32 lastOpRes() const { return m_opRes; }

    Z7_COM7F_IMF(SetTotal(UInt64 total)) override
    {
        return m_cb ? m_cb->Open_SetTotal(nullptr, &total) : S_OK;
    }

    Z7_COM7F_IMF(SetCompleted(const UInt64 *completeValue)) override
    {
        return m_cb ? m_cb->Open_SetCompleted(nullptr, completeValue) : S_OK;
    }

    Z7_COM7F_IMF(GetStream(UInt32 index, ISequentialOutStream **outStream, Int32 askExtractMode)) override
    {
        *outStream = nullptr;
        if (m_outSpec)
        {
            m_outSpec->Close();
            m_outSpec = nullptr;
            m_outRef.Release();
        }
        if (index != m_targetIndex || askExtractMode != NArchive::NExtract::NAskMode::kExtract)
            return S_OK;
        m_outSpec = new COutFileStream;
        m_outRef = m_outSpec;
        if (!m_outSpec->Create_ALWAYS(Internal::qstringToFString(m_tempPath)))
        {
            m_outSpec = nullptr;
            m_outRef.Release();
            return GetLastError_noZero_HRESULT();
        }
        CMyComPtr<ISequentialOutStream> copy(m_outRef);
        *outStream = copy.Detach();
        return S_OK;
    }

    Z7_COM7F_IMF(PrepareOperation(Int32)) override { return S_OK; }

    Z7_COM7F_IMF(SetOperationResult(Int32 opRes)) override
    {
        m_opRes = opRes;
        if (m_outSpec)
        {
            m_outSpec->Close();
            m_outSpec = nullptr;
            m_outRef.Release();
        }
        return S_OK;
    }

    Z7_COM7F_IMF(CryptoGetTextPassword(BSTR *password)) override
    {
        return m_cb ? m_cb->Open_CryptoGetTextPassword(password) : E_ABORT;
    }

private:
    UInt32 m_targetIndex;
    QString m_tempPath;
    QtArchiveCallbacks *m_cb;
    COutFileStream *m_outSpec = nullptr;
    CMyComPtr<ISequentialOutStream> m_outRef;
    Int32 m_opRes = NArchive::NExtract::NOperationResult::kOK;
};

ArchiveItem readArchiveItem(const CArc &arc, UInt32 index)
{
    ArchiveItem item;
    item.index = index;
    IInArchive *archive = arc.Archive;

    UString pathU;
    if (arc.GetItem_Path(index, pathU) == S_OK)
        item.path = Internal::normalizeArchiveSubPath(Internal::ustringToQString(pathU));

    const int slashPos = item.path.lastIndexOf(QLatin1Char('/'));
    item.name = (slashPos >= 0) ? item.path.mid(slashPos + 1) : item.path;
    const int dotPos = item.name.lastIndexOf(QLatin1Char('.'));
    if (dotPos > 0)
        item.extension = item.name.mid(dotPos + 1);

    Archive_IsItem_Dir(archive, index, item.isDir);
    if (arc.Ask_AltStream)
        Archive_IsItem_AltStream(archive, index, item.isAltStream);
    if (arc.Ask_Deleted)
        Archive_IsItem_Deleted(archive, index, item.isDeleted);
    Archive_GetItemBoolProp(archive, index, kpidIsAnti, item.isAnti);
    Archive_GetItemBoolProp(archive, index, kpidEncrypted, item.isEncrypted);

    {
        UInt64 sz = 0;
        if (arc.GetItem_Size(index, sz, item.sizeDefined) == S_OK)
            item.size = sz;
    }
    {
        CPropVariant prop;
        if (archive->GetProperty(index, kpidPackSize, &prop) == S_OK)
        {
            UInt64 psz = 0;
            if (ConvertPropVariantToUInt64(prop, psz))
            {
                item.packedSize = psz;
                item.packedSizeDefined = true;
            }
        }
    }
    {
        CPropVariant prop;
        if (archive->GetProperty(index, kpidCRC, &prop) == S_OK && prop.vt == VT_UI4)
        {
            item.crc = prop.ulVal;
            item.crcDefined = true;
        }
    }
    {
        CPropVariant prop;
        if (archive->GetProperty(index, kpidMTime, &prop) == S_OK && prop.vt == VT_FILETIME)
        {
            item.mTime = Internal::fileTimeToQDateTime(prop.filetime, prop.wReserved1, prop.wReserved2);
            item.mTimeDefined = item.mTime.isValid();
        }
    }
    {
        CPropVariant prop;
        if (archive->GetProperty(index, kpidCTime, &prop) == S_OK && prop.vt == VT_FILETIME)
        {
            item.cTime = Internal::fileTimeToQDateTime(prop.filetime, prop.wReserved1, prop.wReserved2);
            item.cTimeDefined = item.cTime.isValid();
        }
    }
    {
        CPropVariant prop;
        if (archive->GetProperty(index, kpidATime, &prop) == S_OK && prop.vt == VT_FILETIME)
        {
            item.aTime = Internal::fileTimeToQDateTime(prop.filetime, prop.wReserved1, prop.wReserved2);
            item.aTimeDefined = item.aTime.isValid();
        }
    }
    {
        CPropVariant prop;
        if (archive->GetProperty(index, kpidAttrib, &prop) == S_OK && prop.vt == VT_UI4)
        {
            item.attributes = prop.ulVal;
            item.attributesDefined = true;
        }
    }
    {
        CPropVariant prop;
        if (archive->GetProperty(index, kpidPosixAttrib, &prop) == S_OK && prop.vt == VT_UI4)
        {
            item.posixAttributes = prop.ulVal;
            item.posixAttributesDefined = true;
        }
    }
    auto getStrProp = [&](PROPID pid) -> QString {
        CPropVariant prop;
        if (archive->GetProperty(index, pid, &prop) == S_OK && prop.vt != VT_EMPTY)
            return Internal::propVariantToDisplayString(prop, pid);
        return QString();
    };
    item.method = getStrProp(kpidMethod);
    item.hostOS = getStrProp(kpidHostOS);
    item.user = getStrProp(kpidUser);
    item.group = getStrProp(kpidGroup);
    item.comment = getStrProp(kpidComment);
    item.symLinkTarget = getStrProp(kpidSymLink);
    if (!item.symLinkTarget.isEmpty())
        item.isSymLink = true;
    item.hardLinkTarget = getStrProp(kpidHardLink);
    if (!item.hardLinkTarget.isEmpty())
        item.isHardLink = true;

    {
        CPropVariant prop;
        if (archive->GetProperty(index, kpidOffset, &prop) == S_OK)
        {
            UInt64 v = 0;
            if (ConvertPropVariantToUInt64(prop, v))
                item.offset = v;
        }
    }
    {
        CPropVariant prop;
        if (archive->GetProperty(index, kpidBlock, &prop) == S_OK)
        {
            UInt64 v = 0;
            if (ConvertPropVariantToUInt64(prop, v))
                item.blockIndex = v;
        }
    }
    {
        CPropVariant prop;
        if (archive->GetProperty(index, kpidVolume, &prop) == S_OK && prop.vt == VT_UI4)
            item.volumeIndex = prop.ulVal;
    }

    return item;
}

QList<ArchiveProperty> readArcPropertiesForLevel(const CArc &arc, const CCodecs *codecs)
{
    QList<ArchiveProperty> props;
    props.append({kpidPath, QStringLiteral("Path"), Internal::ustringToQString(arc.Path), false});
    if (arc.FormatIndex >= 0 && static_cast<unsigned>(arc.FormatIndex) < codecs->Formats.Size())
        props.append({kpidType, QStringLiteral("Type"),
                      Internal::ustringToQString(codecs->Formats[static_cast<unsigned>(arc.FormatIndex)].Name), false});
    if (arc.PhySize_Defined)
        props.append({kpidPhySize, QStringLiteral("Physical Size"), QString::number(arc.PhySize), false});
    if (arc.Offset != 0)
        props.append({kpidOffset, QStringLiteral("Offset"), QString::number(arc.Offset), false});

    UInt32 numArcProps = 0;
    if (arc.Archive->GetNumberOfArchiveProperties(&numArcProps) == S_OK)
    {
        for (UInt32 i = 0; i < numArcProps; ++i)
        {
            BSTR bstrName = nullptr;
            PROPID propId = 0;
            VARTYPE vt = VT_EMPTY;
            if (arc.Archive->GetArchivePropertyInfo(i, &bstrName, &propId, &vt) != S_OK)
                continue;
            QString name = Internal::propIdToDisplayName(propId, bstrName);
            if (bstrName)
                ::SysFreeString(bstrName);

            CPropVariant prop;
            if (arc.Archive->GetArchiveProperty(propId, &prop) == S_OK && prop.vt != VT_EMPTY)
            {
                const QString val = Internal::propVariantToDisplayString(prop, propId);
                if (!val.isEmpty())
                    props.append({static_cast<quint32>(propId), name, val, false});
            }
        }
    }
    return props;
}

void buildPropertiesFromCompressOptions(const CompressOptions &opts,
                                        const CArcInfoEx &arcInfo,
                                        CObjectVector<CProperty> &properties)
{
    const bool is7z = arcInfo.Is_7z();
    auto addPropStr = [&](const QString &name, const QString &val) {
        CProperty p;
        p.Name = Internal::qstringToUString(name);
        p.Value = Internal::qstringToUString(val);
        properties.Add(p);
    };

    if (opts.level >= 0)
        addPropStr(QStringLiteral("x"), QString::number(opts.level));

    bool methodOverridden = false;
    QStringList customTokens;
    if (!opts.customParameters.trimmed().isEmpty())
    {
        customTokens = opts.customParameters.trimmed().split(QRegularExpression(QStringLiteral("\\s+")),
                                                             Qt::SkipEmptyParts);
        for (QString &tok : customTokens)
        {
            if (tok.startsWith(QStringLiteral("-m"), Qt::CaseInsensitive))
                tok = tok.mid(2);
            if (is7z ? tok.startsWith(QStringLiteral("0=")) : tok.startsWith(QStringLiteral("m="), Qt::CaseInsensitive))
                methodOverridden = true;
        }
    }

    if (!methodOverridden)
    {
        if (!opts.method.isEmpty())
            addPropStr(is7z ? QStringLiteral("0") : QStringLiteral("m"), opts.method);

        const bool isPpmd = opts.method.compare(QStringLiteral("PPMd"), Qt::CaseInsensitive) == 0;
        if (opts.dictionarySize > 0)
        {
            QString key = is7z ? QStringLiteral("0") : QString();
            key += isPpmd ? QStringLiteral("mem") : QStringLiteral("d");
            addPropStr(key, QStringLiteral("%1b").arg(opts.dictionarySize));
        }
        if (opts.wordSize > 0)
        {
            QString key = is7z ? QStringLiteral("0") : QString();
            key += isPpmd ? QStringLiteral("o") : QStringLiteral("fb");
            addPropStr(key, QString::number(opts.wordSize));
        }
    }

    if (opts.solidSpecified)
    {
        if (opts.solidBlockSize == UINT64_MAX)
            addPropStr(QStringLiteral("s"), QStringLiteral("on"));
        else if (opts.solidBlockSize == 0)
            addPropStr(QStringLiteral("s"), QStringLiteral("off"));
        else
            addPropStr(QStringLiteral("s"), QStringLiteral("%1b").arg(opts.solidBlockSize));
    }

    if (opts.numThreads > 0)
        addPropStr(QStringLiteral("mt"), QString::number(opts.numThreads));

    if (!opts.memUsage.trimmed().isEmpty())
        addPropStr(QStringLiteral("memuse"), opts.memUsage.trimmed());

    if (!opts.encryptionMethod.trimmed().isEmpty())
        addPropStr(QStringLiteral("em"), opts.encryptionMethod.trimmed());

    if (is7z && !opts.password.isEmpty())
        addPropStr(QStringLiteral("he"), opts.encryptHeaders ? QStringLiteral("on") : QStringLiteral("off"));

    if (arcInfo.Flags_MTime())
        addPropStr(QStringLiteral("tm"), opts.saveMTime ? QStringLiteral("on") : QStringLiteral("off"));
    if (arcInfo.Flags_CTime() && opts.saveCTime)
        addPropStr(QStringLiteral("tc"), QStringLiteral("on"));
    if (arcInfo.Flags_ATime() && opts.saveATime)
        addPropStr(QStringLiteral("ta"), QStringLiteral("on"));
    if (opts.timePrecision >= 0 && arcInfo.Get_TimePrecFlags() != 0)
        addPropStr(QStringLiteral("tp"), QString::number(opts.timePrecision));

    for (const QString &tok : customTokens)
    {
        const int eq = tok.indexOf(QLatin1Char('='));
        if (eq < 0)
            addPropStr(tok, QString());
        else
            addPropStr(tok.left(eq), tok.mid(eq + 1));
    }
}

const NUpdateArchive::CActionSet *actionSetForUpdateMode(UpdateMode mode)
{
    switch (mode)
    {
    case UpdateMode::Add: return &NUpdateArchive::k_ActionSet_Add;
    case UpdateMode::Update: return &NUpdateArchive::k_ActionSet_Update;
    case UpdateMode::Fresh: return &NUpdateArchive::k_ActionSet_Fresh;
    case UpdateMode::Sync: return &NUpdateArchive::k_ActionSet_Sync;
    }
    return &NUpdateArchive::k_ActionSet_Add;
}

void splitArcPathParts(const QString &subPath, UStringVector &parts)
{
    parts.Clear();
    const QString norm = Internal::normalizeArchiveSubPath(subPath);
    if (norm.isEmpty())
        return;
    const QStringList segs = norm.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (const QString &seg : segs)
        parts.Add(Internal::qstringToUString(seg));
}

} // namespace

namespace Internal {

bool ensureEngineInitialized(QString *errorMessage)
{
    return ArchiveService::instance().initialize(errorMessage);
}

CCodecs *sharedCodecs()
{
    QMutexLocker locker(&g_engineMutex);
    return g_codecs;
}

const CExternalCodecs *sharedExternalCodecs()
{
    return &g_ExternalCodecs;
}

} // namespace Internal

struct ArchiveSession::Impl
{
    struct Frame
    {
        std::unique_ptr<CArchiveLink> link;
        std::unique_ptr<QTemporaryFile> tempFile;
        QString label;
        QString password;
        QList<ArchiveItem> items;
    };

    mutable QRecursiveMutex mutex;
    QList<std::shared_ptr<Frame>> frames;
    QString rootFilePath;
    QString formatOverride;
    bool allowSfxSearch = true;

    ~Impl()
    {
        closeAll();
    }

    void closeAll()
    {
        while (!frames.isEmpty())
        {
            auto f = frames.takeLast();
            if (f && f->link)
            {
                f->link->Close();
                f->link->Release();
            }
        }
    }

    std::shared_ptr<Frame> topFrame() const
    {
        return frames.isEmpty() ? nullptr : frames.last();
    }

    void refreshItemsForTopFrame()
    {
        auto f = topFrame();
        if (!f || !f->link || !f->link->IsOpen)
            return;
        f->items.clear();
        const CArc &arc = f->link->Arcs.Back();
        UInt32 numItems = 0;
        if (arc.Archive->GetNumberOfItems(&numItems) != S_OK)
            return;
        f->items.reserve(static_cast<int>(numItems));
        for (UInt32 i = 0; i < numItems; ++i)
        {
            if (arc.Ask_Aux)
            {
                bool isAux = false;
                if (Archive_IsItem_Aux(arc.Archive, i, isAux) == S_OK && isAux)
                    continue;
            }
            f->items.append(readArchiveItem(arc, i));
        }
    }

    bool reopenRoot(const PasswordCallback &pwCb, QString *errorMessage)
    {
        const QString savedPath = rootFilePath;
        QString savedPw = frames.isEmpty() ? QString() : frames.first()->password;
        closeAll();

        ArchiveOpenOptions opts;
        opts.archivePath = savedPath;
        opts.formatOverride = formatOverride;
        opts.password = savedPw;
        opts.allowSfxSearch = allowSfxSearch;
        auto reopened = ArchiveService::instance().openArchive(opts, {}, pwCb, {}, errorMessage);
        if (!reopened || !reopened->isOpen())
            return false;
        QMutexLocker otherLock(&reopened->d->mutex);
        frames = std::move(reopened->d->frames);
        return true;
    }

    bool collectIndicesForSelection(const QList<quint32> &itemIndices,
                                    const QStringList &virtualDirPaths,
                                    const QStringList &includeWildcards,
                                    QList<quint32> &outSortedIndices,
                                    const QStringList &excludeWildcards = {}) const
    {
        const auto f = topFrame();
        if (!f)
            return false;

        auto itemMatchesMaskList = [](const ArchiveItem &it, const QStringList &masks) -> bool {
            for (const QString &wc : masks)
            {
                const QString wcNorm = Internal::normalizeArchiveSubPath(wc);
                if (wcNorm.isEmpty())
                    continue;
                if (!wcNorm.contains(QLatin1Char('/')))
                {
                    if (Internal::matchesWildcardMask(wcNorm, it.name, Qt::CaseSensitive) ||
                        Internal::matchesWildcardMask(wcNorm, it.path, Qt::CaseSensitive) ||
                        it.path.startsWith(wcNorm + QLatin1Char('/'), Qt::CaseSensitive))
                    {
                        return true;
                    }
                }
                else
                {
                    if (Internal::matchesWildcardMask(wcNorm, it.path, Qt::CaseSensitive) ||
                        it.path.startsWith(wcNorm + QLatin1Char('/'), Qt::CaseSensitive))
                    {
                        return true;
                    }
                }
            }
            return false;
        };

        const bool hasIncludeCriteria =
            !itemIndices.isEmpty() || !virtualDirPaths.isEmpty() || !includeWildcards.isEmpty();

        QSet<quint32> selectedSet;
        QStringList dirPrefixes;
        for (const QString &v : virtualDirPaths)
        {
            const QString norm = Internal::normalizeArchiveSubPath(v);
            if (!norm.isEmpty())
                dirPrefixes.append(norm + QLatin1Char('/'));
        }

        for (quint32 idx : itemIndices)
        {
            if (idx == UINT32_MAX)
                continue;
            selectedSet.insert(idx);
            for (const ArchiveItem &it : f->items)
            {
                if (it.index == idx && it.isDir && !it.path.isEmpty())
                {
                    dirPrefixes.append(it.path + QLatin1Char('/'));
                    break;
                }
            }
        }

        QStringList extraDirPrefixes;
        for (const ArchiveItem &it : f->items)
        {
            if (it.index == UINT32_MAX)
                continue;
            if (!hasIncludeCriteria)
            {
                selectedSet.insert(it.index);
                continue;
            }
            for (const QString &prefix : dirPrefixes)
            {
                if (it.path.startsWith(prefix, Qt::CaseSensitive) ||
                    (it.path + QLatin1Char('/')) == prefix)
                {
                    selectedSet.insert(it.index);
                    break;
                }
            }
            if (!includeWildcards.isEmpty() && itemMatchesMaskList(it, includeWildcards))
            {
                selectedSet.insert(it.index);
                if (it.isDir && !it.path.isEmpty())
                    extraDirPrefixes.append(it.path + QLatin1Char('/'));
            }
        }

        if (!extraDirPrefixes.isEmpty())
        {
            for (const ArchiveItem &it : f->items)
            {
                if (it.index == UINT32_MAX)
                    continue;
                for (const QString &prefix : extraDirPrefixes)
                {
                    if (it.path.startsWith(prefix, Qt::CaseSensitive) ||
                        (it.path + QLatin1Char('/')) == prefix)
                    {
                        selectedSet.insert(it.index);
                        break;
                    }
                }
            }
        }

        if (!excludeWildcards.isEmpty())
        {
            QStringList exclDirPrefixes;
            for (const ArchiveItem &it : f->items)
            {
                if (it.index == UINT32_MAX || !selectedSet.contains(it.index))
                    continue;
                if (itemMatchesMaskList(it, excludeWildcards))
                {
                    selectedSet.remove(it.index);
                    if (it.isDir && !it.path.isEmpty())
                        exclDirPrefixes.append(it.path + QLatin1Char('/'));
                }
            }
            if (!exclDirPrefixes.isEmpty())
            {
                for (const ArchiveItem &it : f->items)
                {
                    if (it.index == UINT32_MAX || !selectedSet.contains(it.index))
                        continue;
                    for (const QString &prefix : exclDirPrefixes)
                    {
                        if (it.path.startsWith(prefix, Qt::CaseSensitive))
                        {
                            selectedSet.remove(it.index);
                            break;
                        }
                    }
                }
            }
        }

        outSortedIndices = selectedSet.values();
        std::sort(outSortedIndices.begin(), outSortedIndices.end());
        return true;
    }
};

ArchiveSession::ArchiveSession(std::unique_ptr<Impl> impl)
    : d(std::move(impl))
{
}

ArchiveSession::~ArchiveSession() = default;

bool ArchiveSession::isOpen() const
{
    QMutexLocker locker(&d->mutex);
    const auto f = d->topFrame();
    return f && f->link && f->link->IsOpen;
}

QString ArchiveSession::archivePath() const
{
    QMutexLocker locker(&d->mutex);
    return d->rootFilePath;
}

int ArchiveSession::nestedDepth() const
{
    QMutexLocker locker(&d->mutex);
    int depth = 0;
    for (const auto &f : d->frames)
    {
        if (f && f->link)
            depth += static_cast<int>(f->link->Arcs.Size());
    }
    return depth;
}

QStringList ArchiveSession::nestedChain() const
{
    QMutexLocker locker(&d->mutex);
    QStringList chain;
    for (const auto &f : d->frames)
    {
        if (!f || !f->link)
            continue;
        for (unsigned i = 0; i < f->link->Arcs.Size(); ++i)
        {
            const CArc &arc = f->link->Arcs[i];
            if (i == 0 && !f->label.isEmpty())
                chain.append(f->label);
            else
                chain.append(Internal::ustringToQString(arc.Path));
        }
    }
    return chain;
}

bool ArchiveSession::canUpdate() const
{
    QMutexLocker locker(&d->mutex);
    if (d->frames.size() != 1)
        return false;
    const auto f = d->topFrame();
    if (!f || !f->link || !f->link->IsOpen || f->link->Arcs.Size() != 1)
        return false;
    if (f->link->VolumePaths.Size() > 1)
        return false;
    const CArc &arc = f->link->Arcs.Back();
    if (arc.ErrorInfo.ThereIsTail || arc.FormatIndex < 0)
        return false;
    CCodecs *codecs = Internal::sharedCodecs();
    if (!codecs || static_cast<unsigned>(arc.FormatIndex) >= codecs->Formats.Size())
        return false;
    return codecs->Formats[static_cast<unsigned>(arc.FormatIndex)].UpdateEnabled;
}

ArchiveInfo ArchiveSession::info() const
{
    QMutexLocker locker(&d->mutex);
    ArchiveInfo out;
    out.filePath = d->rootFilePath;
    out.nestingDepth = nestedDepth();
    out.nestedChain = nestedChain();
    out.canUpdate = canUpdate();

    const auto f = d->topFrame();
    if (!f || !f->link || !f->link->IsOpen)
        return out;

    const CCodecs *codecs = Internal::sharedCodecs();
    const CArc &arc = f->link->Arcs.Back();
    if (codecs && arc.FormatIndex >= 0 && static_cast<unsigned>(arc.FormatIndex) < codecs->Formats.Size())
        out.formatName = Internal::ustringToQString(codecs->Formats[static_cast<unsigned>(arc.FormatIndex)].Name);

    out.physicalSize = arc.PhySize_Defined ? arc.PhySize : arc.FileSize;
    out.offset = static_cast<quint64>(qMax<Int64>(0, arc.Offset));
    out.numItems = static_cast<quint32>(f->items.size());
    out.isMultiVolume = f->link->VolumePaths.Size() > 1;
    out.numVolumes = qMax<quint32>(1, static_cast<quint32>(f->link->VolumePaths.Size()));

    for (const ArchiveItem &it : f->items)
    {
        if (!it.isDir)
        {
            out.unpackedSize += it.size;
            out.packedSize += it.packedSize;
        }
    }

    {
        CPropVariant prop;
        if (arc.Archive->GetArchiveProperty(kpidSolid, &prop) == S_OK && prop.vt == VT_BOOL)
            out.isSolid = VARIANT_BOOLToBool(prop.boolVal);
    }
    {
        CPropVariant prop;
        if (arc.Archive->GetArchiveProperty(kpidHeadersSize, &prop) == S_OK)
        {
            UInt64 hsz = 0;
            if (ConvertPropVariantToUInt64(prop, hsz))
                out.headersSize = hsz;
        }
    }
    {
        CPropVariant prop;
        if (arc.Archive->GetArchiveProperty(kpidMethod, &prop) == S_OK && prop.vt != VT_EMPTY)
            out.method = Internal::propVariantToDisplayString(prop, kpidMethod);
    }
    out.hasEncryptedHeaders = f->link->PasswordWasAsked;
    out.warningMessage = Internal::ustringToQString(arc.ErrorInfo.WarningMessage);
    out.errorMessage = Internal::ustringToQString(arc.ErrorInfo.ErrorMessage);

    for (const auto &fr : d->frames)
    {
        if (!fr || !fr->link)
            continue;
        for (unsigned i = 0; i < fr->link->Arcs.Size(); ++i)
            out.levelProperties.append(readArcPropertiesForLevel(fr->link->Arcs[i], codecs));
    }
    if (!out.levelProperties.isEmpty())
        out.properties = out.levelProperties.last();
    return out;
}

QList<ArchiveItem> ArchiveSession::listAllItems() const
{
    QMutexLocker locker(&d->mutex);
    const auto f = d->topFrame();
    return f ? f->items : QList<ArchiveItem>{};
}

QList<ArchiveItem> ArchiveSession::listDirectory(const QString &dirPath, bool flatMode) const
{
    QMutexLocker locker(&d->mutex);
    const auto f = d->topFrame();
    if (!f)
        return {};

    const QString normDir = Internal::normalizeArchiveSubPath(dirPath);
    const QString prefix = normDir.isEmpty() ? QString() : (normDir + QLatin1Char('/'));

    if (flatMode)
    {
        QList<ArchiveItem> out;
        for (const ArchiveItem &it : f->items)
        {
            if (it.isDeleted)
                continue;
            if (prefix.isEmpty() || it.path.startsWith(prefix))
                out.append(it);
        }
        return out;
    }

    QList<ArchiveItem> dirs;
    QList<ArchiveItem> files;
    QHash<QString, int> dirIndexMap;

    auto ensureDirEntry = [&](const QString &childDirName, const QString &fullChildPath) -> int {
        auto it = dirIndexMap.constFind(childDirName);
        if (it != dirIndexMap.cend())
            return it.value();
        ArchiveItem dItem;
        dItem.index = UINT32_MAX;
        dItem.name = childDirName;
        dItem.path = fullChildPath;
        dItem.isDir = true;
        dItem.isVirtualDir = true;
        const int idx = dirs.size();
        dirs.append(dItem);
        dirIndexMap.insert(childDirName, idx);
        return idx;
    };

    for (const ArchiveItem &it : f->items)
    {
        if (it.isDeleted || it.path.isEmpty())
            continue;
        if (!prefix.isEmpty() && !it.path.startsWith(prefix))
            continue;

        const QString rel = prefix.isEmpty() ? it.path : it.path.mid(prefix.size());
        if (rel.isEmpty())
            continue;

        const int slash = rel.indexOf(QLatin1Char('/'));
        if (slash < 0)
        {
            if (it.isDir)
            {
                const int idx = ensureDirEntry(rel, it.path);
                ArchiveItem &existing = dirs[idx];
                const quint64 accumSize = existing.size;
                const quint64 accumPack = existing.packedSize;
                const quint32 subDirs = existing.numSubDirs;
                const quint32 subFiles = existing.numSubFiles;
                existing = it;
                existing.isVirtualDir = false;
                if (existing.size == 0) existing.size = accumSize;
                if (existing.packedSize == 0) existing.packedSize = accumPack;
                existing.numSubDirs = subDirs;
                existing.numSubFiles = subFiles;
            }
            else
            {
                files.append(it);
            }
        }
        else
        {
            const QString childDirName = rel.left(slash);
            const QString fullChildPath = prefix + childDirName;
            const int idx = ensureDirEntry(childDirName, fullChildPath);
            ArchiveItem &dirEntry = dirs[idx];
            if (it.isDir)
            {
                ++dirEntry.numSubDirs;
            }
            else
            {
                ++dirEntry.numSubFiles;
                dirEntry.size += it.size;
                dirEntry.sizeDefined = true;
                if (it.packedSizeDefined)
                {
                    dirEntry.packedSize += it.packedSize;
                    dirEntry.packedSizeDefined = true;
                }
            }
        }
    }

    std::sort(dirs.begin(), dirs.end(), [](const ArchiveItem &a, const ArchiveItem &b) {
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    std::sort(files.begin(), files.end(), [](const ArchiveItem &a, const ArchiveItem &b) {
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    dirs.append(files);
    return dirs;
}

bool ArchiveSession::getItemByIndex(quint32 index, ArchiveItem &outItem) const
{
    QMutexLocker locker(&d->mutex);
    const auto f = d->topFrame();
    if (!f)
        return false;
    for (const ArchiveItem &it : f->items)
    {
        if (it.index == index)
        {
            outItem = it;
            return true;
        }
    }
    return false;
}

QList<ArchiveProperty> ArchiveSession::itemProperties(quint32 itemIndex) const
{
    QMutexLocker locker(&d->mutex);
    QList<ArchiveProperty> props;
    const auto f = d->topFrame();
    if (!f || !f->link || !f->link->IsOpen)
        return props;

    IInArchive *archive = f->link->Arcs.Back().Archive;
    UInt32 numProps = 0;
    if (archive->GetNumberOfProperties(&numProps) != S_OK)
        return props;

    for (UInt32 i = 0; i < numProps; ++i)
    {
        BSTR bstrName = nullptr;
        PROPID propId = 0;
        VARTYPE vt = VT_EMPTY;
        if (archive->GetPropertyInfo(i, &bstrName, &propId, &vt) != S_OK)
            continue;
        const QString name = Internal::propIdToDisplayName(propId, bstrName);
        if (bstrName)
            ::SysFreeString(bstrName);

        CPropVariant prop;
        if (archive->GetProperty(itemIndex, propId, &prop) == S_OK && prop.vt != VT_EMPTY)
        {
            const QString val = Internal::propVariantToDisplayString(prop, propId);
            if (!val.isEmpty())
                props.append({static_cast<quint32>(propId), name, val, false});
        }
    }
    return props;
}

QList<ArchiveProperty> ArchiveSession::archiveProperties() const
{
    return info().properties;
}

bool ArchiveSession::openNested(quint32 itemIndex,
                                const PasswordCallback &passwordCb,
                                QString *errorMessage)
{
    QMutexLocker locker(&d->mutex);
    auto f = d->topFrame();
    if (!f || !f->link || !f->link->IsOpen)
    {
        if (errorMessage)
            *errorMessage = QStringLiteral("No open archive.");
        return false;
    }

    const CArc &parentArc = f->link->Arcs.Back();
    ArchiveItem targetItem;
    if (!getItemByIndex(itemIndex, targetItem))
    {
        if (errorMessage)
            *errorMessage = QStringLiteral("Archive item index %1 not found.").arg(itemIndex);
        return false;
    }
    if (targetItem.isDir)
    {
        if (errorMessage)
            *errorMessage = QStringLiteral("Cannot open directory as nested archive.");
        return false;
    }

    auto tempFile = std::make_unique<QTemporaryFile>(
        QDir::tempPath() + QStringLiteral("/7zqt_nested_XXXXXX_") + QFileInfo(targetItem.name).fileName());
    tempFile->setAutoRemove(true);
    if (!tempFile->open())
    {
        if (errorMessage)
            *errorMessage = tempFile->errorString();
        return false;
    }
    const QString tempPath = tempFile->fileName();
    tempFile->close();

    QtArchiveCallbacks cb(d->rootFilePath, f->password, false, {}, passwordCb, {}, {});
    SingleFileExtractCallback *exSpec = new SingleFileExtractCallback(itemIndex, tempPath, &cb);
    CMyComPtr<IArchiveExtractCallback> exRef = exSpec;
    const UInt32 idx = itemIndex;
    const HRESULT exHr = parentArc.Archive->Extract(&idx, 1, 0, exRef);
    const Int32 opRes = exSpec->lastOpRes();
    exRef.Release();

    if (exHr != S_OK || opRes != NArchive::NExtract::NOperationResult::kOK)
    {
        if (errorMessage)
        {
            *errorMessage = cb.lastError().isEmpty()
                ? Internal::hresultToQString(exHr)
                : cb.lastError();
        }
        return false;
    }

    CCodecs *codecs = Internal::sharedCodecs();
    if (!codecs)
    {
        if (errorMessage)
            *errorMessage = QStringLiteral("7-Zip engine not initialized.");
        return false;
    }

    auto nestedLink = std::make_unique<CArchiveLink>();
    CObjectVector<COpenType> types;
    CIntVector excl;
    COpenOptions op;
    op.codecs = codecs;
    op.types = &types;
    op.excludedFormats = &excl;
    op.props = nullptr;
    op.filePath = Internal::qstringToUString(tempPath);

    QtArchiveCallbacks openCb(targetItem.path, QString(), false, {}, passwordCb, {}, {});
    const HRESULT openHr = nestedLink->Open_Strict(op, &openCb);
    if (openHr != S_OK || !nestedLink->IsOpen)
    {
        if (errorMessage)
        {
            *errorMessage = openCb.lastError().isEmpty()
                ? QStringLiteral("File is not a supported archive: %1").arg(targetItem.name)
                : openCb.lastError();
        }
        return false;
    }

    auto next = std::make_shared<ArchiveSession::Impl::Frame>();
    next->link = std::move(nestedLink);
    next->tempFile = std::move(tempFile);
    next->label = targetItem.name;
    next->password = openCb.password();
    d->frames.append(std::move(next));
    d->refreshItemsForTopFrame();
    return true;
}

bool ArchiveSession::openNestedByPath(const QString &itemPath,
                                      const PasswordCallback &passwordCb,
                                      QString *errorMessage)
{
    QMutexLocker locker(&d->mutex);
    const QString norm = Internal::normalizeArchiveSubPath(itemPath);
    const auto f = d->topFrame();
    if (!f)
    {
        if (errorMessage)
            *errorMessage = QStringLiteral("No open archive.");
        return false;
    }
    for (const ArchiveItem &it : f->items)
    {
        if (!it.isDir && (it.path == norm || it.name == norm))
            return openNested(it.index, passwordCb, errorMessage);
    }
    if (errorMessage)
        *errorMessage = QStringLiteral("Nested archive item not found: %1").arg(itemPath);
    return false;
}

bool ArchiveSession::closeNested(QString *errorMessage)
{
    QMutexLocker locker(&d->mutex);
    if (d->frames.size() <= 1)
    {
        if (errorMessage)
            *errorMessage = QStringLiteral("Already at top-level archive.");
        return false;
    }
    auto f = d->frames.takeLast();
    if (f && f->link)
    {
        f->link->Close();
        f->link->Release();
    }
    return true;
}

void ArchiveSession::close()
{
    QMutexLocker locker(&d->mutex);
    d->closeAll();
}

OperationResult ArchiveSession::extract(const ExtractOptions &options,
                                        const ProgressCallback &progressCb,
                                        const PasswordCallback &passwordCb,
                                        const OverwriteCallback &overwriteCb,
                                        const CancelToken &cancel)
{
    QMutexLocker locker(&d->mutex);
    OperationResult res;
    auto f = d->topFrame();
    if (!f || !f->link || !f->link->IsOpen)
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = QStringLiteral("No archive is open.");
        return res;
    }

    const CArc &arc = f->link->Arcs.Back();
    const CCodecs *codecs = Internal::sharedCodecs();
    if (!options.testMode && codecs && arc.FormatIndex >= 0 &&
        codecs->Formats[static_cast<unsigned>(arc.FormatIndex)].Flags_HashHandler())
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = QStringLiteral("Hash files can only be tested, not extracted.");
        return res;
    }

    QString effectiveOutDir = options.outputDir;
    if (!options.testMode && options.outDirMode != ExtractOutDirMode::Direct)
    {
        const QString arcBase = Internal::ustringToQString(arc.DefaultName);
        if (options.outDirMode == ExtractOutDirMode::AddArchiveName)
        {
            if (!effectiveOutDir.isEmpty() && !effectiveOutDir.endsWith(QLatin1Char('/')))
                effectiveOutDir.append(QLatin1Char('/'));
            effectiveOutDir += arcBase;
        }
        else if (options.outDirMode == ExtractOutDirMode::ReplaceAsterisk)
        {
            effectiveOutDir.replace(QLatin1Char('*'), arcBase);
        }
    }
    if (!options.testMode && effectiveOutDir.isEmpty())
        effectiveOutDir = QDir::currentPath();

    NExtract::NPathMode::EEnum pathMode = NExtract::NPathMode::kFullPaths;
    switch (options.pathMode)
    {
    case ExtractPathMode::FullPaths: pathMode = NExtract::NPathMode::kFullPaths; break;
    case ExtractPathMode::CurPaths: pathMode = NExtract::NPathMode::kCurPaths; break;
    case ExtractPathMode::NoPaths: pathMode = NExtract::NPathMode::kNoPaths; break;
    case ExtractPathMode::AbsPaths: pathMode = NExtract::NPathMode::kAbsPaths; break;
    }

    NExtract::NOverwriteMode::EEnum owMode = NExtract::NOverwriteMode::kAsk;
    if (options.assumeYes && options.overwriteMode == OverwriteMode::Ask)
    {
        owMode = NExtract::NOverwriteMode::kOverwrite;
    }
    else
    {
        switch (options.overwriteMode)
        {
        case OverwriteMode::Ask: owMode = NExtract::NOverwriteMode::kAsk; break;
        case OverwriteMode::Overwrite: owMode = NExtract::NOverwriteMode::kOverwrite; break;
        case OverwriteMode::Skip: owMode = NExtract::NOverwriteMode::kSkip; break;
        case OverwriteMode::Rename: owMode = NExtract::NOverwriteMode::kRename; break;
        case OverwriteMode::RenameExisting: owMode = NExtract::NOverwriteMode::kRenameExisting; break;
        }
    }

    // Handle ElimDup (eliminates duplicate top-level directory when extracting to folder with same name)
    UStringVector removePathParts;
    if (pathMode == NExtract::NPathMode::kCurPaths && !options.currentArchiveDirPrefix.isEmpty())
    {
        splitArcPathParts(options.currentArchiveDirPrefix, removePathParts);
    }
    else if (!options.testMode && options.elimDup && pathMode != NExtract::NPathMode::kAbsPaths &&
             options.currentArchiveDirPrefix.isEmpty())
    {
        const QString cleanOut = QDir::cleanPath(effectiveOutDir);
        const QString leafName = QFileInfo(cleanOut).fileName();
        if (!leafName.isEmpty() && !f->items.isEmpty())
        {
            bool allMatchLeaf = true;
            for (const ArchiveItem &it : f->items)
            {
                if (it.isDeleted || it.path.isEmpty())
                    continue;
                if (it.path == leafName)
                {
                    if (!it.isDir)
                    {
                        allMatchLeaf = false;
                        break;
                    }
                }
                else if (!it.path.startsWith(leafName + QLatin1Char('/')))
                {
                    allMatchLeaf = false;
                    break;
                }
            }
            if (allMatchLeaf)
            {
                effectiveOutDir = QFileInfo(cleanOut).absolutePath();
                if (effectiveOutDir.isEmpty())
                    effectiveOutDir = QStringLiteral("/");
            }
        }
    }

    if (!options.testMode && !effectiveOutDir.isEmpty())
    {
        if (!effectiveOutDir.endsWith(QLatin1Char('/')))
            effectiveOutDir.append(QLatin1Char('/'));
        QDir().mkpath(effectiveOutDir);
    }

    QList<quint32> selectedIndices;
    const bool useExplicitIndices = !options.itemIndices.isEmpty() || !options.includeWildcards.isEmpty() ||
                                    !options.currentArchiveDirPrefix.isEmpty();
    if (useExplicitIndices)
    {
        QStringList virtualDirs;
        if (options.itemIndices.isEmpty() && options.includeWildcards.isEmpty() &&
            !options.currentArchiveDirPrefix.isEmpty())
        {
            virtualDirs.append(options.currentArchiveDirPrefix);
        }
        d->collectIndicesForSelection(options.itemIndices, virtualDirs, options.includeWildcards,
                                      selectedIndices);
        if (selectedIndices.isEmpty())
        {
            res.ok = true;
            return res;
        }
    }

    const QString initPw = !options.password.isEmpty() ? options.password : f->password;
    QtArchiveCallbacks cb(d->rootFilePath, initPw, false, progressCb, passwordCb, overwriteCb, cancel);
    cb.setOperationName(options.testMode ? QStringLiteral("Testing") : QStringLiteral("Extracting"));

    QtFolderExtractCallback *folderCbSpec = new QtFolderExtractCallback(&cb);
    CMyComPtr<IFolderArchiveExtractCallback> folderCbRef = folderCbSpec;

    CArchiveExtractCallback *ecs = new CArchiveExtractCallback;
    CMyComPtr<IArchiveExtractCallback> ecsRef = ecs;

    ecs->InitForMulti(false, pathMode, owMode, NExtract::NZoneIdMode::kNone, false);
    CExtractNtOptions ntOpts;
    ntOpts.AltStreams.Val = options.extractAltStreams;
    ntOpts.AltStreams.Def = true;
    ntOpts.NtSecurity.Val = options.extractNtSecurity;
    ntOpts.NtSecurity.Def = true;
    ntOpts.SymLinks.Val = options.preserveSymLinks;
    ntOpts.SymLinks.Def = true;
    ntOpts.HardLinks.Val = options.preserveHardLinks;
    ntOpts.HardLinks.Def = true;
    ntOpts.PreserveATime = options.preserveATime;
    if (options.memLimitBytes > 0)
        ntOpts.MemLimit = options.memLimitBytes;

    const FString outDirF = options.testMode ? FString() : Internal::qstringToFString(effectiveOutDir);
    const UInt64 packTotal = arc.GetEstmatedPhySize();
    ecs->Init(ntOpts, nullptr, &arc, folderCbRef, false, options.testMode,
              outDirF, removePathParts, false, packTotal);
    cb.SetTotal(packTotal);

    if (!options.testMode)
    {
        if (useExplicitIndices)
        {
            CRecordVector<UInt32> vec;
            for (quint32 idx : selectedIndices)
                vec.Add(idx);
            ecs->PrepareHardLinks(&vec);
        }
        else
        {
            ecs->PrepareHardLinks(nullptr);
        }
    }

    HRESULT hr = S_OK;
    {
        CArchiveExtractCallback_Closer closer(ecs);
        if (useExplicitIndices)
        {
            CRecordVector<UInt32> vec;
            for (quint32 idx : selectedIndices)
                vec.Add(idx);
            hr = arc.Archive->Extract(vec.ConstData(), vec.Size(),
                                      BoolToInt(options.testMode), ecsRef);
        }
        else
        {
            hr = arc.Archive->Extract(nullptr, static_cast<UInt32>(static_cast<Int32>(-1)),
                                      BoolToInt(options.testMode), ecsRef);
        }
        const HRESULT closeHr = closer.Close();
        if (hr == S_OK)
            hr = closeHr;
    }

    cb.finishProgress();
    res.warnings = cb.warnings();
    res.failedFiles = cb.failedFiles();
    res.processedFiles = ecs->NumFiles;
    res.processedBytes = ecs->UnpackSize;

    if (hr == E_ABORT || cancel.isCancelled())
    {
        res.ok = false;
        res.cancelled = true;
        res.exitCode = 255;
        res.errorMessage = QStringLiteral("Operation cancelled.");
    }
    else if (hr != S_OK || !res.failedFiles.isEmpty())
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = cb.lastError().isEmpty() ? Internal::hresultToQString(hr) : cb.lastError();
    }
    else if (cb.passwordWasAsked() && !cb.password().isEmpty())
    {
        f->password = cb.password();
    }
    return res;
}

OperationResult ArchiveSession::test(const ExtractOptions &options,
                                     const ProgressCallback &progressCb,
                                     const PasswordCallback &passwordCb,
                                     const CancelToken &cancel)
{
    ExtractOptions opts = options;
    opts.testMode = true;
    return extract(opts, progressCb, passwordCb, {}, cancel);
}

OperationResult ArchiveSession::addFiles(const QStringList &localPaths,
                                         const CompressOptions &options,
                                         const ProgressCallback &progressCb,
                                         const PasswordCallback &passwordCb,
                                         const CancelToken &cancel)
{
    QMutexLocker locker(&d->mutex);
    OperationResult res;
    if (!canUpdate())
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = QStringLiteral("Archive format or current nesting level does not support updating.");
        return res;
    }

    CompressOptions opts = options;
    opts.archivePath = d->rootFilePath;
    if (opts.password.isEmpty() && !d->frames.isEmpty())
        opts.password = d->frames.first()->password;

    d->closeAll();
    locker.unlock();
    res = ArchiveService::instance().compress(opts, localPaths, progressCb, passwordCb, cancel);
    locker.relock();

    QString reopenErr;
    d->reopenRoot(passwordCb, &reopenErr);
    return res;
}

OperationResult ArchiveSession::deleteItems(const QList<quint32> &itemIndices,
                                            const QStringList &virtualDirPaths,
                                            const ProgressCallback &progressCb,
                                            const PasswordCallback &passwordCb,
                                            const CancelToken &cancel)
{
    QMutexLocker locker(&d->mutex);
    OperationResult res;
    if (!canUpdate())
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = QStringLiteral("Archive does not support deleting items.");
        return res;
    }

    auto f = d->topFrame();
    QList<quint32> expanded;
    d->collectIndicesForSelection(itemIndices, virtualDirPaths, {}, expanded);
    if (expanded.isEmpty())
    {
        res.ok = true;
        return res;
    }

    const CArc &arc = f->link->Arcs.Back();
    CMyComPtr<IOutArchive> outArchive;
    if (arc.Archive->QueryInterface(IID_IOutArchive, reinterpret_cast<void **>(&outArchive)) != S_OK || !outArchive)
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = QStringLiteral("Archive does not expose IOutArchive.");
        return res;
    }

    UInt32 numArcItems = 0;
    const HRESULT numHr = arc.Archive->GetNumberOfItems(&numArcItems);
    if (numHr != S_OK)
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = Internal::hresultToQString(numHr);
        return res;
    }

    QSet<quint32> toDelete(expanded.cbegin(), expanded.cend());
    CRecordVector<CUpdatePair2> updatePairs;
    for (UInt32 i = 0; i < numArcItems; ++i)
    {
        if (toDelete.contains(i))
            continue;
        CUpdatePair2 up;
        up.SetAs_NoChangeArcItem(i);
        updatePairs.Add(up);
    }

    bool anyEncrypted = f->link->PasswordWasAsked || !f->password.isEmpty();
    if (!anyEncrypted)
    {
        for (const ArchiveItem &it : f->items)
        {
            if (it.isEncrypted)
            {
                anyEncrypted = true;
                break;
            }
        }
    }

    QtArchiveCallbacks cb(d->rootFilePath, f->password, anyEncrypted, progressCb, passwordCb, {}, cancel);
    cb.setOperationName(QStringLiteral("Deleting"));

    CArchiveUpdateCallback *updateCbSpec = new CArchiveUpdateCallback;
    CMyComPtr<IArchiveUpdateCallback> updateCb = updateCbSpec;
    updateCbSpec->UpdatePairs = &updatePairs;
    updateCbSpec->Arc = &arc;
    updateCbSpec->Archive = arc.Archive;
    updateCbSpec->ArcFileName = ExtractFileNameFromPath(arc.Path);
    updateCbSpec->Callback = &cb;

    CWorkDirTempFile tempFile;
    const HRESULT createHr = tempFile.CreateTempFile(Internal::qstringToFString(d->rootFilePath));
    if (createHr != S_OK)
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = Internal::hresultToQString(createHr);
        return res;
    }

    const HRESULT updHr = outArchive->UpdateItems(tempFile.OutStream, updatePairs.Size(), updateCb);
    outArchive.Release();
    updateCb.Release();

    if (updHr != S_OK)
    {
        res.ok = false;
        res.cancelled = (updHr == E_ABORT || cancel.isCancelled());
        res.exitCode = res.cancelled ? 255 : 2;
        res.errorMessage = cb.lastError().isEmpty() ? Internal::hresultToQString(updHr) : cb.lastError();
        return res;
    }

    d->closeAll();
    const HRESULT moveHr = tempFile.MoveToOriginal(true);
    if (moveHr != S_OK)
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = Internal::hresultToQString(moveHr);
        return res;
    }

    cb.finishProgress();
    res.processedFiles = static_cast<quint64>(toDelete.size());

    QString reopenErr;
    d->reopenRoot(passwordCb, &reopenErr);
    return res;
}

OperationResult ArchiveSession::renameItem(quint32 itemIndex,
                                           const QString &oldPath,
                                           const QString &newName,
                                           const ProgressCallback &progressCb,
                                           const PasswordCallback &passwordCb,
                                           const CancelToken &cancel)
{
    QMutexLocker locker(&d->mutex);
    OperationResult res;
    if (!canUpdate())
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = QStringLiteral("Archive does not support renaming items.");
        return res;
    }
    if (newName.trimmed().isEmpty() || newName.contains(QLatin1Char('/')) || newName.contains(QLatin1Char('\\')))
    {
        res.ok = false;
        res.exitCode = 1;
        res.errorMessage = QStringLiteral("Invalid new item name: %1").arg(newName);
        return res;
    }

    auto f = d->topFrame();
    const CArc &arc = f->link->Arcs.Back();

    QString targetOldPath = Internal::normalizeArchiveSubPath(oldPath);
    if (targetOldPath.isEmpty() && itemIndex != UINT32_MAX)
    {
        ArchiveItem found;
        if (getItemByIndex(itemIndex, found))
            targetOldPath = found.path;
    }
    if (targetOldPath.isEmpty())
    {
        res.ok = false;
        res.exitCode = 1;
        res.errorMessage = QStringLiteral("Cannot resolve path of item to rename.");
        return res;
    }

    const int slash = targetOldPath.lastIndexOf(QLatin1Char('/'));
    const QString parentPrefix = (slash >= 0) ? targetOldPath.left(slash + 1) : QString();
    const QString targetNewPath = parentPrefix + newName;

    CMyComPtr<IOutArchive> outArchive;
    if (arc.Archive->QueryInterface(IID_IOutArchive, reinterpret_cast<void **>(&outArchive)) != S_OK || !outArchive)
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = QStringLiteral("Archive does not expose IOutArchive.");
        return res;
    }

    UInt32 numArcItems = 0;
    arc.Archive->GetNumberOfItems(&numArcItems);

    CRecordVector<CUpdatePair2> updatePairs;
    UStringVector newNames;
    int renamedCount = 0;

    for (UInt32 i = 0; i < numArcItems; ++i)
    {
        CUpdatePair2 up;
        up.SetAs_NoChangeArcItem(i);

        UString itemPathU;
        if (arc.GetItem_Path2(i, itemPathU) == S_OK)
        {
            const QString curPath = Internal::normalizeArchiveSubPath(Internal::ustringToQString(itemPathU));
            if (curPath == targetOldPath || curPath.startsWith(targetOldPath + QLatin1Char('/')))
            {
                up.NewProps = true;
                arc.IsItem_Anti(i, up.IsAnti);
                const QString suffix = curPath.mid(targetOldPath.length());
                const QString renamedFull = targetNewPath + suffix;
                up.NewNameIndex = static_cast<int>(newNames.Add(Internal::qstringToUString(renamedFull)));
                up.IsMainRenameItem = (curPath == targetOldPath);
                ++renamedCount;
            }
        }
        updatePairs.Add(up);
    }

    if (renamedCount == 0)
    {
        res.ok = false;
        res.exitCode = 1;
        res.errorMessage = QStringLiteral("Item not found in archive: %1").arg(targetOldPath);
        return res;
    }

    bool anyEncrypted = f->link->PasswordWasAsked || !f->password.isEmpty();
    if (!anyEncrypted)
    {
        for (const ArchiveItem &it : f->items)
        {
            if (it.isEncrypted)
            {
                anyEncrypted = true;
                break;
            }
        }
    }

    QtArchiveCallbacks cb(d->rootFilePath, f->password, anyEncrypted, progressCb, passwordCb, {}, cancel);
    cb.setOperationName(QStringLiteral("Renaming"));

    CArchiveUpdateCallback *updateCbSpec = new CArchiveUpdateCallback;
    CMyComPtr<IArchiveUpdateCallback> updateCb = updateCbSpec;
    updateCbSpec->UpdatePairs = &updatePairs;
    updateCbSpec->NewNames = &newNames;
    updateCbSpec->Arc = &arc;
    updateCbSpec->Archive = arc.Archive;
    updateCbSpec->ArcFileName = ExtractFileNameFromPath(arc.Path);
    updateCbSpec->Callback = &cb;

    CWorkDirTempFile tempFile;
    const HRESULT createHr = tempFile.CreateTempFile(Internal::qstringToFString(d->rootFilePath));
    if (createHr != S_OK)
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = Internal::hresultToQString(createHr);
        return res;
    }

    const HRESULT updHr = outArchive->UpdateItems(tempFile.OutStream, updatePairs.Size(), updateCb);
    outArchive.Release();
    updateCb.Release();

    if (updHr != S_OK)
    {
        res.ok = false;
        res.cancelled = (updHr == E_ABORT || cancel.isCancelled());
        res.exitCode = res.cancelled ? 255 : 2;
        res.errorMessage = cb.lastError().isEmpty() ? Internal::hresultToQString(updHr) : cb.lastError();
        return res;
    }

    d->closeAll();
    const HRESULT moveHr = tempFile.MoveToOriginal(true);
    if (moveHr != S_OK)
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = Internal::hresultToQString(moveHr);
        return res;
    }

    cb.finishProgress();
    res.processedFiles = static_cast<quint64>(renamedCount);

    QString reopenErr;
    d->reopenRoot(passwordCb, &reopenErr);
    return res;
}

OperationResult ArchiveSession::createDirectory(const QString &parentDirInArchive,
                                                const QString &newDirName,
                                                const ProgressCallback &progressCb,
                                                const PasswordCallback &passwordCb,
                                                const CancelToken &cancel)
{
    QMutexLocker locker(&d->mutex);
    OperationResult res;
    if (!canUpdate())
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = QStringLiteral("Archive does not support creating directories.");
        return res;
    }
    const QString cleanNewName = Internal::normalizeArchiveSubPath(newDirName);
    if (cleanNewName.isEmpty())
    {
        res.ok = false;
        res.exitCode = 1;
        res.errorMessage = QStringLiteral("Directory name cannot be empty.");
        return res;
    }

    auto f = d->topFrame();
    const CArc &arc = f->link->Arcs.Back();
    CMyComPtr<IOutArchive> outArchive;
    if (arc.Archive->QueryInterface(IID_IOutArchive, reinterpret_cast<void **>(&outArchive)) != S_OK || !outArchive)
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = QStringLiteral("Archive does not expose IOutArchive.");
        return res;
    }

    UInt32 numArcItems = 0;
    arc.Archive->GetNumberOfItems(&numArcItems);

    CRecordVector<CUpdatePair2> updatePairs;
    for (UInt32 i = 0; i < numArcItems; ++i)
    {
        CUpdatePair2 up;
        up.SetAs_NoChangeArcItem(i);
        updatePairs.Add(up);
    }

    CUpdatePair2 dirUp;
    dirUp.Construct();
    dirUp.NewData = true;
    dirUp.NewProps = true;
    dirUp.UseArcProps = false;
    dirUp.DirIndex = 0;
    updatePairs.Add(dirUp);

    const QString parentNorm = Internal::normalizeArchiveSubPath(parentDirInArchive);
    const QString fullRelPath = parentNorm.isEmpty() ? cleanNewName : (parentNorm + QLatin1Char('/') + cleanNewName);

    CDirItems dirItems;
    CDirItem di;
    di.SetAsDir();
    di.Size = 0;
    di.Name = Internal::qstringToUString(fullRelPath);
    struct timespec nowTs{};
    ::clock_gettime(CLOCK_REALTIME, &nowTs);
    di.CTime = nowTs;
    di.ATime = nowTs;
    di.MTime = nowTs;
    dirItems.Items.Add(di);

    bool anyEncrypted = f->link->PasswordWasAsked || !f->password.isEmpty();
    if (!anyEncrypted)
    {
        for (const ArchiveItem &it : f->items)
        {
            if (it.isEncrypted)
            {
                anyEncrypted = true;
                break;
            }
        }
    }

    QtArchiveCallbacks cb(d->rootFilePath, f->password, anyEncrypted, progressCb, passwordCb, {}, cancel);
    cb.setOperationName(QStringLiteral("Creating folder"));

    CArchiveUpdateCallback *updateCbSpec = new CArchiveUpdateCallback;
    CMyComPtr<IArchiveUpdateCallback> updateCb = updateCbSpec;
    updateCbSpec->Callback = &cb;
    updateCbSpec->DirItems = &dirItems;
    updateCbSpec->UpdatePairs = &updatePairs;
    updateCbSpec->Arc = &arc;
    updateCbSpec->Archive = arc.Archive;
    updateCbSpec->ArcFileName = ExtractFileNameFromPath(arc.Path);

    CWorkDirTempFile tempFile;
    const HRESULT createHr = tempFile.CreateTempFile(Internal::qstringToFString(d->rootFilePath));
    if (createHr != S_OK)
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = Internal::hresultToQString(createHr);
        return res;
    }

    const HRESULT updHr = outArchive->UpdateItems(tempFile.OutStream, updatePairs.Size(), updateCb);
    outArchive.Release();
    updateCb.Release();

    if (updHr != S_OK)
    {
        res.ok = false;
        res.cancelled = (updHr == E_ABORT || cancel.isCancelled());
        res.exitCode = res.cancelled ? 255 : 2;
        res.errorMessage = cb.lastError().isEmpty() ? Internal::hresultToQString(updHr) : cb.lastError();
        return res;
    }

    d->closeAll();
    const HRESULT moveHr = tempFile.MoveToOriginal(true);
    if (moveHr != S_OK)
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = Internal::hresultToQString(moveHr);
        return res;
    }

    cb.finishProgress();
    res.processedFiles = 1;

    QString reopenErr;
    d->reopenRoot(passwordCb, &reopenErr);
    return res;
}

OperationResult ArchiveSession::updateItemFromFile(quint32 itemIndex,
                                                   const QString &archiveItemPath,
                                                   const QString &localFilePath,
                                                   const ProgressCallback &progressCb,
                                                   const PasswordCallback &passwordCb,
                                                   const CancelToken &cancel)
{
    QMutexLocker locker(&d->mutex);
    OperationResult res;
    if (!canUpdate())
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = QStringLiteral("Archive does not support updating items.");
        return res;
    }

    auto f = d->topFrame();
    const CArc &arc = f->link->Arcs.Back();

    quint32 targetIdx = itemIndex;
    if (targetIdx == UINT32_MAX && !archiveItemPath.isEmpty())
    {
        const QString norm = Internal::normalizeArchiveSubPath(archiveItemPath);
        for (const ArchiveItem &it : f->items)
        {
            if (!it.isDir && it.path == norm)
            {
                targetIdx = it.index;
                break;
            }
        }
    }
    if (targetIdx == UINT32_MAX)
    {
        res.ok = false;
        res.exitCode = 1;
        res.errorMessage = QStringLiteral("Target archive item not found: %1").arg(archiveItemPath);
        return res;
    }

    CDirItems dirItems;
    FStringVector filePaths;
    filePaths.Add(Internal::qstringToFString(localFilePath));
    dirItems.EnumerateItems2(FString(), UString(), filePaths, nullptr);
    if (dirItems.Items.Size() != 1)
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = QStringLiteral("Cannot read replacement file: %1").arg(localFilePath);
        return res;
    }

    CMyComPtr<IOutArchive> outArchive;
    if (arc.Archive->QueryInterface(IID_IOutArchive, reinterpret_cast<void **>(&outArchive)) != S_OK || !outArchive)
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = QStringLiteral("Archive does not expose IOutArchive.");
        return res;
    }

    UInt32 numArcItems = 0;
    arc.Archive->GetNumberOfItems(&numArcItems);

    CRecordVector<CUpdatePair2> updatePairs;
    for (UInt32 i = 0; i < numArcItems; ++i)
    {
        CUpdatePair2 up;
        up.SetAs_NoChangeArcItem(i);
        if (i == targetIdx)
        {
            up.DirIndex = 0;
            up.NewData = true;
            up.NewProps = true;
            up.UseArcProps = false;
        }
        updatePairs.Add(up);
    }

    bool anyEncrypted = f->link->PasswordWasAsked || !f->password.isEmpty();
    if (!anyEncrypted)
    {
        for (const ArchiveItem &it : f->items)
        {
            if (it.isEncrypted)
            {
                anyEncrypted = true;
                break;
            }
        }
    }

    QtArchiveCallbacks cb(d->rootFilePath, f->password, anyEncrypted, progressCb, passwordCb, {}, cancel);
    cb.setOperationName(QStringLiteral("Updating"));

    CArchiveUpdateCallback *updateCbSpec = new CArchiveUpdateCallback;
    CMyComPtr<IArchiveUpdateCallback> updateCb = updateCbSpec;
    updateCbSpec->DirItems = &dirItems;
    updateCbSpec->Callback = &cb;
    updateCbSpec->UpdatePairs = &updatePairs;
    updateCbSpec->Arc = &arc;
    updateCbSpec->Archive = arc.Archive;
    updateCbSpec->ArcFileName = ExtractFileNameFromPath(arc.Path);
    updateCbSpec->KeepOriginalItemNames = true;

    CWorkDirTempFile tempFile;
    const HRESULT createHr = tempFile.CreateTempFile(Internal::qstringToFString(d->rootFilePath));
    if (createHr != S_OK)
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = Internal::hresultToQString(createHr);
        return res;
    }

    const HRESULT updHr = outArchive->UpdateItems(tempFile.OutStream, updatePairs.Size(), updateCb);
    outArchive.Release();
    updateCb.Release();

    if (updHr != S_OK)
    {
        res.ok = false;
        res.cancelled = (updHr == E_ABORT || cancel.isCancelled());
        res.exitCode = res.cancelled ? 255 : 2;
        res.errorMessage = cb.lastError().isEmpty() ? Internal::hresultToQString(updHr) : cb.lastError();
        return res;
    }

    d->closeAll();
    const HRESULT moveHr = tempFile.MoveToOriginal(true);
    if (moveHr != S_OK)
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = Internal::hresultToQString(moveHr);
        return res;
    }

    cb.finishProgress();
    res.processedFiles = 1;

    QString reopenErr;
    d->reopenRoot(passwordCb, &reopenErr);
    return res;
}

struct ArchiveService::Impl
{
};

ArchiveService::ArchiveService()
    : d(std::make_unique<Impl>())
{
}

ArchiveService::~ArchiveService() = default;

ArchiveService &ArchiveService::instance()
{
    static ArchiveService inst;
    return inst;
}

void ArchiveService::setSevenZipLibraryPath(const QString &path)
{
    QMutexLocker locker(&g_engineMutex);
    if (g_customLibraryPath != path)
    {
        g_customLibraryPath = path;
        if (g_codecs)
            shutdownEngineLocked();
    }
}

QString ArchiveService::sevenZipLibraryPath() const
{
    QMutexLocker locker(&g_engineMutex);
    return g_customLibraryPath;
}

bool ArchiveService::initialize(QString *errorMessage)
{
    QMutexLocker locker(&g_engineMutex);
    static bool s_crcInitialized = false;
    if (!s_crcInitialized)
    {
        CrcGenerateTable();
        s_crcInitialized = true;
    }
    if (g_codecs && !g_codecs->Formats.IsEmpty())
        return true;

    shutdownEngineLocked();

    const QString resolvedSo = resolveSevenZipSoPath(g_customLibraryPath);
    if (resolvedSo.isEmpty())
    {
        if (errorMessage)
            *errorMessage = QStringLiteral("Could not locate 7z.so shared library.");
        return false;
    }

    const QFileInfo soFi(resolvedSo);
    Internal::setModuleDirOverride(soFi.absolutePath());

    g_codecs = new CCodecs;
    g_ExternalCodecs.GetCodecs = g_codecs;
    g_ExternalCodecs.GetHashers = g_codecs;
    g_codecsReleaser.Set(g_codecs);

    HRESULT hr = S_OK;
    if (soFi.fileName() == QStringLiteral("7z.so"))
    {
        hr = g_codecs->Load();
    }
    else
    {
        bool loadedOk = false;
        hr = g_codecs->LoadDll(Internal::qstringToFString(resolvedSo), false, &loadedOk);
        if (hr == S_OK && loadedOk)
        {
            g_codecs->NeedSetLibCodecs = false;
            g_codecs->Formats.Sort();
        }
        else if (hr == S_OK && !loadedOk)
        {
            hr = E_FAIL;
        }
    }

    if (hr != S_OK || g_codecs->Formats.IsEmpty())
    {
        UString errU;
        g_codecs->GetCodecsErrorMessage(errU);
        const QString detail = Internal::ustringToQString(errU).trimmed();
        if (errorMessage)
        {
            *errorMessage = detail.isEmpty()
                ? QStringLiteral("Failed to load 7z.so from %1").arg(resolvedSo)
                : detail;
        }
        shutdownEngineLocked();
        return false;
    }

    if (g_ExternalCodecs.Load() != S_OK)
    {
        if (errorMessage)
            *errorMessage = QStringLiteral("Failed to initialize external codecs from %1").arg(resolvedSo);
        shutdownEngineLocked();
        return false;
    }
    g_ExternalCodecs_Ptr = &g_ExternalCodecs;
    g_loadedLibraryPath = resolvedSo;
    return true;
}

bool ArchiveService::isLoaded() const
{
    QMutexLocker locker(&g_engineMutex);
    return g_codecs != nullptr && !g_codecs->Formats.IsEmpty();
}

QString ArchiveService::loadedLibraryPath() const
{
    QMutexLocker locker(&g_engineMutex);
    return g_loadedLibraryPath;
}

QString ArchiveService::engineVersion() const
{
    return QStringLiteral(MY_VERSION_NUMBERS);
}

QString ArchiveService::engineCopyright() const
{
    return QStringLiteral(MY_COPYRIGHT_DATE);
}

QList<ArchiveFormatInfo> ArchiveService::supportedFormats() const
{
    QMutexLocker locker(&g_engineMutex);
    QList<ArchiveFormatInfo> out;
    if (!const_cast<ArchiveService *>(this)->initialize(nullptr))
        return out;

    for (unsigned i = 0; i < g_codecs->Formats.Size(); ++i)
    {
        const CArcInfoEx &ai = g_codecs->Formats[i];
        ArchiveFormatInfo info;
        info.formatIndex = static_cast<int>(i);
        info.name = Internal::ustringToQString(ai.Name);
        info.primaryExtension = Internal::ustringToQString(ai.GetMainExt());
        for (unsigned e = 0; e < ai.Exts.Size(); ++e)
        {
            const QString ext = Internal::ustringToQString(ai.Exts[e].Ext);
            const QString addExt = Internal::ustringToQString(ai.Exts[e].AddExt);
            if (!ext.isEmpty())
                info.extensions.append(ext);
            if (!addExt.isEmpty())
                info.addExtensions.append(addExt);
        }
        info.updateEnabled = ai.UpdateEnabled;
        info.keepName = ai.Flags_KeepName();
        info.supportsAltStreams = ai.Flags_AltStreams();
        info.supportsNtSecurity = ai.Flags_NtSecurity();
        info.supportsSymLinks = ai.Flags_SymLinks();
        info.supportsHardLinks = ai.Flags_HardLinks();
        info.isHashHandler = ai.Flags_HashHandler();
        info.flags = ai.Flags;
        info.timeFlags = ai.TimeFlags;
        info.classId = QByteArray(reinterpret_cast<const char *>(&ai.ClassID), sizeof(GUID));
        out.append(info);
    }
    return out;
}

QList<CodecMethodInfo> ArchiveService::supportedCodecs() const
{
    QMutexLocker locker(&g_engineMutex);
    QList<CodecMethodInfo> out;
    if (!const_cast<ArchiveService *>(this)->initialize(nullptr))
        return out;

    ICompressCodecsInfo *codecsInfo = g_codecs;
    UInt32 numMethods = 0;
    if (!codecsInfo || codecsInfo->GetNumMethods(&numMethods) != S_OK)
        return out;

    for (UInt32 i = 0; i < numMethods; ++i)
    {
        CodecMethodInfo info;
        info.codecIndex = static_cast<int>(i);
        UInt64 id = 0;
        if (g_codecs->GetCodec_Id(i, id) == S_OK)
            info.id = id;
        info.name = Internal::astringToQString(g_codecs->GetCodec_Name(i));
        info.encoderAssigned = g_codecs->GetCodec_EncoderIsAssigned(i);
        info.decoderAssigned = g_codecs->GetCodec_DecoderIsAssigned(i);
        bool isFilterAssigned = false;
        info.isFilter = g_codecs->GetCodec_IsFilter(i, isFilterAssigned);
        info.numPackStreams = g_codecs->GetCodec_NumStreams(i);
        {
            CPropVariant prop;
            if (codecsInfo->GetProperty(i, NMethodPropID::kUnpackStreams, &prop) == S_OK && prop.vt == VT_UI4)
                info.numUnpackStreams = prop.ulVal;
        }
        {
            CPropVariant prop;
            if (codecsInfo->GetProperty(i, NMethodPropID::kDescription, &prop) == S_OK && prop.vt == VT_BSTR)
                info.description = QString::fromWCharArray(prop.bstrVal);
        }
        out.append(info);
    }
    return out;
}

QStringList ArchiveService::supportedHashMethods() const
{
    return HashService::instance().availableAlgorithms();
}

FormatCapabilities ArchiveService::formatCapabilities(const QString &formatName, bool sfxMode) const
{
    FormatCapabilities cap;
    cap.formatName = formatName;
    const QString lower = formatName.trimmed().toLower();

    for (const ArchiveFormatInfo &f : supportedFormats())
    {
        if (f.name.compare(formatName, Qt::CaseInsensitive) == 0)
        {
            cap.formatName = f.name;
            cap.canCreate = f.updateEnabled;
            cap.supportsAltStreams = f.supportsAltStreams;
            cap.supportsNtSecurity = f.supportsNtSecurity;
            cap.supportsSymLinks = f.supportsSymLinks;
            cap.supportsHardLinks = f.supportsHardLinks;
            break;
        }
    }

    if (lower == QStringLiteral("7z"))
    {
        cap.canCreate = true;
        cap.supportsSolid = true;
        cap.supportsMultiThread = true;
        cap.supportsEncrypt = true;
        cap.supportsEncryptFileNames = true;
        cap.supportsSfx = true;
        cap.supportsMemUse = true;
        cap.supportsFilter = true;
        cap.defaultMethod = QStringLiteral("LZMA2");
        cap.compressionMethods = sfxMode
            ? QStringList{QStringLiteral("Copy"), QStringLiteral("LZMA"), QStringLiteral("LZMA2"), QStringLiteral("PPMd")}
            : QStringList{QStringLiteral("LZMA2"), QStringLiteral("LZMA"), QStringLiteral("PPMd"),
                          QStringLiteral("BZip2"), QStringLiteral("Deflate"), QStringLiteral("Deflate64"),
                          QStringLiteral("Copy")};
        cap.encryptionMethods = {QStringLiteral("AES-256")};
        cap.supportedLevels = {0, 1, 3, 5, 7, 9};
    }
    else if (lower == QStringLiteral("zip"))
    {
        cap.canCreate = true;
        cap.supportsMultiThread = true;
        cap.supportsEncrypt = true;
        cap.supportsMemUse = true;
        cap.defaultMethod = QStringLiteral("Deflate");
        cap.compressionMethods = {QStringLiteral("Deflate"), QStringLiteral("Deflate64"),
                                  QStringLiteral("BZip2"), QStringLiteral("LZMA"), QStringLiteral("PPMd")};
        cap.encryptionMethods = {QStringLiteral("ZipCrypto"), QStringLiteral("AES-256")};
        cap.supportedLevels = {0, 1, 3, 5, 7, 9};
    }
    else if (lower == QStringLiteral("tar"))
    {
        cap.canCreate = true;
        cap.defaultMethod = QStringLiteral("GNU");
        cap.compressionMethods = {QStringLiteral("GNU"), QStringLiteral("POSIX")};
        cap.supportedLevels = {0};
    }
    else if (lower == QStringLiteral("gzip"))
    {
        cap.canCreate = true;
        cap.defaultMethod = QStringLiteral("Deflate");
        cap.compressionMethods = {QStringLiteral("Deflate")};
        cap.supportedLevels = {1, 5, 7, 9};
    }
    else if (lower == QStringLiteral("bzip2"))
    {
        cap.canCreate = true;
        cap.supportsMultiThread = true;
        cap.supportsMemUse = true;
        cap.defaultMethod = QStringLiteral("BZip2");
        cap.compressionMethods = {QStringLiteral("BZip2")};
        cap.supportedLevels = {1, 3, 5, 7, 9};
    }
    else if (lower == QStringLiteral("xz"))
    {
        cap.canCreate = true;
        cap.supportsSolid = true;
        cap.supportsMultiThread = true;
        cap.supportsMemUse = true;
        cap.supportsFilter = true;
        cap.defaultMethod = QStringLiteral("LZMA2");
        cap.compressionMethods = {QStringLiteral("LZMA2")};
        cap.supportedLevels = {0, 1, 3, 5, 7, 9};
    }
    else if (lower == QStringLiteral("wim"))
    {
        cap.canCreate = true;
        cap.defaultMethod = QStringLiteral("Copy");
        cap.compressionMethods = {QStringLiteral("Copy")};
        cap.supportedLevels = {0};
    }
    return cap;
}

QStringList ArchiveService::availableCompressionMethods(const QString &formatName, bool sfxMode) const
{
    return formatCapabilities(formatName, sfxMode).compressionMethods;
}

QStringList ArchiveService::availableEncryptionMethods(const QString &formatName) const
{
    return formatCapabilities(formatName, false).encryptionMethods;
}

bool ArchiveService::formatSupportsUpdate(const QString &formatName) const
{
    return formatCapabilities(formatName, false).canCreate;
}

QString ArchiveService::detectFormatForPath(const QString &filePath) const
{
    QMutexLocker locker(&g_engineMutex);
    if (!const_cast<ArchiveService *>(this)->initialize(nullptr))
        return QString();
    const int idx = g_codecs->FindFormatForArchiveName(Internal::qstringToUString(filePath));
    if (idx < 0)
        return QString();
    return Internal::ustringToQString(g_codecs->Formats[static_cast<unsigned>(idx)].Name);
}

bool ArchiveService::estimateCompressionMemory(const CompressOptions &options,
                                               quint64 &compressMemBytes,
                                               quint64 &decompressMemBytes)
{
    compressMemBytes = 0;
    decompressMemBytes = 0;

    const int level = options.level >= 0 ? options.level : 5;
    if (level == 0)
    {
        compressMemBytes = 1ULL << 20;
        decompressMemBytes = 1ULL << 20;
        return true;
    }

    const quint32 hw = qMax<quint32>(1, NWindows::NSystem::GetNumberOfProcessors());
    const quint32 numThreads = options.numThreads > 0 ? options.numThreads : hw;

    QString method = options.method.trimmed().toLower();
    const QString fmt = options.formatName.trimmed().toLower();
    if (method.isEmpty())
    {
        if (fmt == QStringLiteral("7z") || fmt == QStringLiteral("xz"))
            method = QStringLiteral("lzma2");
        else if (fmt == QStringLiteral("zip") || fmt == QStringLiteral("gzip"))
            method = QStringLiteral("deflate");
        else if (fmt == QStringLiteral("bzip2"))
            method = QStringLiteral("bzip2");
        else if (fmt == QStringLiteral("tar") || fmt == QStringLiteral("wim"))
            method = QStringLiteral("copy");
    }

    quint64 dict = options.dictionarySize;
    if (dict == 0)
    {
        if (method == QStringLiteral("lzma") || method == QStringLiteral("lzma2"))
        {
            if (level <= 1) dict = 64ULL << 10;
            else if (level <= 3) dict = 1ULL << 20;
            else if (level <= 5) dict = 16ULL << 20;
            else if (level <= 7) dict = 32ULL << 20;
            else dict = 64ULL << 20;
        }
        else if (method == QStringLiteral("ppmd"))
        {
            if (level <= 3) dict = 4ULL << 20;
            else if (level <= 5) dict = 16ULL << 20;
            else if (level <= 7) dict = 64ULL << 20;
            else dict = 192ULL << 20;
        }
    }

    if (method == QStringLiteral("copy"))
    {
        compressMemBytes = 1ULL << 20;
        decompressMemBytes = 1ULL << 20;
        return true;
    }
    if (method == QStringLiteral("deflate") || method == QStringLiteral("deflate64"))
    {
        compressMemBytes = (4ULL << 20) * (fmt == QStringLiteral("zip") && numThreads > 1 ? numThreads : 1);
        decompressMemBytes = 2ULL << 20;
        return true;
    }
    if (method == QStringLiteral("bzip2"))
    {
        compressMemBytes = (10ULL << 20) * numThreads;
        decompressMemBytes = 7ULL << 20;
        return true;
    }
    if (method == QStringLiteral("ppmd"))
    {
        decompressMemBytes = dict + (2ULL << 20);
        compressMemBytes = decompressMemBytes * (fmt == QStringLiteral("zip") ? numThreads : 1);
        return true;
    }

    // LZMA / LZMA2
    static constexpr quint64 kLzmaMaxDict = 15ULL << 28;
    const quint32 d32 = static_cast<quint32>(qMin<quint64>(dict, kLzmaMaxDict));
    quint32 hs = d32 > 1 ? (d32 - 1) : 1;
    hs |= (hs >> 1);
    hs |= (hs >> 2);
    hs |= (hs >> 4);
    hs |= (hs >> 8);
    hs >>= 1;
    if (hs >= (1U << 24))
        hs >>= 1;
    hs |= (1U << 16) - 1;
    if (level < 5)
        hs |= (256U << 10) - 1;
    hs++;

    quint64 size1 = static_cast<quint64>(hs) * 4ULL + static_cast<quint64>(d32) * (level >= 5 ? 8ULL : 4ULL) + (2ULL << 20);
    quint32 threadsPerBlock = 1;
    if (numThreads > 1 && level >= 5)
    {
        size1 += (6ULL << 20);
        threadsPerBlock = 2;
    }
    const quint32 blockThreads = qMax<quint32>(1, numThreads / threadsPerBlock);
    const quint64 blockMem = static_cast<quint64>(d32) + (1ULL << 16) + (threadsPerBlock > 1 ? (1ULL << 20) : 0ULL);
    compressMemBytes = static_cast<quint64>(blockThreads) * (size1 + blockMem + (blockMem >> 1));
    decompressMemBytes = static_cast<quint64>(d32) + (2ULL << 20);
    return true;
}

std::shared_ptr<ArchiveSession> ArchiveService::openArchive(const ArchiveOpenOptions &options,
                                                            const ProgressCallback &progressCb,
                                                            const PasswordCallback &passwordCb,
                                                            const CancelToken &cancel,
                                                            QString *errorMessage)
{
    if (!initialize(errorMessage))
        return nullptr;

    CCodecs *codecs = nullptr;
    {
        QMutexLocker locker(&g_engineMutex);
        codecs = g_codecs;
    }

    auto arcLink = std::make_unique<CArchiveLink>();
    CObjectVector<COpenType> types;
    if (!options.formatOverride.trimmed().isEmpty())
    {
        if (!ParseOpenTypes(*codecs, Internal::qstringToUString(options.formatOverride.trimmed()), types))
        {
            if (errorMessage)
                *errorMessage = QStringLiteral("Unsupported archive format override: %1").arg(options.formatOverride);
            return nullptr;
        }
    }

    CIntVector excl;
    COpenOptions op;
    op.codecs = codecs;
    op.types = &types;
    op.excludedFormats = &excl;
    op.props = nullptr;
    op.filePath = Internal::qstringToUString(options.archivePath);

    QtArchiveCallbacks cb(options.archivePath, options.password, false, progressCb, passwordCb, {}, cancel);
    cb.setOperationName(QStringLiteral("Opening"));

    const HRESULT hr = arcLink->Open_Strict(op, &cb);
    if (hr != S_OK || !arcLink->IsOpen)
    {
        if (errorMessage)
        {
            QString msg = cb.lastError();
            if (msg.isEmpty() && !arcLink->NonOpen_ErrorInfo.ErrorMessage.IsEmpty())
                msg = Internal::ustringToQString(arcLink->NonOpen_ErrorInfo.ErrorMessage);
            if (msg.isEmpty())
                msg = Internal::hresultToQString(hr == S_FALSE ? E_FAIL : hr);
            *errorMessage = msg;
        }
        return nullptr;
    }

    auto impl = std::make_unique<ArchiveSession::Impl>();
    impl->rootFilePath = options.archivePath;
    impl->formatOverride = options.formatOverride;
    impl->allowSfxSearch = options.allowSfxSearch;

    auto root = std::make_shared<ArchiveSession::Impl::Frame>();
    root->link = std::move(arcLink);
    root->label = options.archivePath;
    root->password = cb.password();
    impl->frames.append(std::move(root));
    impl->refreshItemsForTopFrame();

    std::shared_ptr<ArchiveSession> session(new ArchiveSession(std::move(impl)));
    for (const QString &subPath : options.subArchivePath)
    {
        if (!session->openNestedByPath(subPath, passwordCb, errorMessage))
            return nullptr;
    }
    return session;
}

OperationResult ArchiveService::listArchive(const ArchiveOpenOptions &options,
                                            ArchiveInfo &outInfo,
                                            QList<ArchiveItem> &outItems,
                                            const PasswordCallback &passwordCb,
                                            const CancelToken &cancel)
{
    OperationResult res;
    QString err;
    auto session = openArchive(options, {}, passwordCb, cancel, &err);
    if (!session)
    {
        res.ok = false;
        res.cancelled = cancel.isCancelled();
        res.exitCode = res.cancelled ? 255 : 2;
        res.errorMessage = err;
        return res;
    }
    outInfo = session->info();
    outItems = session->listAllItems();
    return res;
}

OperationResult ArchiveService::extract(const QString &archivePath,
                                        const ExtractOptions &options,
                                        const ProgressCallback &progressCb,
                                        const PasswordCallback &passwordCb,
                                        const OverwriteCallback &overwriteCb,
                                        const CancelToken &cancel)
{
    OperationResult res;
    ArchiveOpenOptions openOpts;
    openOpts.archivePath = archivePath;
    openOpts.password = options.password;

    QString err;
    auto session = openArchive(openOpts, progressCb, passwordCb, cancel, &err);
    if (!session)
    {
        res.ok = false;
        res.cancelled = cancel.isCancelled();
        res.exitCode = res.cancelled ? 255 : 2;
        res.errorMessage = err;
        return res;
    }
    return session->extract(options, progressCb, passwordCb, overwriteCb, cancel);
}

OperationResult ArchiveService::test(const QString &archivePath,
                                     const ExtractOptions &options,
                                     const ProgressCallback &progressCb,
                                     const PasswordCallback &passwordCb,
                                     const CancelToken &cancel)
{
    ExtractOptions opts = options;
    opts.testMode = true;
    return extract(archivePath, opts, progressCb, passwordCb, {}, cancel);
}

OperationResult ArchiveService::compress(const CompressOptions &options,
                                         const QStringList &inputPaths,
                                         const ProgressCallback &progressCb,
                                         const PasswordCallback &passwordCb,
                                         const CancelToken &cancel)
{
    OperationResult res;
    QString initErr;
    if (!initialize(&initErr))
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = initErr;
        return res;
    }

    if (inputPaths.isEmpty())
    {
        res.ok = false;
        res.exitCode = 1;
        res.errorMessage = QStringLiteral("No input files specified.");
        return res;
    }

    CCodecs *codecs = Internal::sharedCodecs();
    CUpdateOptions uo;

    QString targetArcPath = options.archivePath;
    QString fmtName = options.formatName.trimmed();
    if (fmtName.isEmpty())
        fmtName = detectFormatForPath(targetArcPath);
    if (fmtName.isEmpty())
        fmtName = QStringLiteral("7z");

    const int fmtIdx = codecs->FindOutFormatFromName(Internal::qstringToUString(fmtName));
    if (fmtIdx < 0)
    {
        res.ok = false;
        res.exitCode = 1;
        res.errorMessage = QStringLiteral("Unsupported output archive format: %1").arg(fmtName);
        return res;
    }

    const CArcInfoEx &arcInfo = codecs->Formats[static_cast<unsigned>(fmtIdx)];

    uo.MethodMode.Type = COpenType();
    uo.MethodMode.Type_Defined = true;
    uo.MethodMode.Type.FormatIndex = fmtIdx;

    buildPropertiesFromCompressOptions(options, arcInfo, uo.MethodMode.Properties);

    const QString mainExt = Internal::ustringToQString(arcInfo.GetMainExt());
    QString matchedExt;
    for (unsigned ei = 0; ei < arcInfo.Exts.Size(); ++ei)
    {
        const QString ext = Internal::ustringToQString(arcInfo.Exts[ei].Ext);
        if (!ext.isEmpty() && targetArcPath.endsWith(QLatin1Char('.') + ext, Qt::CaseInsensitive))
        {
            matchedExt = ext;
            break;
        }
    }

    uo.ArchivePath = CArchivePath();
    uo.ArchivePath.VolExtension = arcInfo.GetMainExt();
    if (!matchedExt.isEmpty())
    {
        uo.ArchivePath.BaseExtension = Internal::qstringToUString(matchedExt);
        uo.ArchivePath.ParseFromPath(Internal::qstringToUString(targetArcPath), k_ArcNameMode_Smart);
    }
    else
    {
        uo.ArchivePath.BaseExtension = arcInfo.GetMainExt();
        uo.ArchivePath.ParseFromPath(Internal::qstringToUString(targetArcPath), k_ArcNameMode_Add);
        targetArcPath = Internal::ustringToQString(uo.ArchivePath.GetFinalPath());
    }

    uo.SfxMode = options.sfxMode;
    if (!options.sfxModulePath.isEmpty())
        uo.SfxModule = Internal::qstringToFString(options.sfxModulePath);
    uo.OpenShareForWrite = options.openShareForWrite;
    uo.DeleteAfterCompressing = options.deleteAfterCompression;
    uo.SetArcMTime = options.setArchiveMTime;
    uo.PreserveATime = options.preserveATime;
    uo.SymLinks.Val = options.storeSymLinks;
    uo.SymLinks.Def = true;
    uo.HardLinks.Val = options.storeHardLinks;
    uo.HardLinks.Def = true;
    uo.AltStreams.Val = options.storeAltStreams;
    uo.AltStreams.Def = true;
    uo.NtSecurity.Val = options.storeNtSecurity;
    uo.NtSecurity.Def = true;
    uo.StoreOwnerId.Val = options.storeOwnerId;
    uo.StoreOwnerId.Def = options.storeOwnerId;
    uo.StoreOwnerName.Val = options.storeOwnerName;
    uo.StoreOwnerName.Def = options.storeOwnerName;

    switch (options.pathMode)
    {
    case CompressPathMode::Relative: uo.PathMode = NWildcard::k_RelatPath; break;
    case CompressPathMode::Full: uo.PathMode = NWildcard::k_FullPath; break;
    case CompressPathMode::Absolute: uo.PathMode = NWildcard::k_AbsPath; break;
    }

    for (quint64 vs : options.volumeSizes)
    {
        if (vs > 0)
            uo.VolumesSizes.Add(vs);
    }

    if (!options.workingDir.isEmpty())
    {
        uo.WorkingDir = Internal::qstringToFString(options.workingDir);
    }
    else
    {
        const QString resolvedWork = SettingsService::instance().resolveWorkingDir(targetArcPath);
        if (!resolvedWork.isEmpty())
            uo.WorkingDir = Internal::qstringToFString(resolvedWork);
    }

    CUpdateArchiveCommand cmd;
    cmd.UserArchivePath = Internal::qstringToUString(targetArcPath);
    cmd.ArchivePath = uo.ArchivePath;
    cmd.ActionSet = *actionSetForUpdateMode(options.updateMode);
    uo.Commands.Add(cmd);

    const QString subDirPrefix = Internal::normalizeArchiveSubPath(options.archiveSubDir);
    if (!subDirPrefix.isEmpty())
    {
        if (!arcInfo.UpdateEnabled)
        {
            res.ok = false;
            res.exitCode = 1;
            res.errorMessage = QStringLiteral("Format %1 does not support adding into archive subdirectories.").arg(fmtName);
            return res;
        }

        CDirItems dirItems;
        dirItems.SymLinks = options.storeSymLinks;
        dirItems.ScanAltStreams = options.storeAltStreams;
        dirItems.ShareForWrite = options.openShareForWrite;
        dirItems.StoreOwnerName = options.storeOwnerName;

        const QString logPrefix = subDirPrefix + QLatin1Char('/');
        const QString cleanBase = options.baseDir.isEmpty() ? QString() : QDir::cleanPath(options.baseDir);
        for (const QString &inPath : inputPaths)
        {
            const QFileInfo fi(inPath);
            QString parentDir = cleanBase.isEmpty() ? fi.absolutePath() : cleanBase;
            if (!parentDir.endsWith(QLatin1Char('/')))
                parentDir.append(QLatin1Char('/'));
            QString relPart = cleanBase.isEmpty() ? fi.fileName() : QDir(cleanBase).relativeFilePath(fi.absoluteFilePath());
            FStringVector oneVec;
            oneVec.Add(Internal::qstringToFString(relPart));
            const HRESULT enumHr = dirItems.EnumerateItems2(
                Internal::qstringToFString(parentDir),
                Internal::qstringToUString(logPrefix),
                oneVec,
                nullptr);
            if (enumHr != S_OK)
            {
                res.ok = false;
                res.exitCode = 2;
                res.errorMessage = Internal::hresultToQString(enumHr);
                return res;
            }
        }

        QHash<QString, unsigned> newPathToDirIdx;
        for (unsigned diIdx = 0; diIdx < dirItems.Items.Size(); ++diIdx)
        {
            const QString lp = Internal::normalizeArchiveSubPath(Internal::ustringToQString(dirItems.GetLogPath(diIdx)));
            newPathToDirIdx.insert(lp, diIdx);
        }

        const bool existsOnDisk = QFileInfo::exists(targetArcPath);
        CArchiveLink existingLink;
        QtArchiveCallbacks openCb(targetArcPath, options.password, !options.password.isEmpty(),
                                  progressCb, passwordCb, {}, cancel);
        openCb.setOperationName(QStringLiteral("Updating"));

        CMyComPtr<IOutArchive> outArchive;
        CRecordVector<CUpdatePair2> updatePairs;
        QSet<unsigned> replacedDirIndices;

        if (existsOnDisk)
        {
            CObjectVector<COpenType> openTypes;
            COpenOptions op;
            op.codecs = codecs;
            op.types = &openTypes;
            CIntVector excl;
            op.excludedFormats = &excl;
            op.props = nullptr;
            op.filePath = Internal::qstringToUString(targetArcPath);
            const HRESULT openHr = existingLink.Open_Strict(op, &openCb);
            if (openHr != S_OK || !existingLink.IsOpen)
            {
                res.ok = false;
                res.exitCode = 2;
                res.errorMessage = openCb.lastError().isEmpty() ? Internal::hresultToQString(openHr) : openCb.lastError();
                return res;
            }
            const CArc &arc = existingLink.Arcs.Back();
            if (arc.Archive->QueryInterface(IID_IOutArchive, reinterpret_cast<void **>(&outArchive)) != S_OK || !outArchive)
            {
                res.ok = false;
                res.exitCode = 2;
                res.errorMessage = QStringLiteral("Archive does not support updating.");
                return res;
            }
            UInt32 numArcItems = 0;
            arc.Archive->GetNumberOfItems(&numArcItems);
            for (UInt32 ai = 0; ai < numArcItems; ++ai)
            {
                UString pU;
                arc.GetItem_Path2(ai, pU);
                const QString pNorm = Internal::normalizeArchiveSubPath(Internal::ustringToQString(pU));
                auto foundIt = newPathToDirIdx.constFind(pNorm);
                if (foundIt != newPathToDirIdx.cend())
                {
                    CUpdatePair2 up;
                    up.Construct();
                    up.ArcIndex = static_cast<int>(ai);
                    up.DirIndex = static_cast<int>(foundIt.value());
                    up.NewData = true;
                    up.NewProps = true;
                    up.UseArcProps = false;
                    updatePairs.Add(up);
                    replacedDirIndices.insert(foundIt.value());
                }
                else
                {
                    CUpdatePair2 up;
                    up.SetAs_NoChangeArcItem(ai);
                    updatePairs.Add(up);
                }
            }
        }
        else
        {
            const HRESULT createArcHr = codecs->CreateOutArchive(static_cast<unsigned>(fmtIdx), outArchive);
            if (createArcHr != S_OK || !outArchive)
            {
                res.ok = false;
                res.exitCode = 2;
                res.errorMessage = Internal::hresultToQString(createArcHr);
                return res;
            }
        }

        for (unsigned diIdx = 0; diIdx < dirItems.Items.Size(); ++diIdx)
        {
            if (replacedDirIndices.contains(diIdx))
                continue;
            CUpdatePair2 up;
            up.Construct();
            up.DirIndex = static_cast<int>(diIdx);
            up.NewData = true;
            up.NewProps = true;
            up.UseArcProps = false;
            updatePairs.Add(up);
        }

        const HRESULT propHr = SetProperties(outArchive, uo.MethodMode.Properties);
        if (propHr != S_OK)
        {
            res.ok = false;
            res.exitCode = 1;
            res.errorMessage = Internal::hresultToQString(propHr);
            return res;
        }

        CArchiveUpdateCallback *updateCbSpec = new CArchiveUpdateCallback;
        CMyComPtr<IArchiveUpdateCallback> updateCb = updateCbSpec;
        updateCbSpec->DirItems = &dirItems;
        updateCbSpec->UpdatePairs = &updatePairs;
        updateCbSpec->Callback = &openCb;
        updateCbSpec->StoreSymLinks = options.storeSymLinks;
        updateCbSpec->StoreHardLinks = options.storeHardLinks;
        updateCbSpec->StoreNtSecurity = options.storeNtSecurity;
        updateCbSpec->PreserveATime = options.preserveATime;
        updateCbSpec->ShareForWrite = options.openShareForWrite;
        updateCbSpec->StoreOwnerId = options.storeOwnerId;
        updateCbSpec->StoreOwnerName = options.storeOwnerName;
        if (existingLink.IsOpen)
        {
            const CArc &arc = existingLink.Arcs.Back();
            updateCbSpec->Arc = &arc;
            updateCbSpec->Archive = arc.Archive;
            updateCbSpec->ArcFileName = ExtractFileNameFromPath(arc.Path);
        }

        CWorkDirTempFile tempFile;
        const HRESULT tfHr = tempFile.CreateTempFile(Internal::qstringToFString(targetArcPath));
        if (tfHr != S_OK)
        {
            res.ok = false;
            res.exitCode = 2;
            res.errorMessage = Internal::hresultToQString(tfHr);
            return res;
        }

        const HRESULT updHr = outArchive->UpdateItems(tempFile.OutStream, updatePairs.Size(), updateCb);
        outArchive.Release();
        updateCb.Release();
        if (existingLink.IsOpen)
        {
            existingLink.Close();
            existingLink.Release();
        }
        if (updHr != S_OK)
        {
            res.ok = false;
            res.cancelled = (updHr == E_ABORT || cancel.isCancelled());
            res.exitCode = res.cancelled ? 255 : 2;
            res.errorMessage = openCb.lastError().isEmpty() ? Internal::hresultToQString(updHr) : openCb.lastError();
            return res;
        }
        const HRESULT moveHr = tempFile.MoveToOriginal(true);
        if (moveHr != S_OK)
        {
            res.ok = false;
            res.exitCode = 2;
            res.errorMessage = Internal::hresultToQString(moveHr);
            return res;
        }
        openCb.finishProgress();
        res.processedFiles = dirItems.Items.Size();
        return res;
    }

    NWildcard::CCensor censor;
    const QString cleanBase = options.baseDir.isEmpty() ? QString() : QDir::cleanPath(options.baseDir);
    if (!cleanBase.isEmpty() && options.pathMode == CompressPathMode::Relative)
    {
        QString prefixStr = cleanBase;
        if (!prefixStr.endsWith(QLatin1Char('/')))
            prefixStr.append(QLatin1Char('/'));
        NWildcard::CPair &pair = censor.Pairs.AddNew();
        pair.Prefix = Internal::qstringToUString(prefixStr);

        for (const QString &inPath : inputPaths)
        {
            const QString cleanIn = QDir::cleanPath(inPath);
            QString rel = QDir(cleanBase).relativeFilePath(cleanIn);
            rel.replace(QLatin1Char('\\'), QLatin1Char('/'));
            while (rel.startsWith(QLatin1Char('/')))
                rel.remove(0, 1);

            NWildcard::CItem item;
            const QStringList segs = rel.split(QLatin1Char('/'), Qt::SkipEmptyParts);
            for (const QString &seg : segs)
                item.PathParts.Add(Internal::qstringToUString(seg));
            item.ForDir = true;
            item.ForFile = true;
            item.Recursive = true;
            item.WildcardMatching = false;
            pair.Head.AddItem(true, item, -1);
        }
    }
    else
    {
        for (const QString &inPath : inputPaths)
            censor.AddPreItem_NoWildcard(Internal::qstringToUString(inPath));
    }

    CObjectVector<COpenType> types;
    types.Add(uo.MethodMode.Type);

    QtArchiveCallbacks cb(targetArcPath, options.password, !options.password.isEmpty(),
                          progressCb, passwordCb, {}, cancel);
    cb.setOperationName(QStringLiteral("Compressing"));

    CUpdateErrorInfo errInfo;
    const HRESULT hr = UpdateArchive(codecs, types, Internal::qstringToUString(targetArcPath),
                                     censor, uo, errInfo, &cb, &cb, false);
    cb.finishProgress();

    res.warnings = cb.warnings();
    res.failedFiles = cb.failedFiles();
    res.processedFiles = cb.processedFiles();
    res.processedBytes = cb.completedBytes();

    if (hr == E_ABORT || cancel.isCancelled())
    {
        res.ok = false;
        res.cancelled = true;
        res.exitCode = 255;
        res.errorMessage = QStringLiteral("Operation cancelled.");
    }
    else if (hr != S_OK || errInfo.ThereIsError())
    {
        res.ok = false;
        res.exitCode = 2;
        QString msg = Internal::astringToQString(errInfo.Message);
        if (msg.isEmpty() && errInfo.SystemError != 0)
            msg = Internal::hresultToQString(HRESULT_FROM_WIN32(errInfo.SystemError));
        if (msg.isEmpty())
            msg = cb.lastError();
        if (msg.isEmpty())
            msg = Internal::hresultToQString(hr);
        res.errorMessage = msg;
    }
    return res;
}

OperationResult ArchiveService::deleteItems(const QString &archivePath,
                                            const QList<quint32> &itemIndices,
                                            const QStringList &virtualDirPaths,
                                            const ProgressCallback &progressCb,
                                            const PasswordCallback &passwordCb,
                                            const CancelToken &cancel)
{
    OperationResult res;
    ArchiveOpenOptions openOpts;
    openOpts.archivePath = archivePath;
    QString err;
    auto session = openArchive(openOpts, {}, passwordCb, cancel, &err);
    if (!session)
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = err;
        return res;
    }
    return session->deleteItems(itemIndices, virtualDirPaths, progressCb, passwordCb, cancel);
}

OperationResult ArchiveService::renameItem(const QString &archivePath,
                                           quint32 itemIndex,
                                           const QString &oldPath,
                                           const QString &newName,
                                           const ProgressCallback &progressCb,
                                           const PasswordCallback &passwordCb,
                                           const CancelToken &cancel)
{
    OperationResult res;
    ArchiveOpenOptions openOpts;
    openOpts.archivePath = archivePath;
    QString err;
    auto session = openArchive(openOpts, {}, passwordCb, cancel, &err);
    if (!session)
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = err;
        return res;
    }
    return session->renameItem(itemIndex, oldPath, newName, progressCb, passwordCb, cancel);
}

OperationResult ArchiveService::createDirectory(const QString &archivePath,
                                                const QString &parentDirInArchive,
                                                const QString &newDirName,
                                                const ProgressCallback &progressCb,
                                                const PasswordCallback &passwordCb,
                                                const CancelToken &cancel)
{
    OperationResult res;
    ArchiveOpenOptions openOpts;
    openOpts.archivePath = archivePath;
    QString err;
    auto session = openArchive(openOpts, {}, passwordCb, cancel, &err);
    if (!session)
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = err;
        return res;
    }
    return session->createDirectory(parentDirInArchive, newDirName, progressCb, passwordCb, cancel);
}

OperationResult ArchiveService::updateItemFromFile(const QString &archivePath,
                                                   quint32 itemIndex,
                                                   const QString &archiveItemPath,
                                                   const QString &localFilePath,
                                                   const ProgressCallback &progressCb,
                                                   const PasswordCallback &passwordCb,
                                                   const CancelToken &cancel)
{
    OperationResult res;
    ArchiveOpenOptions openOpts;
    openOpts.archivePath = archivePath;
    QString err;
    auto session = openArchive(openOpts, {}, passwordCb, cancel, &err);
    if (!session)
    {
        res.ok = false;
        res.exitCode = 2;
        res.errorMessage = err;
        return res;
    }
    return session->updateItemFromFile(itemIndex, archiveItemPath, localFilePath,
                                         progressCb, passwordCb, cancel);
}

} // namespace Core
} // namespace SevenZip
