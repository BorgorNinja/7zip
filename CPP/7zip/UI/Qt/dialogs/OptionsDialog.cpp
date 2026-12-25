// SPDX-License-Identifier: LGPL-2.1-or-later
// Copyright (C) 1999-2026 Igor Pavlov and Qt6 Linux Port contributors
// Modified 2026-12-24 / 2026-12-25: Qt6 GUI modernization, theming, and UI fixes.

#include "OptionsDialog.h"
#include "AppTheme.h"
#include "DialogUtils.h"

#include "core/ArchiveService.h"
#include "core/BenchmarkService.h"
#include "core/SettingsService.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace SevenZip {
namespace UI {

OptionsDialog::OptionsDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Options"));
    setModal(true);
    resize(540, 520);
    setMinimumSize(460, 440);
    applySevenZipIcon(this);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(10);

    m_tabs = new QTabWidget(this);
    m_tabs->addTab(createSystemPage(), tr("System"));
    m_tabs->addTab(createMenuPage(), tr("7-Zip"));
    m_tabs->addTab(createFoldersPage(), tr("Folders"));
    m_tabs->addTab(createEditPage(), tr("Editor"));
    m_tabs->addTab(createSettingsPage(), tr("Settings"));
    m_tabs->addTab(createLangPage(), tr("Language"));
    layout->addWidget(m_tabs, 1);

    m_buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Apply | QDialogButtonBox::Help,
        this);
    m_applyBtn = m_buttons->button(QDialogButtonBox::Apply);
    m_applyBtn->setEnabled(false);
    AppTheme::markPrimaryButton(m_buttons->button(QDialogButtonBox::Ok));

    connect(m_buttons, &QDialogButtonBox::accepted, this, &OptionsDialog::onAccepted);
    connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_applyBtn, &QPushButton::clicked, this, &OptionsDialog::onApply);
    connect(m_buttons->button(QDialogButtonBox::Help), &QPushButton::clicked, this, &OptionsDialog::onHelp);
    layout->addWidget(m_buttons);

    loadAllPages();
    m_initMode = false;
}

QWidget *OptionsDialog::createSystemPage()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setSpacing(8);

    layout->addWidget(new QLabel(tr("Associate 7-Zip with:"), page));

    auto *btnRow = new QHBoxLayout();
    m_assocToggleBtn = new QPushButton(tr("+ (Toggle All)"), page);
    btnRow->addStretch(1);
    btnRow->addWidget(m_assocToggleBtn);
    layout->addLayout(btnRow);

    m_assocTree = new QTreeWidget(page);
    m_assocTree->setColumnCount(2);
    m_assocTree->setHeaderLabels({tr("Type"), tr("Current User")});
    m_assocTree->setRootIsDecorated(false);
    m_assocTree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_assocTree->header()->setStretchLastSection(true);
    layout->addWidget(m_assocTree, 1);

    connect(m_assocToggleBtn, &QPushButton::clicked, this, [this]() {
        bool anyUnchecked = false;
        for (int i = 0; i < m_assocTree->topLevelItemCount(); ++i)
        {
            if (m_assocTree->topLevelItem(i)->checkState(0) == Qt::Unchecked)
            {
                anyUnchecked = true;
                break;
            }
        }
        const Qt::CheckState nextState = anyUnchecked ? Qt::Checked : Qt::Unchecked;
        for (int i = 0; i < m_assocTree->topLevelItemCount(); ++i)
        {
            QTreeWidgetItem *it = m_assocTree->topLevelItem(i);
            it->setCheckState(0, nextState);
            it->setText(1, nextState == Qt::Checked ? QStringLiteral("7-Zip") : QString());
        }
        markChanged();
    });

    connect(m_assocTree, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *it, int col) {
        if (m_initMode || col != 0 || !it)
            return;
        it->setText(1, it->checkState(0) == Qt::Checked ? QStringLiteral("7-Zip") : QString());
        markChanged();
    });

    return page;
}

QWidget *OptionsDialog::createMenuPage()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setSpacing(6);

    m_integrateMenuCheck = new QCheckBox(tr("Integrate 7-Zip to shell context menu"), page);
    m_integrateMenuCheck->setToolTip(tr("Desktop file / file-manager MIME integration on Linux"));
    m_cascadedCheck = new QCheckBox(tr("Cascaded context menu"), page);
    m_menuIconsCheck = new QCheckBox(tr("Icons in context menu"), page);
    m_menuElimDupCheck = new QCheckBox(tr("Eliminate duplication of root folder"), page);

    layout->addWidget(m_integrateMenuCheck);
    layout->addWidget(m_cascadedCheck);
    layout->addWidget(m_menuIconsCheck);
    layout->addWidget(m_menuElimDupCheck);

    auto *zoneRow = new QHBoxLayout();
    zoneRow->addWidget(new QLabel(tr("Propagate Zone.Id stream:"), page));
    m_zoneCombo = new QComboBox(page);
    m_zoneCombo->addItem(tr("* No"), 0);
    m_zoneCombo->addItem(tr("Yes"), 1);
    m_zoneCombo->addItem(tr("For Office files"), 2);
    zoneRow->addWidget(m_zoneCombo);
    layout->addLayout(zoneRow);

    layout->addWidget(new QLabel(tr("Context menu items:"), page));
    m_menuItemsTree = new QTreeWidget(page);
    m_menuItemsTree->setColumnCount(1);
    m_menuItemsTree->setHeaderHidden(true);
    m_menuItemsTree->setRootIsDecorated(false);
    const QStringList menuItems = {
        tr("Open archive"),
        tr("Open archive >"),
        tr("Extract files..."),
        tr("Extract Here"),
        tr("Extract to \"<Folder>\\\""),
        tr("Test archive"),
        tr("Add to archive..."),
        tr("Add to \"<Archive>.7z\""),
        tr("Add to \"<Archive>.zip\""),
        tr("CRC SHA >"),
        tr("7-Zip > CRC SHA >")
    };
    for (const QString &label : menuItems)
    {
        auto *it = new QTreeWidgetItem(m_menuItemsTree);
        it->setText(0, label);
        it->setCheckState(0, Qt::Checked);
    }
    layout->addWidget(m_menuItemsTree, 1);

    connect(m_integrateMenuCheck, &QCheckBox::toggled, this, &OptionsDialog::markChanged);
    connect(m_cascadedCheck, &QCheckBox::toggled, this, &OptionsDialog::markChanged);
    connect(m_menuIconsCheck, &QCheckBox::toggled, this, &OptionsDialog::markChanged);
    connect(m_menuElimDupCheck, &QCheckBox::toggled, this, &OptionsDialog::markChanged);
    connect(m_zoneCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &OptionsDialog::markChanged);
    connect(m_menuItemsTree, &QTreeWidget::itemChanged, this, [this]() { markChanged(); });

    return page;
}

QWidget *OptionsDialog::createFoldersPage()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setSpacing(8);

    layout->addWidget(new QLabel(tr("&Working folder"), page));

    m_workSysRadio = new QRadioButton(tr("&System temp folder"), page);
    m_workCurRadio = new QRadioButton(tr("&Current"), page);
    m_workSpecRadio = new QRadioButton(tr("Specified:"), page);

    layout->addWidget(m_workSysRadio);
    layout->addWidget(m_workCurRadio);
    layout->addWidget(m_workSpecRadio);

    auto *pathRow = new QHBoxLayout();
    pathRow->addSpacing(18);
    m_workPathEdit = new QLineEdit(page);
    m_workBrowseBtn = new QPushButton(QStringLiteral("..."), page);
    m_workBrowseBtn->setFixedWidth(36);
    pathRow->addWidget(m_workPathEdit, 1);
    pathRow->addWidget(m_workBrowseBtn);
    layout->addLayout(pathRow);

    m_workRemovableCheck = new QCheckBox(tr("Use for removable drives only"), page);
    layout->addWidget(m_workRemovableCheck);
    layout->addStretch(1);

    auto updateWorkControls = [this]() {
        const bool spec = m_workSpecRadio->isChecked();
        m_workPathEdit->setEnabled(spec);
        m_workBrowseBtn->setEnabled(spec);
    };

    connect(m_workSysRadio, &QRadioButton::toggled, this, [this, updateWorkControls](bool) {
        updateWorkControls();
        markChanged();
    });
    connect(m_workCurRadio, &QRadioButton::toggled, this, [this, updateWorkControls](bool) {
        updateWorkControls();
        markChanged();
    });
    connect(m_workSpecRadio, &QRadioButton::toggled, this, [this, updateWorkControls](bool) {
        updateWorkControls();
        markChanged();
    });
    connect(m_workPathEdit, &QLineEdit::textChanged, this, &OptionsDialog::markChanged);
    connect(m_workRemovableCheck, &QCheckBox::toggled, this, &OptionsDialog::markChanged);
    connect(m_workBrowseBtn, &QPushButton::clicked, this, [this]() {
        QString chosen;
        if (browseExistingDirectory(this,
                                    tr("Specify a location for temporary archive files."),
                                    m_workPathEdit->text(),
                                    chosen))
        {
            m_workPathEdit->setText(chosen);
        }
    });

    return page;
}

QWidget *OptionsDialog::createEditPage()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setSpacing(8);

    auto addEditorField = [this, page, layout](const QString &labelText, QLineEdit *&editOut) {
        auto *lbl = new QLabel(labelText, page);
        layout->addWidget(lbl);
        auto *row = new QHBoxLayout();
        editOut = new QLineEdit(page);
        lbl->setBuddy(editOut);
        auto *btn = new QPushButton(QStringLiteral("..."), page);
        btn->setFixedWidth(36);
        row->addWidget(editOut, 1);
        row->addWidget(btn);
        layout->addLayout(row);

        connect(editOut, &QLineEdit::textChanged, this, &OptionsDialog::markChanged);
        connect(btn, &QPushButton::clicked, this, [this, editOut]() {
            QString chosen;
            if (browseExistingFile(this, tr("Select program"), editOut->text(), tr("All Files (*)"), chosen))
                editOut->setText(chosen);
        });
    };

    addEditorField(tr("&View:"), m_viewerEdit);
    addEditorField(tr("&Editor:"), m_editorEdit);
    addEditorField(tr("&Diff:"), m_diffEdit);
    layout->addStretch(1);

    return page;
}

QWidget *OptionsDialog::createSettingsPage()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setSpacing(6);

    m_showDotsCheck = new QCheckBox(tr("Show \"..\" item"), page);
    m_realIconsCheck = new QCheckBox(tr("Show real file &icons"), page);
    m_fullRowCheck = new QCheckBox(tr("&Full row select"), page);
    m_showGridCheck = new QCheckBox(tr("Show &grid lines"), page);
    m_singleClickCheck = new QCheckBox(tr("&Single-click to open an item"), page);
    m_altSelectCheck = new QCheckBox(tr("&Alternative selection mode"), page);
    m_showHiddenCheck = new QCheckBox(tr("Show &hidden files"), page);
    m_showSysMenuCheck = new QCheckBox(tr("Show system &menu"), page);
    m_largePagesCheck = new QCheckBox(tr("Use &large memory pages"), page);

    layout->addWidget(m_showDotsCheck);
    layout->addWidget(m_realIconsCheck);
    layout->addWidget(m_fullRowCheck);
    layout->addWidget(m_showGridCheck);
    layout->addWidget(m_singleClickCheck);
    layout->addWidget(m_altSelectCheck);
    layout->addWidget(m_showHiddenCheck);
    layout->addWidget(m_showSysMenuCheck);
    layout->addWidget(m_largePagesCheck);
    layout->addSpacing(6);

    auto *themeRow = new QHBoxLayout();
    auto *themeLabel = new QLabel(tr("Color theme:"), page);
    m_themeCombo = new QComboBox(page);
    m_themeCombo->addItem(tr("System (Auto)"), 0);
    m_themeCombo->addItem(tr("Light"), 1);
    m_themeCombo->addItem(tr("Dark"), 2);
    themeLabel->setBuddy(m_themeCombo);
    themeRow->addWidget(themeLabel);
    themeRow->addWidget(m_themeCombo);
    themeRow->addStretch(1);
    layout->addLayout(themeRow);
    layout->addSpacing(4);

    auto *memLabel = new QLabel(tr("Maximum amount of RAM memory usage allowed to unpack archives:"), page);
    memLabel->setWordWrap(true);
    layout->addWidget(memLabel);

    auto *memRow = new QHBoxLayout();
    memRow->addSpacing(12);
    m_memLimitCheck = new QCheckBox(tr("Enable RAM limit:"), page);
    m_memLimitSpin = new QSpinBox(page);
    m_memLimitSpin->setMinimum(1);
    m_memLimitSpin->setMaximum(16384);
    m_memRamLabel = new QLabel(tr("GB"), page);
    memRow->addWidget(m_memLimitCheck);
    memRow->addWidget(m_memLimitSpin);
    memRow->addWidget(m_memRamLabel);
    memRow->addStretch(1);
    layout->addLayout(memRow);
    layout->addStretch(1);

    const QCheckBox *checks[] = {
        m_showDotsCheck, m_realIconsCheck, m_fullRowCheck, m_showGridCheck,
        m_singleClickCheck, m_altSelectCheck, m_showHiddenCheck,
        m_showSysMenuCheck, m_largePagesCheck
    };
    for (const QCheckBox *chk : checks)
        connect(chk, &QCheckBox::toggled, this, &OptionsDialog::markChanged);

    connect(m_themeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &OptionsDialog::markChanged);
    connect(m_memLimitCheck, &QCheckBox::toggled, this, [this](bool checked) {
        m_memLimitSpin->setEnabled(checked);
        markChanged();
    });
    connect(m_memLimitSpin, QOverload<int>::of(&QSpinBox::valueChanged), this, &OptionsDialog::markChanged);

    return page;
}

QWidget *OptionsDialog::createLangPage()
{
    auto *page = new QWidget(this);
    auto *layout = new QVBoxLayout(page);
    layout->setSpacing(8);

    auto *lbl = new QLabel(tr("Language:"), page);
    layout->addWidget(lbl);

    m_langCombo = new QComboBox(page);
    m_langCombo->addItem(tr("English : English  ---"), QStringLiteral("-"));
    lbl->setBuddy(m_langCombo);
    layout->addWidget(m_langCombo);

    m_langInfoLabel = new QLabel(tr("- : Built-in English (100%)"), page);
    m_langInfoLabel->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_langInfoLabel->setWordWrap(true);
    layout->addWidget(m_langInfoLabel, 1);

    connect(m_langCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &OptionsDialog::markChanged);

    return page;
}

void OptionsDialog::loadAllPages()
{
    Core::SettingsService &svc = Core::SettingsService::instance();

    // System page
    const Core::SystemSettings sys = svc.systemSettings();
    m_assocTree->clear();
    QStringList exts;
    Core::ArchiveService &arcSvc = Core::ArchiveService::instance();
    if (!arcSvc.isLoaded())
        arcSvc.initialize();
    for (const Core::ArchiveFormatInfo &f : arcSvc.supportedFormats())
    {
        if (f.isHashHandler)
            continue;
        for (const QString &e : f.extensions)
        {
            if (!e.isEmpty() && !exts.contains(e, Qt::CaseInsensitive))
                exts.append(e.toLower());
        }
    }
    if (exts.isEmpty())
    {
        exts = {QStringLiteral("7z"), QStringLiteral("zip"), QStringLiteral("rar"),
                QStringLiteral("tar"), QStringLiteral("gz"), QStringLiteral("bz2"),
                QStringLiteral("xz"), QStringLiteral("iso"), QStringLiteral("cab"),
                QStringLiteral("wim")};
    }
    exts.sort();
    for (const QString &ext : exts)
    {
        const bool assoc = sys.associatedExtensions.contains(ext, Qt::CaseInsensitive);
        auto *it = new QTreeWidgetItem(m_assocTree);
        it->setText(0, ext);
        it->setCheckState(0, assoc ? Qt::Checked : Qt::Unchecked);
        it->setText(1, assoc ? QStringLiteral("7-Zip") : QString());
    }
    m_assocTree->resizeColumnToContents(0);

    // Menu page
    m_cascadedCheck->setChecked(sys.contextMenuCascaded);
    m_menuIconsCheck->setChecked(sys.contextMenuIcons);
    m_menuElimDupCheck->setChecked(sys.contextMenuElimDup);
    m_integrateMenuCheck->setChecked(!sys.associatedExtensions.isEmpty());

    // Folders page
    const Core::FoldersSettings fs = svc.foldersSettings();
    if (fs.workDirMode == Core::FoldersSettings::WorkDirMode::Current)
        m_workCurRadio->setChecked(true);
    else if (fs.workDirMode == Core::FoldersSettings::WorkDirMode::Specified)
        m_workSpecRadio->setChecked(true);
    else
        m_workSysRadio->setChecked(true);
    m_workPathEdit->setText(fs.workDirPath);
    m_workPathEdit->setEnabled(m_workSpecRadio->isChecked());
    m_workBrowseBtn->setEnabled(m_workSpecRadio->isChecked());
    m_workRemovableCheck->setChecked(fs.forRemovableOnly);

    // Editor page
    const Core::EditorSettings es = svc.editorSettings();
    m_viewerEdit->setText(es.viewerPath);
    m_editorEdit->setText(es.editorPath);
    m_diffEdit->setText(es.diffPath);

    // Settings page
    const Core::FmViewSettings fm = svc.fmSettings();
    m_showDotsCheck->setChecked(fm.showDots);
    m_realIconsCheck->setChecked(fm.showRealFileIcons);
    m_fullRowCheck->setChecked(fm.fullRowSelect);
    m_showGridCheck->setChecked(fm.showGrid);
    m_singleClickCheck->setChecked(fm.singleClick);
    m_altSelectCheck->setChecked(fm.alternativeSelection);
    m_showHiddenCheck->setChecked(fm.showHidden);
    m_showSysMenuCheck->setChecked(fm.showSystemMenu);
    m_largePagesCheck->setChecked(fm.largePages);

    const quint64 ramBytes = Core::BenchmarkService::totalRamBytes();
    const quint32 ramGB = qMax<quint32>(1, static_cast<quint32>((ramBytes + (1ULL << 29)) >> 30));
    m_memRamLabel->setText(ramBytes > 0 ? tr("GB / %1 GB (RAM)").arg(ramGB) : tr("GB"));
    const int maxLimit = (ramGB >= 16384) ? 16384 : (ramGB > 1 ? static_cast<int>(ramGB) - 1 : 1);
    m_memLimitSpin->setRange(1, qMax(1, maxLimit));

    const bool hasLimit = (fm.extractMemLimitGB > 0);
    m_memLimitCheck->setChecked(hasLimit);
    m_memLimitSpin->setEnabled(hasLimit);
    m_memLimitSpin->setValue(hasLimit ? static_cast<int>(fm.extractMemLimitGB) : 4);

    if (m_themeCombo)
    {
        const int tIdx = m_themeCombo->findData(fm.uiTheme);
        m_themeCombo->setCurrentIndex(tIdx >= 0 ? tIdx : 0);
    }

    // Language page
    m_initialLang = sys.language.isEmpty() ? QStringLiteral("-") : sys.language;
    const int lIdx = m_langCombo->findData(m_initialLang);
    if (lIdx >= 0)
        m_langCombo->setCurrentIndex(lIdx);
}

bool OptionsDialog::applyAllPages()
{
    Core::SettingsService &svc = Core::SettingsService::instance();

    Core::SystemSettings sys = svc.systemSettings();
    sys.associatedExtensions.clear();
    for (int i = 0; i < m_assocTree->topLevelItemCount(); ++i)
    {
        QTreeWidgetItem *it = m_assocTree->topLevelItem(i);
        if (it->checkState(0) == Qt::Checked)
            sys.associatedExtensions.append(it->text(0));
    }
    sys.contextMenuCascaded = m_cascadedCheck->isChecked();
    sys.contextMenuIcons = m_menuIconsCheck->isChecked();
    sys.contextMenuElimDup = m_menuElimDupCheck->isChecked();
    const QString chosenLang = m_langCombo->currentData().toString();
    const bool langChanged = (chosenLang != m_initialLang);
    sys.language = chosenLang;
    svc.setSystemSettings(sys);

    Core::FoldersSettings fs;
    if (m_workCurRadio->isChecked())
        fs.workDirMode = Core::FoldersSettings::WorkDirMode::Current;
    else if (m_workSpecRadio->isChecked())
        fs.workDirMode = Core::FoldersSettings::WorkDirMode::Specified;
    else
        fs.workDirMode = Core::FoldersSettings::WorkDirMode::System;
    fs.workDirPath = m_workPathEdit->text().trimmed();
    fs.forRemovableOnly = m_workRemovableCheck->isChecked();
    svc.setFoldersSettings(fs);

    Core::EditorSettings es;
    es.viewerPath = m_viewerEdit->text().trimmed();
    es.editorPath = m_editorEdit->text().trimmed();
    es.diffPath = m_diffEdit->text().trimmed();
    svc.setEditorSettings(es);

    Core::FmViewSettings fm = svc.fmSettings();
    fm.showDots = m_showDotsCheck->isChecked();
    fm.showRealFileIcons = m_realIconsCheck->isChecked();
    fm.fullRowSelect = m_fullRowCheck->isChecked();
    fm.showGrid = m_showGridCheck->isChecked();
    fm.singleClick = m_singleClickCheck->isChecked();
    fm.alternativeSelection = m_altSelectCheck->isChecked();
    fm.showHidden = m_showHiddenCheck->isChecked();
    fm.showSystemMenu = m_showSysMenuCheck->isChecked();
    fm.largePages = m_largePagesCheck->isChecked();
    fm.extractMemLimitGB = m_memLimitCheck->isChecked()
                               ? static_cast<quint32>(m_memLimitSpin->value())
                               : 0u;
    if (m_themeCombo)
        fm.uiTheme = m_themeCombo->currentData().toInt();
    svc.setFmSettings(fm);
    svc.sync();

    if (QApplication *app = qobject_cast<QApplication *>(QApplication::instance()))
        AppTheme::applyTheme(*app, AppTheme::modeFromInt(fm.uiTheme));

    m_initialLang = chosenLang;
    m_settingsChanged = true;
    m_languageChanged = m_languageChanged || langChanged;
    m_dirty = false;
    m_applyBtn->setEnabled(false);
    emit settingsApplied(langChanged);
    return true;
}

void OptionsDialog::markChanged()
{
    if (m_initMode)
        return;
    m_dirty = true;
    m_applyBtn->setEnabled(true);
}

void OptionsDialog::onApply()
{
    applyAllPages();
}

void OptionsDialog::onAccepted()
{
    if (m_dirty)
        applyAllPages();
    accept();
}

void OptionsDialog::onHelp()
{
    const char *topics[] = {
        "fm/options.htm#system",
        "fm/options.htm#sevenZip",
        "fm/options.htm#folders",
        "fm/options.htm#editor",
        "fm/options.htm#settings",
        "fm/options.htm#language"
    };
    const int idx = qBound(0, m_tabs->currentIndex(), 5);
    showHelpTopic(this, QLatin1String(topics[idx]));
}

} // namespace UI
} // namespace SevenZip
