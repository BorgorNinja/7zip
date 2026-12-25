// SPDX-License-Identifier: LGPL-2.1-or-later
// Copyright (C) 1999-2026 Igor Pavlov and Qt6 Linux Port contributors
// Modified 2026-12-24 / 2026-12-25: Qt6 GUI modernization, theming, and UI fixes.

#include "ExtractDialog.h"
#include "AppTheme.h"
#include "DialogUtils.h"

#include "core/SettingsService.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace SevenZip {
namespace UI {

ExtractDialog::ExtractDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Extract"));
    setModal(true);
    setMinimumWidth(580);
    applySevenZipIcon(this);

    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(14, 14, 14, 14);
    mainLayout->setSpacing(10);

    auto *destGroup = new QGroupBox(tr("Destination"), this);
    auto *destLayout = new QVBoxLayout(destGroup);
    destLayout->setSpacing(8);

    auto *extractToLabel = new QLabel(tr("E&xtract to:"), destGroup);
    destLayout->addWidget(extractToLabel);

    auto *pathRow = new QHBoxLayout();
    pathRow->setSpacing(6);
    m_pathCombo = new QComboBox(destGroup);
    m_pathCombo->setEditable(true);
    m_pathCombo->setInsertPolicy(QComboBox::NoInsert);
    extractToLabel->setBuddy(m_pathCombo);
    pathRow->addWidget(m_pathCombo, 1);

    auto *browseBtn = new QPushButton(QStringLiteral("..."), destGroup);
    browseBtn->setFixedWidth(36);
    browseBtn->setToolTip(tr("Specify a location for extracted files"));
    pathRow->addWidget(browseBtn);
    destLayout->addLayout(pathRow);

    auto *splitRow = new QHBoxLayout();
    splitRow->setSpacing(8);
    m_splitDestCheck = new QCheckBox(tr("Subfolder:"), destGroup);
    m_splitDestCheck->setToolTip(tr("Extract into archive-named subfolder"));
    m_subDirEdit = new QLineEdit(destGroup);
    splitRow->addWidget(m_splitDestCheck);
    splitRow->addWidget(m_subDirEdit, 1);
    destLayout->addLayout(splitRow);

    mainLayout->addWidget(destGroup);

    auto *columnsRow = new QHBoxLayout();
    columnsRow->setSpacing(12);

    // Left card: path mode, elim dup, overwrite mode
    auto *optsGroup = new QGroupBox(tr("Extraction Options"), this);
    auto *leftCol = new QVBoxLayout(optsGroup);
    leftCol->setSpacing(8);

    auto *pathModeLabel = new QLabel(tr("Path mode:"), optsGroup);
    leftCol->addWidget(pathModeLabel);

    m_pathModeCombo = new QComboBox(optsGroup);
    m_pathModeCombo->addItem(tr("Full pathnames"), static_cast<int>(Core::ExtractPathMode::FullPaths));
    m_pathModeCombo->addItem(tr("No pathnames"), static_cast<int>(Core::ExtractPathMode::NoPaths));
    m_pathModeCombo->addItem(tr("Absolute pathnames"), static_cast<int>(Core::ExtractPathMode::AbsPaths));
    pathModeLabel->setBuddy(m_pathModeCombo);
    leftCol->addWidget(m_pathModeCombo);

    m_elimDupCheck = new QCheckBox(tr("Eliminate duplication of root folder"), optsGroup);
    leftCol->addWidget(m_elimDupCheck);

    auto *overwriteLabel = new QLabel(tr("Overwrite mode:"), optsGroup);
    leftCol->addWidget(overwriteLabel);

    m_overwriteModeCombo = new QComboBox(optsGroup);
    m_overwriteModeCombo->addItem(tr("Ask before overwrite"), static_cast<int>(Core::OverwriteMode::Ask));
    m_overwriteModeCombo->addItem(tr("Overwrite without prompt"), static_cast<int>(Core::OverwriteMode::Overwrite));
    m_overwriteModeCombo->addItem(tr("Skip existing files"), static_cast<int>(Core::OverwriteMode::Skip));
    m_overwriteModeCombo->addItem(tr("Auto rename"), static_cast<int>(Core::OverwriteMode::Rename));
    m_overwriteModeCombo->addItem(tr("Auto rename existing files"), static_cast<int>(Core::OverwriteMode::RenameExisting));
    overwriteLabel->setBuddy(m_overwriteModeCombo);
    leftCol->addWidget(m_overwriteModeCombo);
    leftCol->addStretch(1);

    // Right column: Password card + Security options
    auto *rightCol = new QVBoxLayout();
    rightCol->setSpacing(10);

    auto *pwdGroup = new QGroupBox(tr("Password"), this);
    auto *pwdLayout = new QVBoxLayout(pwdGroup);
    pwdLayout->setSpacing(8);
    m_passwordEdit = new QLineEdit(pwdGroup);
    m_passwordEdit->setEchoMode(QLineEdit::Password);
    m_passwordEdit->setPlaceholderText(tr("Leave empty if unencrypted"));
    pwdLayout->addWidget(m_passwordEdit);

    m_showPasswordCheck = new QCheckBox(tr("Show Password"), pwdGroup);
    pwdLayout->addWidget(m_showPasswordCheck);
    rightCol->addWidget(pwdGroup);

    auto *secGroup = new QGroupBox(tr("Security"), this);
    auto *secLayout = new QVBoxLayout(secGroup);
    m_ntSecurityCheck = new QCheckBox(tr("Restore file security"), secGroup);
    secLayout->addWidget(m_ntSecurityCheck);
    secLayout->addStretch(1);
    rightCol->addWidget(secGroup, 1);

    columnsRow->addWidget(optsGroup, 1);
    columnsRow->addLayout(rightCol, 1);
    mainLayout->addLayout(columnsRow);

    auto *buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Help,
        this);
    AppTheme::markPrimaryButton(buttons->button(QDialogButtonBox::Ok));
    connect(buttons, &QDialogButtonBox::accepted, this, &ExtractDialog::onAccepted);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons->button(QDialogButtonBox::Help), &QPushButton::clicked, this, &ExtractDialog::onHelp);
    mainLayout->addWidget(buttons);

    connect(browseBtn, &QPushButton::clicked, this, &ExtractDialog::onBrowsePath);
    connect(m_splitDestCheck, &QCheckBox::toggled, this, &ExtractDialog::onSplitDestToggled);
    connect(m_showPasswordCheck, &QCheckBox::toggled, this, &ExtractDialog::onShowPasswordToggled);

    loadFromSettings();
}

void ExtractDialog::setArchivePath(const QString &archivePath)
{
    m_archivePath = archivePath;
    if (m_archivePath.isEmpty())
        setWindowTitle(tr("Extract"));
    else
        setWindowTitle(tr("Extract : ") + m_archivePath);
}

void ExtractDialog::setOptions(const Core::ExtractOptions &options)
{
    m_options = options;
    loadFromSettings();
}

void ExtractDialog::splitPathToParts(const QString &dirPath, QString &outPrefix, QString &outName) const
{
    QString clean = dirPath;
    while (clean.size() > 1 && clean.endsWith(QLatin1Char('/')))
        clean.chop(1);

    const int slash = clean.lastIndexOf(QLatin1Char('/'));
    if (slash < 0)
    {
        outPrefix.clear();
        outName = clean;
    }
    else
    {
        outPrefix = clean.left(slash + 1);
        outName = clean.mid(slash + 1);
    }
}

void ExtractDialog::loadFromSettings()
{
    const Core::ExtractSettings saved = Core::SettingsService::instance().extractSettings();
    const QStringList history = Core::SettingsService::instance().extractPathHistory();

    Core::ExtractPathMode pathMode = m_options.pathMode;
    if (pathMode == Core::ExtractPathMode::CurPaths)
        pathMode = Core::ExtractPathMode::FullPaths;
    if (!m_pathModeForce && saved.pathModeForce)
    {
        pathMode = (saved.pathMode == Core::ExtractPathMode::CurPaths)
                       ? Core::ExtractPathMode::FullPaths
                       : saved.pathMode;
    }
    const int pathIdx = m_pathModeCombo->findData(static_cast<int>(pathMode));
    if (pathIdx >= 0)
        m_pathModeCombo->setCurrentIndex(pathIdx);

    Core::OverwriteMode overwriteMode = m_options.overwriteMode;
    if (!m_overwriteModeForce && saved.overwriteModeForce)
        overwriteMode = saved.overwriteMode;
    const int owIdx = m_overwriteModeCombo->findData(static_cast<int>(overwriteMode));
    if (owIdx >= 0)
        m_overwriteModeCombo->setCurrentIndex(owIdx);

    m_elimDupCheck->setChecked(m_options.elimDup && saved.elimDup);
    m_ntSecurityCheck->setChecked(m_options.extractNtSecurity || saved.ntSecurity);

    m_showPasswordCheck->setChecked(saved.showPassword);
    onShowPasswordToggled(saved.showPassword);
    m_passwordEdit->setText(m_options.password);

    QString dirPath = m_options.outputDir;
    if (dirPath.isEmpty())
        dirPath = QDir::currentPath() + QLatin1Char('/');
    else if (!dirPath.endsWith(QLatin1Char('/')))
        dirPath += QLatin1Char('/');

    QString prefix = dirPath;
    QString subDir;
    const QString arcStem = m_archivePath.isEmpty()
                                ? QString()
                                : QFileInfo(m_archivePath).completeBaseName();

    QString candidatePrefix;
    QString lastPart;
    splitPathToParts(dirPath, candidatePrefix, lastPart);
    if (!candidatePrefix.isEmpty() &&
        (lastPart == QLatin1String("*") || (!arcStem.isEmpty() && lastPart == arcStem)))
    {
        prefix = candidatePrefix;
        subDir = lastPart;
    }
    else
    {
        subDir = arcStem;
    }

    if (saved.splitDest)
    {
        m_splitDestCheck->setChecked(true);
        m_subDirEdit->setText(subDir);
        m_subDirEdit->setVisible(true);
    }
    else
    {
        m_splitDestCheck->setChecked(false);
        m_subDirEdit->setText(subDir);
        m_subDirEdit->setVisible(false);
    }

    populateComboHistory(m_pathCombo, prefix, history, 16);
}

void ExtractDialog::saveToSettings(const QString &finalPath)
{
    Core::SettingsService &svc = Core::SettingsService::instance();
    Core::ExtractSettings saved = svc.extractSettings();

    saved.pathMode = m_options.pathMode;
    saved.pathModeForce = true;
    if (!m_overwriteModeForce)
        saved.overwriteModeForce = (saved.overwriteMode != m_options.overwriteMode) || saved.overwriteModeForce;
    saved.overwriteMode = m_options.overwriteMode;
    saved.splitDest = m_splitDestCheck->isChecked();
    saved.elimDup = m_options.elimDup;
    saved.ntSecurity = m_options.extractNtSecurity;
    saved.showPassword = m_showPasswordCheck->isChecked();

    svc.setExtractSettings(saved);
    svc.addExtractPathHistory(finalPath, 16);
}

void ExtractDialog::onBrowsePath()
{
    QString chosen;
    if (browseExistingDirectory(this,
                                tr("Specify a location for extracted files."),
                                m_pathCombo->currentText(),
                                chosen))
    {
        m_pathCombo->setCurrentIndex(-1);
        m_pathCombo->setEditText(chosen);
    }
}

void ExtractDialog::onSplitDestToggled(bool checked)
{
    m_subDirEdit->setVisible(checked);
}

void ExtractDialog::onShowPasswordToggled(bool checked)
{
    m_passwordEdit->setEchoMode(checked ? QLineEdit::Normal : QLineEdit::Password);
}

void ExtractDialog::onHelp()
{
    showHelpTopic(this, QStringLiteral("fm/plugins/7-zip/extract.htm"));
}

void ExtractDialog::onAccepted()
{
    m_options.pathMode = static_cast<Core::ExtractPathMode>(m_pathModeCombo->currentData().toInt());
    m_options.overwriteMode = static_cast<Core::OverwriteMode>(m_overwriteModeCombo->currentData().toInt());
    m_options.elimDup = m_elimDupCheck->isChecked();
    m_options.extractNtSecurity = m_ntSecurityCheck->isChecked();
    m_options.password = m_passwordEdit->text();

    QString outDir = m_pathCombo->currentText().trimmed();
    if (!outDir.isEmpty() && !outDir.endsWith(QLatin1Char('/')))
        outDir += QLatin1Char('/');

    if (m_splitDestCheck->isChecked())
    {
        const QString sub = m_subDirEdit->text().trimmed();
        if (!sub.isEmpty())
        {
            outDir += sub;
            if (!outDir.endsWith(QLatin1Char('/')))
                outDir += QLatin1Char('/');
        }
    }

    m_options.outputDir = outDir;
    saveToSettings(outDir);
    accept();
}

} // namespace UI
} // namespace SevenZip
