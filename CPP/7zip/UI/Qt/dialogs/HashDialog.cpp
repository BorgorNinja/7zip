// SPDX-License-Identifier: LGPL-2.1-or-later
// Copyright (C) 1999-2026 Igor Pavlov and Qt6 Linux Port contributors
// Modified 2026-12-24 / 2026-12-25: Qt6 GUI modernization, theming, and UI fixes.

#include "HashDialog.h"
#include "AppTheme.h"
#include "DialogUtils.h"
#include "EditDialog.h"
#include "ProgressDialog.h"

#include "common/FormatHelpers.h"
#include "core/HashService.h"

#include <QBrush>
#include <QCheckBox>
#include <QColor>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QPushButton>
#include <QShortcut>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace SevenZip {
namespace UI {

HashDialog::HashDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Checksum information"));
    setModal(true);
    resize(940, 500);
    setMinimumSize(780, 400);
    applySevenZipIcon(this);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(10);

    // Optional interactive algorithm selector (shown when setInputPaths is used without summary)
    m_algoPanel = new QGroupBox(tr("Algorithms"), this);
    auto *algoLayout = new QHBoxLayout(m_algoPanel);
    QStringList algos = Core::HashService::instance().availableAlgorithms();
    if (algos.isEmpty())
        algos = {QStringLiteral("CRC32"), QStringLiteral("CRC64"), QStringLiteral("SHA1"), QStringLiteral("SHA256"), QStringLiteral("BLAKE2sp"), QStringLiteral("XXH64")};

    for (const QString &alg : algos)
    {
        auto *chk = new QCheckBox(alg, m_algoPanel);
        if (alg == QLatin1String("CRC32") || alg == QLatin1String("SHA256"))
            chk->setChecked(true);
        algoLayout->addWidget(chk);
        m_algoChecks.append(chk);
    }
    m_calcBtn = new QPushButton(tr("&Calculate"), m_algoPanel);
    AppTheme::markPrimaryButton(m_calcBtn);
    algoLayout->addWidget(m_calcBtn);
    m_algoPanel->setVisible(false);
    layout->addWidget(m_algoPanel);

    m_tree = new QTreeWidget(this);
    m_tree->setColumnCount(2);
    m_tree->setHeaderLabels({tr("Property"), tr("Value")});
    m_tree->setRootIsDecorated(false);
    m_tree->setIndentation(0);
    m_tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_tree->setAllColumnsShowFocus(true);
    m_tree->setAlternatingRowColors(true);
    m_tree->header()->setStretchLastSection(true);
    layout->addWidget(m_tree, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    QPushButton *copyBtn = buttons->addButton(tr("Copy"), QDialogButtonBox::ActionRole);
    AppTheme::markPrimaryButton(buttons->button(QDialogButtonBox::Close));
    connect(copyBtn, &QPushButton::clicked, this, [this]() {
        copyTreeRowsToClipboard(m_tree, true);
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::accept);
    layout->addWidget(buttons);

    connect(m_calcBtn, &QPushButton::clicked, this, &HashDialog::onCalculateClicked);
    connect(m_tree, &QTreeWidget::itemActivated, this, &HashDialog::onItemActivated);

    auto *copyShortcut = new QShortcut(QKeySequence::Copy, m_tree);
    connect(copyShortcut, &QShortcut::activated, this, [this]() {
        copyTreeRowsToClipboard(m_tree, false);
    });
    auto *selectAllShortcut = new QShortcut(QKeySequence::SelectAll, m_tree);
    connect(selectAllShortcut, &QShortcut::activated, this, [this]() {
        m_tree->selectAll();
    });
}

void HashDialog::setSummary(const Core::HashSummary &summary)
{
    m_algoPanel->setVisible(false);
    setWindowTitle(tr("Checksum information"));
    populateSummaryTree(summary);
}

void HashDialog::setInputPaths(const QStringList &paths, const QStringList &selectedAlgorithms)
{
    m_inputPaths = paths;
    m_algoPanel->setVisible(true);
    setWindowTitle(tr("Checksum"));
    if (!selectedAlgorithms.isEmpty())
    {
        for (QCheckBox *chk : m_algoChecks)
        {
            const bool want = selectedAlgorithms.contains(chk->text(), Qt::CaseInsensitive)
                              || selectedAlgorithms.contains(QStringLiteral("*"));
            chk->setChecked(want);
        }
    }
}

void HashDialog::populateSummaryTree(const Core::HashSummary &summary)
{
    m_tree->clear();
    QFont monoFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    if (monoFont.pointSizeF() > 9.0)
        monoFont.setPointSizeF(monoFont.pointSizeF() - 1.0);

    auto addRow = [this, &monoFont](const QString &key, const QString &val, bool mono = false) {
        auto *item = new QTreeWidgetItem(m_tree);
        item->setText(0, key);
        QFont keyFont = item->font(0);
        keyFont.setWeight(QFont::DemiBold);
        item->setFont(0, keyFont);
        QString disp = val;
        disp.replace(QStringLiteral("\r\n"), QStringLiteral(" "));
        disp.replace(QLatin1Char('\n'), QLatin1Char(' '));
        item->setText(1, disp);
        item->setData(1, Qt::UserRole, val);
        item->setToolTip(1, disp);
        if (mono)
            item->setFont(1, monoFont);
    };

    if (summary.numErrors > 0)
        addRow(tr("Errors"), Z7Qt::formatNumber(summary.numErrors));

    if (summary.numFiles == 1 && summary.numDirs == 0 && !summary.files.isEmpty())
        addRow(tr("Name"), summary.files.first().filePath);
    else
    {
        if (summary.numDirs > 0)
            addRow(tr("Folders"), Z7Qt::formatNumber(summary.numDirs));
        addRow(tr("Files"), Z7Qt::formatNumber(summary.numFiles));
    }

    addRow(tr("Size"), formatDetailedBytes(summary.totalBytes));

    if (summary.numFiles == 1 && summary.numDirs == 0 && !summary.files.isEmpty())
    {
        for (const Core::HashResult &hr : summary.files.first().hashes)
            addRow(hr.algorithm, hr.hexDigest, true);
    }
    else
    {
        for (const Core::HashResult &hr : summary.dataSums)
            addRow(tr("%1 for data").arg(hr.algorithm), hr.hexDigest, true);
        for (const Core::HashResult &hr : summary.dataAndNamesSums)
            addRow(tr("%1 for data and names").arg(hr.algorithm), hr.hexDigest, true);
    }

    if (!summary.files.isEmpty() && summary.files.size() > 1)
    {
        auto *sep = new QTreeWidgetItem(m_tree);
        sep->setFlags(Qt::NoItemFlags);
        sep->setFirstColumnSpanned(true);
        sep->setSizeHint(0, QSize(0, 8));
        const QColor tint = AppTheme::isDarkActive()
                                ? QColor(QStringLiteral("#2A303B"))
                                : QColor(QStringLiteral("#E2E8F0"));
        sep->setBackground(0, QBrush(tint));
        sep->setBackground(1, QBrush(tint));
        for (const Core::FileHashReport &fr : summary.files)
        {
            QStringList vals;
            for (const Core::HashResult &hr : fr.hashes)
                vals << QStringLiteral("%1: %2").arg(hr.algorithm, hr.hexDigest);
            addRow(fr.filePath, vals.join(QStringLiteral(" | ")), true);
        }
    }

    m_tree->resizeColumnToContents(0);
    if (m_tree->columnWidth(0) < 180)
        m_tree->setColumnWidth(0, 180);
}

void HashDialog::onCalculateClicked()
{
    QStringList selected;
    for (QCheckBox *chk : m_algoChecks)
    {
        if (chk->isChecked())
            selected << chk->text();
    }
    if (selected.isEmpty())
    {
        showErrorBox(this, tr("Please select at least one hash algorithm."));
        return;
    }

    Core::HashSummary summary;
    const Core::OperationResult res = ProgressDialog::runTask(
        this,
        tr("Calculating checksum..."),
        false,
        [this, selected, &summary](const Core::ProgressCallback &pcb,
                                    const Core::PasswordCallback &,
                                    const Core::OverwriteCallback &,
                                    const Core::CancelToken &cancel) {
            summary = Core::HashService::instance().computeHashes(m_inputPaths, selected, pcb, cancel);
            Core::OperationResult op;
            op.cancelled = cancel.isCancelled();
            op.ok = (summary.numErrors == 0 && !op.cancelled);
            op.warnings = summary.errors;
            return op;
        },
        false);

    if (!res.cancelled)
        populateSummaryTree(summary);
}

void HashDialog::onItemActivated(QTreeWidgetItem *item, int /*column*/)
{
    if (!item || !(item->flags() & Qt::ItemIsSelectable))
        return;
    const QString fullVal = item->data(1, Qt::UserRole).isValid()
                                ? item->data(1, Qt::UserRole).toString()
                                : item->text(1);
    EditDialog dlg(this);
    dlg.setTitle(item->text(0));
    dlg.setText(fullVal);
    dlg.exec();
}

Core::OperationResult HashDialog::computeAndShow(QWidget *parent,
                                                 const QStringList &paths,
                                                 const QStringList &algorithms)
{
    Core::HashSummary summary;
    const Core::OperationResult res = ProgressDialog::runTask(
        parent,
        tr("Calculating checksum..."),
        false,
        [paths, algorithms, &summary](const Core::ProgressCallback &pcb,
                                      const Core::PasswordCallback &,
                                      const Core::OverwriteCallback &,
                                      const Core::CancelToken &cancel) {
            summary = Core::HashService::instance().computeHashes(paths, algorithms, pcb, cancel);
            Core::OperationResult op;
            op.cancelled = cancel.isCancelled();
            op.ok = (summary.numErrors == 0 && !op.cancelled);
            op.warnings = summary.errors;
            op.processedFiles = summary.numFiles;
            op.processedBytes = summary.totalBytes;
            return op;
        },
        false);

    if (!res.cancelled)
    {
        HashDialog dlg(parent);
        dlg.setSummary(summary);
        dlg.exec();
    }
    return res;
}

} // namespace UI
} // namespace SevenZip
