// SPDX-License-Identifier: LGPL-2.1-or-later
// Copyright (C) 1999-2026 Igor Pavlov and Qt6 Linux Port contributors
// Modified 2026-12-24 / 2026-12-25: Qt6 GUI modernization, theming, and UI fixes.

#include "ProgressDialog.h"
#include "DialogUtils.h"
#include "OverwriteDialog.h"
#include "PasswordDialog.h"

#include "common/FormatHelpers.h"
#include "core/SettingsService.h"

#include <QCloseEvent>
#include <QDateTime>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QMetaObject>
#include <QMutexLocker>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QShortcut>
#include <QThread>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <memory>

namespace SevenZip {
namespace UI {

ProgressDialog::ProgressDialog(QWidget *parent)
    : QDialog(parent)
{
    qRegisterMetaType<SevenZip::Core::OperationResult>("SevenZip::Core::OperationResult");
    setWindowTitle(m_baseTitle);
    setModal(true);
    resize(580, 250);
    setMinimumSize(480, 220);
    applySevenZipIcon(this);

    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(14, 14, 14, 14);
    mainLayout->setSpacing(10);

    // 2-column statistics card matching ProgressDialog2a.rc
    auto *statsCard = new QFrame(this);
    statsCard->setObjectName(QStringLiteral("statsCard"));
    auto *statsGrid = new QGridLayout(statsCard);
    statsGrid->setContentsMargins(12, 10, 12, 10);
    statsGrid->setHorizontalSpacing(14);
    statsGrid->setVerticalSpacing(5);
    statsGrid->setColumnStretch(1, 1);
    statsGrid->setColumnStretch(3, 1);

    auto makeKeyLabel = [statsCard](const QString &text) {
        auto *lbl = new QLabel(text, statsCard);
        lbl->setProperty("muted", true);
        return lbl;
    };
    auto makeValLabel = [statsCard]() {
        auto *lbl = new QLabel(statsCard);
        lbl->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        return lbl;
    };

    m_elapsedVal = makeValLabel();
    m_remainingVal = makeValLabel();
    m_filesVal = makeValLabel();
    m_errorsLabel = makeKeyLabel(tr("Errors:"));
    m_errorsVal = makeValLabel();

    m_totalVal = makeValLabel();
    m_speedVal = makeValLabel();
    m_processedVal = makeValLabel();
    m_packedLabel = makeKeyLabel(tr("Compressed size:"));
    m_packedVal = makeValLabel();
    m_ratioLabel = makeKeyLabel(tr("Compression ratio:"));
    m_ratioVal = makeValLabel();

    statsGrid->addWidget(makeKeyLabel(tr("Elapsed time:")), 0, 0);
    statsGrid->addWidget(m_elapsedVal, 0, 1);
    statsGrid->addWidget(makeKeyLabel(tr("Remaining time:")), 1, 0);
    statsGrid->addWidget(m_remainingVal, 1, 1);
    statsGrid->addWidget(makeKeyLabel(tr("Files:")), 2, 0);
    statsGrid->addWidget(m_filesVal, 2, 1);
    statsGrid->addWidget(m_errorsLabel, 3, 0);
    statsGrid->addWidget(m_errorsVal, 3, 1);

    statsGrid->addWidget(makeKeyLabel(tr("Total size:")), 0, 2);
    statsGrid->addWidget(m_totalVal, 0, 3);
    statsGrid->addWidget(makeKeyLabel(tr("Speed:")), 1, 2);
    statsGrid->addWidget(m_speedVal, 1, 3);
    statsGrid->addWidget(makeKeyLabel(tr("Processed:")), 2, 2);
    statsGrid->addWidget(m_processedVal, 2, 3);
    statsGrid->addWidget(m_packedLabel, 3, 2);
    statsGrid->addWidget(m_packedVal, 3, 3);
    statsGrid->addWidget(m_ratioLabel, 4, 2);
    statsGrid->addWidget(m_ratioVal, 4, 3);

    mainLayout->addWidget(statsCard);

    m_statusLabel = new QLabel(this);
    m_statusLabel->setProperty("muted", true);
    mainLayout->addWidget(m_statusLabel);

    m_filePathLabel = new QLabel(QStringLiteral("\n"), this);
    m_filePathLabel->setTextFormat(Qt::PlainText);
    mainLayout->addWidget(m_filePathLabel);

    m_progressBar = new QProgressBar(this);
    m_progressBar->setRange(0, 1000);
    m_progressBar->setValue(0);
    m_progressBar->setTextVisible(true);
    m_progressBar->setFormat(QStringLiteral("%p%"));
    m_progressBar->setMinimumHeight(20);
    mainLayout->addWidget(m_progressBar);

    m_messagesTree = new QTreeWidget(this);
    m_messagesTree->setColumnCount(2);
    m_messagesTree->setHeaderHidden(true);
    m_messagesTree->setRootIsDecorated(false);
    m_messagesTree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_messagesTree->header()->setStretchLastSection(true);
    m_messagesTree->header()->resizeSection(0, 44);
    mainLayout->addWidget(m_messagesTree, 1);

    showErrorsPanel(false);

    auto *btnRow = new QHBoxLayout();
    btnRow->addStretch(1);
    m_backgroundBtn = new QPushButton(tr("&Background"), this);
    m_pauseBtn = new QPushButton(tr("&Pause"), this);
    m_cancelBtn = new QPushButton(tr("Cancel"), this);
    m_backgroundBtn->setMinimumWidth(110);
    m_pauseBtn->setMinimumWidth(110);
    m_cancelBtn->setMinimumWidth(110);
    btnRow->addWidget(m_backgroundBtn);
    btnRow->addWidget(m_pauseBtn);
    btnRow->addWidget(m_cancelBtn);
    mainLayout->addLayout(btnRow);

    m_timer = new QTimer(this);
    m_timer->setInterval(150);
    connect(m_timer, &QTimer::timeout, this, &ProgressDialog::onUpdateTimer);

    connect(m_backgroundBtn, &QPushButton::clicked, this, &ProgressDialog::onBackgroundClicked);
    connect(m_pauseBtn, &QPushButton::clicked, this, &ProgressDialog::onPauseClicked);
    connect(m_cancelBtn, &QPushButton::clicked, this, &ProgressDialog::onCancelOrCloseClicked);

    auto *copyShortcut = new QShortcut(QKeySequence::Copy, m_messagesTree);
    connect(copyShortcut, &QShortcut::activated, this, [this]() {
        copyTreeRowsToClipboard(m_messagesTree, true);
    });
    auto *selectAllShortcut = new QShortcut(QKeySequence::SelectAll, m_messagesTree);
    connect(selectAllShortcut, &QShortcut::activated, this, [this]() {
        m_messagesTree->selectAll();
    });
}

ProgressDialog::~ProgressDialog()
{
    m_shuttingDown.store(true);
    waitForWorker();
}

void ProgressDialog::setTaskTitle(const QString &title)
{
    m_baseTitle = title.isEmpty() ? tr("Progress") : title;
    updateTitle();
}

void ProgressDialog::setMainTitle(const QString &title)
{
    m_mainTitle = title;
}

void ProgressDialog::setShowCompressionInfo(bool show)
{
    m_showCompressionInfo = show;
    m_packedLabel->setVisible(show);
    m_packedVal->setVisible(show);
    m_ratioLabel->setVisible(show);
    m_ratioVal->setVisible(show);
}

void ProgressDialog::setAssumeYes(bool assumeYes)
{
    m_assumeYes = assumeYes;
}

void ProgressDialog::setAutoCloseOnSuccess(bool autoClose)
{
    m_autoCloseOnSuccess = autoClose;
}

void ProgressDialog::setCompletionSummary(const QString &title, const QString &message)
{
    m_okTitle = title;
    m_okMessage = message;
}

void ProgressDialog::setTask(TaskFunction task)
{
    m_task = std::move(task);
}

Core::OperationResult ProgressDialog::operationResult() const
{
    QMutexLocker locker(&m_mutex);
    return m_result;
}

void ProgressDialog::addDiagnosticMessage(const QString &message)
{
    if (message.isEmpty())
        return;
    QMutexLocker locker(&m_mutex);
    m_pendingMessages.append(message);
}

Core::ProgressCallback ProgressDialog::makeProgressCallback()
{
    return [this](const Core::ProgressSnapshot &snap) -> bool {
        if (m_shuttingDown.load() || m_cancelToken.isCancelled())
            return false;
        m_cancelToken.waitIfPaused();
        if (m_shuttingDown.load() || m_cancelToken.isCancelled())
            return false;

        QMutexLocker locker(&m_mutex);
        m_latestSnapshot = snap;
        return true;
    };
}

Core::PasswordCallback ProgressDialog::makePasswordCallback()
{
    return [this](Core::PasswordRequest &req) -> bool {
        if (m_shuttingDown.load() || m_cancelToken.isCancelled())
        {
            req.cancelled = true;
            return false;
        }
        struct State {
            bool done = false;
            bool accepted = false;
            Core::PasswordRequest req;
        };
        auto state = std::make_shared<State>();
        state->req = req;
        QPointer<ProgressDialog> guard(this);

        QMetaObject::invokeMethod(
            this,
            [guard, state]() {
                bool ok = false;
                if (guard && !guard->m_shuttingDown.load() && !guard->m_cancelToken.isCancelled())
                    ok = guard->promptPasswordOnGuiThread(state->req);
                else
                    state->req.cancelled = true;

                if (guard)
                {
                    QMutexLocker lock(&guard->m_promptMutex);
                    state->accepted = ok;
                    state->done = true;
                    guard->m_promptCond.wakeAll();
                }
            },
            Qt::QueuedConnection);

        QMutexLocker lock(&m_promptMutex);
        while (!state->done && !m_shuttingDown.load() && !m_cancelToken.isCancelled())
            m_promptCond.wait(&m_promptMutex, 200);

        if (!state->done || m_shuttingDown.load() || m_cancelToken.isCancelled())
        {
            req.cancelled = true;
            return false;
        }
        req = state->req;
        return state->accepted;
    };
}

Core::OverwriteCallback ProgressDialog::makeOverwriteCallback()
{
    return [this](const Core::OverwriteRequest &req) -> Core::OverwriteResponse {
        if (m_shuttingDown.load() || m_cancelToken.isCancelled())
            return {Core::OverwriteDecision::Cancel, {}};
        struct State {
            bool done = false;
            Core::OverwriteResponse resp{Core::OverwriteDecision::Cancel, {}};
        };
        auto state = std::make_shared<State>();
        QPointer<ProgressDialog> guard(this);

        QMetaObject::invokeMethod(
            this,
            [guard, req, state]() {
                Core::OverwriteResponse resp{Core::OverwriteDecision::Cancel, {}};
                if (guard && !guard->m_shuttingDown.load() && !guard->m_cancelToken.isCancelled())
                    resp = guard->promptOverwriteOnGuiThread(req);

                if (guard)
                {
                    QMutexLocker lock(&guard->m_promptMutex);
                    state->resp = resp;
                    state->done = true;
                    guard->m_promptCond.wakeAll();
                }
            },
            Qt::QueuedConnection);

        QMutexLocker lock(&m_promptMutex);
        while (!state->done && !m_shuttingDown.load() && !m_cancelToken.isCancelled())
            m_promptCond.wait(&m_promptMutex, 200);

        if (!state->done || m_shuttingDown.load() || m_cancelToken.isCancelled())
            return {Core::OverwriteDecision::Cancel, {}};
        return state->resp;
    };
}

bool ProgressDialog::promptPasswordOnGuiThread(Core::PasswordRequest &req)
{
    if (m_shuttingDown.load() || m_assumeYes)
    {
        req.cancelled = true;
        return false;
    }
    const QString prompt = req.archivePath.isEmpty()
                               ? tr("&Enter password:")
                               : tr("Enter password for %1:").arg(req.archivePath);
    QString pwd = req.password;
    Core::ExtractSettings es = Core::SettingsService::instance().extractSettings();
    bool showPwd = es.showPassword;
    if (!PasswordDialog::getPassword(this, pwd, &showPwd, prompt))
    {
        req.cancelled = true;
        return false;
    }
    if (showPwd != es.showPassword)
    {
        es.showPassword = showPwd;
        Core::SettingsService::instance().setExtractSettings(es);
    }
    req.password = pwd;
    req.cancelled = false;
    return true;
}

Core::OverwriteResponse ProgressDialog::promptOverwriteOnGuiThread(const Core::OverwriteRequest &req)
{
    Core::OverwriteResponse resp;
    if (m_shuttingDown.load() || m_assumeYes)
    {
        resp.decision = m_assumeYes ? Core::OverwriteDecision::YesToAll : Core::OverwriteDecision::Cancel;
        return resp;
    }
    resp.decision = OverwriteDialog::ask(this, req, true, false);
    return resp;
}

void ProgressDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    startWorkerIfNeeded();
}

void ProgressDialog::startWorkerIfNeeded()
{
    if (m_workerStarted)
        return;
    m_workerStarted = true;
    m_lastTickMs = QDateTime::currentMSecsSinceEpoch();
    m_elapsedAccumMs = 0;
    m_timer->start();

    if (!m_task)
        return;

    m_cancelToken.reset();
    TaskFunction taskCopy = m_task;
    auto progressCb = makeProgressCallback();
    auto passwordCb = makePasswordCallback();
    auto overwriteCb = makeOverwriteCallback();

    m_workerThread = QThread::create([this, taskCopy, progressCb, passwordCb, overwriteCb]() {
        Core::OperationResult res;
        try
        {
            res = taskCopy(progressCb, passwordCb, overwriteCb, m_cancelToken);
        }
        catch (const std::exception &ex)
        {
            res.ok = false;
            res.exitCode = 2;
            res.errorMessage = QString::fromUtf8(ex.what());
        }
        catch (...)
        {
            res.ok = false;
            res.exitCode = 2;
            res.errorMessage = tr("Unexpected internal error");
        }

        if (!m_shuttingDown.load())
        {
            QMetaObject::invokeMethod(
                this,
                [this, res]() { onWorkerCompleted(res); },
                Qt::QueuedConnection);
        }
    });
    if (m_backgroundMode)
        m_workerThread->start(QThread::LowestPriority);
    else
        m_workerThread->start();
}

void ProgressDialog::waitForWorker()
{
    m_shuttingDown.store(true);
    if (m_timer && m_timer->isActive())
        m_timer->stop();

    m_cancelToken.setPaused(false);
    m_cancelToken.cancel();
    {
        QMutexLocker lock(&m_promptMutex);
        m_promptCond.wakeAll();
    }

    const bool hadWorker = (m_workerThread != nullptr);
    if (m_workerThread)
    {
        if (m_workerThread->isRunning())
            m_workerThread->wait();
        delete m_workerThread;
        m_workerThread = nullptr;
    }

    if (!m_finished && (hadWorker || m_cancelConfirmed || m_workerStarted))
    {
        m_finished = true;
        QMutexLocker locker(&m_mutex);
        if (m_result.ok && !m_result.cancelled)
        {
            m_result.ok = false;
            m_result.cancelled = true;
            m_result.exitCode = 255;
            if (m_result.errorMessage.isEmpty())
                m_result.errorMessage = tr("Operation was cancelled.");
        }
    }
}

void ProgressDialog::finishExternalTask(const Core::OperationResult &result)
{
    onWorkerCompleted(result);
}

void ProgressDialog::onWorkerCompleted(const Core::OperationResult &result)
{
    if (m_finished)
        return;
    m_finished = true;
    if (m_timer->isActive())
        m_timer->stop();

    if (m_workerThread && m_workerThread->isRunning())
        m_workerThread->wait();

    {
        QMutexLocker locker(&m_mutex);
        m_result = result;
        for (const QString &w : result.warnings)
        {
            if (!w.isEmpty())
                m_pendingMessages.append(w);
        }
        if (!result.ok && !result.cancelled && !result.errorMessage.isEmpty())
            m_pendingMessages.append(result.errorMessage);
    }

    updateStatistics(true);
    emit taskCompleted(result);

    m_backgroundBtn->setVisible(false);
    m_pauseBtn->setVisible(false);
    m_cancelBtn->setText(tr("&Close"));
    m_cancelBtn->setDefault(true);

    const bool hasDiagMessages = (m_messagesTree->topLevelItemCount() > 0);
    if (!result.ok && !result.cancelled && !result.errorMessage.isEmpty() && !m_assumeYes)
    {
        showErrorBox(this, result.errorMessage);
    }
    else if (result.ok && !result.cancelled && !hasDiagMessages && !m_okMessage.isEmpty() && !m_assumeYes)
    {
        QMessageBox::information(this, m_okTitle.isEmpty() ? m_baseTitle : m_okTitle, m_okMessage);
    }

    if (!m_assumeYes && hasDiagMessages && !m_cancelConfirmed)
    {
        m_waitCloseByButton = true;
        return;
    }

    if (result.cancelled)
        QDialog::reject();
    else if (m_autoCloseOnSuccess || !result.ok)
        QDialog::accept();
}

void ProgressDialog::onUpdateTimer()
{
    if (!m_cancelToken.isPaused())
    {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (now > m_lastTickMs)
            m_elapsedAccumMs += static_cast<quint64>(now - m_lastTickMs);
        m_lastTickMs = now;
    }
    updateStatistics(false);
}

void ProgressDialog::updateStatistics(bool forceAll)
{
    Core::ProgressSnapshot snap;
    QStringList newMessages;
    {
        QMutexLocker locker(&m_mutex);
        snap = m_latestSnapshot;
        if (!m_pendingMessages.isEmpty())
        {
            newMessages = m_pendingMessages;
            m_pendingMessages.clear();
        }
    }

    if (!newMessages.isEmpty())
        appendMessagesFromSnapshot(newMessages);

    const quint64 elapsedMs = (snap.elapsedMs > 0) ? snap.elapsedMs : m_elapsedAccumMs;
    m_elapsedVal->setText(Z7Qt::formatDurationMs(elapsedMs));

    if (snap.totalBytes > 0)
    {
        m_progressBar->setRange(0, 1000);
        const int val = static_cast<int>(qBound<double>(0.0, (static_cast<double>(snap.completedBytes) * 1000.0) / static_cast<double>(snap.totalBytes), 1000.0));
        m_progressBar->setValue(val);
        m_totalVal->setText(Z7Qt::formatCompactSize(snap.totalBytes));
        if (snap.etaMs > 0)
            m_remainingVal->setText(Z7Qt::formatDurationMs(snap.etaMs));
        else if (snap.completedBytes > 0 && snap.completedBytes < snap.totalBytes && elapsedMs > 0)
        {
            const quint64 remMs = (elapsedMs * (snap.totalBytes - snap.completedBytes)) / snap.completedBytes;
            m_remainingVal->setText(Z7Qt::formatDurationMs(remMs));
        }
        else if (forceAll)
        {
            m_remainingVal->setText(Z7Qt::formatDuration(0));
        }
    }
    else
    {
        m_totalVal->clear();
        m_remainingVal->clear();
    }

    if (snap.speedBytesPerSec > 0)
        m_speedVal->setText(Z7Qt::formatSpeed(snap.speedBytesPerSec));
    else if (snap.completedBytes > 0 && elapsedMs > 0)
        m_speedVal->setText(Z7Qt::formatSpeed(snap.completedBytes, elapsedMs));

    QString filesText = Z7Qt::formatNumber(snap.completedFiles);
    if (snap.totalFiles > 0)
        filesText += QStringLiteral(" / ") + Z7Qt::formatNumber(snap.totalFiles);
    m_filesVal->setText(filesText);

    const quint64 processed = (snap.unpackedBytes > 0) ? snap.unpackedBytes : snap.completedBytes;
    m_processedVal->setText(processed > 0 ? Z7Qt::formatCompactSize(processed) : QString());

    if (m_showCompressionInfo)
    {
        m_packedVal->setText(snap.packedBytes > 0 ? Z7Qt::formatCompactSize(snap.packedBytes) : QString());
        if (processed > 0 && snap.packedBytes > 0)
            m_ratioVal->setText(Z7Qt::formatRatio(snap.packedBytes, processed));
    }

    const quint64 errCount = qMax<quint64>(snap.errorsCount, static_cast<quint64>(m_postedMessagesCount));
    if (errCount > 0)
    {
        m_errorsVal->setText(Z7Qt::formatNumber(errCount));
        showErrorsPanel(true);
    }

    if (!snap.currentOperation.isEmpty())
        m_statusLabel->setText(reduceDisplayString(snap.currentOperation, 80));

    if (!snap.currentFile.isEmpty())
    {
        const int slash = snap.currentFile.lastIndexOf(QLatin1Char('/'));
        if (slash >= 0)
        {
            const QString dirPart = reduceDisplayString(snap.currentFile.left(slash + 1), 80);
            const QString filePart = reduceDisplayString(snap.currentFile.mid(slash + 1), 80);
            m_filePathLabel->setText(dirPart + QLatin1Char('\n') + filePart);
        }
        else
        {
            m_filePathLabel->setText(QLatin1Char('\n') + reduceDisplayString(snap.currentFile, 80));
        }
    }

    updateTitle();
}

void ProgressDialog::updateTitle()
{
    QString prefix;
    if (m_cancelToken.isPaused())
        prefix += tr("Paused ");
    Core::ProgressSnapshot snap;
    {
        QMutexLocker locker(&m_mutex);
        snap = m_latestSnapshot;
    }
    if (snap.totalBytes > 0)
    {
        const int pct = static_cast<int>(qBound<double>(0.0, (static_cast<double>(snap.completedBytes) * 100.0) / static_cast<double>(snap.totalBytes), 100.0));
        prefix += QStringLiteral("%1% ").arg(pct);
    }
    if (m_backgroundMode)
        prefix += tr("Background ");
    setWindowTitle(prefix + m_baseTitle);
}

void ProgressDialog::showErrorsPanel(bool visible)
{
    m_errorsLabel->setVisible(visible);
    m_errorsVal->setVisible(visible);
    m_messagesTree->setVisible(visible);
    if (visible && height() < 360)
    {
        setMinimumSize(480, 340);
        resize(qMax(width(), 600), 360);
    }
}

void ProgressDialog::appendMessagesFromSnapshot(const QStringList &msgs)
{
    for (const QString &msg : msgs)
    {
        ++m_postedMessagesCount;
        const QStringList lines = msg.split(QLatin1Char('\n'));
        bool first = true;
        for (const QString &line : lines)
        {
            auto *item = new QTreeWidgetItem(m_messagesTree);
            item->setText(0, first ? QString::number(m_postedMessagesCount) : QString());
            item->setText(1, line);
            first = false;
        }
    }
    m_messagesTree->resizeColumnToContents(0);
    showErrorsPanel(true);
}

void ProgressDialog::onPauseClicked()
{
    const bool newPaused = !m_cancelToken.isPaused();
    m_cancelToken.setPaused(newPaused);
    if (newPaused)
    {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (now > m_lastTickMs)
            m_elapsedAccumMs += static_cast<quint64>(now - m_lastTickMs);
    }
    else
    {
        m_lastTickMs = QDateTime::currentMSecsSinceEpoch();
    }
    m_pauseBtn->setText(newPaused ? tr("&Continue") : tr("&Pause"));
    updateTitle();
}

void ProgressDialog::onBackgroundClicked()
{
    m_backgroundMode = !m_backgroundMode;
    m_backgroundBtn->setText(m_backgroundMode ? tr("&Foreground") : tr("&Background"));
    if (m_workerThread && m_workerThread->isRunning())
    {
        m_workerThread->setPriority(m_backgroundMode ? QThread::LowestPriority : QThread::NormalPriority);
    }
    updateTitle();
}

void ProgressDialog::onCancelOrCloseClicked()
{
    if (m_waitCloseByButton || m_finished)
    {
        if (m_result.cancelled || m_cancelConfirmed || m_shuttingDown.load())
            QDialog::reject();
        else
            QDialog::accept();
        return;
    }

    if (m_cancelConfirmed || m_shuttingDown.load())
        return;

    if (m_cancelToken.isCancelled())
    {
        m_cancelConfirmed = true;
        m_cancelToken.setPaused(false);
        m_cancelBtn->setEnabled(false);
        m_pauseBtn->setEnabled(false);
        return;
    }

    const bool wasPaused = m_cancelToken.isPaused();
    if (!wasPaused)
        onPauseClicked();

    const auto ans = QMessageBox::question(
        this,
        m_baseTitle,
        tr("Are you sure you want to cancel?"),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);

    if (ans == QMessageBox::Yes)
    {
        m_cancelConfirmed = true;
        m_cancelToken.cancel();
        m_cancelToken.setPaused(false);
        m_cancelBtn->setEnabled(false);
        m_pauseBtn->setEnabled(false);
    }
    else if (!wasPaused)
    {
        onPauseClicked();
    }
}

void ProgressDialog::reject()
{
    if (m_cancelConfirmed || m_shuttingDown.load() || (m_finished && m_result.cancelled))
    {
        QDialog::reject();
        return;
    }
    if (m_waitCloseByButton || m_finished)
    {
        QDialog::accept();
        return;
    }
    if (!m_workerStarted)
    {
        QDialog::reject();
        return;
    }
    onCancelOrCloseClicked();
}

void ProgressDialog::closeEvent(QCloseEvent *event)
{
    if (!m_finished && m_workerThread && m_workerThread->isRunning())
    {
        if (!m_cancelConfirmed && !m_shuttingDown.load())
        {
            onCancelOrCloseClicked();
            if (!m_cancelConfirmed && !m_finished)
            {
                event->ignore();
                return;
            }
        }
        waitForWorker();
    }
    else if (!m_finished && m_workerThread && (m_cancelConfirmed || m_cancelToken.isCancelled()))
    {
        waitForWorker();
    }
    QDialog::closeEvent(event);
}

Core::OperationResult ProgressDialog::runTask(QWidget *parent,
                                              const QString &title,
                                              bool showCompressionInfo,
                                              TaskFunction task,
                                              bool assumeYes,
                                              const QString &completionOkTitle,
                                              const QString &completionOkMessage)
{
    ProgressDialog dlg(parent);
    dlg.setTaskTitle(title);
    dlg.setShowCompressionInfo(showCompressionInfo);
    dlg.setAssumeYes(assumeYes);
    if (!completionOkMessage.isEmpty())
        dlg.setCompletionSummary(completionOkTitle, completionOkMessage);
    dlg.setTask(std::move(task));
    dlg.exec();
    return dlg.operationResult();
}

} // namespace UI
} // namespace SevenZip
