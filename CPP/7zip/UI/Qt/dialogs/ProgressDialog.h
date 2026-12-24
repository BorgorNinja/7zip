#pragma once

#include "core/CoreTypes.h"

#include <QDialog>
#include <QMutex>
#include <QString>
#include <QStringList>
#include <QWaitCondition>

#include <atomic>
#include <functional>

class QLabel;
class QProgressBar;
class QPushButton;
class QThread;
class QTimer;
class QTreeWidget;

namespace SevenZip {
namespace UI {

/// Progress dialog matching upstream CPP/7zip/UI/FileManager/ProgressDialog2.
class ProgressDialog : public QDialog
{
    Q_OBJECT

public:
    using TaskFunction = std::function<Core::OperationResult(
        const Core::ProgressCallback &progressCb,
        const Core::PasswordCallback &passwordCb,
        const Core::OverwriteCallback &overwriteCb,
        const Core::CancelToken &cancelToken)>;

    explicit ProgressDialog(QWidget *parent = nullptr);
    ~ProgressDialog() override;

    void setTaskTitle(const QString &title);
    void setMainTitle(const QString &title);
    void setShowCompressionInfo(bool show);
    void setAssumeYes(bool assumeYes);
    void setAutoCloseOnSuccess(bool autoClose);
    void setCompletionSummary(const QString &title, const QString &message);

    /// Assigns the background task to run when exec()/start() is invoked.
    void setTask(TaskFunction task);

    /// Convenience helper: runs task with modal ProgressDialog and returns its OperationResult.
    static Core::OperationResult runTask(QWidget *parent,
                                         const QString &title,
                                         bool showCompressionInfo,
                                         TaskFunction task,
                                         bool assumeYes = false,
                                         const QString &completionOkTitle = QString(),
                                         const QString &completionOkMessage = QString());

    /// Direct hooks if caller drives progress from an external thread.
    Core::ProgressCallback makeProgressCallback();
    Core::PasswordCallback makePasswordCallback();
    Core::OverwriteCallback makeOverwriteCallback();
    Core::CancelToken &cancelToken() { return m_cancelToken; }
    Core::OperationResult operationResult() const;

    void addDiagnosticMessage(const QString &message);

public slots:
    void finishExternalTask(const SevenZip::Core::OperationResult &result);

signals:
    void taskCompleted(const SevenZip::Core::OperationResult &result);

protected:
    void showEvent(QShowEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void reject() override;

private slots:
    void onUpdateTimer();
    void onPauseClicked();
    void onBackgroundClicked();
    void onCancelOrCloseClicked();
    void onWorkerCompleted(const SevenZip::Core::OperationResult &result);

private:
    void startWorkerIfNeeded();
    void waitForWorker();
    void updateStatistics(bool forceAll);
    void updateTitle();
    void showErrorsPanel(bool visible);
    void appendMessagesFromSnapshot(const QStringList &msgs);

    struct PromptWaitState;
    bool promptPasswordOnGuiThread(Core::PasswordRequest &req);
    Core::OverwriteResponse promptOverwriteOnGuiThread(const Core::OverwriteRequest &req);

    QString m_baseTitle = QStringLiteral("Progress");
    QString m_mainTitle;
    QString m_okTitle;
    QString m_okMessage;
    bool m_showCompressionInfo = true;
    bool m_assumeYes = false;
    bool m_autoCloseOnSuccess = true;
    bool m_backgroundMode = false;
    bool m_workerStarted = false;
    bool m_finished = false;
    bool m_waitCloseByButton = false;
    bool m_cancelConfirmed = false;
    std::atomic<bool> m_shuttingDown{false};

    TaskFunction m_task;
    Core::CancelToken m_cancelToken;
    QThread *m_workerThread = nullptr;

    mutable QMutex m_mutex;
    QMutex m_promptMutex;
    QWaitCondition m_promptCond;
    Core::ProgressSnapshot m_latestSnapshot;
    Core::OperationResult m_result;
    QStringList m_pendingMessages;
    int m_postedMessagesCount = 0;

    quint64 m_elapsedAccumMs = 0;
    qint64 m_lastTickMs = 0;

    QTimer *m_timer = nullptr;

    // UI widgets
    QLabel *m_elapsedVal = nullptr;
    QLabel *m_remainingVal = nullptr;
    QLabel *m_filesVal = nullptr;
    QLabel *m_errorsLabel = nullptr;
    QLabel *m_errorsVal = nullptr;

    QLabel *m_totalVal = nullptr;
    QLabel *m_speedVal = nullptr;
    QLabel *m_processedVal = nullptr;
    QLabel *m_packedLabel = nullptr;
    QLabel *m_packedVal = nullptr;
    QLabel *m_ratioLabel = nullptr;
    QLabel *m_ratioVal = nullptr;

    QLabel *m_statusLabel = nullptr;
    QLabel *m_filePathLabel = nullptr;
    QProgressBar *m_progressBar = nullptr;
    QTreeWidget *m_messagesTree = nullptr;

    QPushButton *m_backgroundBtn = nullptr;
    QPushButton *m_pauseBtn = nullptr;
    QPushButton *m_cancelBtn = nullptr;
};

} // namespace UI
} // namespace SevenZip
