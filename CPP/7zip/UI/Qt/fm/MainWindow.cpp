// SPDX-License-Identifier: LGPL-2.1-or-later
// Copyright (C) 1999-2026 Igor Pavlov and Qt6 Linux Port contributors
// Modified 2026-12-24 / 2026-12-25: Qt6 GUI modernization, theming, and UI fixes.

#include "MainWindow.h"
#include "TextViewerEditorDialog.h"

#include "ArchiveService.h"
#include "FileSystemService.h"
#include "HashService.h"
#include "PropertyNames.h"
#include "PropID.h"
#include "QtStringUtils.h"
#include "SettingsService.h"

#include "dialogs/AboutDialog.h"
#include "dialogs/AppTheme.h"
#include "dialogs/BenchmarkDialog.h"
#include "dialogs/ComboDialog.h"
#include "dialogs/CompressDialog.h"
#include "dialogs/CopyDialog.h"
#include "dialogs/DialogUtils.h"
#include "dialogs/ExtractDialog.h"
#include "dialogs/HashDialog.h"
#include "dialogs/LinkDialog.h"
#include "dialogs/ListViewDialog.h"
#include "dialogs/MessagesDialog.h"
#include "dialogs/ModernIcons.h"
#include "dialogs/OptionsDialog.h"
#include "dialogs/PasswordDialog.h"
#include "dialogs/ProgressDialog.h"
#include "dialogs/PropertiesDialog.h"
#include "dialogs/SplitDialog.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QShortcut>
#include <QSplitter>
#include <QTemporaryDir>
#include <QToolBar>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

namespace SevenZip {
namespace FM {

namespace {

QString stripExtensionForArchiveFolder(const QString &fileName)
{
    const int dot = fileName.lastIndexOf(QLatin1Char('.'));
    if (dot > 0)
        return fileName.left(dot);
    return fileName + QStringLiteral("_files");
}

QString createDefaultArchiveName(const QStringList &paths)
{
    if (paths.isEmpty())
        return QStringLiteral("Archive.7z");
    if (paths.size() == 1)
    {
        const QFileInfo fi(paths.first());
        if (fi.isDir())
            return fi.fileName() + QStringLiteral(".7z");
        const QString base = fi.completeBaseName();
        return (base.isEmpty() ? fi.fileName() : base) + QStringLiteral(".7z");
    }
    const QFileInfo parentFi(QFileInfo(paths.first()).absolutePath());
    const QString dirName = parentFi.fileName();
    return (dirName.isEmpty() ? QStringLiteral("Archive") : dirName) + QStringLiteral(".7z");
}

class AutoRefreshPauseGuard
{
public:
    AutoRefreshPauseGuard(PanelWidget *p0, PanelWidget *p1)
        : m_p0(p0), m_p1(p1)
    {
        if (m_p0) m_p0->setAutoRefreshPaused(true);
        if (m_p1) m_p1->setAutoRefreshPaused(true);
    }
    ~AutoRefreshPauseGuard()
    {
        if (m_p0) m_p0->setAutoRefreshPaused(false);
        if (m_p1) m_p1->setAutoRefreshPaused(false);
    }
private:
    PanelWidget *m_p0;
    PanelWidget *m_p1;
};

void clearDynamicMenu(QMenu *menu)
{
    if (!menu)
        return;
    const auto subMenus = menu->findChildren<QMenu *>(QString(), Qt::FindDirectChildrenOnly);
    for (QMenu *sub : subMenus)
        delete sub;
    const auto groups = menu->findChildren<QActionGroup *>(QString(), Qt::FindDirectChildrenOnly);
    for (QActionGroup *grp : groups)
        delete grp;
    menu->clear();
}

} // namespace

MainWindow::MainWindow(const QString &initialPath,
                       const QString &initialFormat,
                       QWidget *parent)
    : QMainWindow(parent)
    , m_tempWatcher(new TempFileWatcher(this))
{
    setWindowTitle(QStringLiteral("7-Zip File Manager"));
    setWindowIcon(UI::sevenZipWindowIcon());
    resize(1120, 700);

    auto *centralHost = new QWidget(this);
    auto *centralLayout = new QVBoxLayout(centralHost);
    centralLayout->setContentsMargins(8, 8, 8, 8);
    centralLayout->setSpacing(0);

    m_splitter = new QSplitter(Qt::Horizontal, centralHost);
    m_splitter->setHandleWidth(6);
    m_splitter->setChildrenCollapsible(false);
    m_panels[0] = new PanelWidget(0, m_splitter);
    m_panels[1] = new PanelWidget(1, m_splitter);
    m_splitter->addWidget(m_panels[0]);
    m_splitter->addWidget(m_panels[1]);
    centralLayout->addWidget(m_splitter);
    setCentralWidget(centralHost);

    for (int i = 0; i < 2; ++i)
    {
        connect(m_panels[i], &PanelWidget::panelFocused, this, &MainWindow::onPanelFocused);
        connect(m_panels[i], &PanelWidget::pathChanged, this, &MainWindow::onPanelPathChanged);
        connect(m_panels[i], &PanelWidget::switchTabRequested, this, &MainWindow::onSwitchTab);
        connect(m_panels[i], &PanelWidget::openOutsideRequested, this, [this](int p, int r) {
            onOpenOutside(p, r);
        });
        connect(m_panels[i], &PanelWidget::viewItemRequested, this, &MainWindow::onViewItem);
        connect(m_panels[i], &PanelWidget::editItemRequested, this, &MainWindow::onEditItem);
        connect(m_panels[i], &PanelWidget::copyRequested, this, [this](int p, bool move, bool copyToSame) {
            m_activePanel = p;
            onCopyTo(move, copyToSame);
        });
        connect(m_panels[i], &PanelWidget::deleteRequested, this, [this](int p, bool toTrash) {
            m_activePanel = p;
            onDelete(toTrash);
        });
        connect(m_panels[i], &PanelWidget::createFolderRequested, this, [this](int p) {
            m_activePanel = p;
            onCreateFolder();
        });
        connect(m_panels[i], &PanelWidget::createFileRequested, this, [this](int p) {
            m_activePanel = p;
            onCreateFile();
        });
        connect(m_panels[i], &PanelWidget::propertiesRequested, this, [this](int p) {
            m_activePanel = p;
            onProperties();
        });
        connect(m_panels[i], &PanelWidget::commentRequested, this, [this](int p) {
            m_activePanel = p;
            onCommentItem();
        });
        connect(m_panels[i], &PanelWidget::contextMenuRequested, this, &MainWindow::onContextMenuRequested);
        connect(m_panels[i], &PanelWidget::setOtherSameFolderRequested, this, &MainWindow::onSetOtherSameFolder);
        connect(m_panels[i], &PanelWidget::setOtherSubFolderRequested, this, &MainWindow::onSetOtherSubFolder);
        connect(m_panels[i], &PanelWidget::openBookmarkRequested, this, &MainWindow::onOpenBookmark);
        connect(m_panels[i], &PanelWidget::setBookmarkRequested, this, &MainWindow::onSetBookmark);
        connect(m_panels[i], &PanelWidget::foldersHistoryRequested, this, [this](int p) {
            m_activePanel = p;
            onFoldersHistory();
        });
        connect(m_panels[i], &PanelWidget::dropReceived, this, &MainWindow::onDropReceived);
        connect(m_panels[i], &PanelWidget::pasteRequested, this, [this](int p) {
            m_activePanel = p;
            onEditPaste();
        });
    }

    connect(m_tempWatcher, &TempFileWatcher::updateArchiveItemRequested,
            this, &MainWindow::onTempFileModified);

    buildMenus();
    buildToolbars();

    auto *scAltF1 = new QShortcut(QKeySequence(QStringLiteral("Alt+F1")), this);
    connect(scAltF1, &QShortcut::activated, this, [this]() {
        panelAt(0)->focusPathBar(true);
    });
    auto *scAltF2 = new QShortcut(QKeySequence(QStringLiteral("Alt+F2")), this);
    connect(scAltF2, &QShortcut::activated, this, [this]() {
        const int target = (m_numPanels == 1) ? m_activePanel : 1;
        panelAt(target)->focusPathBar(true);
    });

    loadLayoutAndSettings(initialPath, initialFormat);
}

MainWindow::~MainWindow()
{
    m_tempWatcher->cleanupAll();
}

PanelWidget *MainWindow::activePanel() const
{
    return m_panels[qBound(0, m_activePanel, 1)];
}

PanelWidget *MainWindow::inactivePanel() const
{
    if (m_numPanels <= 1)
        return activePanel();
    return m_panels[1 - qBound(0, m_activePanel, 1)];
}

PanelWidget *MainWindow::panelAt(int index) const
{
    return m_panels[qBound(0, index, 1)];
}

void MainWindow::setTwoPanels(bool twoPanels)
{
    const int targetNum = twoPanels ? 2 : 1;
    if (m_numPanels == targetNum)
        return;

    if (m_numPanels == 2)
    {
        const QList<int> curSizes = m_splitter->sizes();
        if (curSizes.size() >= 2 && curSizes.at(0) > 100 && curSizes.at(1) > 100)
            m_lastTwoPaneSplitterPos = curSizes.at(0);
    }

    m_numPanels = targetNum;
    if (m_numPanels == 2)
    {
        const int other = 1 - m_activePanel;
        m_panels[other]->setVisible(true);
        m_panels[other]->setEnabled(true);
        if (m_panels[other]->currentPath().isEmpty())
            m_panels[other]->bindToPath(QDir::homePath());
        const int leftW = qBound(120, m_lastTwoPaneSplitterPos, qMax(240, m_splitter->width() - 120));
        const int rightW = qMax(120, m_splitter->width() - leftW);
        m_splitter->setSizes({leftW, rightW});
    }
    else
    {
        const int other = 1 - m_activePanel;
        m_panels[other]->setVisible(false);
        m_panels[other]->setEnabled(false);
    }
    if (m_cornerPanelsBtn)
    {
        const QSignalBlocker blocker(m_cornerPanelsBtn);
        m_cornerPanelsBtn->setChecked(m_numPanels == 2);
    }
    onPanelFocused(m_activePanel);
}

void MainWindow::toggleTwoPanels()
{
    setTwoPanels(m_numPanels == 1);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    m_tempWatcher->checkModifiedFiles();
    saveLayoutAndSettings();
    m_tempWatcher->cleanupAll();
    QMainWindow::closeEvent(event);
}

void MainWindow::buildMenus()
{
    m_fileMenu = menuBar()->addMenu(tr("&File"));
    connect(m_fileMenu, &QMenu::aboutToShow, this, &MainWindow::onFileMenuAboutToShow);

    m_editMenu = menuBar()->addMenu(tr("&Edit"));
    connect(m_editMenu, &QMenu::aboutToShow, this, &MainWindow::onEditMenuAboutToShow);

    m_viewMenu = menuBar()->addMenu(tr("&View"));
    connect(m_viewMenu, &QMenu::aboutToShow, this, &MainWindow::onViewMenuAboutToShow);

    m_favoritesMenu = menuBar()->addMenu(tr("F&avorites"));
    connect(m_favoritesMenu, &QMenu::aboutToShow, this, &MainWindow::onFavoritesMenuAboutToShow);

    m_toolsMenu = menuBar()->addMenu(tr("&Tools"));
    QAction *optAct = m_toolsMenu->addAction(tr("&Options..."));
    connect(optAct, &QAction::triggered, this, &MainWindow::onOptions);
    m_toolsMenu->addSeparator();
    QAction *benchAct = m_toolsMenu->addAction(tr("&Benchmark"));
    connect(benchAct, &QAction::triggered, this, &MainWindow::onBenchmark);
    m_toolsMenu->addSeparator();
    QAction *tmpAct = m_toolsMenu->addAction(tr("Delete Temporary Files..."));
    connect(tmpAct, &QAction::triggered, this, &MainWindow::onDeleteTempFiles);

    m_helpMenu = menuBar()->addMenu(tr("&Help"));
    QAction *helpAct = m_helpMenu->addAction(tr("&Contents..."));
    helpAct->setShortcut(QKeySequence(Qt::Key_F1));
    connect(helpAct, &QAction::triggered, this, &MainWindow::onHelpContents);
    m_helpMenu->addSeparator();
    QAction *aboutAct = m_helpMenu->addAction(tr("&About 7-Zip..."));
    connect(aboutAct, &QAction::triggered, this, &MainWindow::onAbout);

    // Global shortcuts that should work anywhere in the window
    auto *scF9 = new QShortcut(QKeySequence(Qt::Key_F9), this);
    connect(scF9, &QShortcut::activated, this, &MainWindow::toggleTwoPanels);

    auto *scAltF12 = new QShortcut(QKeySequence(QStringLiteral("Alt+F12")), this);
    connect(scAltF12, &QShortcut::activated, this, &MainWindow::onFoldersHistory);

    auto *scQuit = new QShortcut(QKeySequence(QStringLiteral("Ctrl+W")), this);
    connect(scQuit, &QShortcut::activated, this, &QWidget::close);

    for (int i = 0; i < 10; ++i)
    {
        auto *scOpenBm = new QShortcut(QKeySequence(QStringLiteral("Alt+%1").arg(i)), this);
        connect(scOpenBm, &QShortcut::activated, this, [this, i]() { onOpenBookmark(i); });

        auto *scSetBm = new QShortcut(QKeySequence(QStringLiteral("Alt+Shift+%1").arg(i)), this);
        connect(scSetBm, &QShortcut::activated, this, [this, i]() { onSetBookmark(i); });
    }

    auto *corner = new QWidget(menuBar());
    auto *cornerLayout = new QHBoxLayout(corner);
    cornerLayout->setContentsMargins(0, 2, 6, 2);
    cornerLayout->setSpacing(4);

    m_cornerThemeBtn = new QToolButton(corner);
    m_cornerThemeBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_cornerThemeBtn->setIconSize(QSize(14, 14));
    m_cornerThemeBtn->setToolTip(tr("Cycle Theme (Auto / Light / Dark)"));
    UI::AppTheme::markMiniNavButton(m_cornerThemeBtn);
    connect(m_cornerThemeBtn, &QToolButton::clicked, this, [this]() {
        const int cur = UI::AppTheme::intFromMode(UI::AppTheme::currentMode());
        const int next = (cur + 1) % 3;
        applyThemeMode(next, true);
    });
    cornerLayout->addWidget(m_cornerThemeBtn);

    m_cornerPanelsBtn = new QToolButton(corner);
    m_cornerPanelsBtn->setCheckable(true);
    m_cornerPanelsBtn->setChecked(m_numPanels == 2);
    m_cornerPanelsBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_cornerPanelsBtn->setIconSize(QSize(14, 14));
    m_cornerPanelsBtn->setText(tr("2 Panels"));
    m_cornerPanelsBtn->setToolTip(tr("Toggle Dual-Pane View (F9)"));
    UI::AppTheme::markMiniNavButton(m_cornerPanelsBtn);
    connect(m_cornerPanelsBtn, &QToolButton::clicked, this, &MainWindow::toggleTwoPanels);
    cornerLayout->addWidget(m_cornerPanelsBtn);

    menuBar()->setCornerWidget(corner, Qt::TopRightCorner);
}

void MainWindow::buildToolbars()
{
    m_archiveToolBar = addToolBar(tr("Archive Toolbar"));
    m_archiveToolBar->setObjectName(QStringLiteral("ArchiveToolbar"));
    m_archiveToolBar->setMovable(true);

    m_tbAddAction = m_archiveToolBar->addAction(tr("Add"));
    m_tbAddAction->setToolTip(tr("Add to archive"));
    connect(m_tbAddAction, &QAction::triggered, this, &MainWindow::onAddToArchive);

    m_tbExtractAction = m_archiveToolBar->addAction(tr("Extract"));
    m_tbExtractAction->setToolTip(tr("Extract files"));
    connect(m_tbExtractAction, &QAction::triggered, this, &MainWindow::onExtractArchives);

    m_tbTestAction = m_archiveToolBar->addAction(tr("Test"));
    m_tbTestAction->setToolTip(tr("Test archive"));
    connect(m_tbTestAction, &QAction::triggered, this, &MainWindow::onTestArchives);

    m_standardToolBar = addToolBar(tr("Standard Toolbar"));
    m_standardToolBar->setObjectName(QStringLiteral("StandardToolbar"));
    m_standardToolBar->setMovable(true);

    m_tbCopyAction = m_standardToolBar->addAction(tr("Copy"));
    m_tbCopyAction->setToolTip(tr("Copy To... (F5)"));
    connect(m_tbCopyAction, &QAction::triggered, this, [this]() { onCopyTo(false, false); });

    m_tbMoveAction = m_standardToolBar->addAction(tr("Move"));
    m_tbMoveAction->setToolTip(tr("Move To... (F6)"));
    connect(m_tbMoveAction, &QAction::triggered, this, [this]() { onCopyTo(true, false); });

    m_tbDeleteAction = m_standardToolBar->addAction(tr("Delete"));
    m_tbDeleteAction->setToolTip(tr("Delete (Del)"));
    connect(m_tbDeleteAction, &QAction::triggered, this, [this]() { onDelete(true); });

    m_tbInfoAction = m_standardToolBar->addAction(tr("Info"));
    m_tbInfoAction->setToolTip(tr("Properties (Alt+Enter)"));
    connect(m_tbInfoAction, &QAction::triggered, this, &MainWindow::onProperties);

    updateToolbarAppearance();
}

void MainWindow::updateToolbarAppearance()
{
    const QSize iconSz = m_largeButtons ? QSize(32, 32) : QSize(22, 22);
    const Qt::ToolButtonStyle style =
        m_showButtonsText ? Qt::ToolButtonTextUnderIcon : Qt::ToolButtonIconOnly;
    const bool dark = UI::AppTheme::isDarkActive();

    m_tbAddAction->setIcon(UI::ModernIcons::toolbarIcon(UI::ToolbarActionIcon::Add, dark));
    m_tbExtractAction->setIcon(UI::ModernIcons::toolbarIcon(UI::ToolbarActionIcon::Extract, dark));
    m_tbTestAction->setIcon(UI::ModernIcons::toolbarIcon(UI::ToolbarActionIcon::Test, dark));
    m_tbCopyAction->setIcon(UI::ModernIcons::toolbarIcon(UI::ToolbarActionIcon::Copy, dark));
    m_tbMoveAction->setIcon(UI::ModernIcons::toolbarIcon(UI::ToolbarActionIcon::Move, dark));
    m_tbDeleteAction->setIcon(UI::ModernIcons::toolbarIcon(UI::ToolbarActionIcon::Delete, dark));
    m_tbInfoAction->setIcon(UI::ModernIcons::toolbarIcon(UI::ToolbarActionIcon::Info, dark));

    for (QToolBar *tb : {m_archiveToolBar, m_standardToolBar})
    {
        tb->setIconSize(iconSz);
        tb->setToolButtonStyle(style);
    }

    m_archiveToolBar->setVisible(m_showArchiveToolbar);
    m_standardToolBar->setVisible(m_showStandardToolbar);

    if (m_cornerThemeBtn)
    {
        const UI::ThemeMode mode = UI::AppTheme::currentMode();
        UI::NavActionIcon themeIcon = UI::NavActionIcon::ThemeAuto;
        QString label = tr("Auto");
        if (mode == UI::ThemeMode::Light)
        {
            themeIcon = UI::NavActionIcon::ThemeLight;
            label = tr("Light");
        }
        else if (mode == UI::ThemeMode::Dark)
        {
            themeIcon = UI::NavActionIcon::ThemeDark;
            label = tr("Dark");
        }
        m_cornerThemeBtn->setIcon(UI::ModernIcons::navIcon(themeIcon, dark));
        m_cornerThemeBtn->setText(label);
    }
    if (m_cornerPanelsBtn)
    {
        m_cornerPanelsBtn->setIcon(UI::ModernIcons::navIcon(
            m_numPanels == 2 ? UI::NavActionIcon::DualPane : UI::NavActionIcon::SinglePane, dark));
        const QSignalBlocker blocker(m_cornerPanelsBtn);
        m_cornerPanelsBtn->setChecked(m_numPanels == 2);
    }
}

void MainWindow::applyThemeMode(int modeInt, bool persist)
{
    const UI::ThemeMode mode = UI::AppTheme::modeFromInt(modeInt);
    if (QApplication *app = qobject_cast<QApplication *>(QApplication::instance()))
        UI::AppTheme::applyTheme(*app, mode);

    if (persist)
    {
        auto &svc = Core::SettingsService::instance();
        Core::FmViewSettings fm = svc.fmSettings();
        fm.uiTheme = UI::AppTheme::intFromMode(mode);
        svc.setFmSettings(fm);
        svc.sync();
    }

    refreshThemeVisuals();
}

void MainWindow::refreshThemeVisuals()
{
    setWindowIcon(UI::sevenZipWindowIcon());
    updateToolbarAppearance();
    for (int i = 0; i < 2; ++i)
    {
        if (m_panels[i])
        {
            m_panels[i]->invalidateTheme();
            m_panels[i]->setPanelActiveVisual(i == m_activePanel);
        }
    }
}

void MainWindow::populateFileMenu(QMenu *menu, bool isProgramMenu)
{
    clearDynamicMenu(menu);
    PanelWidget *panel = activePanel();
    const bool readOnly = panel->isReadOnly();
    const bool isFs = panel->isFileSystemFolder();
    const bool isArc = panel->isArchiveFolder();
    const bool isRoot = panel->isRootFolder();
    const QList<int> opRows = panel->operatedRows();
    const int numItems = opRows.size();
    bool allAreFiles = !opRows.isEmpty();
    for (int r : opRows)
    {
        const PanelRow *pr = panel->model()->rowAt(r);
        if (!pr || pr->isDir)
        {
            allAreFiles = false;
            break;
        }
    }

    // Context menu in FS mode includes quick 7-Zip archive actions at top
    if (!isProgramMenu && isFs && numItems > 0)
    {
        QMenu *zMenu = menu->addMenu(UI::sevenZipWindowIcon(), QStringLiteral("7-Zip"));
        connect(zMenu->addAction(tr("Add to archive...")), &QAction::triggered,
                this, &MainWindow::onAddToArchive);
        if (allAreFiles)
        {
            connect(zMenu->addAction(tr("Extract files...")), &QAction::triggered,
                    this, &MainWindow::onExtractArchives);
            connect(zMenu->addAction(tr("Test archive")), &QAction::triggered,
                    this, &MainWindow::onTestArchives);
        }
        menu->addSeparator();
    }

    connect(menu->addAction(tr("&Open\tEnter")), &QAction::triggered, this, &MainWindow::onOpenItem);
    connect(menu->addAction(tr("Open &Inside\tCtrl+PgDn")), &QAction::triggered,
            this, [this]() { onOpenInside(); });
    connect(menu->addAction(tr("Open Inside *")), &QAction::triggered,
            this, [this]() { onOpenInside(QStringLiteral("*")); });
    connect(menu->addAction(tr("Open Inside #")), &QAction::triggered,
            this, [this]() { onOpenInside(QStringLiteral("#")); });
    connect(menu->addAction(tr("Open O&utside\tShift+Enter")), &QAction::triggered,
            this, [this]() { onOpenOutside(-1, -1); });

    QAction *viewAct = menu->addAction(tr("&View\tF3"));
    viewAct->setEnabled(!isRoot && numItems <= 1);
    connect(viewAct, &QAction::triggered, this, [this]() { onViewItem(-1, -1); });

    QAction *editAct = menu->addAction(tr("&Edit\tF4"));
    editAct->setEnabled(!isRoot && numItems <= 1 && allAreFiles);
    connect(editAct, &QAction::triggered, this, [this]() { onEditItem(-1, -1); });

    menu->addSeparator();

    QAction *renameAct = menu->addAction(tr("Rena&me\tF2"));
    renameAct->setEnabled(!readOnly);
    connect(renameAct, &QAction::triggered, this, &MainWindow::onRenameItem);

    QAction *copyAct = menu->addAction(tr("&Copy To...\tF5"));
    copyAct->setEnabled(!isRoot && numItems > 0);
    connect(copyAct, &QAction::triggered, this, [this]() { onCopyTo(false, false); });

    QAction *moveAct = menu->addAction(tr("&Move To...\tF6"));
    moveAct->setEnabled(!readOnly && numItems > 0);
    connect(moveAct, &QAction::triggered, this, [this]() { onCopyTo(true, false); });

    QAction *delAct = menu->addAction(tr("&Delete\tDel"));
    delAct->setEnabled(!readOnly && numItems > 0);
    connect(delAct, &QAction::triggered, this, [this]() {
        const bool shift = QApplication::keyboardModifiers().testFlag(Qt::ShiftModifier);
        onDelete(!shift);
    });

    menu->addSeparator();

    const bool oneFsFile = isFs && numItems == 1 && allAreFiles;
    QAction *splitAct = menu->addAction(tr("&Split file..."));
    splitAct->setEnabled(oneFsFile);
    connect(splitAct, &QAction::triggered, this, &MainWindow::onSplitFile);

    QAction *combAct = menu->addAction(tr("Com&bine files..."));
    combAct->setEnabled(oneFsFile);
    connect(combAct, &QAction::triggered, this, &MainWindow::onCombineFiles);

    menu->addSeparator();

    QAction *propAct = menu->addAction(tr("P&roperties\tAlt+Enter"));
    propAct->setEnabled(!isRoot || numItems > 0);
    connect(propAct, &QAction::triggered, this, &MainWindow::onProperties);

    QAction *commentAct = menu->addAction(tr("Comme&nt...\tCtrl+Z"));
    commentAct->setEnabled(!readOnly && numItems == 1);
    connect(commentAct, &QAction::triggered, this, &MainWindow::onCommentItem);

    QMenu *crcMenu = menu->addMenu(tr("CRC"));
    const QStringList algos = {
        QStringLiteral("CRC32"), QStringLiteral("CRC64"), QStringLiteral("XXH64"),
        QStringLiteral("MD5"), QStringLiteral("SHA1"), QStringLiteral("SHA256"),
        QStringLiteral("SHA384"), QStringLiteral("SHA512"), QStringLiteral("SHA3-256"),
        QStringLiteral("BLAKE2sp"), QStringLiteral("*")
    };
    const QStringList algoLabels = {
        QStringLiteral("CRC-32"), QStringLiteral("CRC-64"), QStringLiteral("XXH64"),
        QStringLiteral("MD5"), QStringLiteral("SHA-1"), QStringLiteral("SHA-256"),
        QStringLiteral("SHA-384"), QStringLiteral("SHA-512"), QStringLiteral("SHA3-256"),
        QStringLiteral("BLAKE2sp"), QStringLiteral("*")
    };
    for (int i = 0; i < algos.size(); ++i)
    {
        const QString alg = algos.at(i);
        connect(crcMenu->addAction(algoLabels.at(i)), &QAction::triggered,
                this, [this, alg]() { onCalculateCrc(alg); });
    }
    crcMenu->setEnabled(!isRoot && (isFs || isArc));

    const QString diffPath = Core::SettingsService::instance().editorSettings().diffPath;
    if (!diffPath.isEmpty())
    {
        QAction *diffAct = menu->addAction(tr("Di&ff"));
        diffAct->setEnabled(isFs);
        connect(diffAct, &QAction::triggered, this, &MainWindow::onDiffFiles);
    }

    menu->addSeparator();

    QAction *mkdirAct = menu->addAction(tr("Create Folder\tF7"));
    mkdirAct->setEnabled(!readOnly);
    connect(mkdirAct, &QAction::triggered, this, &MainWindow::onCreateFolder);

    QAction *mkfileAct = menu->addAction(tr("Create File\tCtrl+N"));
    mkfileAct->setEnabled(!readOnly);
    connect(mkfileAct, &QAction::triggered, this, &MainWindow::onCreateFile);

    menu->addSeparator();

    QAction *linkAct = menu->addAction(tr("&Link..."));
    linkAct->setEnabled(isFs && numItems == 1);
    connect(linkAct, &QAction::triggered, this, &MainWindow::onCreateLink);

    QAction *altStreamsAct = menu->addAction(tr("&Alternate streams"));
    altStreamsAct->setEnabled(false);

    if (isProgramMenu)
    {
        menu->addSeparator();
        QAction *exitAct = menu->addAction(tr("E&xit\tAlt+F4"));
        connect(exitAct, &QAction::triggered, this, &QWidget::close);
    }
}

void MainWindow::onFileMenuAboutToShow()
{
    populateFileMenu(m_fileMenu, true);
}

void MainWindow::onEditMenuAboutToShow()
{
    clearDynamicMenu(m_editMenu);
    PanelWidget *panel = activePanel();

    QAction *cutAct = m_editMenu->addAction(tr("Cu&t\tCtrl+X"));
    cutAct->setEnabled(panel->isFileSystemFolder() && !panel->operatedRows().isEmpty());
    connect(cutAct, &QAction::triggered, this, &MainWindow::onEditCut);

    QAction *copyAct = m_editMenu->addAction(tr("&Copy\tCtrl+C"));
    copyAct->setEnabled(!panel->operatedRows().isEmpty());
    connect(copyAct, &QAction::triggered, this, &MainWindow::onEditCopy);

    QAction *pasteAct = m_editMenu->addAction(tr("&Paste\tCtrl+V"));
    const QClipboard *cb = QApplication::clipboard();
    const QMimeData *clip = cb ? cb->mimeData() : nullptr;
    pasteAct->setEnabled(!panel->isReadOnly() && clip && clip->hasUrls());
    connect(pasteAct, &QAction::triggered, this, &MainWindow::onEditPaste);

    m_editMenu->addSeparator();

    connect(m_editMenu->addAction(tr("Select &All\tShift+[Grey +]")), &QAction::triggered,
            this, [this]() { activePanel()->selectAll(true); });
    connect(m_editMenu->addAction(tr("Deselect All\tShift+[Grey -]")), &QAction::triggered,
            this, [this]() { activePanel()->selectAll(false); });
    connect(m_editMenu->addAction(tr("&Invert Selection\tGrey *")), &QAction::triggered,
            this, [this]() { activePanel()->invertSelection(); });
    connect(m_editMenu->addAction(tr("Select...\tGrey +")), &QAction::triggered,
            this, [this]() { activePanel()->selectByMask(true); });
    connect(m_editMenu->addAction(tr("Deselect...\tGrey -")), &QAction::triggered,
            this, [this]() { activePanel()->selectByMask(false); });

    m_editMenu->addSeparator();

    connect(m_editMenu->addAction(tr("Select by Type\tAlt+[Grey +]")), &QAction::triggered,
            this, [this]() { activePanel()->selectByType(true); });
    connect(m_editMenu->addAction(tr("Deselect by Type\tAlt+[Grey -]")), &QAction::triggered,
            this, [this]() { activePanel()->selectByType(false); });
}

void MainWindow::onViewMenuAboutToShow()
{
    clearDynamicMenu(m_viewMenu);
    PanelWidget *panel = activePanel();

    auto *viewGroup = new QActionGroup(m_viewMenu);
    const QStringList viewNames = {
        tr("Lar&ge Icons\tCtrl+1"),
        tr("S&mall Icons\tCtrl+2"),
        tr("&List\tCtrl+3"),
        tr("&Details\tCtrl+4")
    };
    for (int i = 0; i < 4; ++i)
    {
        QAction *act = m_viewMenu->addAction(viewNames.at(i));
        act->setCheckable(true);
        act->setChecked(panel->listViewMode() == i);
        viewGroup->addAction(act);
        connect(act, &QAction::triggered, this, [this, i]() { activePanel()->setListViewMode(i); });
    }

    m_viewMenu->addSeparator();

    auto *sortGroup = new QActionGroup(m_viewMenu);
    struct SortOpt { QString label; quint32 propId; };
    const QList<SortOpt> sorts = {
        { tr("Name\tCtrl+F3"),     kpidName },
        { tr("Type\tCtrl+F4"),     kpidExtension },
        { tr("Date\tCtrl+F5"),     kpidMTime },
        { tr("Size\tCtrl+F6"),     kpidSize },
        { tr("Unsorted\tCtrl+F7"), kpidNoProperty }
    };
    for (const auto &s : sorts)
    {
        QAction *act = m_viewMenu->addAction(s.label);
        act->setCheckable(true);
        act->setChecked(panel->sortPropId() == s.propId);
        sortGroup->addAction(act);
        const quint32 pid = s.propId;
        connect(act, &QAction::triggered, this, [this, pid]() { activePanel()->sortByPropId(pid); });
    }

    m_viewMenu->addSeparator();

    QAction *flatAct = m_viewMenu->addAction(tr("Flat View"));
    flatAct->setCheckable(true);
    flatAct->setChecked(panel->flatMode());
    flatAct->setEnabled(!panel->isRootFolder());
    connect(flatAct, &QAction::triggered, this, [this]() {
        activePanel()->setFlatMode(!activePanel()->flatMode());
    });

    QAction *twoPanAct = m_viewMenu->addAction(tr("&2 Panels\tF9"));
    twoPanAct->setCheckable(true);
    twoPanAct->setChecked(m_numPanels == 2);
    connect(twoPanAct, &QAction::triggered, this, &MainWindow::toggleTwoPanels);

    // Time precision popup
    const QDateTime nowDt = QDateTime::currentDateTime();
    QMenu *timeMenu = m_viewMenu->addMenu(
        tr("Timestamp Format (%1)").arg(
            Z7Qt::formatDateTime(nowDt, Z7Qt::TimestampPrecision::Day, m_showUtc)));
    auto *timeGroup = new QActionGroup(timeMenu);
    const QList<Z7Qt::TimestampPrecision> levels = {
        Z7Qt::TimestampPrecision::Day,
        Z7Qt::TimestampPrecision::Minute,
        Z7Qt::TimestampPrecision::Seconds,
        Z7Qt::TimestampPrecision::Subsec7,
        Z7Qt::TimestampPrecision::Nanoseconds
    };
    for (auto lvl : levels)
    {
        QAction *act = timeMenu->addAction(Z7Qt::formatDateTime(nowDt, lvl, m_showUtc));
        act->setCheckable(true);
        act->setChecked(m_timePrecision == lvl);
        timeGroup->addAction(act);
        connect(act, &QAction::triggered, this, [this, lvl]() {
            m_timePrecision = lvl;
            m_panels[0]->setTimestampPrecision(lvl);
            m_panels[1]->setTimestampPrecision(lvl);
        });
    }
    timeMenu->addSeparator();
    QAction *utcAct = timeMenu->addAction(QStringLiteral("UTC"));
    utcAct->setCheckable(true);
    utcAct->setChecked(m_showUtc);
    connect(utcAct, &QAction::triggered, this, [this]() {
        m_showUtc = !m_showUtc;
        m_panels[0]->setShowUtc(m_showUtc);
        m_panels[1]->setShowUtc(m_showUtc);
    });

    // Theme submenu
    QMenu *themeMenu = m_viewMenu->addMenu(tr("Theme"));
    auto *themeGroup = new QActionGroup(themeMenu);
    const int curTheme = UI::AppTheme::intFromMode(UI::AppTheme::currentMode());
    const struct {
        const char *label;
        int mode;
    } themes[] = {
        {"System (Auto)", 0},
        {"Light", 1},
        {"Dark", 2}
    };
    for (const auto &t : themes)
    {
        QAction *act = themeMenu->addAction(tr(t.label));
        act->setCheckable(true);
        act->setChecked(curTheme == t.mode);
        themeGroup->addAction(act);
        const int modeVal = t.mode;
        connect(act, &QAction::triggered, this, [this, modeVal]() {
            applyThemeMode(modeVal, true);
        });
    }

    // Toolbars submenu
    QMenu *tbMenu = m_viewMenu->addMenu(tr("Toolbars"));
    QAction *arcTbAct = tbMenu->addAction(tr("Archive Toolbar"));
    arcTbAct->setCheckable(true);
    arcTbAct->setChecked(m_showArchiveToolbar);
    connect(arcTbAct, &QAction::triggered, this, [this]() {
        m_showArchiveToolbar = !m_showArchiveToolbar;
        updateToolbarAppearance();
    });

    QAction *stdTbAct = tbMenu->addAction(tr("Standard Toolbar"));
    stdTbAct->setCheckable(true);
    stdTbAct->setChecked(m_showStandardToolbar);
    connect(stdTbAct, &QAction::triggered, this, [this]() {
        m_showStandardToolbar = !m_showStandardToolbar;
        updateToolbarAppearance();
    });

    tbMenu->addSeparator();

    QAction *largeBtnAct = tbMenu->addAction(tr("Large Buttons"));
    largeBtnAct->setCheckable(true);
    largeBtnAct->setChecked(m_largeButtons);
    connect(largeBtnAct, &QAction::triggered, this, [this]() {
        m_largeButtons = !m_largeButtons;
        updateToolbarAppearance();
    });

    QAction *textBtnAct = tbMenu->addAction(tr("Show Buttons Text"));
    textBtnAct->setCheckable(true);
    textBtnAct->setChecked(m_showButtonsText);
    connect(textBtnAct, &QAction::triggered, this, [this]() {
        m_showButtonsText = !m_showButtonsText;
        updateToolbarAppearance();
    });

    connect(m_viewMenu->addAction(tr("Open Root Folder\t\\")), &QAction::triggered,
            this, [this]() { activePanel()->openRootFolder(); });
    connect(m_viewMenu->addAction(tr("Up One Level\tBackspace")), &QAction::triggered,
            this, [this]() { activePanel()->openParentFolder(); });
    connect(m_viewMenu->addAction(tr("Folders History...\tAlt+F12")), &QAction::triggered,
            this, &MainWindow::onFoldersHistory);
    connect(m_viewMenu->addAction(tr("&Refresh\tCtrl+R")), &QAction::triggered,
            this, [this]() { activePanel()->refresh(); });

    QAction *autoRefAct = m_viewMenu->addAction(tr("Auto Refresh"));
    autoRefAct->setCheckable(true);
    autoRefAct->setChecked(m_autoRefresh);
    connect(autoRefAct, &QAction::triggered, this, [this]() {
        m_autoRefresh = !m_autoRefresh;
        m_panels[0]->setAutoRefresh(m_autoRefresh);
        m_panels[1]->setAutoRefresh(m_autoRefresh);
    });
}

void MainWindow::onFavoritesMenuAboutToShow()
{
    clearDynamicMenu(m_favoritesMenu);
    QMenu *addMenu = m_favoritesMenu->addMenu(tr("&Add folder to Favorites as"));
    for (int i = 0; i < 10; ++i)
    {
        QAction *act = addMenu->addAction(tr("Bookmark %1\tAlt+Shift+%1").arg(i));
        connect(act, &QAction::triggered, this, [this, i]() { onSetBookmark(i); });
    }
    m_favoritesMenu->addSeparator();

    auto &settings = Core::SettingsService::instance();
    for (int i = 0; i < 10; ++i)
    {
        QString fav = settings.favorite(i);
        if (fav.size() > 80)
            fav = fav.left(38) + QStringLiteral(" ... ") + fav.right(38);
        const QString label = fav.isEmpty() ? QStringLiteral("-") : fav;
        QAction *act = m_favoritesMenu->addAction(QStringLiteral("%1\tAlt+%2").arg(label).arg(i));
        act->setEnabled(!fav.isEmpty());
        connect(act, &QAction::triggered, this, [this, i]() { onOpenBookmark(i); });
    }
}

void MainWindow::onPanelFocused(int panelIndex)
{
    m_activePanel = qBound(0, panelIndex, 1);
    m_panels[0]->setPanelActiveVisual(m_activePanel == 0);
    m_panels[1]->setPanelActiveVisual(m_activePanel == 1);
    updateWindowTitle();
}

void MainWindow::onPanelPathChanged(int panelIndex, const QString &)
{
    if (panelIndex == m_activePanel)
        updateWindowTitle();
}

void MainWindow::onSwitchTab()
{
    if (m_numPanels <= 1)
        return;
    const int next = 1 - m_activePanel;
    onPanelFocused(next);
    m_panels[next]->focusItemView();
}

void MainWindow::updateWindowTitle()
{
    const QString path = activePanel()->currentPath();
    if (path.isEmpty())
        setWindowTitle(QStringLiteral("7-Zip File Manager"));
    else
        setWindowTitle(QStringLiteral("%1 - 7-Zip File Manager").arg(path));
}

void MainWindow::loadLayoutAndSettings(const QString &initialPath, const QString &initialFormat)
{
    auto &settings = Core::SettingsService::instance();
    const Core::WindowLayoutSettings wl = settings.windowLayout();
    const quint32 tbMask = settings.toolbarsMask();

    m_showArchiveToolbar = (tbMask & Core::Toolbar_Archive) != 0;
    m_showStandardToolbar = (tbMask & Core::Toolbar_Standard) != 0;
    m_largeButtons = (tbMask & Core::Toolbar_LargeButtons) != 0;
    m_showButtonsText = (tbMask & Core::Toolbar_ShowText) != 0;
    updateToolbarAppearance();

    if (wl.defined)
    {
        if (!wl.geometry.isEmpty())
            restoreGeometry(wl.geometry);
        if (!wl.state.isEmpty())
            restoreState(wl.state);
        m_numPanels = qBound(1, wl.numPanels, 2);
        m_activePanel = qBound(0, wl.activePanel, 1);
    }

    if (m_numPanels == 1)
    {
        const int other = 1 - m_activePanel;
        m_panels[other]->setVisible(false);
        m_panels[other]->setEnabled(false);
    }
    else if (wl.defined && wl.splitterPos > 100)
    {
        m_lastTwoPaneSplitterPos = wl.splitterPos;
        const int total = qMax(wl.splitterPos + 200, m_splitter->width());
        m_splitter->setSizes({wl.splitterPos, qMax(120, total - wl.splitterPos)});
    }
    else
    {
        m_splitter->setSizes({500, 500});
    }

    // Bind panels
    QString mainTarget = initialPath;
    if (!mainTarget.isEmpty())
    {
        QFileInfo fi(mainTarget);
        if (!fi.exists() && QFileInfo::exists(QDir::current().filePath(mainTarget)))
            mainTarget = QDir::current().filePath(mainTarget);
        else if (fi.exists())
            mainTarget = fi.absoluteFilePath();
    }

    const int mainPanelIdx = m_activePanel;
    const int otherPanelIdx = 1 - mainPanelIdx;

    if (m_numPanels > 1)
    {
        QString otherPath = settings.panelPath(otherPanelIdx);
        if (otherPath.isEmpty())
            otherPath = QDir::homePath();
        m_panels[otherPanelIdx]->bindToPath(otherPath);
    }

    if (!mainTarget.isEmpty())
    {
        QString err;
        m_panels[mainPanelIdx]->bindToPath(mainTarget, initialFormat, &err);
        if (!err.isEmpty())
        {
            m_startupError = err;
            UI::showErrorBox(this, err);
        }
    }
    else
    {
        QString savedPath = settings.panelPath(mainPanelIdx);
        if (savedPath.isEmpty())
            savedPath = QDir::homePath();
        m_panels[mainPanelIdx]->bindToPath(savedPath);
    }

    onPanelFocused(mainPanelIdx);
    activePanel()->focusItemView();
}

void MainWindow::saveLayoutAndSettings()
{
    m_panels[0]->saveViewState();
    m_panels[1]->saveViewState();

    auto &settings = Core::SettingsService::instance();

    Core::WindowLayoutSettings wl;
    wl.defined = true;
    wl.geometry = saveGeometry();
    wl.state = saveState();
    wl.maximized = isMaximized();
    wl.numPanels = m_numPanels;
    wl.activePanel = m_activePanel;
    const QList<int> sizes = m_splitter->sizes();
    if (m_numPanels == 2 && sizes.size() >= 2 && sizes.at(0) > 100 && sizes.at(1) > 100)
        m_lastTwoPaneSplitterPos = sizes.at(0);
    wl.splitterPos = m_lastTwoPaneSplitterPos;
    settings.setWindowLayout(wl);

    quint32 mask = 0;
    if (m_showArchiveToolbar) mask |= Core::Toolbar_Archive;
    if (m_showStandardToolbar) mask |= Core::Toolbar_Standard;
    if (m_largeButtons) mask |= Core::Toolbar_LargeButtons;
    if (m_showButtonsText) mask |= Core::Toolbar_ShowText;
    settings.setToolbarsMask(mask);
    settings.sync();
}

void MainWindow::refreshBothPanels()
{
    m_panels[0]->refresh();
    if (m_numPanels > 1)
        m_panels[1]->refresh();
    updateWindowTitle();
}

void MainWindow::onAddToArchive()
{
    PanelWidget *panel = activePanel();
    if (!panel->isFileSystemFolder())
    {
        UI::showErrorBox(this, tr("Operation is not supported."));
        return;
    }

    const QStringList paths = panel->operatedFsPaths();
    if (paths.isEmpty())
    {
        UI::showErrorBox(this, tr("You must select one or more files."));
        return;
    }

    const QString curDir = panel->currentFsPath();
    const QString arcName = createDefaultArchiveName(paths);

    Core::CompressOptions co;
    co.archivePath = QDir(curDir).filePath(arcName);
    co.formatName = QStringLiteral("7z");
    co.baseDir = curDir;

    UI::CompressDialog dlg(this);
    if (paths.size() == 1)
    {
        const QFileInfo fi(paths.first());
        if (!fi.isDir())
            dlg.setSingleFileMode(true, fi.fileName());
    }
    dlg.setOptions(co);
    if (dlg.exec() != QDialog::Accepted)
        return;

    co = dlg.options();
    if (co.baseDir.isEmpty())
        co.baseDir = curDir;

    AutoRefreshPauseGuard guard(m_panels[0], m_panels[1]);
    const Core::OperationResult res = UI::ProgressDialog::runTask(
        this,
        tr("Compressing"),
        true,
        [&](const Core::ProgressCallback &pcb,
            const Core::PasswordCallback &pwcb,
            const Core::OverwriteCallback &,
            const Core::CancelToken &cancel) {
            return Core::ArchiveService::instance().compress(co, paths, pcb, pwcb, cancel);
        });

    if (!res.ok && !res.cancelled && !res.errorMessage.isEmpty())
        UI::showErrorBox(this, res.errorMessage);
    refreshBothPanels();
}

void MainWindow::onExtractArchives()
{
    PanelWidget *panel = activePanel();
    if (panel->isArchiveFolder())
    {
        onCopyTo(false, false);
        return;
    }
    if (!panel->isFileSystemFolder())
    {
        UI::showErrorBox(this, tr("Operation is not supported."));
        return;
    }

    const QList<int> rows = panel->operatedRows();
    QStringList archivePaths;
    for (int r : rows)
    {
        const PanelRow *pr = panel->model()->rowAt(r);
        if (!pr || pr->isDir)
        {
            UI::showErrorBox(this, tr("You must select one or more files."));
            return;
        }
        archivePaths.append(pr->fullPath);
    }
    if (archivePaths.isEmpty())
    {
        UI::showErrorBox(this, tr("You must select one or more files."));
        return;
    }

    QString defaultOut = panel->currentFsPath();
    if (archivePaths.size() == 1)
        defaultOut = QDir(defaultOut).filePath(stripExtensionForArchiveFolder(QFileInfo(archivePaths.first()).fileName()));
    else
        defaultOut = QDir(defaultOut).filePath(QStringLiteral("*"));
    if (!defaultOut.endsWith(QLatin1Char('/')))
        defaultOut += QLatin1Char('/');

    Core::ExtractOptions eo;
    eo.outputDir = defaultOut;

    UI::ExtractDialog dlg(this);
    dlg.setArchivePath(archivePaths.first());
    dlg.setOptions(eo);
    if (dlg.exec() != QDialog::Accepted)
        return;

    eo = dlg.options();
    AutoRefreshPauseGuard guard(m_panels[0], m_panels[1]);

    const Core::OperationResult res = UI::ProgressDialog::runTask(
        this,
        tr("Extracting"),
        false,
        [&](const Core::ProgressCallback &pcb,
            const Core::PasswordCallback &pwcb,
            const Core::OverwriteCallback &owcb,
            const Core::CancelToken &cancel) -> Core::OperationResult {
            Core::OperationResult combined;
            for (const QString &arcPath : archivePaths)
            {
                if (cancel.isCancelled())
                {
                    combined.ok = false;
                    combined.cancelled = true;
                    return combined;
                }
                Core::ExtractOptions itemOpts = eo;
                if (itemOpts.outputDir.contains(QLatin1Char('*')))
                {
                    const QString sub = stripExtensionForArchiveFolder(QFileInfo(arcPath).fileName());
                    itemOpts.outputDir.replace(QLatin1Char('*'), sub);
                }
                const Core::OperationResult one =
                    Core::ArchiveService::instance().extract(arcPath, itemOpts, pcb, pwcb, owcb, cancel);
                combined.processedFiles += one.processedFiles;
                combined.processedBytes += one.processedBytes;
                combined.warnings.append(one.warnings);
                combined.failedFiles.append(one.failedFiles);
                if (!one.ok)
                {
                    combined.ok = false;
                    combined.cancelled = one.cancelled;
                    combined.exitCode = one.exitCode;
                    combined.errorMessage = one.errorMessage;
                    if (one.cancelled)
                        return combined;
                }
            }
            return combined;
        });

    if (!res.ok && !res.cancelled && !res.errorMessage.isEmpty())
        UI::showErrorBox(this, res.errorMessage);
    refreshBothPanels();
}

void MainWindow::onTestArchives()
{
    PanelWidget *panel = activePanel();
    if (panel->isArchiveFolder() && panel->archiveSession())
    {
        QStringList virtualDirs;
        const QList<quint32> indices = panel->operatedArchiveIndices(true, &virtualDirs);
        if (indices.isEmpty() && virtualDirs.isEmpty())
            return;

        Core::ExtractOptions opts;
        opts.testMode = true;
        opts.itemIndices = indices;
        opts.currentArchiveDirPrefix = panel->currentArchiveInternalDir();

        auto session = panel->archiveSession();
        const Core::OperationResult res = UI::ProgressDialog::runTask(
            this,
            tr("Testing"),
            false,
            [session, opts](const Core::ProgressCallback &pcb,
                            const Core::PasswordCallback &pwcb,
                            const Core::OverwriteCallback &,
                            const Core::CancelToken &cancel) {
                return session->test(opts, pcb, pwcb, cancel);
            },
            false,
            tr("Test Result"),
            tr("There are no errors"));

        if (!res.ok && !res.cancelled && !res.errorMessage.isEmpty())
            UI::showErrorBox(this, res.errorMessage);
        return;
    }

    if (!panel->isFileSystemFolder())
    {
        UI::showErrorBox(this, tr("Operation is not supported."));
        return;
    }

    QStringList paths;
    for (int r : panel->operatedSmartRows())
    {
        const PanelRow *pr = panel->model()->rowAt(r);
        if (pr && !pr->isDir)
            paths.append(pr->fullPath);
    }
    if (paths.isEmpty())
    {
        UI::showErrorBox(this, tr("You must select one or more files."));
        return;
    }

    const Core::OperationResult res = UI::ProgressDialog::runTask(
        this,
        tr("Testing"),
        false,
        [paths](const Core::ProgressCallback &pcb,
                const Core::PasswordCallback &pwcb,
                const Core::OverwriteCallback &,
                const Core::CancelToken &cancel) -> Core::OperationResult {
            Core::OperationResult combined;
            for (const QString &p : paths)
            {
                if (cancel.isCancelled())
                {
                    combined.ok = false;
                    combined.cancelled = true;
                    return combined;
                }
                const Core::OperationResult one =
                    Core::ArchiveService::instance().test(p, {}, pcb, pwcb, cancel);
                combined.processedFiles += one.processedFiles;
                combined.processedBytes += one.processedBytes;
                combined.warnings.append(one.warnings);
                combined.failedFiles.append(one.failedFiles);
                if (!one.ok)
                {
                    combined.ok = false;
                    combined.cancelled = one.cancelled;
                    combined.exitCode = one.exitCode;
                    combined.errorMessage = one.errorMessage;
                    if (one.cancelled)
                        return combined;
                }
            }
            return combined;
        },
        false,
        tr("Test Result"),
        tr("There are no errors"));

    if (!res.ok && !res.cancelled && !res.errorMessage.isEmpty())
        UI::showErrorBox(this, res.errorMessage);
}

QString MainWindow::defaultCopyDestination(int srcPanelIdx, bool copyToSame) const
{
    PanelWidget *src = panelAt(srcPanelIdx);
    PanelWidget *dst = (m_numPanels <= 1) ? src : panelAt(1 - srcPanelIdx);
    if (copyToSame)
    {
        const PanelRow *pr = src->focusedPanelRow();
        return (pr && !pr->isParentDotDot) ? pr->name : QString();
    }
    if (dst->isRootFolder())
        return QString();
    return dst->currentPath();
}

void MainWindow::onCopyTo(bool move, bool copyToSame)
{
    PanelWidget *src = activePanel();
    PanelWidget *dst = inactivePanel();

    if (src->isRootFolder() || (move && src->isReadOnly()) || (copyToSame && !src->isFileSystemFolder()))
    {
        UI::showErrorBox(this, tr("Operation is not supported."));
        return;
    }

    QList<int> rows = copyToSame ? QList<int>{src->focusedRow()} : src->operatedRows();
    rows.erase(std::remove_if(rows.begin(), rows.end(), [src](int r) {
        const PanelRow *pr = src->model()->rowAt(r);
        return !pr || pr->isParentDotDot;
    }), rows.end());
    if (rows.isEmpty())
        return;

    UI::CopyDialog dlg(this);
    dlg.setTitle(move ? tr("Move") : tr("Copy"));
    dlg.setPrompt(move ? tr("Move to:") : tr("Copy to:"));
    dlg.setHistory(Core::SettingsService::instance().copyHistory());
    dlg.setValue(defaultCopyDestination(m_activePanel, copyToSame));
    dlg.setInfoText(src->itemsSummaryText(rows));
    if (dlg.exec() != QDialog::Accepted)
        return;

    QString destPath = dlg.value().trimmed();
    if (destPath.isEmpty())
    {
        UI::showErrorBox(this, tr("Operation is not supported."));
        return;
    }

    // Resolve relative path against source FS path
    if (!QDir::isAbsolutePath(destPath))
    {
        if (src->isFileSystemFolder())
            destPath = QDir(src->currentFsPath()).filePath(destPath);
        else
        {
            UI::showErrorBox(this, tr("Operation is not supported."));
            return;
        }
    }

    Core::SettingsService::instance().addCopyHistory(destPath);

    // Check if destination matches an open archive in destination panel
    const bool destIsInactiveArchive =
        (m_numPanels > 1 && !copyToSame && dst->isArchiveFolder() &&
         QDir::cleanPath(destPath) == QDir::cleanPath(dst->currentPath()));

    if (destIsInactiveArchive && !dst->canUpdateArchive())
    {
        UI::showErrorBox(this, tr("Destination archive is read-only."));
        return;
    }

    // Handle copyToSame in FileSystem (duplicate / rename single item)
    if (copyToSame && src->isFileSystemFolder() && rows.size() == 1)
    {
        const PanelRow *pr = src->model()->rowAt(rows.first());
        if (pr && QDir::cleanPath(destPath) == QDir::cleanPath(pr->fullPath))
        {
            UI::showErrorBox(this, tr("Cannot copy files onto itself."));
            return;
        }
        if (move)
        {
            QString err;
            if (!Core::FileSystemService::instance().renameItem(pr->fullPath, destPath, &err))
                UI::showErrorBox(this, err);
            refreshBothPanels();
            return;
        }
        if (pr && !pr->isDir && !destPath.endsWith(QLatin1Char('/')) && !QFileInfo(destPath).isDir())
        {
            if (QFileInfo::exists(destPath))
            {
                UI::showErrorBox(this, tr("File %1 already exists.").arg(destPath));
                return;
            }
            const QString parentDir = QFileInfo(destPath).absolutePath();
            if (!QDir().mkpath(parentDir) || !QFile::copy(pr->fullPath, destPath))
                UI::showErrorBox(this, tr("Cannot copy file to %1").arg(destPath));
            refreshBothPanels();
            return;
        }
    }

    AutoRefreshPauseGuard guard(m_panels[0], m_panels[1]);

    if (src->isFileSystemFolder())
    {
        QStringList srcPaths;
        for (int r : rows)
        {
            if (const PanelRow *pr = src->model()->rowAt(r))
                srcPaths.append(pr->fullPath);
        }

        if (destIsInactiveArchive)
        {
            auto dstSess = dst->archiveSession();
            Core::CompressOptions co;
            co.archivePath = dstSess->archivePath();
            co.formatName = dstSess->info().formatName;
            co.baseDir = src->currentFsPath();
            co.archiveSubDir = dst->currentArchiveInternalDir();
            co.deleteAfterCompression = move;

            const Core::OperationResult res = UI::ProgressDialog::runTask(
                this,
                tr("Copying..."),
                true,
                [dstSess, srcPaths, co](const Core::ProgressCallback &pcb,
                                        const Core::PasswordCallback &pwcb,
                                        const Core::OverwriteCallback &,
                                        const Core::CancelToken &cancel) {
                    return dstSess->addFiles(srcPaths, co, pcb, pwcb, cancel);
                });
            if (!res.ok && !res.cancelled && !res.errorMessage.isEmpty())
                UI::showErrorBox(this, res.errorMessage);
            src->killSelection();
            refreshBothPanels();
            return;
        }

        // FS -> FS
        if (QDir::cleanPath(destPath) == QDir::cleanPath(src->currentFsPath()))
        {
            UI::showErrorBox(this, tr("Cannot copy files onto itself."));
            return;
        }

        const Core::OperationResult res = UI::ProgressDialog::runTask(
            this,
            move ? tr("Moving...") : tr("Copying..."),
            false,
            [srcPaths, destPath, move](const Core::ProgressCallback &pcb,
                                        const Core::PasswordCallback &,
                                        const Core::OverwriteCallback &owcb,
                                        const Core::CancelToken &cancel) {
                if (move)
                    return Core::FileSystemService::instance().moveItems(
                        srcPaths, destPath, Core::OverwriteMode::Ask, pcb, owcb, cancel);
                return Core::FileSystemService::instance().copyItems(
                    srcPaths, destPath, Core::OverwriteMode::Ask, pcb, owcb, cancel);
            });
        if (!res.ok && !res.cancelled && !res.errorMessage.isEmpty())
            UI::showErrorBox(this, res.errorMessage);
        if (res.ok && !copyToSame)
            src->killSelection();
        refreshBothPanels();
        return;
    }

    // Source is Archive
    if (src->isArchiveFolder() && src->archiveSession())
    {
        if (destIsInactiveArchive)
        {
            QTemporaryDir tmpDir;
            if (!tmpDir.isValid())
            {
                UI::showErrorBox(this, tr("Cannot create temporary directory."));
                return;
            }
            if (!extractArchiveRowsToDir(src, rows, tmpDir.path(), move))
                return;

            QStringList extractedEntries;
            const QDir td(tmpDir.path());
            for (const QFileInfo &fi : td.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System))
                extractedEntries.append(fi.absoluteFilePath());

            auto dstSess = dst->archiveSession();
            Core::CompressOptions co;
            co.archivePath = dstSess->archivePath();
            co.formatName = dstSess->info().formatName;
            co.baseDir = tmpDir.path();
            co.archiveSubDir = dst->currentArchiveInternalDir();

            const Core::OperationResult addRes = UI::ProgressDialog::runTask(
                this,
                tr("Copying..."),
                true,
                [dstSess, extractedEntries, co](const Core::ProgressCallback &pcb,
                                                const Core::PasswordCallback &pwcb,
                                                const Core::OverwriteCallback &,
                                                const Core::CancelToken &cancel) {
                    return dstSess->addFiles(extractedEntries, co, pcb, pwcb, cancel);
                });
            if (!addRes.ok && !addRes.cancelled && !addRes.errorMessage.isEmpty())
                UI::showErrorBox(this, addRes.errorMessage);
            src->killSelection();
            refreshBothPanels();
            return;
        }

        if (extractArchiveRowsToDir(src, rows, destPath, move))
            src->killSelection();
        refreshBothPanels();
    }
}

bool MainWindow::extractArchiveRowsToDir(PanelWidget *srcPanel,
                                         const QList<int> &rows,
                                         const QString &destDir,
                                         bool removeExtractedFromArchive)
{
    auto session = srcPanel->archiveSession();
    if (!session || destDir.isEmpty() || !QDir::isAbsolutePath(destDir))
        return false;

    QList<quint32> indices;
    QStringList virtualDirs;
    const QList<Core::ArchiveItem> allItems = session->listAllItems();
    QSet<quint32> idxSet;

    for (int r : rows)
    {
        const PanelRow *pr = srcPanel->model()->rowAt(r);
        if (!pr || pr->isParentDotDot)
            continue;
        if (pr->archiveIndex != UINT32_MAX)
        {
            idxSet.insert(pr->archiveIndex);
        }
        else if (pr->isDir)
        {
            virtualDirs.append(pr->fullPath);
            const QString pfx = pr->fullPath + QLatin1Char('/');
            for (const Core::ArchiveItem &it : allItems)
            {
                if (!it.isDeleted && (it.path == pr->fullPath || it.path.startsWith(pfx)))
                    idxSet.insert(it.index);
            }
        }
    }
    indices = idxSet.values();
    std::sort(indices.begin(), indices.end());
    if (indices.isEmpty())
        return true;

    Core::ExtractOptions opts;
    opts.outputDir = destDir;
    opts.pathMode = Core::ExtractPathMode::CurPaths;
    opts.overwriteMode = Core::OverwriteMode::Ask;
    opts.elimDup = false;
    opts.itemIndices = indices;
    opts.currentArchiveDirPrefix = srcPanel->currentArchiveInternalDir();

    const Core::OperationResult exRes = UI::ProgressDialog::runTask(
        this,
        tr("Copying..."),
        false,
        [session, opts](const Core::ProgressCallback &pcb,
                        const Core::PasswordCallback &pwcb,
                        const Core::OverwriteCallback &owcb,
                        const Core::CancelToken &cancel) {
            return session->extract(opts, pcb, pwcb, owcb, cancel);
        });
    if (!exRes.ok)
    {
        if (!exRes.cancelled && !exRes.errorMessage.isEmpty())
            UI::showErrorBox(this, exRes.errorMessage);
        return false;
    }

    if (removeExtractedFromArchive && session->canUpdate())
    {
        const Core::OperationResult delRes = UI::ProgressDialog::runTask(
            this,
            tr("Deleting..."),
            false,
            [session, indices, virtualDirs](const Core::ProgressCallback &pcb,
                                            const Core::PasswordCallback &pwcb,
                                            const Core::OverwriteCallback &,
                                            const Core::CancelToken &cancel) {
                return session->deleteItems(indices, virtualDirs, pcb, pwcb, cancel);
            });
        if (!delRes.ok && !delRes.cancelled && !delRes.errorMessage.isEmpty())
            UI::showErrorBox(this, delRes.errorMessage);
    }
    return true;
}

void MainWindow::onDelete(bool toTrash)
{
    PanelWidget *panel = activePanel();
    if (panel->isReadOnly())
    {
        UI::showErrorBox(this, tr("Operation is not supported."));
        return;
    }

    const QList<int> rows = panel->operatedRows();
    if (rows.isEmpty())
        return;

    QString confirmMsg;
    QString confirmTitle;
    if (rows.size() == 1)
    {
        const PanelRow *pr = panel->model()->rowAt(rows.first());
        if (!pr)
            return;
        confirmTitle = pr->isDir ? tr("Confirm Folder Delete") : tr("Confirm File Delete");
        if (panel->isFileSystemFolder() && toTrash)
            confirmMsg = tr("Are you sure you want to move '%1' to the Trash?").arg(pr->name);
        else
            confirmMsg = pr->isDir
                ? tr("Are you sure you want to delete the folder '%1' and all its contents?").arg(pr->name)
                : tr("Are you sure you want to delete '%1'?").arg(pr->name);
    }
    else
    {
        confirmTitle = tr("Confirm Multiple File Delete");
        if (panel->isFileSystemFolder() && toTrash)
            confirmMsg = tr("Are you sure you want to move these %1 items to the Trash?").arg(rows.size());
        else
            confirmMsg = tr("Are you sure you want to delete these %1 items?").arg(rows.size());
    }

    if (QMessageBox::question(this, confirmTitle, confirmMsg,
                              QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel) != QMessageBox::Yes)
        return;

    AutoRefreshPauseGuard guard(m_panels[0], m_panels[1]);

    if (panel->isFileSystemFolder())
    {
        const QStringList paths = panel->operatedFsPaths();
        const Core::OperationResult res = UI::ProgressDialog::runTask(
            this,
            tr("Deleting..."),
            false,
            [paths, toTrash](const Core::ProgressCallback &pcb,
                             const Core::PasswordCallback &,
                             const Core::OverwriteCallback &,
                             const Core::CancelToken &cancel) {
                return Core::FileSystemService::instance().deleteItems(paths, toTrash, pcb, cancel);
            });
        if (!res.ok && !res.cancelled && !res.errorMessage.isEmpty())
            UI::showErrorBox(this, res.errorMessage);
        refreshBothPanels();
        return;
    }

    if (panel->isArchiveFolder() && panel->archiveSession())
    {
        QStringList virtualDirs;
        const QList<quint32> indices = panel->operatedArchiveIndices(false, &virtualDirs);
        auto session = panel->archiveSession();
        const Core::OperationResult res = UI::ProgressDialog::runTask(
            this,
            tr("Deleting..."),
            false,
            [session, indices, virtualDirs](const Core::ProgressCallback &pcb,
                                            const Core::PasswordCallback &pwcb,
                                            const Core::OverwriteCallback &,
                                            const Core::CancelToken &cancel) {
                return session->deleteItems(indices, virtualDirs, pcb, pwcb, cancel);
            });
        if (!res.ok && !res.cancelled && !res.errorMessage.isEmpty())
            UI::showErrorBox(this, res.errorMessage);
        refreshBothPanels();
    }
}

void MainWindow::onProperties()
{
    PanelWidget *panel = activePanel();
    const QList<int> rows = panel->operatedRows();
    if (rows.isEmpty() && !panel->isArchiveFolder())
        return;

    UI::PropertiesDialog dlg(this);

    if (panel->isFileSystemFolder())
    {
        if (rows.size() == 1)
        {
            const PanelRow *pr = panel->model()->rowAt(rows.first());
            if (!pr)
                return;
            Core::LocalFileEntry entry;
            QString err;
            if (Core::FileSystemService::instance().getEntryInfo(pr->fullPath, entry, &err))
                dlg.setLocalFileEntry(entry);
            else
                dlg.addProperty(tr("Error"), err);
        }
        else
        {
            quint64 dirs = 0, files = 0, size = 0;
            for (int r : rows)
            {
                const PanelRow *pr = panel->model()->rowAt(r);
                if (!pr) continue;
                if (pr->isDir) ++dirs;
                else { ++files; size += pr->size; }
            }
            dlg.setMultiSelectionSummary(rows.size(), dirs, files, size, 0, false);
        }
        dlg.exec();
        return;
    }

    if (panel->isArchiveFolder() && panel->archiveSession())
    {
        auto session = panel->archiveSession();
        const Core::ArchiveInfo info = session->info();
        if (rows.isEmpty())
        {
            dlg.setArchiveInfo(info);
        }
        else if (rows.size() == 1)
        {
            const PanelRow *pr = panel->model()->rowAt(rows.first());
            if (!pr)
                return;
            Core::ArchiveItem item;
            if (pr->archiveIndex != UINT32_MAX && session->getItemByIndex(pr->archiveIndex, item))
            {
                const QList<Core::ArchiveProperty> extra = session->itemProperties(pr->archiveIndex);
                dlg.setArchiveItem(item, extra, &info);
            }
            else
            {
                dlg.addProperty(tr("Path"), pr->fullPath);
                dlg.addProperty(tr("Folder"), pr->isDir ? QStringLiteral("+") : QStringLiteral("-"));
                dlg.addProperty(tr("Folders"), QString::number(pr->numSubDirs));
                dlg.addProperty(tr("Files"), QString::number(pr->numSubFiles));
                dlg.addProperty(tr("Size"), UI::formatDetailedBytes(pr->size));
                dlg.addSeparator();
                dlg.appendArchiveInfo(info);
            }
        }
        else
        {
            quint64 dirs = 0, files = 0, size = 0, packed = 0;
            for (int r : rows)
            {
                const PanelRow *pr = panel->model()->rowAt(r);
                if (!pr) continue;
                if (pr->isDir)
                {
                    ++dirs;
                    dirs += pr->numSubDirs;
                    files += pr->numSubFiles;
                }
                else
                {
                    ++files;
                }
                size += pr->size;
                packed += pr->packedSize;
            }
            dlg.setMultiSelectionSummary(rows.size(), dirs, files, size, packed, true);
        }
        dlg.exec();
    }
}

void MainWindow::onOpenItem()
{
    activePanel()->openSelectedItems(true);
}

void MainWindow::onOpenInside(const QString &formatOverride)
{
    activePanel()->openFocusedAsArchive(formatOverride);
}

void MainWindow::onOpenOutside(int panelIndex, int row)
{
    PanelWidget *panel = (panelIndex >= 0) ? panelAt(panelIndex) : activePanel();
    const int targetRow = (row >= 0) ? row : panel->focusedRow();
    openOrEditInternal(panel->panelIndex(), targetRow, false, false, true);
}

void MainWindow::onViewItem(int panelIndex, int row)
{
    PanelWidget *panel = (panelIndex >= 0) ? panelAt(panelIndex) : activePanel();
    const int targetRow = (row >= 0) ? row : panel->focusedRow();
    const PanelRow *pr = panel->model()->rowAt(targetRow);
    if (!pr || pr->isParentDotDot)
        return;
    if (pr->isDir)
    {
        panel->calculateFocusedDirSize();
        return;
    }
    openOrEditInternal(panel->panelIndex(), targetRow, true, false, false);
}

void MainWindow::onEditItem(int panelIndex, int row)
{
    PanelWidget *panel = (panelIndex >= 0) ? panelAt(panelIndex) : activePanel();
    const int targetRow = (row >= 0) ? row : panel->focusedRow();
    const PanelRow *pr = panel->model()->rowAt(targetRow);
    if (!pr || pr->isParentDotDot || pr->isDir)
        return;
    openOrEditInternal(panel->panelIndex(), targetRow, true, true, false);
}

void MainWindow::openOrEditInternal(int panelIndex,
                                    int row,
                                    bool editMode,
                                    bool useEditor,
                                    bool openExternalSystem)
{
    PanelWidget *panel = panelAt(panelIndex);
    const PanelRow *pr = panel->model()->rowAt(row);
    if (!pr || pr->isParentDotDot)
        return;

    const Core::EditorSettings edSet = Core::SettingsService::instance().editorSettings();
    const QString configuredCmd = useEditor ? edSet.editorPath : edSet.viewerPath;

    if (panel->isFileSystemFolder())
    {
        if (openExternalSystem)
        {
            QString err;
            if (!Core::FileSystemService::instance().openWithSystem(pr->fullPath, &err))
                UI::showErrorBox(this, err);
            return;
        }
        if (pr->isDir)
            return;
        if (!configuredCmd.isEmpty())
        {
            QString err;
            if (!Core::FileSystemService::instance().openWithEditor(pr->fullPath, configuredCmd, &err))
                UI::showErrorBox(this, err);
        }
        else
        {
            TextViewerEditorDialog dlg(pr->fullPath, useEditor, this);
            dlg.exec();
            if (dlg.wasSaved())
                panel->refresh(pr->name);
        }
        return;
    }

    if (panel->isArchiveFolder() && panel->archiveSession())
    {
        if (pr->isDir || pr->archiveIndex == UINT32_MAX)
            return;

        auto tempDir = std::make_shared<QTemporaryDir>(QDir::tempPath() + QStringLiteral("/7zO_XXXXXX"));
        if (!tempDir->isValid())
        {
            UI::showErrorBox(this, tr("Cannot create temporary directory."));
            return;
        }
        tempDir->setAutoRemove(true);

        auto session = panel->archiveSession();
        Core::ExtractOptions opts;
        opts.outputDir = tempDir->path();
        opts.pathMode = Core::ExtractPathMode::NoPaths;
        opts.overwriteMode = Core::OverwriteMode::Overwrite;
        opts.itemIndices = {pr->archiveIndex};

        const Core::OperationResult exRes = UI::ProgressDialog::runTask(
            this,
            tr("Extracting..."),
            false,
            [session, opts](const Core::ProgressCallback &pcb,
                            const Core::PasswordCallback &pwcb,
                            const Core::OverwriteCallback &owcb,
                            const Core::CancelToken &cancel) {
                return session->extract(opts, pcb, pwcb, owcb, cancel);
            });
        if (!exRes.ok)
        {
            if (!exRes.cancelled && !exRes.errorMessage.isEmpty())
                UI::showErrorBox(this, exRes.errorMessage);
            return;
        }

        const QString extractedPath = QDir(tempDir->path()).filePath(QFileInfo(pr->name).fileName());
        if (!QFileInfo::exists(extractedPath))
            return;

        WatchedArchiveTempFile wat;
        wat.session = session;
        wat.itemIndex = pr->archiveIndex;
        wat.archiveItemPath = pr->fullPath;
        wat.localFilePath = extractedPath;
        wat.tempDir = tempDir;
        wat.readOnly = !session->canUpdate();

        if (!openExternalSystem && editMode && configuredCmd.isEmpty())
        {
            TextViewerEditorDialog dlg(extractedPath, useEditor, this);
            dlg.exec();
            if (useEditor && dlg.wasSaved())
                onTempFileModified(wat);
            return;
        }

        m_tempWatcher->trackTempFile(wat);
        QString err;
        if (!openExternalSystem && !configuredCmd.isEmpty())
        {
            if (!Core::FileSystemService::instance().openWithEditor(extractedPath, configuredCmd, &err))
                UI::showErrorBox(this, err);
        }
        else
        {
            if (!Core::FileSystemService::instance().openWithSystem(extractedPath, &err))
                UI::showErrorBox(this, err);
        }
    }
}

void MainWindow::onTempFileModified(const WatchedArchiveTempFile &entry)
{
    if (!entry.session || !entry.session->isOpen())
        return;

    if (entry.readOnly || !entry.session->canUpdate())
    {
        UI::showErrorBox(this,
            tr("Cannot update file\n'%1'\nArchive is read-only.").arg(entry.localFilePath));
        return;
    }

    const auto ans = QMessageBox::question(
        this,
        QStringLiteral("7-Zip"),
        tr("File '%1' was modified.\nDo you want to update it in the archive?").arg(entry.archiveItemPath),
        QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel);
    if (ans != QMessageBox::Yes)
        return;

    auto session = entry.session;
    const quint32 idx = entry.itemIndex;
    const QString arcPath = entry.archiveItemPath;
    const QString localPath = entry.localFilePath;

    const Core::OperationResult res = UI::ProgressDialog::runTask(
        this,
        tr("Updating..."),
        true,
        [session, idx, arcPath, localPath](const Core::ProgressCallback &pcb,
                                           const Core::PasswordCallback &pwcb,
                                           const Core::OverwriteCallback &,
                                           const Core::CancelToken &cancel) {
            return session->updateItemFromFile(idx, arcPath, localPath, pcb, pwcb, cancel);
        });

    if (!res.ok && !res.cancelled)
    {
        UI::showErrorBox(this,
            tr("Cannot update file\n'%1'\n%2").arg(entry.localFilePath, res.errorMessage));
    }
    refreshBothPanels();
}

void MainWindow::onRenameItem()
{
    activePanel()->startInlineRename();
}

void MainWindow::onSplitFile()
{
    PanelWidget *panel = activePanel();
    if (!panel->isFileSystemFolder())
    {
        UI::showErrorBox(this, tr("Operation is not supported."));
        return;
    }
    const QList<int> rows = panel->operatedRows();
    if (rows.size() != 1)
    {
        UI::showErrorBox(this, tr("You must select one file."));
        return;
    }
    const PanelRow *pr = panel->model()->rowAt(rows.first());
    if (!pr || pr->isDir)
    {
        UI::showErrorBox(this, tr("You must select one file."));
        return;
    }

    QString outDir = panel->currentFsPath();
    if (m_numPanels > 1 && inactivePanel()->isFileSystemFolder())
        outDir = inactivePanel()->currentFsPath();

    UI::SplitDialog dlg(this);
    dlg.setFilePath(pr->fullPath);
    dlg.setOutputDir(outDir);
    dlg.setPathHistory(Core::SettingsService::instance().splitPathHistory());
    if (dlg.exec() != QDialog::Accepted)
        return;

    const Core::SplitOptions so = dlg.splitOptions();
    if (so.volumeSizes.isEmpty())
        return;

    const quint64 vol0 = so.volumeSizes.first();
    if (vol0 >= pr->size)
    {
        UI::showErrorBox(this, tr("Volume size must be smaller than size of original file."));
        return;
    }

    const quint64 estParts = (pr->size + vol0 - 1) / vol0;
    if (estParts >= 100)
    {
        if (QMessageBox::question(this, tr("Confirm Splitting"),
                tr("Are you sure you want to split file into %1 volumes?").arg(estParts),
                QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel) != QMessageBox::Yes)
            return;
    }

    Core::SettingsService::instance().addSplitPathHistory(so.outputDir);
    AutoRefreshPauseGuard guard(m_panels[0], m_panels[1]);

    const Core::OperationResult res = UI::ProgressDialog::runTask(
        this,
        tr("Splitting..."),
        false,
        [so](const Core::ProgressCallback &pcb,
             const Core::PasswordCallback &,
             const Core::OverwriteCallback &,
             const Core::CancelToken &cancel) {
            return Core::FileSystemService::instance().splitFile(so, pcb, cancel);
        });
    if (!res.ok && !res.cancelled && !res.errorMessage.isEmpty())
        UI::showErrorBox(this, res.errorMessage);
    refreshBothPanels();
}

void MainWindow::onCombineFiles()
{
    PanelWidget *panel = activePanel();
    if (!panel->isFileSystemFolder())
    {
        UI::showErrorBox(this, tr("Operation is not supported."));
        return;
    }
    const QList<int> rows = panel->operatedRows();
    if (rows.size() != 1)
    {
        UI::showErrorBox(this, tr("Select only first part of split file."));
        return;
    }
    const PanelRow *pr = panel->model()->rowAt(rows.first());
    if (!pr || pr->isDir)
    {
        UI::showErrorBox(this, tr("Select only first part of split file."));
        return;
    }

    QString baseName = pr->name;
    const int dot = baseName.lastIndexOf(QLatin1Char('.'));
    if (dot <= 0)
    {
        UI::showErrorBox(this, tr("Cannot detect file as split file."));
        return;
    }
    const QString combinedName = baseName.left(dot);

    QString destDir = panel->currentFsPath();
    if (m_numPanels > 1 && inactivePanel()->isFileSystemFolder())
        destDir = inactivePanel()->currentFsPath();

    UI::CopyDialog dlg(this);
    dlg.setTitle(tr("Combine Files %1").arg(pr->name));
    dlg.setPrompt(tr("Combine to:"));
    dlg.setValue(destDir);
    dlg.setInfoText(QStringLiteral("%1\n\n%2").arg(combinedName, pr->fullPath));
    if (dlg.exec() != QDialog::Accepted)
        return;

    const QString chosenDir = dlg.value().trimmed();
    if (chosenDir.isEmpty())
        return;
    QDir().mkpath(chosenDir);

    Core::CombineOptions co;
    co.firstVolumePath = pr->fullPath;
    co.outputFilePath = QDir(chosenDir).filePath(combinedName);

    if (QFileInfo::exists(co.outputFilePath))
    {
        UI::showErrorBox(this, tr("File %1 already exists.").arg(co.outputFilePath));
        return;
    }

    AutoRefreshPauseGuard guard(m_panels[0], m_panels[1]);
    const Core::OperationResult res = UI::ProgressDialog::runTask(
        this,
        tr("Combining..."),
        false,
        [co](const Core::ProgressCallback &pcb,
             const Core::PasswordCallback &,
             const Core::OverwriteCallback &,
             const Core::CancelToken &cancel) {
            return Core::FileSystemService::instance().combineFiles(co, pcb, cancel);
        });
    if (!res.ok && !res.cancelled && !res.errorMessage.isEmpty())
        UI::showErrorBox(this, res.errorMessage);
    refreshBothPanels();
}

void MainWindow::onCommentItem()
{
    PanelWidget *panel = activePanel();
    const PanelRow *pr = panel->focusedPanelRow();
    if (!pr || pr->isParentDotDot || panel->isReadOnly())
    {
        UI::showErrorBox(this, tr("Operation is not supported."));
        return;
    }
    QString val = pr->comment;
    if (!UI::ComboDialog::promptText(this, tr("%1 : Comment").arg(pr->name), tr("Comment:"), val))
        return;
    UI::showErrorBox(this, tr("Setting comments is not supported for this item type."));
}

void MainWindow::onCalculateCrc(const QString &algorithm)
{
    PanelWidget *panel = activePanel();
    if (panel->isRootFolder())
        return;

    QStringList algos;
    if (algorithm == QLatin1String("*"))
        algos = Core::HashService::instance().availableAlgorithms();
    else
        algos = {algorithm};

    if (panel->isFileSystemFolder())
    {
        const QStringList paths = panel->operatedSmartRows().isEmpty()
            ? QStringList{}
            : [&]() {
                  QStringList out;
                  for (int r : panel->operatedSmartRows())
                  {
                      if (const PanelRow *pr = panel->model()->rowAt(r))
                          out.append(pr->fullPath);
                  }
                  return out;
              }();
        if (paths.isEmpty())
            return;
        UI::HashDialog::computeAndShow(this, paths, algos);
        return;
    }

    if (panel->isArchiveFolder() && panel->archiveSession())
    {
        const QList<int> rows = panel->operatedSmartRows();
        if (rows.isEmpty())
            return;
        QTemporaryDir tmpDir(QDir::tempPath() + QStringLiteral("/7zCrc_XXXXXX"));
        if (!tmpDir.isValid())
            return;
        if (!extractArchiveRowsToDir(panel, rows, tmpDir.path(), false))
            return;

        QStringList extracted;
        const QDir td(tmpDir.path());
        for (const QFileInfo &fi : td.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System))
            extracted.append(fi.absoluteFilePath());
        if (!extracted.isEmpty())
            UI::HashDialog::computeAndShow(this, extracted, algos);
    }
}

void MainWindow::onDiffFiles()
{
    const QString diffCmd = Core::SettingsService::instance().editorSettings().diffPath;
    if (diffCmd.isEmpty())
        return;

    PanelWidget *panel = activePanel();
    if (!panel->isFileSystemFolder())
    {
        UI::showErrorBox(this, tr("Operation is not supported."));
        return;
    }

    const QStringList sel = panel->selectedFsPaths();
    QString p1, p2;
    if (sel.size() == 2)
    {
        p1 = sel.at(0);
        p2 = sel.at(1);
    }
    else if (sel.size() == 1 && m_numPanels >= 2 && inactivePanel()->isFileSystemFolder())
    {
        p1 = sel.at(0);
        const QStringList otherSel = inactivePanel()->selectedFsPaths();
        if (otherSel.size() == 1)
            p2 = otherSel.at(0);
        else
            p2 = QDir(inactivePanel()->currentFsPath()).filePath(QFileInfo(p1).fileName());
    }
    else
    {
        return;
    }

    QString err;
    if (!Core::FileSystemService::instance().launchDiff(p1, p2, diffCmd, &err))
        UI::showErrorBox(this, err);
}

void MainWindow::onCreateFolder()
{
    PanelWidget *panel = activePanel();
    if (panel->isReadOnly())
    {
        UI::showErrorBox(this, tr("Operation is not supported."));
        return;
    }

    QString name = tr("New Folder");
    if (!UI::ComboDialog::promptText(this, tr("Create Folder"), tr("Folder name:"), name))
        return;
    name = name.trimmed();
    if (name.isEmpty() || name == QLatin1String(".") || name == QLatin1String(".."))
    {
        UI::showErrorBox(this, tr("Invalid folder name."));
        return;
    }

    AutoRefreshPauseGuard guard(m_panels[0], m_panels[1]);

    if (panel->isFileSystemFolder())
    {
        QString err;
        if (!Core::FileSystemService::instance().createDirectory(panel->currentFsPath(), name, &err))
        {
            UI::showErrorBox(this, err.isEmpty() ? tr("Error Creating Folder") : err);
            return;
        }
        panel->refresh(name.section(QLatin1Char('/'), 0, 0));
        return;
    }

    if (panel->isArchiveFolder() && panel->archiveSession())
    {
        auto session = panel->archiveSession();
        const QString parentDir = panel->currentArchiveInternalDir();
        const Core::OperationResult res = UI::ProgressDialog::runTask(
            this,
            tr("Create Folder"),
            false,
            [session, parentDir, name](const Core::ProgressCallback &pcb,
                                       const Core::PasswordCallback &pwcb,
                                       const Core::OverwriteCallback &,
                                       const Core::CancelToken &cancel) {
                return session->createDirectory(parentDir, name, pcb, pwcb, cancel);
            });
        if (!res.ok && !res.cancelled)
            UI::showErrorBox(this, res.errorMessage.isEmpty() ? tr("Error Creating Folder") : res.errorMessage);
        panel->refresh(name.section(QLatin1Char('/'), 0, 0));
    }
}

void MainWindow::onCreateFile()
{
    PanelWidget *panel = activePanel();
    if (panel->isReadOnly())
    {
        UI::showErrorBox(this, tr("Operation is not supported."));
        return;
    }

    QString name = tr("New File");
    if (!UI::ComboDialog::promptText(this, tr("Create File"), tr("File Name:"), name))
        return;
    name = name.trimmed();
    if (name.isEmpty() || name == QLatin1String(".") || name == QLatin1String(".."))
    {
        UI::showErrorBox(this, tr("Invalid file name."));
        return;
    }

    AutoRefreshPauseGuard guard(m_panels[0], m_panels[1]);

    if (panel->isFileSystemFolder())
    {
        QString err;
        if (!Core::FileSystemService::instance().createEmptyFile(panel->currentFsPath(), name, &err))
        {
            UI::showErrorBox(this, err.isEmpty() ? tr("Error Creating File") : err);
            return;
        }
        panel->refresh(name.section(QLatin1Char('/'), 0, 0));
        return;
    }

    if (panel->isArchiveFolder() && panel->archiveSession())
    {
        QTemporaryDir tmpDir;
        if (!tmpDir.isValid())
            return;
        const QString tempFilePath = QDir(tmpDir.path()).filePath(QFileInfo(name).fileName());
        QFile f(tempFilePath);
        if (!f.open(QIODevice::WriteOnly))
        {
            UI::showErrorBox(this, f.errorString());
            return;
        }
        f.close();

        auto session = panel->archiveSession();
        Core::CompressOptions co;
        co.archivePath = session->archivePath();
        co.formatName = session->info().formatName;
        co.baseDir = tmpDir.path();
        co.archiveSubDir = panel->currentArchiveInternalDir();

        const Core::OperationResult res = UI::ProgressDialog::runTask(
            this,
            tr("Create File"),
            false,
            [session, tempFilePath, co](const Core::ProgressCallback &pcb,
                                         const Core::PasswordCallback &pwcb,
                                         const Core::OverwriteCallback &,
                                         const Core::CancelToken &cancel) {
                return session->addFiles({tempFilePath}, co, pcb, pwcb, cancel);
            });
        if (!res.ok && !res.cancelled)
            UI::showErrorBox(this, res.errorMessage.isEmpty() ? tr("Error Creating File") : res.errorMessage);
        panel->refresh(name.section(QLatin1Char('/'), 0, 0));
    }
}

void MainWindow::onCreateLink()
{
    PanelWidget *panel = activePanel();
    if (!panel->isFileSystemFolder())
    {
        UI::showErrorBox(this, tr("Operation is not supported."));
        return;
    }
    const QList<int> rows = panel->operatedRows();
    if (rows.size() != 1)
    {
        UI::showErrorBox(this, tr("You must select one file."));
        return;
    }
    const PanelRow *pr = panel->model()->rowAt(rows.first());
    if (!pr)
        return;

    QString otherPath = panel->currentFsPath();
    if (m_numPanels > 1 && inactivePanel()->isFileSystemFolder())
        otherPath = inactivePanel()->currentFsPath();

    UI::LinkDialog dlg(this);
    dlg.setPaths(panel->currentFsPath(), pr->fullPath, otherPath);
    if (dlg.exec() == QDialog::Accepted)
        refreshBothPanels();
}

void MainWindow::onEditCut()
{
    PanelWidget *panel = activePanel();
    if (!panel->isFileSystemFolder())
        return;
    const QStringList paths = panel->operatedFsPaths();
    if (paths.isEmpty())
        return;

    QClipboard *cb = QApplication::clipboard();
    if (!cb)
        return;

    m_clipboardCut = true;
    m_clipboardCutPaths = paths;

    auto *mime = new QMimeData();
    QList<QUrl> urls;
    for (const QString &p : paths)
        urls.append(QUrl::fromLocalFile(p));
    mime->setUrls(urls);
    mime->setText(paths.join(QLatin1Char('\n')));
    cb->setMimeData(mime);
}

void MainWindow::onEditCopy()
{
    PanelWidget *panel = activePanel();
    m_clipboardCut = false;
    m_clipboardCutPaths.clear();

    if (panel->isFileSystemFolder())
    {
        QClipboard *cb = QApplication::clipboard();
        if (!cb)
            return;
        const QStringList paths = panel->operatedFsPaths();
        if (paths.isEmpty())
            return;
        auto *mime = new QMimeData();
        QList<QUrl> urls;
        for (const QString &p : paths)
            urls.append(QUrl::fromLocalFile(p));
        mime->setUrls(urls);
        mime->setText(paths.join(QLatin1Char('\n')));
        cb->setMimeData(mime);
    }
    else
    {
        panel->copySelectedNamesToClipboard();
    }
}

void MainWindow::onEditPaste()
{
    PanelWidget *panel = activePanel();
    if (panel->isReadOnly())
        return;

    const QClipboard *cb = QApplication::clipboard();
    const QMimeData *mime = cb ? cb->mimeData() : nullptr;
    if (!mime || !mime->hasUrls())
        return;

    QStringList srcPaths;
    for (const QUrl &u : mime->urls())
    {
        if (u.isLocalFile())
            srcPaths.append(u.toLocalFile());
    }
    if (srcPaths.isEmpty())
        return;

    const bool isCutMove = m_clipboardCut && (srcPaths == m_clipboardCutPaths);
    DropPayload payload;
    payload.targetPanelId = m_activePanel;
    payload.sourcePaths = srcPaths;
    executeDropCopyOrMove(payload, isCutMove, false);
    if (isCutMove)
    {
        m_clipboardCut = false;
        m_clipboardCutPaths.clear();
    }
}

void MainWindow::onFoldersHistory()
{
    UI::ListViewDialog dlg(this);
    dlg.setTitle(tr("Folders History"));
    dlg.setDeleteAllowed(true);
    dlg.setSelectFirst(true);
    dlg.setStrings(Core::SettingsService::instance().folderHistory());
    if (dlg.exec() != QDialog::Accepted)
        return;

    if (dlg.stringsWereChanged())
    {
        auto &settings = Core::SettingsService::instance();
        settings.clearFolderHistory();
        const QStringList updated = dlg.strings();
        for (int i = updated.size() - 1; i >= 0; --i)
            settings.addFolderHistory(updated.at(i));
    }

    const int idx = dlg.focusedItemIndex();
    const QStringList items = dlg.strings();
    if (idx >= 0 && idx < items.size())
        activePanel()->bindToPath(items.at(idx));
}

void MainWindow::onOpenBookmark(int index)
{
    const QString path = Core::SettingsService::instance().favorite(index);
    if (!path.isEmpty())
        activePanel()->bindToPath(path);
}

void MainWindow::onSetBookmark(int index)
{
    Core::SettingsService::instance().setFavorite(index, activePanel()->currentPath());
}

void MainWindow::onSetOtherSameFolder(int srcPanelIndex)
{
    if (m_numPanels <= 1)
        return;
    PanelWidget *src = panelAt(srcPanelIndex);
    PanelWidget *dst = panelAt(1 - srcPanelIndex);
    dst->bindToPath(src->currentPath());
}

void MainWindow::onSetOtherSubFolder(int srcPanelIndex)
{
    if (m_numPanels <= 1)
        return;
    PanelWidget *src = panelAt(srcPanelIndex);
    PanelWidget *dst = panelAt(1 - srcPanelIndex);
    const PanelRow *pr = src->focusedPanelRow();
    if (!pr || !pr->isDir)
        return;

    if (pr->isParentDotDot)
    {
        dst->bindToPath(src->currentPath());
        dst->openParentFolder();
        return;
    }

    if (src->isArchiveFolder())
    {
        QString target = src->currentPath();
        if (!target.endsWith(QLatin1Char('/')))
            target += QLatin1Char('/');
        target += pr->name;
        dst->bindToPath(target);
    }
    else
    {
        dst->bindToPath(pr->fullPath);
    }
}

void MainWindow::onContextMenuRequested(int panelIndex, const QPoint &globalPos)
{
    m_activePanel = panelIndex;
    QMenu menu(this);
    populateFileMenu(&menu, false);
    menu.exec(globalPos);
}

void MainWindow::onDropReceived(const DropPayload &payload)
{
    PanelWidget *targetPanel = panelAt(payload.targetPanelId);
    if (payload.fromInternal && payload.sourcePanelId == payload.targetPanelId &&
        payload.targetSubDir.isEmpty())
    {
        return; // Dropped onto same panel without targeting a subfolder
    }

    bool moveMode = (payload.suggestedAction == Qt::MoveAction);
    bool forceAddToArc = false;

    if (payload.isRightButtonDrag)
    {
        QMenu dragMenu(this);
        QAction *copyAct = nullptr;
        QAction *moveAct = nullptr;
        QAction *copyToArcAct = nullptr;
        QAction *addToArcAct = nullptr;

        if (targetPanel->isFileSystemFolder())
        {
            copyAct = dragMenu.addAction(tr("Copy"));
            if (!payload.fromInternal || payload.sourceMode == FolderMode::FileSystem)
                moveAct = dragMenu.addAction(tr("Move"));
            addToArcAct = dragMenu.addAction(tr("Add to archive..."));
        }
        else if (targetPanel->isArchiveFolder())
        {
            copyToArcAct = dragMenu.addAction(tr("Copy to archive"));
            addToArcAct = dragMenu.addAction(tr("Add to archive..."));
        }
        else
        {
            addToArcAct = dragMenu.addAction(tr("Add to archive..."));
        }
        dragMenu.addSeparator();
        QAction *cancelAct = dragMenu.addAction(tr("Cancel"));

        QAction *chosen = dragMenu.exec(payload.globalPos);
        if (!chosen || chosen == cancelAct)
            return;
        if (chosen == moveAct)
            moveMode = true;
        else if (chosen == copyAct || chosen == copyToArcAct)
            moveMode = false;
        else if (chosen == addToArcAct)
            forceAddToArc = true;
    }
    else if (targetPanel->isArchiveFolder())
    {
        if (targetPanel->canUpdateArchive())
        {
            const auto ans = QMessageBox::question(
                this,
                tr("Confirm File Copy"),
                tr("Copy to:\n%1\n\nAre you sure you want to copy files to archive?").arg(targetPanel->currentPath()),
                QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel);
            if (ans != QMessageBox::Yes)
                return;
        }
        else
        {
            forceAddToArc = true;
        }
    }

    executeDropCopyOrMove(payload, moveMode, forceAddToArc);
}

void MainWindow::executeDropCopyOrMove(const DropPayload &payload,
                                       bool moveMode,
                                       bool forceAddToArchive)
{
    PanelWidget *targetPanel = panelAt(payload.targetPanelId);

    if (forceAddToArchive)
    {
        if (payload.sourcePaths.isEmpty())
            return;
        QString baseDir = QFileInfo(payload.sourcePaths.first()).absolutePath();
        if (targetPanel->isFileSystemFolder() && !targetPanel->currentFsPath().isEmpty())
            baseDir = targetPanel->currentFsPath();

        Core::CompressOptions co;
        co.archivePath = QDir(baseDir).filePath(createDefaultArchiveName(payload.sourcePaths));
        co.formatName = QStringLiteral("7z");
        co.baseDir = QFileInfo(payload.sourcePaths.first()).absolutePath();

        UI::CompressDialog dlg(this);
        if (payload.sourcePaths.size() == 1 && !QFileInfo(payload.sourcePaths.first()).isDir())
            dlg.setSingleFileMode(true, QFileInfo(payload.sourcePaths.first()).fileName());
        dlg.setOptions(co);
        if (dlg.exec() != QDialog::Accepted)
            return;
        co = dlg.options();

        AutoRefreshPauseGuard guard(m_panels[0], m_panels[1]);
        const Core::OperationResult res = UI::ProgressDialog::runTask(
            this,
            tr("Compressing"),
            true,
            [&](const Core::ProgressCallback &pcb,
                const Core::PasswordCallback &pwcb,
                const Core::OverwriteCallback &,
                const Core::CancelToken &cancel) {
                return Core::ArchiveService::instance().compress(co, payload.sourcePaths, pcb, pwcb, cancel);
            });
        if (!res.ok && !res.cancelled && !res.errorMessage.isEmpty())
            UI::showErrorBox(this, res.errorMessage);
        refreshBothPanels();
        return;
    }

    AutoRefreshPauseGuard guard(m_panels[0], m_panels[1]);

    // Case 1: Source is open Archive from other panel
    if (payload.fromInternal && payload.sourceMode == FolderMode::Archive && payload.sourcePanelId >= 0)
    {
        PanelWidget *srcPanel = panelAt(payload.sourcePanelId);
        if (!srcPanel->archiveSession())
            return;
        auto srcSess = srcPanel->archiveSession();

        QList<int> rows;
        for (const QString &p : payload.sourcePaths)
        {
            const int r = srcPanel->model()->findRowByNameOrRelPath(p);
            if (r >= 0)
                rows.append(r);
        }
        if (rows.isEmpty())
            return;

        if (targetPanel->isFileSystemFolder())
        {
            const QString destDir = payload.targetSubDir.isEmpty()
                ? targetPanel->currentFsPath()
                : payload.targetSubDir;
            extractArchiveRowsToDir(srcPanel, rows, destDir, moveMode);
            refreshBothPanels();
            return;
        }
        if (targetPanel->isArchiveFolder() && targetPanel->canUpdateArchive())
        {
            QTemporaryDir tmpDir;
            if (!tmpDir.isValid())
                return;
            if (!extractArchiveRowsToDir(srcPanel, rows, tmpDir.path(), moveMode))
                return;
            QStringList extracted;
            const QDir td(tmpDir.path());
            for (const QFileInfo &fi : td.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System))
                extracted.append(fi.absoluteFilePath());
            if (!extracted.isEmpty())
            {
                auto dstSess = targetPanel->archiveSession();
                Core::CompressOptions co;
                co.archivePath = dstSess->archivePath();
                co.formatName = dstSess->info().formatName;
                co.baseDir = tmpDir.path();
                co.archiveSubDir = payload.targetSubDir.isEmpty()
                    ? targetPanel->currentArchiveInternalDir()
                    : Z7Qt::normalizeArchivePath(payload.targetSubDir);
                UI::ProgressDialog::runTask(
                    this, tr("Copying..."), true,
                    [dstSess, extracted, co](const Core::ProgressCallback &pcb,
                                             const Core::PasswordCallback &pwcb,
                                             const Core::OverwriteCallback &,
                                             const Core::CancelToken &cancel) {
                        return dstSess->addFiles(extracted, co, pcb, pwcb, cancel);
                    });
            }
            refreshBothPanels();
            return;
        }
        return;
    }

    // Case 2: Source is local FS paths (from other panel or external file manager)
    if (payload.sourcePaths.isEmpty())
        return;

    if (targetPanel->isFileSystemFolder())
    {
        const QString destDir = payload.targetSubDir.isEmpty()
            ? targetPanel->currentFsPath()
            : payload.targetSubDir;

        const Core::OperationResult res = UI::ProgressDialog::runTask(
            this,
            moveMode ? tr("Moving...") : tr("Copying..."),
            false,
            [&](const Core::ProgressCallback &pcb,
                const Core::PasswordCallback &,
                const Core::OverwriteCallback &owcb,
                const Core::CancelToken &cancel) {
                if (moveMode)
                    return Core::FileSystemService::instance().moveItems(
                        payload.sourcePaths, destDir, Core::OverwriteMode::Ask, pcb, owcb, cancel);
                return Core::FileSystemService::instance().copyItems(
                    payload.sourcePaths, destDir, Core::OverwriteMode::Ask, pcb, owcb, cancel);
            });
        if (!res.ok && !res.cancelled && !res.errorMessage.isEmpty())
            UI::showErrorBox(this, res.errorMessage);
        refreshBothPanels();
        return;
    }

    if (targetPanel->isArchiveFolder() && targetPanel->canUpdateArchive())
    {
        auto dstSess = targetPanel->archiveSession();
        Core::CompressOptions co;
        co.archivePath = dstSess->archivePath();
        co.formatName = dstSess->info().formatName;
        co.baseDir = QFileInfo(payload.sourcePaths.first()).absolutePath();
        co.archiveSubDir = payload.targetSubDir.isEmpty()
            ? targetPanel->currentArchiveInternalDir()
            : Z7Qt::normalizeArchivePath(payload.targetSubDir);
        co.deleteAfterCompression = moveMode;

        const Core::OperationResult res = UI::ProgressDialog::runTask(
            this,
            tr("Copying..."),
            true,
            [dstSess, payload, co](const Core::ProgressCallback &pcb,
                                   const Core::PasswordCallback &pwcb,
                                   const Core::OverwriteCallback &,
                                   const Core::CancelToken &cancel) {
                return dstSess->addFiles(payload.sourcePaths, co, pcb, pwcb, cancel);
            });
        if (!res.ok && !res.cancelled && !res.errorMessage.isEmpty())
            UI::showErrorBox(this, res.errorMessage);
        refreshBothPanels();
    }
}

void MainWindow::onOptions()
{
    UI::OptionsDialog dlg(this);
    connect(&dlg, &UI::OptionsDialog::settingsApplied, this, [this](bool) {
        const Core::FmViewSettings fm = Core::SettingsService::instance().fmSettings();
        m_panels[0]->applyFmSettings(fm);
        m_panels[1]->applyFmSettings(fm);
        refreshThemeVisuals();
        refreshBothPanels();
    });
    if (dlg.exec() == QDialog::Accepted)
    {
        const Core::FmViewSettings fm = Core::SettingsService::instance().fmSettings();
        m_panels[0]->applyFmSettings(fm);
        m_panels[1]->applyFmSettings(fm);
        refreshThemeVisuals();
        refreshBothPanels();
    }
}

void MainWindow::onBenchmark()
{
    UI::BenchmarkDialog dlg(this);
    dlg.setAutoStart(true);
    dlg.exec();
}

void MainWindow::onDeleteTempFiles()
{
    const QDir tmpDir(QDir::tempPath());
    const QFileInfoList entries = tmpDir.entryInfoList(
        {QStringLiteral("7z*"), QStringLiteral("7zqt_*")},
        QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System,
        QDir::Time);

    QStringList items;
    for (const QFileInfo &fi : entries)
        items.append(fi.absoluteFilePath());

    UI::ListViewDialog dlg(this);
    dlg.setTitle(tr("Delete Temporary Files"));
    dlg.setDeleteAllowed(true);
    dlg.setCloseOnly(true);
    dlg.setStrings(items);
    dlg.exec();

    if (dlg.stringsWereChanged())
    {
        const QSet<QString> kept(dlg.strings().cbegin(), dlg.strings().cend());
        QStringList toDelete;
        for (const QString &orig : items)
        {
            if (!kept.contains(orig))
                toDelete.append(orig);
        }
        if (!toDelete.isEmpty())
            Core::FileSystemService::instance().deleteItems(toDelete, false);
    }
}

void MainWindow::onHelpContents()
{
    UI::showHelpTopic(this, QStringLiteral("FM/index.htm"),
        tr("7-Zip File Manager (Qt6 Linux Port)\n\n"
           "Key Shortcuts:\n"
           "  Tab          : Switch active panel\n"
           "  F2           : Rename item\n"
           "  F3 / F4      : View / Edit file (F3 on folder computes size)\n"
           "  F5 / F6      : Copy / Move between panels\n"
           "  F7 / Ctrl+N  : Create folder / Create file\n"
           "  F9           : Toggle 1-Panel / 2-Panel view\n"
           "  Alt+Enter    : Properties\n"
           "  Del / Shift+Del : Move to Trash / Permanent Delete\n"
           "  Ctrl+PgDn    : Open Inside archive\n"
           "  Backspace    : Up one level\n"
           "  \\ or /       : Open Root / Computer mounts\n"
           "  Num+ / Num- / Num* : Select / Deselect / Invert selection\n"
           "  Alt+0..9 / Alt+Shift+0..9 : Open / Set Bookmark"));
}

void MainWindow::onAbout()
{
    UI::AboutDialog dlg(this);
    dlg.exec();
}

} // namespace FM
} // namespace SevenZip
