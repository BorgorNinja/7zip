#include "SplitDialog.h"
#include "DialogUtils.h"

#include "core/FileSystemService.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace SevenZip {
namespace UI {

SplitDialog::SplitDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Split File"));
    setModal(true);
    setMinimumWidth(460);
    applySevenZipIcon(this);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(8);

    auto *pathLabel = new QLabel(tr("&Split to:"), this);
    layout->addWidget(pathLabel);

    auto *pathRow = new QHBoxLayout();
    m_pathCombo = new QComboBox(this);
    m_pathCombo->setEditable(true);
    m_pathCombo->setInsertPolicy(QComboBox::NoInsert);
    pathLabel->setBuddy(m_pathCombo);
    pathRow->addWidget(m_pathCombo, 1);

    auto *browseBtn = new QPushButton(QStringLiteral("..."), this);
    browseBtn->setFixedWidth(36);
    pathRow->addWidget(browseBtn);
    layout->addLayout(pathRow);

    auto *volLabel = new QLabel(tr("Split to &volumes, bytes:"), this);
    layout->addWidget(volLabel);

    m_volumeCombo = new QComboBox(this);
    m_volumeCombo->setEditable(true);
    m_volumeCombo->setInsertPolicy(QComboBox::NoInsert);
    volLabel->setBuddy(m_volumeCombo);
    const QStringList presets = Core::FileSystemService::presetVolumeSizeStrings();
    m_volumeCombo->addItems(presets);
    if (m_volumeCombo->count() > 0)
        m_volumeCombo->setCurrentIndex(0);
    m_volumeCombo->setMaximumWidth(220);
    layout->addWidget(m_volumeCombo);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &SplitDialog::onAccepted);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(browseBtn, &QPushButton::clicked, this, &SplitDialog::onBrowseDir);
}

void SplitDialog::setFilePath(const QString &filePath)
{
    m_filePath = filePath;
    if (m_filePath.isEmpty())
        setWindowTitle(tr("Split File"));
    else
        setWindowTitle(tr("Split File") + QLatin1Char(' ') + m_filePath);
}

void SplitDialog::setOutputDir(const QString &outputDir)
{
    m_pathCombo->setEditText(outputDir);
}

void SplitDialog::setPathHistory(const QStringList &history)
{
    populateComboHistory(m_pathCombo, m_pathCombo->currentText(), history);
}

QString SplitDialog::outputDir() const
{
    return m_pathCombo->currentText().trimmed();
}

Core::SplitOptions SplitDialog::splitOptions() const
{
    Core::SplitOptions opts;
    opts.inputFilePath = m_filePath;
    opts.outputDir = outputDir();
    opts.volumeSizes = m_volumeSizes;
    return opts;
}

void SplitDialog::onBrowseDir()
{
    QString chosen;
    if (browseExistingDirectory(this, tr("Specify a location"), m_pathCombo->currentText(), chosen))
    {
        m_pathCombo->setCurrentIndex(-1);
        m_pathCombo->setEditText(chosen);
    }
}

void SplitDialog::onAccepted()
{
    const QString volStr = m_volumeCombo->currentText().trimmed();
    bool ok = false;
    const QList<quint64> sizes = Core::FileSystemService::parseVolumeSizes(volStr, &ok);
    if (!ok || sizes.isEmpty())
    {
        showErrorBox(this, tr("Incorrect volume size"));
        return;
    }
    m_volumeSizes = sizes;
    accept();
}

} // namespace UI
} // namespace SevenZip
