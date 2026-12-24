#pragma once

#include "core/BenchmarkService.h"

#include <QDialog>
#include <QMutex>
#include <QString>

#include <atomic>

class QComboBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QThread;
class QTimer;

namespace SevenZip {
namespace UI {

/// LZMA Benchmark dialog matching upstream CPP/7zip/UI/GUI/BenchmarkDialog.
class BenchmarkDialog : public QDialog
{
    Q_OBJECT

public:
    explicit BenchmarkDialog(QWidget *parent = nullptr);
    ~BenchmarkDialog() override;

    void setInitialOptions(const Core::BenchmarkOptions &options);
    void setAutoStart(bool autoStart) { m_autoStart = autoStart; }

public slots:
    void restartBenchmark();
    void stopBenchmark();

protected:
    void showEvent(QShowEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void reject() override;

private slots:
    void onParamsChanged();
    void onTimerTick();
    void onBenchmarkFinished(const SevenZip::Core::OperationResult &result,
                             const SevenZip::Core::BenchStats &finalStats);
    void onHelp();

private:
    void populateCombos();
    void startBenchmark();
    void waitForWorker();
    void updateMemoryLabel();
    void applyStatsToUi(const Core::BenchStats &stats);

    Core::BenchmarkOptions m_initialOptions;
    bool m_autoStart = true;
    bool m_startedOnce = false;
    bool m_updatingUi = false;
    bool m_needRestart = false;
    bool m_exitAsked = false;
    bool m_stoppedInUi = false;
    std::atomic<bool> m_shuttingDown{false};

    quint64 m_ramBytes = 0;
    quint64 m_ramLimitBytes = 0;
    qint64 m_startTickMs = 0;
    qint64 m_finishTickMs = 0;
    bool m_finishTimeSet = false;

    Core::CancelToken m_cancelToken;
    QThread *m_workerThread = nullptr;
    QMutex m_statsMutex;
    Core::BenchStats m_latestStats;
    bool m_statsDirty = false;
    QTimer *m_timer = nullptr;

    QComboBox *m_dictCombo = nullptr;
    QLabel *m_memValLabel = nullptr;
    QComboBox *m_threadsCombo = nullptr;
    QLabel *m_hwThreadsLabel = nullptr;
    QComboBox *m_passesCombo = nullptr;

    QPushButton *m_restartBtn = nullptr;
    QPushButton *m_stopBtn = nullptr;
    QPushButton *m_cancelBtn = nullptr;

    // Compressing row 1 (current) & 2 (resulting)
    QLabel *m_compSize1 = nullptr;
    QLabel *m_compUsage1 = nullptr;
    QLabel *m_compSpeed1 = nullptr;
    QLabel *m_compRpu1 = nullptr;
    QLabel *m_compRating1 = nullptr;

    QLabel *m_compSize2 = nullptr;
    QLabel *m_compUsage2 = nullptr;
    QLabel *m_compSpeed2 = nullptr;
    QLabel *m_compRpu2 = nullptr;
    QLabel *m_compRating2 = nullptr;

    // Decompressing row 1 (current) & 2 (resulting)
    QLabel *m_decompSize1 = nullptr;
    QLabel *m_decompUsage1 = nullptr;
    QLabel *m_decompSpeed1 = nullptr;
    QLabel *m_decompRpu1 = nullptr;
    QLabel *m_decompRating1 = nullptr;

    QLabel *m_decompSize2 = nullptr;
    QLabel *m_decompUsage2 = nullptr;
    QLabel *m_decompSpeed2 = nullptr;
    QLabel *m_decompRpu2 = nullptr;
    QLabel *m_decompRating2 = nullptr;

    // Total Rating
    QLabel *m_totalUsageVal = nullptr;
    QLabel *m_totalRpuVal = nullptr;
    QLabel *m_totalRatingVal = nullptr;

    QLabel *m_elapsedVal = nullptr;
    QLabel *m_passesVal = nullptr;
    QLabel *m_errorLabel = nullptr;
    QLabel *m_cpuLabel = nullptr;
    QLabel *m_sysLabel = nullptr;
    QLabel *m_verLabel = nullptr;
    QPlainTextEdit *m_logEdit = nullptr;
};

} // namespace UI
} // namespace SevenZip
