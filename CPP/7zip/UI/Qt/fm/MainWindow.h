// SPDX-License-Identifier: LGPL-2.1-or-later
// Copyright (C) 1999-2026 Igor Pavlov and Qt6 Linux Port contributors
// Modified 2026-12-24 / 2026-12-25: Qt6 GUI modernization, theming, and UI fixes.

#ifndef Z7FM_MAIN_WINDOW_H
#define Z7FM_MAIN_WINDOW_H

#include "PanelWidget.h"
#include "TempFileWatcher.h"

#include <QMainWindow>
#include <QPointer>
#include <QString>
#include <QStringList>

class QAction;
class QActionGroup;
class QMenu;
class QSplitter;
class QToolBar;
class QToolButton;

namespace SevenZip {
namespace FM {

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(const QString &initialPath = QString(),
                        const QString &initialFormat = QString(),
                        QWidget *parent = nullptr);
    ~MainWindow() override;

    PanelWidget *activePanel() const;
    PanelWidget *inactivePanel() const;
    PanelWidget *panelAt(int index) const;
    int activePanelIndex() const { return m_activePanel; }
    int numPanels() const { return m_numPanels; }

    bool startupError() const { return !m_startupError.isEmpty(); }
    QString startupErrorMessage() const { return m_startupError; }

    // Exposed actions for tests & menu/toolbar wiring
    void setTwoPanels(bool twoPanels);
    void toggleTwoPanels();

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onPanelFocused(int panelIndex);
    void onPanelPathChanged(int panelIndex, const QString &displayPath);
    void onSwitchTab();

    // Menus dynamically populated before showing
    void onFileMenuAboutToShow();
    void onEditMenuAboutToShow();
    void onViewMenuAboutToShow();
    void onFavoritesMenuAboutToShow();

    // Archive / Standard Toolbar actions
    void onAddToArchive();
    void onExtractArchives();
    void onTestArchives();
    void onCopyTo(bool move, bool copyToSame);
    void onDelete(bool toTrash);
    void onProperties();

    // File actions
    void onOpenItem();
    void onOpenInside(const QString &formatOverride = QString());
    void onOpenOutside(int panelIndex = -1, int row = -1);
    void onViewItem(int panelIndex = -1, int row = -1);
    void onEditItem(int panelIndex = -1, int row = -1);
    void onRenameItem();
    void onSplitFile();
    void onCombineFiles();
    void onCommentItem();
    void onCalculateCrc(const QString &algorithm);
    void onDiffFiles();
    void onCreateFolder();
    void onCreateFile();
    void onCreateLink();

    // Clipboard & Selection
    void onEditCut();
    void onEditCopy();
    void onEditPaste();

    // View & Navigation
    void onFoldersHistory();
    void onOpenBookmark(int index);
    void onSetBookmark(int index);
    void onSetOtherSameFolder(int srcPanelIndex);
    void onSetOtherSubFolder(int srcPanelIndex);
    void onContextMenuRequested(int panelIndex, const QPoint &globalPos);
    void onDropReceived(const DropPayload &payload);
    void onTempFileModified(const WatchedArchiveTempFile &entry);

    // Tools & Help
    void onOptions();
    void onBenchmark();
    void onDeleteTempFiles();
    void onHelpContents();
    void onAbout();

private:
    void buildMenus();
    void buildToolbars();
    void populateFileMenu(QMenu *menu, bool isProgramMenu);
    void updateToolbarAppearance();
    void applyThemeMode(int modeInt, bool persist);
    void refreshThemeVisuals();
    void updateWindowTitle();
    void saveLayoutAndSettings();
    void loadLayoutAndSettings(const QString &initialPath, const QString &initialFormat);
    void refreshBothPanels();
    void openOrEditInternal(int panelIndex, int row, bool editMode, bool useEditor, bool openExternalSystem);
    void executeDropCopyOrMove(const DropPayload &payload, bool moveMode, bool forceAddToArchive);
    bool extractArchiveRowsToDir(PanelWidget *srcPanel,
                                 const QList<int> &rows,
                                 const QString &destDir,
                                 bool removeExtractedFromArchive);
    QString defaultCopyDestination(int srcPanelIdx, bool copyToSame) const;

    QSplitter *m_splitter = nullptr;
    PanelWidget *m_panels[2] = {nullptr, nullptr};
    int m_activePanel = 0;
    int m_numPanels = 2;
    int m_lastTwoPaneSplitterPos = 500;

    // Toolbars & toolbar preferences
    QToolBar *m_archiveToolBar = nullptr;
    QToolBar *m_standardToolBar = nullptr;
    bool m_showArchiveToolbar = true;
    bool m_showStandardToolbar = true;
    bool m_largeButtons = false;
    bool m_showButtonsText = true;

    QAction *m_tbAddAction = nullptr;
    QAction *m_tbExtractAction = nullptr;
    QAction *m_tbTestAction = nullptr;
    QAction *m_tbCopyAction = nullptr;
    QAction *m_tbMoveAction = nullptr;
    QAction *m_tbDeleteAction = nullptr;
    QAction *m_tbInfoAction = nullptr;

    QToolButton *m_cornerThemeBtn = nullptr;
    QToolButton *m_cornerPanelsBtn = nullptr;

    // Menus
    QMenu *m_fileMenu = nullptr;
    QMenu *m_editMenu = nullptr;
    QMenu *m_viewMenu = nullptr;
    QMenu *m_favoritesMenu = nullptr;
    QMenu *m_toolsMenu = nullptr;
    QMenu *m_helpMenu = nullptr;

    // View state shared across panels
    Z7Qt::TimestampPrecision m_timePrecision = Z7Qt::TimestampPrecision::Minute;
    bool m_showUtc = false;
    bool m_autoRefresh = true;

    // Clipboard Cut/Copy state
    bool m_clipboardCut = false;
    QStringList m_clipboardCutPaths;

    // Temp file modification watcher for archive View/Edit/Open Outside
    TempFileWatcher *m_tempWatcher = nullptr;
    QString m_startupError;
};

} // namespace FM
} // namespace SevenZip

#endif // Z7FM_MAIN_WINDOW_H
