#include "LinkDialog.h"
#include "DialogUtils.h"

#include "core/FileSystemService.h"

#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

namespace SevenZip {
namespace UI {

LinkDialog::LinkDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Link"));
    setModal(true);
    setMinimumWidth(480);
    applySevenZipIcon(this);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(8);

    auto *fromLabel = new QLabel(tr("Link from:"), this);
    layout->addWidget(fromLabel);

    auto *fromRow = new QHBoxLayout();
    m_fromCombo = new QComboBox(this);
    m_fromCombo->setEditable(true);
    m_fromCombo->setInsertPolicy(QComboBox::NoInsert);
    fromLabel->setBuddy(m_fromCombo);
    fromRow->addWidget(m_fromCombo, 1);

    auto *fromBrowse = new QPushButton(QStringLiteral("..."), this);
    fromBrowse->setFixedWidth(36);
    fromRow->addWidget(fromBrowse);
    layout->addLayout(fromRow);

    auto *toLabel = new QLabel(tr("Link to:"), this);
    layout->addWidget(toLabel);

    auto *toRow = new QHBoxLayout();
    m_toCombo = new QComboBox(this);
    m_toCombo->setEditable(true);
    m_toCombo->setInsertPolicy(QComboBox::NoInsert);
    toLabel->setBuddy(m_toCombo);
    toRow->addWidget(m_toCombo, 1);

    auto *toBrowse = new QPushButton(QStringLiteral("..."), this);
    toBrowse->setFixedWidth(36);
    toRow->addWidget(toBrowse);
    layout->addLayout(toRow);

    m_currentTargetLabel = new QLabel(this);
    m_currentTargetLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_currentTargetLabel);

    auto *typeGroup = new QGroupBox(tr("Link Type"), this);
    auto *typeLayout = new QVBoxLayout(typeGroup);
    m_hardRadio = new QRadioButton(tr("Hard Link"), typeGroup);
    m_symFileRadio = new QRadioButton(tr("File Symbolic Link"), typeGroup);
    m_symDirRadio = new QRadioButton(tr("Directory Symbolic Link"), typeGroup);
    m_junctionRadio = new QRadioButton(tr("Directory Junction (Windows NTFS)"), typeGroup);
    m_wslRadio = new QRadioButton(tr("WSL (Windows NTFS)"), typeGroup);

    m_junctionRadio->setEnabled(false);
    m_junctionRadio->setToolTip(tr("NTFS junction points are only supported on Windows"));
    m_wslRadio->setEnabled(false);
    m_wslRadio->setToolTip(tr("WSL reparse points are only supported on Windows"));

    m_symFileRadio->setChecked(true);

    typeLayout->addWidget(m_hardRadio);
    typeLayout->addWidget(m_symFileRadio);
    typeLayout->addWidget(m_symDirRadio);
    typeLayout->addWidget(m_junctionRadio);
    typeLayout->addWidget(m_wslRadio);
    layout->addWidget(typeGroup);

    auto *btnRow = new QHBoxLayout();
    btnRow->addStretch(1);
    auto *linkBtn = new QPushButton(tr("&Link"), this);
    linkBtn->setDefault(true);
    auto *cancelBtn = new QPushButton(tr("Cancel"), this);
    btnRow->addWidget(linkBtn);
    btnRow->addWidget(cancelBtn);
    layout->addLayout(btnRow);

    connect(fromBrowse, &QPushButton::clicked, this, &LinkDialog::onBrowseFrom);
    connect(toBrowse, &QPushButton::clicked, this, &LinkDialog::onBrowseTo);
    connect(linkBtn, &QPushButton::clicked, this, &LinkDialog::onLinkClicked);
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
}

void LinkDialog::setPaths(const QString &curDirPrefix,
                          const QString &filePath,
                          const QString &anotherPanelPath)
{
    m_curDirPrefix = curDirPrefix;
    m_filePath = filePath;
    m_anotherPath = anotherPanelPath.isEmpty() ? curDirPrefix : anotherPanelPath;
    inspectFilePath();
}

void LinkDialog::inspectFilePath()
{
    m_currentTargetLabel->clear();
    if (m_filePath.isEmpty())
    {
        m_fromCombo->setEditText(m_anotherPath);
        return;
    }

    Core::LocalFileEntry entry;
    if (!Core::FileSystemService::instance().getEntryInfo(m_filePath, entry))
    {
        m_fromCombo->setEditText(m_anotherPath);
        m_toCombo->setEditText(m_filePath);
        m_symFileRadio->setChecked(true);
        return;
    }

    if (entry.isSymLink)
    {
        m_currentTargetLabel->setText(entry.symLinkTarget);
        m_fromCombo->setEditText(m_filePath);
        m_toCombo->setEditText(entry.symLinkTarget);
        if (entry.isDir)
            m_symDirRadio->setChecked(true);
        else
            m_symFileRadio->setChecked(true);
    }
    else
    {
        m_fromCombo->setEditText(m_anotherPath);
        m_toCombo->setEditText(m_filePath);
        if (entry.isDir)
            m_symDirRadio->setChecked(true);
        else
            m_hardRadio->setChecked(true);
    }
}

QString LinkDialog::linkFrom() const
{
    return m_fromCombo->currentText().trimmed();
}

QString LinkDialog::linkTo() const
{
    return m_toCombo->currentText().trimmed();
}

bool LinkDialog::isSymbolicLink() const
{
    return !m_hardRadio->isChecked();
}

void LinkDialog::onBrowseFrom()
{
    QString chosen;
    if (browseExistingDirectory(this, tr("Specify a location"), m_fromCombo->currentText(), chosen))
        m_fromCombo->setEditText(chosen);
}

void LinkDialog::onBrowseTo()
{
    const QString cur = m_toCombo->currentText();
    const QString chosen = QFileDialog::getOpenFileName(
        this,
        tr("Select link target"),
        cur.isEmpty() ? m_curDirPrefix : cur);
    if (!chosen.isEmpty())
        m_toCombo->setEditText(chosen);
}

void LinkDialog::onLinkClicked()
{
    QString from = linkFrom();
    const QString to = linkTo();
    if (from.isEmpty())
        return;

    if (!QFileInfo(from).isAbsolute() && !m_curDirPrefix.isEmpty())
        from = QDir(m_curDirPrefix).filePath(from);

    if (to.isEmpty())
    {
        showErrorBox(this, tr("Incorrect link target"));
        return;
    }

    const QFileInfo toInfo(to);
    const bool isDirLink = m_symDirRadio->isChecked();
    if (m_hardRadio->isChecked() && toInfo.exists() && toInfo.isDir())
    {
        showErrorBox(this, tr("Hard links to directories are not supported"));
        return;
    }
    if (!m_hardRadio->isChecked() && toInfo.exists() && toInfo.isDir() != isDirLink)
    {
        // On POSIX symlinks are uniform, but warn if user picked mismatched file/dir type
        // only when target exists and clearly mismatches: wait - upstream rejects mismatch.
        // We match upstream strict check when target exists!
        showErrorBox(this, tr("Incorrect link type"));
        return;
    }

    QString err;
    if (!Core::FileSystemService::instance().createLink(from, to, isSymbolicLink(), &err))
    {
        showErrorBox(this, err.isEmpty() ? tr("Cannot create link") : err);
        return;
    }

    accept();
}

} // namespace UI
} // namespace SevenZip
