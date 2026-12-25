// SPDX-License-Identifier: LGPL-2.1-or-later
// Copyright (C) 1999-2026 Igor Pavlov and Qt6 Linux Port contributors
// Modified 2026-12-24 / 2026-12-25: Qt6 GUI modernization, theming, and UI fixes.

#ifndef Z7FM_PANEL_WIDGET_H
#define Z7FM_PANEL_WIDGET_H

#include "ArchiveService.h"
#include "CoreTypes.h"
#include "FormatHelpers.h"
#include "PanelModel.h"

#include <QComboBox>
#include <QListView>
#include <QTreeView>
#include <QWidget>

#include <memory>

class QFileSystemWatcher;
class QFrame;
class QLabel;
class QStackedWidget;
class QTimer;
class QToolButton;

namespace SevenZip {
namespace FM {

struct DropPayload
{
    int targetPanelId = 0;
    int sourcePanelId = -1;
    bool fromInternal = false;
    FolderMode sourceMode = FolderMode::FileSystem;
    QString sourceDirPath;
    QList<quint32> sourceArchiveIndices;
    QStringList sourcePaths;
    QString targetSubDir;
    Qt::DropAction suggestedAction = Qt::CopyAction;
    bool isRightButtonDrag = false;
    QPoint globalPos;
};

class PathComboBox : public QComboBox
{
    Q_OBJECT

public:
    explicit PathComboBox(QWidget *parent = nullptr);

    void showPopup() override;

signals:
    void popupRequested();
    void pathEntered(const QString &path);
    void editCancelled();

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
};

class PanelTreeView : public QTreeView
{
    Q_OBJECT

public:
    explicit PanelTreeView(QWidget *parent = nullptr);

signals:
    void keyActionTriggered(QKeyEvent *event);
    void mouseClickedWithModifiers(const QModelIndex &index, Qt::KeyboardModifiers mods, Qt::MouseButton button);
    void filesDropped(const QMimeData *mimeData, const QModelIndex &targetIdx, Qt::DropAction action, Qt::MouseButtons buttons, const QPoint &globalPos);
    void focusedIn();

protected:
    bool event(QEvent *e) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void startDrag(Qt::DropActions supportedActions) override;

private:
    Qt::MouseButtons m_lastDragButtons = Qt::LeftButton;
};

class PanelListView : public QListView
{
    Q_OBJECT

public:
    explicit PanelListView(QWidget *parent = nullptr);

signals:
    void keyActionTriggered(QKeyEvent *event);
    void mouseClickedWithModifiers(const QModelIndex &index, Qt::KeyboardModifiers mods, Qt::MouseButton button);
    void filesDropped(const QMimeData *mimeData, const QModelIndex &targetIdx, Qt::DropAction action, Qt::MouseButtons buttons, const QPoint &globalPos);
    void focusedIn();

protected:
    bool event(QEvent *e) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void startDrag(Qt::DropActions supportedActions) override;

private:
    Qt::MouseButtons m_lastDragButtons = Qt::LeftButton;
};

class PanelWidget : public QWidget
{
    Q_OBJECT

public:
    static constexpr const char *kRootSentinel = "__7ZFM_ROOT__";

    explicit PanelWidget(int panelIndex, QWidget *parent = nullptr);
    ~PanelWidget() override;

    int panelIndex() const { return m_panelIndex; }
    PanelModel *model() const { return m_model; }

    // Mode & path inspection
    FolderMode folderMode() const { return m_mode; }
    bool isRootFolder() const { return m_mode == FolderMode::Root; }
    bool isFileSystemFolder() const { return m_mode == FolderMode::FileSystem; }
    bool isArchiveFolder() const { return m_mode == FolderMode::Archive; }
    bool isReadOnly() const;
    bool canUpdateArchive() const;
    void invalidateTheme();

    QString currentPath() const;
    QString currentFsPath() const;
    QString currentArchiveInternalDir() const { return m_archiveInternalDir; }
    std::shared_ptr<Core::ArchiveSession> archiveSession() const { return m_archiveSession; }

    // Navigation
    bool bindToPath(const QString &path,
                    const QString &formatOverride = QString(),
                    QString *errorMessageOut = nullptr);
    void openRootFolder();
    void openParentFolder();
    void openItemAtRow(int row, bool tryInternal, bool tryExternal, const QString &formatOverride = QString());
    void openSelectedItems(bool tryInternal);
    void openFocusedAsArchive(const QString &formatOverride = QString());
    void refresh(const QString &focusNameOverride = QString());
    void focusPathBar(bool openDropdown = false);
    void focusItemView();

    // View & display settings
    void setListViewMode(int mode);
    int listViewMode() const { return m_listViewMode; }

    void setFlatMode(bool flat);
    bool flatMode() const { return m_flatMode; }

    void setTimestampPrecision(Z7Qt::TimestampPrecision precision);
    void setShowUtc(bool showUtc);
    void setAutoRefresh(bool enabled);
    void setAutoRefreshPaused(bool paused);
    void applyFmSettings(const Core::FmViewSettings &settings);
    void setPanelActiveVisual(bool active);

    // Selection & sorting
    void selectAll(bool selectMode);
    void invertSelection();
    void selectByMask(bool selectMode);
    void selectByType(bool selectMode);
    void killSelection();
    void sortByPropId(quint32 propId);
    quint32 sortPropId() const;

    QList<int> selectedRows() const;
    QList<int> operatedRows() const;
    QList<int> operatedSmartRows() const;
    int focusedRow() const;
    const PanelRow *focusedPanelRow() const;

    QStringList selectedFsPaths() const;
    QStringList operatedFsPaths() const;
    QList<quint32> operatedArchiveIndices(bool smartFallback, QStringList *virtualDirsOut = nullptr) const;
    QString itemsSummaryText(const QList<int> &rows) const;

    // Inline operations
    void startInlineRename();
    void calculateFocusedDirSize();
    void copySelectedNamesToClipboard();
    void updateStatusBar();
    void saveViewState() const;

signals:
    void panelFocused(int panelIndex);
    void pathChanged(int panelIndex, const QString &displayPath);
    void switchTabRequested();
    void openOutsideRequested(int panelIndex, int row);
    void viewItemRequested(int panelIndex, int row);
    void editItemRequested(int panelIndex, int row);
    void copyRequested(int panelIndex, bool move, bool copyToSame);
    void deleteRequested(int panelIndex, bool toTrash);
    void createFolderRequested(int panelIndex);
    void createFileRequested(int panelIndex);
    void propertiesRequested(int panelIndex);
    void commentRequested(int panelIndex);
    void contextMenuRequested(int panelIndex, const QPoint &globalPos);
    void setOtherSameFolderRequested(int panelIndex);
    void setOtherSubFolderRequested(int panelIndex);
    void openBookmarkRequested(int index);
    void setBookmarkRequested(int index);
    void foldersHistoryRequested(int panelIndex);
    void dropReceived(const DropPayload &payload);
    void pasteRequested(int panelIndex);

private slots:
    void onUpClicked();
    void onPathEntered(const QString &path);
    void onPathDropdownRequested();
    void onPathComboActivated(int index);
    void onItemActivated(const QModelIndex &index);
    void onItemClicked(const QModelIndex &index);
    void onViewSelectionChanged();
    void onViewContextMenu(const QPoint &pos);
    void onHeaderContextMenu(const QPoint &pos);
    void onRenameRequested(int row, const QString &newName);
    void onViewKeyAction(QKeyEvent *event);
    void onViewMousePressed(const QModelIndex &index, Qt::KeyboardModifiers mods, Qt::MouseButton button);
    void onViewDrop(const QMimeData *mimeData,
                    const QModelIndex &targetIdx,
                    Qt::DropAction action,
                    Qt::MouseButtons buttons,
                    const QPoint &globalPos);
    void onFsDirectoryChanged();
    void onAutoRefreshTimeout();

private:
    QAbstractItemView *activeView() const;
    void applyColumnWidthsToTree();
    void syncTreeSortIndicator();
    void updateHeaderBar();
    void updateFsWatcher();
    void setFocusToRow(int row, bool selectRow = false);
    void openArchiveFromFileSystem(const QString &archivePath,
                                   const QString &internalDir,
                                   const QString &formatOverride,
                                   QString *errorMessageOut = nullptr);
    void loadCurrentArchiveDir(const QString &focusTarget = QString());
    void loadCurrentFsDir(const QString &focusTarget = QString());
    bool confirmAndHandleSortOrNavKey(QKeyEvent *event);
    QString resolveArchivePathAndSubDir(const QString &inputPath,
                                        QString &outArcPath,
                                        QString &outSubPath) const;

    int m_panelIndex = 0;
    FolderMode m_mode = FolderMode::FileSystem;
    QString m_fsPath;

    std::shared_ptr<Core::ArchiveSession> m_archiveSession;
    QString m_archiveInternalDir;
    QStringList m_nestedParentDirs;
    QStringList m_nestedEntryNames;

    int m_listViewMode = 3;
    bool m_flatMode = false;
    bool m_flatModeForDisk = false;
    bool m_flatModeForArc = false;
    bool m_showDots = false;
    bool m_fullRowSelect = true;
    bool m_showGrid = false;
    bool m_singleClick = false;
    bool m_altSelectMode = false;
    bool m_showHidden = true;
    bool m_autoRefresh = true;
    bool m_autoRefreshPaused = false;
    bool m_isActivePanel = false;
    int m_altAnchorRow = 0;

    PanelModel *m_model = nullptr;
    QFrame *m_cardFrame = nullptr;
    QFrame *m_headerBar = nullptr;
    QToolButton *m_upButton = nullptr;
    QToolButton *m_homeButton = nullptr;
    PathComboBox *m_pathCombo = nullptr;
    QLabel *m_modeBadge = nullptr;
    QStackedWidget *m_viewStack = nullptr;
    PanelTreeView *m_treeView = nullptr;
    PanelListView *m_listView = nullptr;
    QFrame *m_footerBar = nullptr;

    QLabel *m_statusCountLabel = nullptr;
    QLabel *m_statusSelSizeLabel = nullptr;
    QLabel *m_statusItemSizeLabel = nullptr;
    QLabel *m_statusItemDateLabel = nullptr;

    QFileSystemWatcher *m_fsWatcher = nullptr;
    QTimer *m_fsRefreshTimer = nullptr;
};

} // namespace FM
} // namespace SevenZip

#endif // Z7FM_PANEL_WIDGET_H
