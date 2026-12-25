// SPDX-License-Identifier: LGPL-2.1-or-later
// Copyright (C) 1999-2026 Igor Pavlov and Qt6 Linux Port contributors
// Modified 2026-12-24 / 2026-12-25: Qt6 GUI modernization, theming, and UI fixes.

#pragma once

#include <QDialog>
#include <QString>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QRadioButton;
class QSpinBox;
class QTabWidget;
class QTreeWidget;

namespace SevenZip {
namespace UI {

/// Options dialog with System, 7-Zip, Folders, Editor, Settings, and Language tabs
/// matching upstream CPP/7zip/UI/FileManager/OptionsDialog + *Page.
class OptionsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit OptionsDialog(QWidget *parent = nullptr);
    ~OptionsDialog() override = default;

    bool languageChanged() const { return m_languageChanged; }
    bool settingsChanged() const { return m_settingsChanged; }

signals:
    void settingsApplied(bool languageChanged);

private slots:
    void onApply();
    void onAccepted();
    void onHelp();
    void markChanged();

private:
    QWidget *createSystemPage();
    QWidget *createMenuPage();
    QWidget *createFoldersPage();
    QWidget *createEditPage();
    QWidget *createSettingsPage();
    QWidget *createLangPage();

    void loadAllPages();
    bool applyAllPages();

    QTabWidget *m_tabs = nullptr;
    QDialogButtonBox *m_buttons = nullptr;
    QPushButton *m_applyBtn = nullptr;

    bool m_initMode = true;
    bool m_dirty = false;
    bool m_settingsChanged = false;
    bool m_languageChanged = false;

    // System page
    QTreeWidget *m_assocTree = nullptr;
    QPushButton *m_assocToggleBtn = nullptr;

    // 7-Zip / Menu page
    QCheckBox *m_integrateMenuCheck = nullptr;
    QCheckBox *m_cascadedCheck = nullptr;
    QCheckBox *m_menuIconsCheck = nullptr;
    QCheckBox *m_menuElimDupCheck = nullptr;
    QComboBox *m_zoneCombo = nullptr;
    QTreeWidget *m_menuItemsTree = nullptr;

    // Folders page
    QRadioButton *m_workSysRadio = nullptr;
    QRadioButton *m_workCurRadio = nullptr;
    QRadioButton *m_workSpecRadio = nullptr;
    QLineEdit *m_workPathEdit = nullptr;
    QPushButton *m_workBrowseBtn = nullptr;
    QCheckBox *m_workRemovableCheck = nullptr;

    // Editor page
    QLineEdit *m_viewerEdit = nullptr;
    QLineEdit *m_editorEdit = nullptr;
    QLineEdit *m_diffEdit = nullptr;

    // Settings page
    QCheckBox *m_showDotsCheck = nullptr;
    QCheckBox *m_realIconsCheck = nullptr;
    QCheckBox *m_fullRowCheck = nullptr;
    QCheckBox *m_showGridCheck = nullptr;
    QCheckBox *m_singleClickCheck = nullptr;
    QCheckBox *m_altSelectCheck = nullptr;
    QCheckBox *m_showHiddenCheck = nullptr;
    QCheckBox *m_showSysMenuCheck = nullptr;
    QCheckBox *m_largePagesCheck = nullptr;
    QCheckBox *m_memLimitCheck = nullptr;
    QSpinBox *m_memLimitSpin = nullptr;
    QLabel *m_memRamLabel = nullptr;
    QComboBox *m_themeCombo = nullptr;

    // Language page
    QComboBox *m_langCombo = nullptr;
    QLabel *m_langInfoLabel = nullptr;
    QString m_initialLang;
};

} // namespace UI
} // namespace SevenZip
