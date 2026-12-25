// SPDX-License-Identifier: LGPL-2.1-or-later
// Copyright (C) 1999-2026 Igor Pavlov and Qt6 Linux Port contributors
// Modified 2026-12-24 / 2026-12-25: Qt6 GUI modernization, theming, and UI fixes.

#include "BenchmarkDialog.h"
#include "AppTheme.h"
#include "DialogUtils.h"

#include "C/7zVersion.h"

#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMetaObject>
#include <QMutexLocker>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStyle>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>

namespace SevenZip {
namespace UI {

namespace {

static QString formatGips(double mips)
{
    return QStringLiteral("%1 GIPS").arg(mips / 1000.0, 0, 'f', 3);
}

static QString formatDictComboLabel(quint64 dictBytes)
{
    if (dictBytes >= (1ULL << 30))
        return QStringLiteral("%1 GB").arg(dictBytes >> 30);
    if (dictBytes >= (1ULL << 21))
        return QStringLiteral("%1 MB").arg(dictBytes >> 20);
    return QStringLiteral("%1 KB").arg(dictBytes >> 10);
}

} // namespace

BenchmarkDialog::BenchmarkDialog(QWidget *parent)
    : QDialog(parent)
{
    qRegisterMetaType<SevenZip::Core::BenchStats>("SevenZip::Core::BenchStats");
    qRegisterMetaType<SevenZip::Core::OperationResult>("SevenZip::Core::OperationResult");

    setWindowTitle(tr("Benchmark"));
    setModal(true);
    resize(1000, 600);
    setMinimumSize(940, 560);
    applySevenZipIcon(this);

    m_ramBytes = Core::BenchmarkService::totalRamBytes();
    if (m_ramBytes == 0)
        m_ramBytes = (4ULL << 30);
    m_ramLimitBytes = (m_ramBytes / 16ULL) * 15ULL;

    auto *outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(14, 14, 14, 14);
    outerLayout->setSpacing(10);

    auto *bodyRow = new QHBoxLayout();
    bodyRow->setSpacing(12);

    // Left main column
    auto *leftCol = new QVBoxLayout();
    leftCol->setSpacing(10);

    // Top configuration card
    auto *topCard = new QFrame(this);
    topCard->setObjectName(QStringLiteral("statsCard"));
    auto *topGrid = new QGridLayout(topCard);
    topGrid->setContentsMargins(12, 10, 12, 10);
    topGrid->setHorizontalSpacing(10);
    topGrid->setVerticalSpacing(6);

    auto *dictLabel = new QLabel(tr("&Dictionary size:"), topCard);
    m_dictCombo = new QComboBox(topCard);
    m_dictCombo->setMinimumWidth(96);
    dictLabel->setBuddy(m_dictCombo);

    auto *memTitle = new QLabel(tr("Memory usage:"), topCard);
    memTitle->setProperty("muted", true);
    m_memValLabel = new QLabel(topCard);
    m_memValLabel->setMinimumWidth(145);

    auto *threadsLabel = new QLabel(tr("&Number of CPU threads:"), topCard);
    threadsLabel->setMinimumWidth(threadsLabel->sizeHint().width() + 4);
    m_threadsCombo = new QComboBox(topCard);
    m_threadsCombo->setMinimumWidth(96);
    threadsLabel->setBuddy(m_threadsCombo);
    m_hwThreadsLabel = new QLabel(topCard);
    m_hwThreadsLabel->setProperty("muted", true);

    m_restartBtn = new QPushButton(tr("&Restart"), topCard);
    m_stopBtn = new QPushButton(tr("&Stop"), topCard);
    m_restartBtn->setMinimumWidth(96);
    m_stopBtn->setMinimumWidth(96);
    AppTheme::markPrimaryButton(m_restartBtn);

    topGrid->addWidget(dictLabel, 0, 0);
    topGrid->addWidget(m_dictCombo, 0, 1);
    topGrid->addWidget(memTitle, 0, 2);
    topGrid->addWidget(m_memValLabel, 0, 3);
    topGrid->addWidget(m_restartBtn, 0, 4);

    topGrid->addWidget(threadsLabel, 1, 0);
    topGrid->addWidget(m_threadsCombo, 1, 1);
    topGrid->addWidget(m_hwThreadsLabel, 1, 2, 1, 2);
    topGrid->addWidget(m_stopBtn, 1, 4);
    topGrid->setColumnStretch(3, 1);
    leftCol->addWidget(topCard);

    // Unified performance card so headers, Compressing, and Decompressing align pixel-for-pixel
    auto *perfCard = new QFrame(this);
    perfCard->setObjectName(QStringLiteral("statsCard"));
    auto *perfGrid = new QGridLayout(perfCard);
    perfGrid->setContentsMargins(12, 10, 12, 10);
    perfGrid->setHorizontalSpacing(10);
    perfGrid->setVerticalSpacing(6);
    perfGrid->setColumnStretch(0, 1);

    auto *hdrSize = new QLabel(tr("Size"), perfCard);
    auto *hdrUsage = new QLabel(tr("CPU Usage"), perfCard);
    auto *hdrSpeed = new QLabel(tr("Speed"), perfCard);
    auto *hdrRpu = new QLabel(tr("Rating / Usage"), perfCard);
    auto *hdrRating = new QLabel(tr("Rating"), perfCard);

    const int colW[5] = {
        qMax(74, hdrSize->sizeHint().width() + 12),
        qMax(88, hdrUsage->sizeHint().width() + 14),
        qMax(98, hdrSpeed->sizeHint().width() + 14),
        qMax(116, hdrRpu->sizeHint().width() + 18),
        qMax(94, hdrRating->sizeHint().width() + 14)
    };

    auto makeVal = [perfCard, &colW](int colIdx) {
        auto *lbl = new QLabel(QStringLiteral("..."), perfCard);
        lbl->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        lbl->setFixedWidth(colW[colIdx]);
        return lbl;
    };

    auto makeSectionTitle = [perfCard](const QString &text) {
        auto *lbl = new QLabel(text, perfCard);
        QFont f = lbl->font();
        f.setBold(true);
        lbl->setFont(f);
        return lbl;
    };

    auto makeDivider = [perfCard]() {
        auto *div = new QFrame(perfCard);
        div->setObjectName(QStringLiteral("sectionDivider"));
        div->setFrameShape(QFrame::HLine);
        return div;
    };

    auto *metricColHdr = new QLabel(tr("Phase"), perfCard);
    metricColHdr->setProperty("muted", true);
    QFont hdrFont = metricColHdr->font();
    hdrFont.setWeight(QFont::DemiBold);
    metricColHdr->setFont(hdrFont);
    perfGrid->addWidget(metricColHdr, 0, 0);

    QLabel *hdrLabels[5] = { hdrSize, hdrUsage, hdrSpeed, hdrRpu, hdrRating };
    for (int i = 0; i < 5; ++i)
    {
        hdrLabels[i]->setProperty("muted", true);
        hdrLabels[i]->setFont(hdrFont);
        hdrLabels[i]->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        hdrLabels[i]->setFixedWidth(colW[i]);
        perfGrid->addWidget(hdrLabels[i], 0, i + 1);
        perfGrid->setColumnMinimumWidth(i + 1, colW[i]);
    }

    perfGrid->addWidget(makeDivider(), 1, 0, 1, 6);
    perfGrid->addWidget(makeSectionTitle(tr("Compressing")), 2, 0, 1, 6);

    m_compSize1 = makeVal(0);
    m_compUsage1 = makeVal(1);
    m_compSpeed1 = makeVal(2);
    m_compRpu1 = makeVal(3);
    m_compRating1 = makeVal(4);

    m_compSize2 = makeVal(0);
    m_compUsage2 = makeVal(1);
    m_compSpeed2 = makeVal(2);
    m_compRpu2 = makeVal(3);
    m_compRating2 = makeVal(4);

    perfGrid->addWidget(new QLabel(tr("Current"), perfCard), 3, 0);
    perfGrid->addWidget(m_compSize1, 3, 1);
    perfGrid->addWidget(m_compUsage1, 3, 2);
    perfGrid->addWidget(m_compSpeed1, 3, 3);
    perfGrid->addWidget(m_compRpu1, 3, 4);
    perfGrid->addWidget(m_compRating1, 3, 5);

    perfGrid->addWidget(new QLabel(tr("Resulting"), perfCard), 4, 0);
    perfGrid->addWidget(m_compSize2, 4, 1);
    perfGrid->addWidget(m_compUsage2, 4, 2);
    perfGrid->addWidget(m_compSpeed2, 4, 3);
    perfGrid->addWidget(m_compRpu2, 4, 4);
    perfGrid->addWidget(m_compRating2, 4, 5);

    perfGrid->addWidget(makeDivider(), 5, 0, 1, 6);
    perfGrid->addWidget(makeSectionTitle(tr("Decompressing")), 6, 0, 1, 6);

    m_decompSize1 = makeVal(0);
    m_decompUsage1 = makeVal(1);
    m_decompSpeed1 = makeVal(2);
    m_decompRpu1 = makeVal(3);
    m_decompRating1 = makeVal(4);

    m_decompSize2 = makeVal(0);
    m_decompUsage2 = makeVal(1);
    m_decompSpeed2 = makeVal(2);
    m_decompRpu2 = makeVal(3);
    m_decompRating2 = makeVal(4);

    perfGrid->addWidget(new QLabel(tr("Current"), perfCard), 7, 0);
    perfGrid->addWidget(m_decompSize1, 7, 1);
    perfGrid->addWidget(m_decompUsage1, 7, 2);
    perfGrid->addWidget(m_decompSpeed1, 7, 3);
    perfGrid->addWidget(m_decompRpu1, 7, 4);
    perfGrid->addWidget(m_decompRating1, 7, 5);

    perfGrid->addWidget(new QLabel(tr("Resulting"), perfCard), 8, 0);
    perfGrid->addWidget(m_decompSize2, 8, 1);
    perfGrid->addWidget(m_decompUsage2, 8, 2);
    perfGrid->addWidget(m_decompSpeed2, 8, 3);
    perfGrid->addWidget(m_decompRpu2, 8, 4);
    perfGrid->addWidget(m_decompRating2, 8, 5);

    leftCol->addWidget(perfCard);

    m_errorLabel = new QLabel(this);
    m_errorLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    leftCol->addWidget(m_errorLabel);

    // Elapsed / Passes + Total Rating row
    auto *bottomStatsRow = new QHBoxLayout();
    bottomStatsRow->setSpacing(12);

    auto *elapsedCard = new QFrame(this);
    elapsedCard->setObjectName(QStringLiteral("statsCard"));
    auto *elapsedGrid = new QGridLayout(elapsedCard);
    elapsedGrid->setContentsMargins(12, 10, 12, 10);
    elapsedGrid->setHorizontalSpacing(10);
    elapsedGrid->setVerticalSpacing(6);

    m_elapsedVal = new QLabel(QStringLiteral("0 s"), elapsedCard);
    m_elapsedVal->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_passesVal = new QLabel(QStringLiteral("0 /"), elapsedCard);
    m_passesVal->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_passesCombo = new QComboBox(elapsedCard);
    m_passesCombo->setMinimumWidth(64);

    elapsedGrid->addWidget(new QLabel(tr("Elapsed time:"), elapsedCard), 0, 0);
    elapsedGrid->addWidget(m_elapsedVal, 0, 1, 1, 2);
    elapsedGrid->addWidget(new QLabel(tr("Passes:"), elapsedCard), 1, 0);
    elapsedGrid->addWidget(m_passesVal, 1, 1);
    elapsedGrid->addWidget(m_passesCombo, 1, 2);
    bottomStatsRow->addWidget(elapsedCard);
    bottomStatsRow->addStretch(1);

    auto *totalGroup = new QGroupBox(tr("Total Rating"), this);
    auto *totalGrid = new QGridLayout(totalGroup);
    totalGrid->setContentsMargins(10, 8, 10, 10);
    totalGrid->setHorizontalSpacing(12);
    totalGrid->setVerticalSpacing(4);

    auto *totHdr1 = new QLabel(tr("CPU Usage"), totalGroup);
    auto *totHdr2 = new QLabel(tr("Rating / Usage"), totalGroup);
    auto *totHdr3 = new QLabel(tr("Rating"), totalGroup);
    for (QLabel *lbl : {totHdr1, totHdr2, totHdr3})
    {
        lbl->setProperty("muted", true);
        lbl->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    }

    m_totalUsageVal = makeVal(1);
    m_totalRpuVal = makeVal(3);
    m_totalRatingVal = makeVal(4);
    m_totalUsageVal->setParent(totalGroup);
    m_totalRpuVal->setParent(totalGroup);
    m_totalRatingVal->setParent(totalGroup);
    QFont ratingBold = m_totalRatingVal->font();
    ratingBold.setBold(true);
    m_totalRatingVal->setFont(ratingBold);

    totalGrid->addWidget(totHdr1, 0, 0);
    totalGrid->addWidget(totHdr2, 0, 1);
    totalGrid->addWidget(totHdr3, 0, 2);
    totalGrid->addWidget(m_totalUsageVal, 1, 0);
    totalGrid->addWidget(m_totalRpuVal, 1, 1);
    totalGrid->addWidget(m_totalRatingVal, 1, 2);
    bottomStatsRow->addWidget(totalGroup);
    leftCol->addLayout(bottomStatsRow);

    // CPU & system info footer
    m_cpuLabel = new QLabel(Core::BenchmarkService::cpuName(), this);
    m_cpuLabel->setProperty("muted", true);
    m_cpuLabel->setWordWrap(true);
    leftCol->addWidget(m_cpuLabel);

    auto *sysRow = new QHBoxLayout();
    m_sysLabel = new QLabel(Core::BenchmarkService::systemInfo(), this);
    m_sysLabel->setProperty("muted", true);
    m_verLabel = new QLabel(QStringLiteral("7-Zip " MY_VERSION), this);
    m_verLabel->setProperty("muted", true);
    m_verLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    sysRow->addWidget(m_sysLabel, 1);
    sysRow->addWidget(m_verLabel);
    leftCol->addLayout(sysRow);

    // Right log pane with clear heading
    auto *logGroup = new QGroupBox(tr("Benchmark Log"), this);
    auto *logLayout = new QVBoxLayout(logGroup);
    logLayout->setContentsMargins(8, 8, 8, 8);
    m_logEdit = new QPlainTextEdit(logGroup);
    m_logEdit->setReadOnly(true);
    m_logEdit->setFont(monospaceFont());
    m_logEdit->setMinimumWidth(220);
    logLayout->addWidget(m_logEdit);

    bodyRow->addLayout(leftCol, 2);
    bodyRow->addWidget(logGroup, 1);
    outerLayout->addLayout(bodyRow, 1);

    // Bottom buttons
    auto *btnRow = new QHBoxLayout();
    btnRow->addStretch(1);
    auto *helpBtn = new QPushButton(tr("&Help"), this);
    m_cancelBtn = new QPushButton(tr("Cancel"), this);
    btnRow->addWidget(helpBtn);
    btnRow->addWidget(m_cancelBtn);
    outerLayout->addLayout(btnRow);

    m_timer = new QTimer(this);
    m_timer->setInterval(500);
    connect(m_timer, &QTimer::timeout, this, &BenchmarkDialog::onTimerTick);

    connect(m_restartBtn, &QPushButton::clicked, this, &BenchmarkDialog::restartBenchmark);
    connect(m_stopBtn, &QPushButton::clicked, this, &BenchmarkDialog::stopBenchmark);
    connect(helpBtn, &QPushButton::clicked, this, &BenchmarkDialog::onHelp);
    connect(m_cancelBtn, &QPushButton::clicked, this, &BenchmarkDialog::reject);

    connect(m_dictCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &BenchmarkDialog::onParamsChanged);
    connect(m_threadsCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &BenchmarkDialog::onParamsChanged);
    connect(m_passesCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &BenchmarkDialog::onParamsChanged);

    populateCombos();
    updateMemoryLabel();
}

BenchmarkDialog::~BenchmarkDialog()
{
    m_shuttingDown.store(true);
    waitForWorker();
}

void BenchmarkDialog::setInitialOptions(const Core::BenchmarkOptions &options)
{
    m_initialOptions = options;
    populateCombos();
    updateMemoryLabel();
}

void BenchmarkDialog::populateCombos()
{
    m_updatingUi = true;

    const quint32 hwThreads = qMax<quint32>(1, Core::BenchmarkService::hardwareThreadCount());
    m_hwThreadsLabel->setText(QStringLiteral("/ %1").arg(hwThreads));

    quint32 numThreads = (m_initialOptions.numThreads > 0) ? m_initialOptions.numThreads : hwThreads;
    numThreads &= ~1u;
    if (numThreads == 0)
        numThreads = 1;

    m_threadsCombo->clear();
    const quint32 maxThreads = hwThreads * 2;
    int tCur = 0;
    for (quint32 v = 1; v <= maxThreads; v += (v < 2 ? 1 : 2))
    {
        m_threadsCombo->addItem(QString::number(v), v);
        const int idx = m_threadsCombo->count() - 1;
        if (v <= numThreads)
            tCur = idx;
    }
    m_threadsCombo->setCurrentIndex(tCur);

    quint64 initDict = m_initialOptions.dictionarySize;
    if (initDict == 0)
    {
        unsigned log = 25;
        for (; log > 18; --log)
        {
            const quint64 mem = Core::BenchmarkService::estimateMemoryUsageBytes(numThreads, 1ULL << log, 5);
            if (mem + (1ULL << 20) <= m_ramLimitBytes)
                break;
        }
        initDict = (1ULL << log);
    }

    m_dictCombo->clear();
    const quint64 kMinDict = (1ULL << 18);
    const quint64 kMaxDict = (1ULL << 30);
    initDict = qBound(kMinDict, initDict, kMaxDict);

    int dCur = 0;
    for (unsigned i = (18 - 1) * 2; i <= (32 - 1) * 2; ++i)
    {
        const quint64 dict = (2ULL + (i & 1u)) << (i / 2);
        m_dictCombo->addItem(formatDictComboLabel(dict), QVariant::fromValue<qulonglong>(dict));
        const int idx = m_dictCombo->count() - 1;
        if (dict <= initDict)
            dCur = idx;
        if (dict >= kMaxDict)
            break;
    }
    m_dictCombo->setCurrentIndex(dCur);

    m_passesCombo->clear();
    const quint32 targetPasses = (m_initialOptions.numPasses > 0) ? m_initialOptions.numPasses : 1;
    int pCur = 0;
    for (quint32 v = 1;;)
    {
        m_passesCombo->addItem(QString::number(v), v);
        const int idx = m_passesCombo->count() - 1;
        const bool isLast = (v >= 10000000u);
        quint32 vNext = v * 10u;
        if (v < 2) vNext = 2;
        else if (v < 5) vNext = 5;
        else if (v < 10) vNext = 10;

        if (v <= targetPasses && (isLast || targetPasses < vNext))
        {
            if (v != targetPasses)
            {
                m_passesCombo->addItem(QString::number(targetPasses), targetPasses);
                pCur = m_passesCombo->count() - 1;
            }
            else
            {
                pCur = idx;
            }
        }
        v = vNext;
        if (isLast)
            break;
    }
    m_passesCombo->setCurrentIndex(pCur);

    m_updatingUi = false;
}

void BenchmarkDialog::updateMemoryLabel()
{
    const quint32 threads = m_threadsCombo->currentData().toUInt();
    const quint64 dict = m_dictCombo->currentData().toULongLong();
    const quint64 memUsage = Core::BenchmarkService::estimateMemoryUsageBytes(threads, dict, 5);
    const quint64 memMB = (memUsage + (1ULL << 20) - 1) >> 20;
    const quint64 ramMB = (m_ramBytes + (1ULL << 20) - 1) >> 20;
    m_memValLabel->setText(QStringLiteral("%1 MB / %2 MB").arg(memMB).arg(ramMB));
}

void BenchmarkDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    if (m_autoStart && !m_startedOnce)
    {
        m_startedOnce = true;
        QTimer::singleShot(0, this, &BenchmarkDialog::startBenchmark);
    }
}

void BenchmarkDialog::onParamsChanged()
{
    if (m_updatingUi)
        return;
    updateMemoryLabel();
    restartBenchmark();
}

void BenchmarkDialog::restartBenchmark()
{
    if (m_exitAsked)
        return;
    if (m_workerThread && m_workerThread->isRunning())
    {
        m_needRestart = true;
        m_errorLabel->setText(tr("Stop for restart ..."));
        m_cancelToken.cancel();
    }
    else
    {
        startBenchmark();
    }
}

void BenchmarkDialog::stopBenchmark()
{
    if (m_exitAsked)
        return;
    m_stoppedInUi = true;
    m_stopBtn->setEnabled(false);
    if (m_workerThread && m_workerThread->isRunning())
    {
        m_errorLabel->setText(tr("Stop ..."));
        m_cancelToken.cancel();
    }
}

void BenchmarkDialog::startBenchmark()
{
    m_needRestart = false;
    m_stoppedInUi = false;
    m_errorLabel->clear();
    m_logEdit->clear();
    m_elapsedVal->setText(QStringLiteral("0 s"));
    m_passesVal->setText(QStringLiteral("0 /"));

    QLabel *placeholders[] = {
        m_compSize1, m_compUsage1, m_compSpeed1, m_compRpu1, m_compRating1,
        m_compSize2, m_compUsage2, m_compSpeed2, m_compRpu2, m_compRating2,
        m_decompSize1, m_decompUsage1, m_decompSpeed1, m_decompRpu1, m_decompRating1,
        m_decompSize2, m_decompUsage2, m_decompSpeed2, m_decompRpu2, m_decompRating2,
        m_totalUsageVal, m_totalRpuVal, m_totalRatingVal
    };
    for (QLabel *lbl : placeholders)
        lbl->setText(QStringLiteral("..."));

    updateMemoryLabel();

    Core::BenchmarkOptions opts = m_initialOptions;
    opts.dictionarySize = m_dictCombo->currentData().toULongLong();
    opts.numThreads = m_threadsCombo->currentData().toUInt();
    opts.numPasses = m_passesCombo->currentData().toUInt();

    const quint64 memUsage = Core::BenchmarkService::estimateMemoryUsageBytes(opts.numThreads, opts.dictionarySize, 5);
    if (memUsage + (1ULL << 20) > m_ramLimitBytes)
    {
        const QString msg = tr("Required memory (%1) exceeds available RAM (%2).")
                                .arg(formatMemorySize(memUsage), formatMemorySize(m_ramLimitBytes));
        m_errorLabel->setText(tr("ERROR: ") + msg);
        showErrorBox(this, msg);
        return;
    }

    m_stopBtn->setEnabled(true);
    m_startTickMs = QDateTime::currentMSecsSinceEpoch();
    m_finishTimeSet = false;
    m_cancelToken.reset();

    {
        QMutexLocker locker(&m_statsMutex);
        m_latestStats = Core::BenchStats();
        m_statsDirty = false;
    }

    m_timer->start();

    m_workerThread = QThread::create([this, opts]() {
        Core::BenchStats finalStats;
        auto progressCb = [this](const Core::BenchStats &st) {
            if (m_shuttingDown.load())
                return;
            QMutexLocker locker(&m_statsMutex);
            m_latestStats = st;
            m_statsDirty = true;
        };

        Core::OperationResult res = Core::BenchmarkService::instance().runBenchmark(
            opts, finalStats, progressCb, m_cancelToken);

        if (!m_shuttingDown.load())
        {
            QMetaObject::invokeMethod(
                this,
                [this, res, finalStats]() { onBenchmarkFinished(res, finalStats); },
                Qt::QueuedConnection);
        }
    });
    m_workerThread->start();
}

void BenchmarkDialog::onTimerTick()
{
    const qint64 now = m_finishTimeSet ? m_finishTickMs : QDateTime::currentMSecsSinceEpoch();
    const quint64 elapsedMs = static_cast<quint64>(qMax<qint64>(0, now - m_startTickMs));
    if (m_finishTimeSet)
        m_elapsedVal->setText(QStringLiteral("%1.%2 s").arg(elapsedMs / 1000).arg(elapsedMs % 1000, 3, 10, QLatin1Char('0')));
    else
        m_elapsedVal->setText(QStringLiteral("%1 s").arg(elapsedMs / 1000));

    Core::BenchStats stats;
    bool dirty = false;
    {
        QMutexLocker locker(&m_statsMutex);
        if (m_statsDirty)
        {
            stats = m_latestStats;
            m_statsDirty = false;
            dirty = true;
        }
    }
    if (dirty)
        applyStatsToUi(stats);
}

void BenchmarkDialog::applyStatsToUi(const Core::BenchStats &stats)
{
    m_passesVal->setText(QStringLiteral("%1 /").arg(stats.passesCompleted));

    if (stats.dictionarySize > 0)
    {
        const QString sizeStr = formatDictComboLabel(stats.dictionarySize);
        m_compSize1->setText(sizeStr);
        m_compSize2->setText(sizeStr);
        m_decompSize1->setText(sizeStr);
        m_decompSize2->setText(sizeStr);
    }

    if (stats.compSpeedKBps > 0.0 || stats.compRatingMips > 0.0)
    {
        const QString cUsage = QStringLiteral("%1%").arg(qRound(stats.compCpuUsagePercent));
        const QString cSpeed = QStringLiteral("%1 KB/s").arg(qRound64(stats.compSpeedKBps));
        const QString cRpu = formatGips(stats.compRpuMips);
        const QString cRating = formatGips(stats.compRatingMips);

        m_compUsage1->setText(cUsage);
        m_compSpeed1->setText(cSpeed);
        m_compRpu1->setText(cRpu);
        m_compRating1->setText(cRating);

        m_compUsage2->setText(cUsage);
        m_compSpeed2->setText(cSpeed);
        m_compRpu2->setText(cRpu);
        m_compRating2->setText(cRating);
    }

    if (stats.decompSpeedKBps > 0.0 || stats.decompRatingMips > 0.0)
    {
        const QString dUsage = QStringLiteral("%1%").arg(qRound(stats.decompCpuUsagePercent));
        const QString dSpeed = QStringLiteral("%1 KB/s").arg(qRound64(stats.decompSpeedKBps));
        const QString dRpu = formatGips(stats.decompRpuMips);
        const QString dRating = formatGips(stats.decompRatingMips);

        m_decompUsage1->setText(dUsage);
        m_decompSpeed1->setText(dSpeed);
        m_decompRpu1->setText(dRpu);
        m_decompRating1->setText(dRating);

        m_decompUsage2->setText(dUsage);
        m_decompSpeed2->setText(dSpeed);
        m_decompRpu2->setText(dRpu);
        m_decompRating2->setText(dRating);
    }

    if (stats.totalRatingMips > 0.0 || stats.finished)
    {
        m_totalUsageVal->setText(QStringLiteral("%1%").arg(qRound(stats.totalCpuUsagePercent)));
        m_totalRpuVal->setText(formatGips(stats.totalRpuMips));
        m_totalRatingVal->setText(formatGips(stats.totalRatingMips));
    }

    if (!stats.cpuName.isEmpty())
        m_cpuLabel->setText(stats.cpuName);
    if (!stats.sysInfo.isEmpty())
        m_sysLabel->setText(stats.sysInfo);
    if (!stats.logText.isEmpty())
        m_logEdit->setPlainText(stats.logText);
}

void BenchmarkDialog::onBenchmarkFinished(const Core::OperationResult &result,
                                          const Core::BenchStats &finalStats)
{
    m_finishTickMs = QDateTime::currentMSecsSinceEpoch();
    m_finishTimeSet = true;
    m_timer->stop();

    if (m_workerThread)
    {
        if (m_workerThread->isRunning())
            m_workerThread->wait();
        delete m_workerThread;
        m_workerThread = nullptr;
    }

    m_stopBtn->setEnabled(false);

    if (m_exitAsked)
    {
        QDialog::reject();
        return;
    }

    applyStatsToUi(finalStats);
    onTimerTick();

    if (!result.ok && !result.cancelled && !result.errorMessage.isEmpty())
    {
        m_errorLabel->setText(tr("ERROR: ") + result.errorMessage);
        showErrorBox(this, result.errorMessage);
    }
    else
    {
        m_errorLabel->clear();
    }

    if (m_needRestart)
        startBenchmark();
}

void BenchmarkDialog::waitForWorker()
{
    if (m_timer && m_timer->isActive())
        m_timer->stop();
    m_cancelToken.cancel();
    if (m_workerThread)
    {
        if (m_workerThread->isRunning())
            m_workerThread->wait();
        delete m_workerThread;
        m_workerThread = nullptr;
    }
}

void BenchmarkDialog::reject()
{
    m_exitAsked = true;
    if (m_workerThread && m_workerThread->isRunning())
    {
        m_errorLabel->setText(tr("Cancel ..."));
        m_cancelToken.cancel();
        return;
    }
    QDialog::reject();
}

void BenchmarkDialog::closeEvent(QCloseEvent *event)
{
    m_shuttingDown.store(true);
    waitForWorker();
    QDialog::closeEvent(event);
}

void BenchmarkDialog::onHelp()
{
    showHelpTopic(this, QStringLiteral("fm/benchmark.htm"));
}

} // namespace UI
} // namespace SevenZip
