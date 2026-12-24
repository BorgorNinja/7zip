#pragma once

#include "core/CoreTypes.h"

#include <QDialog>
#include <QList>
#include <QString>
#include <QStringList>

class QCheckBox;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;
class QWidget;

namespace SevenZip {
namespace UI {

/// Checksum calculation and results dialog matching upstream HashGUI / ShowHashResults.
class HashDialog : public QDialog
{
    Q_OBJECT

public:
    explicit HashDialog(QWidget *parent = nullptr);
    ~HashDialog() override = default;

    void setSummary(const Core::HashSummary &summary);
    void setInputPaths(const QStringList &paths, const QStringList &selectedAlgorithms = {});

    /// Runs hash calculation with ProgressDialog and displays results in HashDialog.
    static Core::OperationResult computeAndShow(QWidget *parent,
                                                const QStringList &paths,
                                                const QStringList &algorithms);

private slots:
    void onCalculateClicked();
    void onItemActivated(QTreeWidgetItem *item, int column);

private:
    void populateSummaryTree(const Core::HashSummary &summary);

    QStringList m_inputPaths;
    QWidget *m_algoPanel = nullptr;
    QList<QCheckBox *> m_algoChecks;
    QPushButton *m_calcBtn = nullptr;
    QTreeWidget *m_tree = nullptr;
};

} // namespace UI
} // namespace SevenZip
