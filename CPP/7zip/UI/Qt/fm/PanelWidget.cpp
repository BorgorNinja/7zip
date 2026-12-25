// SPDX-License-Identifier: LGPL-2.1-or-later
// Copyright (C) 1999-2026 Igor Pavlov and Qt6 Linux Port contributors
// Modified 2026-12-24 / 2026-12-25: Qt6 GUI modernization, theming, and UI fixes.

#include "PanelWidget.h"

#include "FileSystemService.h"
#include "PropID.h"
#include "PropertyNames.h"
#include "QtStringUtils.h"
#include "SettingsService.h"

#include "dialogs/AppTheme.h"
#include "dialogs/ComboDialog.h"
#include "dialogs/DialogUtils.h"
#include "dialogs/ModernIcons.h"
#include "dialogs/PasswordDialog.h"
#include "dialogs/ProgressDialog.h"

#include <QApplication>
#include <QClipboard>
#include <QDataStream>
#include <QDir>
#include <QDirIterator>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QStackedWidget>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

namespace SevenZip {
namespace FM {

namespace {

bool isAlwaysExternalExtension(const QString &name)
{
    static const QSet<QString> kExt = {
        QStringLiteral("txt"), QStringLiteral("log"), QStringLiteral("md"),
        QStringLiteral("c"), QStringLiteral("cc"), QStringLiteral("cpp"),
        QStringLiteral("cxx"), QStringLiteral("h"), QStringLiteral("hpp"),
        QStringLiteral("py"), QStringLiteral("js"), QStringLiteral("ts"),
        QStringLiteral("json"), QStringLiteral("xml"), QStringLiteral("yaml"),
        QStringLiteral("yml"), QStringLiteral("html"), QStringLiteral("htm"),
        QStringLiteral("css"), QStringLiteral("sh"), QStringLiteral("pdf"),
        QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"),
        QStringLiteral("gif"), QStringLiteral("bmp"), QStringLiteral("svg"),
        QStringLiteral("webp"), QStringLiteral("mp3"), QStringLiteral("wav"),
        QStringLiteral("ogg"), QStringLiteral("mp4"), QStringLiteral("mkv"),
        QStringLiteral("webm"), QStringLiteral("avi"), QStringLiteral("odt"),
        QStringLiteral("ods"), QStringLiteral("odp")
    };
    const int dot = name.lastIndexOf(QLatin1Char('.'));
    if (dot < 0)
        return false;
    return kExt.contains(name.mid(dot + 1).toLower());
}

bool s_internalDragRightButton = false;

QString normalizeDirDisplay(const QString &dir)
{
    QString clean = QDir::cleanPath(dir);
    if (clean.isEmpty())
        return QStringLiteral("/");
    if (!clean.endsWith(QLatin1Char('/')))
        clean += QLatin1Char('/');
    return clean;
}

template <typename ViewT>
bool handleCommonDragEnterOrMove(ViewT *view, QDragMoveEvent *event)
{
    if (event->mimeData()->hasFormat(QString::fromLatin1(PanelModel::kMimeTypeInternalDrag)) ||
        event->mimeData()->hasUrls())
    {
        event->acceptProposedAction();
        return true;
    }
    Q_UNUSED(view);
    return false;
}

} // namespace

// ---------------- PathComboBox ----------------

PathComboBox::PathComboBox(QWidget *parent)
    : QComboBox(parent)
{
    setEditable(true);
    setInsertPolicy(QComboBox::NoInsert);
    setMinimumWidth(120);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void PathComboBox::showPopup()
{
    emit popupRequested();
    QComboBox::showPopup();
}

void PathComboBox::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
    {
        event->accept();
        emit pathEntered(currentText());
        return;
    }
    if (event->key() == Qt::Key_Escape)
    {
        event->accept();
        emit editCancelled();
        return;
    }
    QComboBox::keyPressEvent(event);
}

void PathComboBox::focusInEvent(QFocusEvent *event)
{
    QComboBox::focusInEvent(event);
}

// ---------------- PanelTreeView ----------------

PanelTreeView::PanelTreeView(QWidget *parent)
    : QTreeView(parent)
{
    setRootIsDecorated(false);
    setItemsExpandable(false);
    setUniformRowHeights(true);
    setAllColumnsShowFocus(true);
    setSortingEnabled(false);
    setDragEnabled(true);
    setAcceptDrops(true);
    setDropIndicatorShown(true);
    setDragDropMode(QAbstractItemView::DragDrop);
    setDefaultDropAction(Qt::CopyAction);
    setEditTriggers(QAbstractItemView::EditKeyPressed);
    setContextMenuPolicy(Qt::CustomContextMenu);
    header()->setSortIndicatorShown(true);
    header()->setSectionsClickable(true);
    header()->setSectionsMovable(true);
    header()->setContextMenuPolicy(Qt::CustomContextMenu);
    header()->setStretchLastSection(false);
    setIndentation(0);
}

bool PanelTreeView::event(QEvent *e)
{
    if (e->type() == QEvent::KeyPress)
    {
        auto *ke = static_cast<QKeyEvent *>(e);
        if (ke->key() == Qt::Key_Tab || ke->key() == Qt::Key_Backtab)
        {
            emit keyActionTriggered(ke);
            if (ke->isAccepted())
                return true;
        }
    }
    return QTreeView::event(e);
}

void PanelTreeView::keyPressEvent(QKeyEvent *event)
{
    if (state() == QAbstractItemView::EditingState)
    {
        QTreeView::keyPressEvent(event);
        return;
    }
    emit keyActionTriggered(event);
    if (event->isAccepted())
        return;
    QTreeView::keyPressEvent(event);
}

void PanelTreeView::mousePressEvent(QMouseEvent *event)
{
    m_lastDragButtons = event->buttons();
    const QModelIndex idx = indexAt(event->pos());
    QTreeView::mousePressEvent(event);
    emit mouseClickedWithModifiers(idx, event->modifiers(), event->button());
}

void PanelTreeView::focusInEvent(QFocusEvent *event)
{
    QTreeView::focusInEvent(event);
    emit focusedIn();
}

void PanelTreeView::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasFormat(QString::fromLatin1(PanelModel::kMimeTypeInternalDrag)) ||
        event->mimeData()->hasUrls())
    {
        event->acceptProposedAction();
        return;
    }
    QTreeView::dragEnterEvent(event);
}

void PanelTreeView::dragMoveEvent(QDragMoveEvent *event)
{
    if (handleCommonDragEnterOrMove(this, event))
        return;
    QTreeView::dragMoveEvent(event);
}

void PanelTreeView::dropEvent(QDropEvent *event)
{
    const QModelIndex targetIdx = indexAt(event->position().toPoint());
    const QPoint gp = viewport()->mapToGlobal(event->position().toPoint());
    emit filesDropped(event->mimeData(), targetIdx, event->proposedAction(), event->buttons(), gp);
    event->acceptProposedAction();
}

void PanelTreeView::startDrag(Qt::DropActions supportedActions)
{
    s_internalDragRightButton = m_lastDragButtons.testFlag(Qt::RightButton);
    QTreeView::startDrag(supportedActions);
    s_internalDragRightButton = false;
}

// ---------------- PanelListView ----------------

PanelListView::PanelListView(QWidget *parent)
    : QListView(parent)
{
    setUniformItemSizes(true);
    setWrapping(true);
    setResizeMode(QListView::Adjust);
    setDragEnabled(true);
    setAcceptDrops(true);
    setDropIndicatorShown(true);
    setDragDropMode(QAbstractItemView::DragDrop);
    setDefaultDropAction(Qt::CopyAction);
    setEditTriggers(QAbstractItemView::EditKeyPressed);
    setContextMenuPolicy(Qt::CustomContextMenu);
}

bool PanelListView::event(QEvent *e)
{
    if (e->type() == QEvent::KeyPress)
    {
        auto *ke = static_cast<QKeyEvent *>(e);
        if (ke->key() == Qt::Key_Tab || ke->key() == Qt::Key_Backtab)
        {
            emit keyActionTriggered(ke);
            if (ke->isAccepted())
                return true;
        }
    }
    return QListView::event(e);
}

void PanelListView::keyPressEvent(QKeyEvent *event)
{
    if (state() == QAbstractItemView::EditingState)
    {
        QListView::keyPressEvent(event);
        return;
    }
    emit keyActionTriggered(event);
    if (event->isAccepted())
        return;
    QListView::keyPressEvent(event);
}

void PanelListView::mousePressEvent(QMouseEvent *event)
{
    m_lastDragButtons = event->buttons();
    const QModelIndex idx = indexAt(event->pos());
    QListView::mousePressEvent(event);
    emit mouseClickedWithModifiers(idx, event->modifiers(), event->button());
}

void PanelListView::focusInEvent(QFocusEvent *event)
{
    QListView::focusInEvent(event);
    emit focusedIn();
}

void PanelListView::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasFormat(QString::fromLatin1(PanelModel::kMimeTypeInternalDrag)) ||
        event->mimeData()->hasUrls())
    {
        event->acceptProposedAction();
        return;
    }
    QListView::dragEnterEvent(event);
}

void PanelListView::dragMoveEvent(QDragMoveEvent *event)
{
    if (handleCommonDragEnterOrMove(this, event))
        return;
    QListView::dragMoveEvent(event);
}

void PanelListView::dropEvent(QDropEvent *event)
{
    const QModelIndex targetIdx = indexAt(event->position().toPoint());
    const QPoint gp = viewport()->mapToGlobal(event->position().toPoint());
    emit filesDropped(event->mimeData(), targetIdx, event->proposedAction(), event->buttons(), gp);
    event->acceptProposedAction();
}

void PanelListView::startDrag(Qt::DropActions supportedActions)
{
    s_internalDragRightButton = m_lastDragButtons.testFlag(Qt::RightButton);
    QListView::startDrag(supportedActions);
    s_internalDragRightButton = false;
}

// ---------------- PanelWidget ----------------

PanelWidget::PanelWidget(int panelIndex, QWidget *parent)
    : QWidget(parent)
    , m_panelIndex(panelIndex)
    , m_model(new PanelModel(this))
    , m_fsWatcher(new QFileSystemWatcher(this))
    , m_fsRefreshTimer(new QTimer(this))
{
    m_model->setSourcePanelId(panelIndex);

    m_fsRefreshTimer->setSingleShot(true);
    m_fsRefreshTimer->setInterval(350);
    connect(m_fsRefreshTimer, &QTimer::timeout, this, &PanelWidget::onAutoRefreshTimeout);
    connect(m_fsWatcher, &QFileSystemWatcher::directoryChanged, this, &PanelWidget::onFsDirectoryChanged);

    const bool dark = UI::AppTheme::isDarkActive();

    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    m_cardFrame = new QFrame(this);
    m_cardFrame->setObjectName(QStringLiteral("panelCard"));
    m_cardFrame->setProperty("activePanel", false);
    auto *cardLayout = new QVBoxLayout(m_cardFrame);
    cardLayout->setContentsMargins(0, 0, 0, 0);
    cardLayout->setSpacing(0);

    // Modern header bar with Up, Home, path combobox, and mode badge pill
    m_headerBar = new QFrame(m_cardFrame);
    m_headerBar->setObjectName(QStringLiteral("panelHeaderBar"));
    m_headerBar->setProperty("activePanel", false);
    auto *headerLayout = new QHBoxLayout(m_headerBar);
    headerLayout->setContentsMargins(8, 6, 8, 6);
    headerLayout->setSpacing(5);

    m_upButton = new QToolButton(m_headerBar);
    m_upButton->setIcon(UI::ModernIcons::navIcon(UI::NavActionIcon::Up, dark));
    m_upButton->setIconSize(QSize(16, 16));
    m_upButton->setToolTip(tr("Up One Level (Backspace)"));
    UI::AppTheme::markMiniNavButton(m_upButton);
    headerLayout->addWidget(m_upButton);

    m_homeButton = new QToolButton(m_headerBar);
    m_homeButton->setIcon(UI::ModernIcons::navIcon(UI::NavActionIcon::Home, dark));
    m_homeButton->setIconSize(QSize(16, 16));
    m_homeButton->setToolTip(tr("Open Home Folder"));
    UI::AppTheme::markMiniNavButton(m_homeButton);
    headerLayout->addWidget(m_homeButton);

    m_pathCombo = new PathComboBox(m_headerBar);
    m_pathCombo->setMinimumHeight(26);
    headerLayout->addWidget(m_pathCombo, 1);

    m_modeBadge = new QLabel(tr("Local"), m_headerBar);
    m_modeBadge->setObjectName(QStringLiteral("panelModeBadge"));
    m_modeBadge->setProperty("modeType", QStringLiteral("fs"));
    m_modeBadge->setAlignment(Qt::AlignCenter);
    headerLayout->addWidget(m_modeBadge);

    cardLayout->addWidget(m_headerBar);

    // Views stack
    m_viewStack = new QStackedWidget(m_cardFrame);
    m_treeView = new PanelTreeView(m_viewStack);
    m_treeView->setObjectName(QStringLiteral("panelTree"));
    m_treeView->setAlternatingRowColors(true);
    m_treeView->setIconSize(QSize(18, 18));

    m_listView = new PanelListView(m_viewStack);
    m_listView->setObjectName(QStringLiteral("panelList"));
    m_listView->setIconSize(QSize(18, 18));

    m_treeView->setModel(m_model);
    m_listView->setModel(m_model);
    m_listView->setSelectionModel(m_treeView->selectionModel());
    syncTreeSortIndicator();

    m_viewStack->addWidget(m_treeView); // index 0 = Details
    m_viewStack->addWidget(m_listView); // index 1 = Large/Small/List
    cardLayout->addWidget(m_viewStack, 1);

    // Sleek flat 4-part footer bar
    m_footerBar = new QFrame(m_cardFrame);
    m_footerBar->setObjectName(QStringLiteral("panelFooterBar"));
    auto *statusLayout = new QHBoxLayout(m_footerBar);
    statusLayout->setContentsMargins(8, 4, 8, 4);
    statusLayout->setSpacing(6);

    auto makeSeg = [this](int minW, Qt::Alignment align) {
        auto *lbl = new QLabel(m_footerBar);
        lbl->setObjectName(QStringLiteral("panelFooterSeg"));
        lbl->setMinimumWidth(minW);
        lbl->setAlignment(align);
        return lbl;
    };
    auto makeSep = [this]() {
        auto *sep = new QFrame(m_footerBar);
        sep->setObjectName(QStringLiteral("panelFooterSep"));
        sep->setFrameShape(QFrame::VLine);
        sep->setFixedHeight(12);
        return sep;
    };

    m_statusCountLabel = makeSeg(105, Qt::AlignLeft | Qt::AlignVCenter);
    m_statusSelSizeLabel = makeSeg(56, Qt::AlignRight | Qt::AlignVCenter);
    m_statusItemSizeLabel = makeSeg(56, Qt::AlignRight | Qt::AlignVCenter);
    m_statusItemDateLabel = makeSeg(90, Qt::AlignLeft | Qt::AlignVCenter);

    statusLayout->addWidget(m_statusCountLabel, 2);
    statusLayout->addWidget(makeSep());
    statusLayout->addWidget(m_statusSelSizeLabel, 1);
    statusLayout->addWidget(makeSep());
    statusLayout->addWidget(m_statusItemSizeLabel, 1);
    statusLayout->addWidget(makeSep());
    statusLayout->addWidget(m_statusItemDateLabel, 2);
    cardLayout->addWidget(m_footerBar);

    rootLayout->addWidget(m_cardFrame);

    // Connections
    connect(m_upButton, &QToolButton::clicked, this, &PanelWidget::onUpClicked);
    connect(m_homeButton, &QToolButton::clicked, this, [this]() {
        bindToPath(QDir::homePath());
        focusItemView();
    });
    connect(m_pathCombo, &PathComboBox::popupRequested, this, &PanelWidget::onPathDropdownRequested);
    connect(m_pathCombo, &PathComboBox::pathEntered, this, &PanelWidget::onPathEntered);
    connect(m_pathCombo, &PathComboBox::editCancelled, this, [this]() {
        updateHeaderBar();
        focusItemView();
    });
    connect(m_pathCombo, qOverload<int>(&QComboBox::activated),
            this, &PanelWidget::onPathComboActivated);

    connect(m_model, &PanelModel::renameRequested, this, &PanelWidget::onRenameRequested);
    connect(m_model, &QAbstractItemModel::modelReset, this, [this]() {
        applyColumnWidthsToTree();
        syncTreeSortIndicator();
        updateStatusBar();
    });
    connect(m_model, &QAbstractItemModel::layoutChanged, this, [this]() {
        syncTreeSortIndicator();
        updateStatusBar();
    });

    connect(m_treeView->header(), &QHeaderView::sortIndicatorChanged,
            this, [this](int logicalIndex, Qt::SortOrder order) {
        m_model->sort(logicalIndex, order);
    });
    connect(m_treeView->header(), &QHeaderView::sectionResized, this, [this](int logicalIdx, int, int newSize) {
        const int visualIdx = m_treeView->header()->visualIndex(logicalIdx);
        m_model->updateColumnLayoutFromView(logicalIdx, newSize, visualIdx);
    });
    connect(m_treeView->header(), &QHeaderView::sectionMoved, this, [this](int logicalIdx, int, int newVisual) {
        m_model->updateColumnLayoutFromView(logicalIdx, m_treeView->header()->sectionSize(logicalIdx), newVisual);
    });
    connect(m_treeView->header(), &QWidget::customContextMenuRequested,
            this, &PanelWidget::onHeaderContextMenu);

    connect(m_treeView->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &PanelWidget::onViewSelectionChanged);
    connect(m_treeView->selectionModel(), &QItemSelectionModel::currentChanged,
            this, &PanelWidget::onViewSelectionChanged);

    auto hookViewSignals = [this](auto *view) {
        connect(view, &QAbstractItemView::doubleClicked, this, &PanelWidget::onItemActivated);
        connect(view, &QAbstractItemView::clicked, this, &PanelWidget::onItemClicked);
        connect(view, &QWidget::customContextMenuRequested, this, &PanelWidget::onViewContextMenu);
        connect(view, &std::remove_pointer_t<decltype(view)>::keyActionTriggered,
                this, &PanelWidget::onViewKeyAction);
        connect(view, &std::remove_pointer_t<decltype(view)>::mouseClickedWithModifiers,
                this, &PanelWidget::onViewMousePressed);
        connect(view, &std::remove_pointer_t<decltype(view)>::filesDropped,
                this, &PanelWidget::onViewDrop);
        connect(view, &std::remove_pointer_t<decltype(view)>::focusedIn, this, [this]() {
            emit panelFocused(m_panelIndex);
        });
    };
    hookViewSignals(m_treeView);
    hookViewSignals(m_listView);

    // Load initial preferences
    auto &settings = Core::SettingsService::instance();
    m_flatModeForArc = settings.panelFlatView(m_panelIndex);
    applyFmSettings(settings.fmSettings());
    setListViewMode(settings.panelListMode(m_panelIndex));
}

PanelWidget::~PanelWidget()
{
    saveViewState();
}

bool PanelWidget::isReadOnly() const
{
    if (m_mode == FolderMode::Root)
        return true;
    if (m_mode == FolderMode::Archive)
        return !m_archiveSession || !m_archiveSession->canUpdate();
    return false;
}

bool PanelWidget::canUpdateArchive() const
{
    return m_mode == FolderMode::Archive && m_archiveSession && m_archiveSession->canUpdate();
}

QString PanelWidget::currentPath() const
{
    if (m_mode == FolderMode::Root)
        return QStringLiteral("Computer/");
    if (m_mode == FolderMode::FileSystem)
        return m_fsPath;
    if (m_mode == FolderMode::Archive && m_archiveSession)
    {
        QStringList parts = m_archiveSession->nestedChain();
        QString base;
        for (int i = 0; i < parts.size(); ++i)
        {
            if (i == 0)
            {
                base = parts.at(i);
            }
            else
            {
                if (!base.endsWith(QLatin1Char('/')))
                    base += QLatin1Char('/');
                if (i - 1 < m_nestedParentDirs.size() && !m_nestedParentDirs.at(i - 1).isEmpty())
                    base += m_nestedParentDirs.at(i - 1) + QLatin1Char('/');
                base += parts.at(i);
            }
        }
        if (!base.endsWith(QLatin1Char('/')))
            base += QLatin1Char('/');
        if (!m_archiveInternalDir.isEmpty())
        {
            base += m_archiveInternalDir;
            if (!base.endsWith(QLatin1Char('/')))
                base += QLatin1Char('/');
        }
        return base;
    }
    return {};
}

QString PanelWidget::currentFsPath() const
{
    if (m_mode == FolderMode::FileSystem)
        return m_fsPath;
    return {};
}

QAbstractItemView *PanelWidget::activeView() const
{
    if (m_listViewMode == 3)
        return m_treeView;
    return m_listView;
}

void PanelWidget::invalidateTheme()
{
    const bool dark = UI::AppTheme::isDarkActive();
    if (m_upButton)
        m_upButton->setIcon(UI::ModernIcons::navIcon(UI::NavActionIcon::Up, dark));
    if (m_homeButton)
        m_homeButton->setIcon(UI::ModernIcons::navIcon(UI::NavActionIcon::Home, dark));
    if (m_model)
        m_model->invalidateIcons();

    UI::AppTheme::repolish(m_cardFrame);
    UI::AppTheme::repolish(m_headerBar);
    UI::AppTheme::repolish(m_modeBadge);
    UI::AppTheme::repolish(m_footerBar);
    UI::AppTheme::repolish(m_treeView);
    UI::AppTheme::repolish(m_listView);
}

void PanelWidget::setPanelActiveVisual(bool active)
{
    m_isActivePanel = active;
    if (m_cardFrame)
    {
        m_cardFrame->setProperty("activePanel", active);
        UI::AppTheme::repolish(m_cardFrame);
    }
    if (m_headerBar)
    {
        m_headerBar->setProperty("activePanel", active);
        UI::AppTheme::repolish(m_headerBar);
    }
}

void PanelWidget::applyFmSettings(const Core::FmViewSettings &settings)
{
    m_showDots = settings.showDots;
    m_fullRowSelect = settings.fullRowSelect;
    m_showGrid = settings.showGrid;
    m_singleClick = settings.singleClick;
    m_altSelectMode = settings.alternativeSelection;
    m_showHidden = settings.showHidden;

    m_model->setShowRealFileIcons(settings.showRealFileIcons);
    m_model->setAlternativeSelection(m_altSelectMode);

    m_treeView->setSelectionBehavior(
        m_fullRowSelect ? QAbstractItemView::SelectRows : QAbstractItemView::SelectItems);
    m_treeView->setProperty("showGrid", m_showGrid);
    UI::AppTheme::repolish(m_treeView);

    const QAbstractItemView::SelectionMode selMode =
        m_altSelectMode ? QAbstractItemView::SingleSelection : QAbstractItemView::ExtendedSelection;
    m_treeView->setSelectionMode(selMode);
    m_listView->setSelectionMode(selMode);
}

void PanelWidget::setListViewMode(int mode)
{
    m_listViewMode = qBound(0, mode, 3);
    if (m_listViewMode == 3)
    {
        m_viewStack->setCurrentWidget(m_treeView);
    }
    else
    {
        if (m_listViewMode == 0)
        {
            m_listView->setViewMode(QListView::IconMode);
            m_listView->setFlow(QListView::LeftToRight);
            m_listView->setIconSize(QSize(48, 48));
            m_listView->setGridSize(QSize(114, 96));
            m_listView->setWordWrap(true);
        }
        else if (m_listViewMode == 1)
        {
            m_listView->setViewMode(QListView::IconMode);
            m_listView->setFlow(QListView::LeftToRight);
            m_listView->setIconSize(QSize(18, 18));
            m_listView->setGridSize(QSize(168, 30));
            m_listView->setWordWrap(false);
        }
        else
        {
            m_listView->setViewMode(QListView::ListMode);
            m_listView->setFlow(QListView::TopToBottom);
            m_listView->setIconSize(QSize(18, 18));
            m_listView->setGridSize(QSize());
            m_listView->setWordWrap(false);
        }
        m_viewStack->setCurrentWidget(m_listView);
    }
    updateStatusBar();
}

void PanelWidget::setFlatMode(bool flat)
{
    m_flatMode = flat;
    if (m_mode == FolderMode::Archive)
        m_flatModeForArc = flat;
    else if (m_mode == FolderMode::FileSystem)
        m_flatModeForDisk = flat;
    refresh();
}

void PanelWidget::setTimestampPrecision(Z7Qt::TimestampPrecision precision)
{
    m_model->setTimestampPrecision(precision);
    updateStatusBar();
}

void PanelWidget::setShowUtc(bool showUtc)
{
    m_model->setShowUtc(showUtc);
    updateStatusBar();
}

void PanelWidget::setAutoRefresh(bool enabled)
{
    m_autoRefresh = enabled;
    updateFsWatcher();
}

void PanelWidget::setAutoRefreshPaused(bool paused)
{
    m_autoRefreshPaused = paused;
}

void PanelWidget::saveViewState() const
{
    m_model->saveColumnState();
    auto &settings = Core::SettingsService::instance();
    settings.setPanelListMode(m_panelIndex, m_listViewMode);
    settings.setPanelFlatView(m_panelIndex, m_flatModeForArc);
    if (m_mode == FolderMode::Archive && m_archiveSession)
        settings.setPanelPath(m_panelIndex, m_archiveSession->archivePath());
    else if (m_mode == FolderMode::FileSystem)
        settings.setPanelPath(m_panelIndex, m_fsPath);
    else
        settings.setPanelPath(m_panelIndex, QStringLiteral("Computer/"));
}

QString PanelWidget::resolveArchivePathAndSubDir(const QString &inputPath,
                                                 QString &outArcPath,
                                                 QString &outSubPath) const
{
    QString clean = QDir::cleanPath(inputPath);
    QFileInfo directFi(clean);
    if (directFi.exists())
    {
        if (directFi.isDir())
            return {};
        outArcPath = directFi.absoluteFilePath();
        outSubPath.clear();
        return outArcPath;
    }

    // Walk up segments to find if a prefix is an existing archive file
    QString probe = clean;
    while (probe.size() > 1)
    {
        const int slash = probe.lastIndexOf(QLatin1Char('/'));
        if (slash <= 0)
            break;
        probe = probe.left(slash);
        QFileInfo fi(probe);
        if (fi.exists())
        {
            if (fi.isFile())
            {
                outArcPath = fi.absoluteFilePath();
                outSubPath = clean.mid(probe.size() + 1);
                return outArcPath;
            }
            return {};
        }
    }
    return {};
}

bool PanelWidget::bindToPath(const QString &path,
                             const QString &formatOverride,
                             QString *errorMessageOut)
{
    QString trimmed = path.trimmed();
    if (trimmed.startsWith(QLatin1Char('"')) && trimmed.endsWith(QLatin1Char('"')) && trimmed.size() >= 2)
        trimmed = trimmed.mid(1, trimmed.size() - 2);

    if (trimmed.isEmpty() ||
        trimmed == QLatin1String(kRootSentinel) ||
        trimmed.compare(QStringLiteral("Computer"), Qt::CaseInsensitive) == 0 ||
        trimmed.compare(QStringLiteral("Computer/"), Qt::CaseInsensitive) == 0)
    {
        openRootFolder();
        return true;
    }

    // Check if navigating within already-open root archive
    if (m_mode == FolderMode::Archive && m_archiveSession && m_archiveSession->isOpen())
    {
        const QString rootArc = m_archiveSession->archivePath();
        if (trimmed == rootArc || trimmed.startsWith(rootArc + QLatin1Char('/')))
        {
            QString rel = trimmed.mid(rootArc.size());
            while (rel.startsWith(QLatin1Char('/')))
                rel.remove(0, 1);
            while (rel.endsWith(QLatin1Char('/')))
                rel.chop(1);

            while (m_archiveSession->nestedDepth() > 1)
            {
                m_archiveSession->closeNested();
                if (!m_nestedParentDirs.isEmpty())
                    m_nestedParentDirs.removeLast();
                if (!m_nestedEntryNames.isEmpty())
                    m_nestedEntryNames.removeLast();
            }

            if (rel.isEmpty())
            {
                m_archiveInternalDir.clear();
                loadCurrentArchiveDir();
                return true;
            }

            // Walk components in case there is a nested archive along the path
            const QStringList parts = rel.split(QLatin1Char('/'), Qt::SkipEmptyParts);
            QString curDir;
            for (int i = 0; i < parts.size(); ++i)
            {
                const QString candidate = curDir.isEmpty() ? parts.at(i) : (curDir + QLatin1Char('/') + parts.at(i));
                bool matchedFile = false;
                const auto allItems = m_archiveSession->listAllItems();
                for (const Core::ArchiveItem &it : allItems)
                {
                    if (!it.isDir && it.path == candidate)
                    {
                        QString err;
                        auto pwCb = [this](Core::PasswordRequest &req) -> bool {
                            return UI::PasswordDialog::getPassword(this, req.password);
                        };
                        if (m_archiveSession->openNested(it.index, pwCb, &err))
                        {
                            m_nestedParentDirs.append(curDir);
                            m_nestedEntryNames.append(it.name);
                            curDir.clear();
                            matchedFile = true;
                        }
                        break;
                    }
                }
                if (!matchedFile)
                    curDir = candidate;
            }
            m_archiveInternalDir = curDir;
            loadCurrentArchiveDir();
            return true;
        }
    }

    const QFileInfo directFi(trimmed);
    if (directFi.exists() && directFi.isDir())
    {
        m_archiveSession.reset();
        m_archiveInternalDir.clear();
        m_nestedParentDirs.clear();
        m_nestedEntryNames.clear();
        m_mode = FolderMode::FileSystem;
        m_fsPath = normalizeDirDisplay(directFi.absoluteFilePath());
        m_flatMode = m_flatModeForDisk;
        loadCurrentFsDir();
        return true;
    }

    QString arcPath;
    QString subPath;
    if (!resolveArchivePathAndSubDir(trimmed, arcPath, subPath).isEmpty())
    {
        openArchiveFromFileSystem(arcPath, subPath, formatOverride, errorMessageOut);
        return m_mode == FolderMode::Archive;
    }

    // Fallback: walk up to nearest existing parent directory
    QString probe = QDir::cleanPath(trimmed);
    while (!probe.isEmpty() && probe != QStringLiteral("/"))
    {
        if (QFileInfo::exists(probe) && QFileInfo(probe).isDir())
            break;
        const int slash = probe.lastIndexOf(QLatin1Char('/'));
        if (slash <= 0)
        {
            probe = QStringLiteral("/");
            break;
        }
        probe = probe.left(slash);
    }
    if (!QFileInfo::exists(probe))
        probe = QDir::homePath();

    m_archiveSession.reset();
    m_archiveInternalDir.clear();
    m_nestedParentDirs.clear();
    m_nestedEntryNames.clear();
    m_mode = FolderMode::FileSystem;
    m_fsPath = normalizeDirDisplay(probe);
    m_flatMode = m_flatModeForDisk;
    loadCurrentFsDir();
    return false;
}

void PanelWidget::openRootFolder()
{
    m_archiveSession.reset();
    m_archiveInternalDir.clear();
    m_nestedParentDirs.clear();
    m_nestedEntryNames.clear();
    m_mode = FolderMode::Root;
    m_flatMode = false;
    updateFsWatcher();

    const QList<Core::DriveEntry> drives = Core::FileSystemService::instance().listRootLocations();
    m_model->loadRoot(drives);
    setFocusToRow(0, false);
    updateHeaderBar();
    updateStatusBar();
    emit pathChanged(m_panelIndex, currentPath());
}

void PanelWidget::openParentFolder()
{
    if (m_mode == FolderMode::Root)
        return;

    if (m_mode == FolderMode::Archive && m_archiveSession)
    {
        if (!m_archiveInternalDir.isEmpty())
        {
            const int slash = m_archiveInternalDir.lastIndexOf(QLatin1Char('/'));
            const QString exitedName = (slash >= 0) ? m_archiveInternalDir.mid(slash + 1) : m_archiveInternalDir;
            m_archiveInternalDir = (slash >= 0) ? m_archiveInternalDir.left(slash) : QString();
            loadCurrentArchiveDir(exitedName);
            return;
        }

        if (m_archiveSession->nestedDepth() > 1)
        {
            const QString exitedArc = m_nestedEntryNames.isEmpty() ? QString() : m_nestedEntryNames.takeLast();
            const QString parentDir = m_nestedParentDirs.isEmpty() ? QString() : m_nestedParentDirs.takeLast();
            m_archiveSession->closeNested();
            m_archiveInternalDir = parentDir;
            loadCurrentArchiveDir(exitedArc);
            return;
        }

        const QString arcFileName = QFileInfo(m_archiveSession->archivePath()).fileName();
        const QString parentFsDir = QFileInfo(m_archiveSession->archivePath()).absolutePath();
        m_archiveSession.reset();
        m_archiveInternalDir.clear();
        m_nestedParentDirs.clear();
        m_nestedEntryNames.clear();
        m_mode = FolderMode::FileSystem;
        m_fsPath = normalizeDirDisplay(parentFsDir);
        m_flatMode = m_flatModeForDisk;
        loadCurrentFsDir(arcFileName);
        return;
    }

    // FileSystem mode
    const QString clean = QDir::cleanPath(m_fsPath);
    if (clean == QStringLiteral("/"))
    {
        openRootFolder();
        return;
    }
    const QFileInfo fi(clean);
    const QString exitedDir = fi.fileName();
    m_fsPath = normalizeDirDisplay(fi.absolutePath());
    loadCurrentFsDir(exitedDir);
}

void PanelWidget::openArchiveFromFileSystem(const QString &archivePath,
                                            const QString &internalDir,
                                            const QString &formatOverride,
                                            QString *errorMessageOut)
{
    Core::ArchiveOpenOptions opts;
    opts.archivePath = archivePath;
    opts.formatOverride = formatOverride;
    opts.allowSfxSearch = true;

    QString err;
    auto pwCb = [this](Core::PasswordRequest &req) -> bool {
        return UI::PasswordDialog::getPassword(this, req.password);
    };

    auto session = Core::ArchiveService::instance().openArchive(opts, {}, pwCb, {}, &err);
    if (!session || !session->isOpen())
    {
        if (errorMessageOut)
            *errorMessageOut = err;
        else if (!err.isEmpty())
            UI::showErrorBox(this, err);
        return;
    }

    m_archiveSession = std::move(session);
    m_nestedParentDirs.clear();
    m_nestedEntryNames.clear();
    m_mode = FolderMode::Archive;
    m_flatMode = m_flatModeForArc;

    QString cleanSub = Z7Qt::normalizeArchivePath(internalDir);
    if (!cleanSub.isEmpty())
    {
        const QStringList parts = cleanSub.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        QString curDir;
        for (const QString &part : parts)
        {
            const QString candidate = curDir.isEmpty() ? part : (curDir + QLatin1Char('/') + part);
            bool openedNested = false;
            for (const Core::ArchiveItem &it : m_archiveSession->listAllItems())
            {
                if (!it.isDir && it.path == candidate)
                {
                    if (m_archiveSession->openNested(it.index, pwCb, &err))
                    {
                        m_nestedParentDirs.append(curDir);
                        m_nestedEntryNames.append(it.name);
                        curDir.clear();
                        openedNested = true;
                    }
                    break;
                }
            }
            if (!openedNested)
                curDir = candidate;
        }
        m_archiveInternalDir = curDir;
    }
    else
    {
        m_archiveInternalDir.clear();
    }

    updateFsWatcher();
    loadCurrentArchiveDir();
}

void PanelWidget::loadCurrentFsDir(const QString &focusTarget)
{
    QString err;
    const QList<Core::LocalFileEntry> entries = Core::FileSystemService::instance().listDirectory(
        m_fsPath, m_flatMode, m_showHidden, &err);
    if (!err.isEmpty() && entries.isEmpty())
        UI::showErrorBox(this, err);

    m_model->loadFileSystem(m_fsPath, entries, m_showDots, m_flatMode);
    applyColumnWidthsToTree();
    syncTreeSortIndicator();
    updateFsWatcher();
    updateHeaderBar();

    const int targetRow = focusTarget.isEmpty() ? -1 : m_model->findRowByNameOrRelPath(focusTarget);
    setFocusToRow(targetRow >= 0 ? targetRow : 0, targetRow >= 0);
    updateStatusBar();

    Core::SettingsService::instance().addFolderHistory(m_fsPath);
    emit pathChanged(m_panelIndex, currentPath());
}

void PanelWidget::loadCurrentArchiveDir(const QString &focusTarget)
{
    if (!m_archiveSession || !m_archiveSession->isOpen())
        return;

    const Core::ArchiveInfo info = m_archiveSession->info();
    const QList<Core::ArchiveItem> items = m_archiveSession->listDirectory(m_archiveInternalDir, m_flatMode);
    m_model->loadArchive(info.formatName, m_archiveInternalDir, items, m_showDots, m_flatMode);
    applyColumnWidthsToTree();
    syncTreeSortIndicator();
    updateFsWatcher();
    updateHeaderBar();

    const int targetRow = focusTarget.isEmpty() ? -1 : m_model->findRowByNameOrRelPath(focusTarget);
    setFocusToRow(targetRow >= 0 ? targetRow : 0, targetRow >= 0);
    updateStatusBar();

    Core::SettingsService::instance().addFolderHistory(currentPath());
    emit pathChanged(m_panelIndex, currentPath());
}

void PanelWidget::refresh(const QString &focusNameOverride)
{
    QString targetName = focusNameOverride;
    if (targetName.isEmpty())
    {
        if (const PanelRow *r = focusedPanelRow())
            targetName = r->relativePath;
    }

    if (m_mode == FolderMode::Root)
        openRootFolder();
    else if (m_mode == FolderMode::FileSystem)
        loadCurrentFsDir(targetName);
    else if (m_mode == FolderMode::Archive)
        loadCurrentArchiveDir(targetName);
}

void PanelWidget::openItemAtRow(int row, bool tryInternal, bool tryExternal, const QString &formatOverride)
{
    const PanelRow *pr = m_model->rowAt(row);
    if (!pr)
        return;

    if (pr->isParentDotDot)
    {
        openParentFolder();
        return;
    }

    if (m_mode == FolderMode::Root)
    {
        bindToPath(pr->fullPath);
        return;
    }

    if (m_mode == FolderMode::FileSystem)
    {
        if (pr->isDir)
        {
            if (tryInternal)
            {
                m_fsPath = normalizeDirDisplay(pr->fullPath);
                loadCurrentFsDir();
            }
            else if (tryExternal)
            {
                QString err;
                if (!Core::FileSystemService::instance().openWithSystem(pr->fullPath, &err))
                    UI::showErrorBox(this, err);
            }
            return;
        }

        if (tryInternal && (!tryExternal || !formatOverride.isEmpty() || !isAlwaysExternalExtension(pr->name)))
        {
            const QString detected = formatOverride.isEmpty()
                ? Core::ArchiveService::instance().detectFormatForPath(pr->fullPath)
                : formatOverride;
            if (!formatOverride.isEmpty() || !detected.isEmpty())
            {
                QString err;
                openArchiveFromFileSystem(pr->fullPath, QString(), formatOverride, &err);
                if (m_mode == FolderMode::Archive)
                    return;
                if (!formatOverride.isEmpty() && !err.isEmpty())
                {
                    UI::showErrorBox(this, err);
                    return;
                }
            }
        }

        if (tryExternal)
        {
            QString err;
            if (!Core::FileSystemService::instance().openWithSystem(pr->fullPath, &err))
                UI::showErrorBox(this, err);
        }
        return;
    }

    // Archive mode
    if (pr->isDir)
    {
        if (tryInternal)
        {
            m_archiveInternalDir = pr->fullPath;
            loadCurrentArchiveDir();
        }
        return;
    }

    if (tryInternal && (!tryExternal || !formatOverride.isEmpty() || !isAlwaysExternalExtension(pr->name)))
    {
        if (m_archiveSession && pr->archiveIndex != UINT32_MAX)
        {
            const QString detected = formatOverride.isEmpty()
                ? Core::ArchiveService::instance().detectFormatForPath(pr->name)
                : formatOverride;
            if (!formatOverride.isEmpty() || !detected.isEmpty())
            {
                QString err;
                auto pwCb = [this](Core::PasswordRequest &req) -> bool {
                    return UI::PasswordDialog::getPassword(this, req.password);
                };
                if (m_archiveSession->openNested(pr->archiveIndex, pwCb, &err))
                {
                    m_nestedParentDirs.append(m_archiveInternalDir);
                    m_nestedEntryNames.append(pr->name);
                    m_archiveInternalDir.clear();
                    loadCurrentArchiveDir();
                    return;
                }
                if (!formatOverride.isEmpty())
                {
                    UI::showErrorBox(this, err.isEmpty() ? tr("Cannot open nested archive.") : err);
                    return;
                }
            }
        }
    }

    if (tryExternal)
        emit openOutsideRequested(m_panelIndex, row);
}

void PanelWidget::openSelectedItems(bool tryInternal)
{
    const QList<int> rows = operatedRows();
    if (rows.isEmpty())
    {
        const int f = focusedRow();
        if (f >= 0)
            openItemAtRow(f, tryInternal, true);
        return;
    }
    if (rows.size() > 20)
    {
        UI::showErrorBox(this, tr("Too many items selected."));
        return;
    }

    for (int r : rows)
    {
        const PanelRow *pr = m_model->rowAt(r);
        if (!pr)
            continue;
        if (pr->isDir || pr->isParentDotDot)
        {
            openItemAtRow(r, tryInternal, !tryInternal);
            if (tryInternal)
                break;
        }
        else
        {
            openItemAtRow(r, tryInternal && rows.size() == 1, true);
        }
    }
}

void PanelWidget::openFocusedAsArchive(const QString &formatOverride)
{
    const int f = focusedRow();
    if (f < 0)
        return;
    openItemAtRow(f, true, false, formatOverride);
}

void PanelWidget::focusPathBar(bool openDropdown)
{
    m_pathCombo->setFocus();
    m_pathCombo->lineEdit()->selectAll();
    if (openDropdown)
        m_pathCombo->showPopup();
}

void PanelWidget::focusItemView()
{
    activeView()->setFocus();
}

void PanelWidget::selectAll(bool selectMode)
{
    if (m_altSelectMode)
    {
        m_model->selectAllAlt(selectMode);
    }
    else
    {
        auto *sel = m_treeView->selectionModel();
        if (!selectMode)
        {
            sel->clearSelection();
        }
        else
        {
            const int n = m_model->rowCount();
            const int start = (n > 0 && m_model->rowAt(0)->isParentDotDot) ? 1 : 0;
            if (start < n)
            {
                QItemSelection allSel(m_model->index(start, 0),
                                      m_model->index(n - 1, qMax(0, m_model->columnCount() - 1)));
                sel->select(allSel, QItemSelectionModel::Select | QItemSelectionModel::Rows);
            }
        }
    }
    updateStatusBar();
}

void PanelWidget::invertSelection()
{
    if (m_altSelectMode)
    {
        m_model->invertAltSelection();
    }
    else
    {
        auto *sel = m_treeView->selectionModel();
        const int n = m_model->rowCount();
        const int cols = qMax(0, m_model->columnCount() - 1);
        for (int r = 0; r < n; ++r)
        {
            const PanelRow *pr = m_model->rowAt(r);
            if (!pr || pr->isParentDotDot)
                continue;
            const QModelIndex idx = m_model->index(r, 0);
            const bool isSel = sel->isSelected(idx);
            QItemSelection rowSel(idx, m_model->index(r, cols));
            sel->select(rowSel, (isSel ? QItemSelectionModel::Deselect : QItemSelectionModel::Select) | QItemSelectionModel::Rows);
        }
    }
    updateStatusBar();
}

void PanelWidget::selectByMask(bool selectMode)
{
    QString mask = QStringLiteral("*");
    if (!UI::ComboDialog::promptText(
            this,
            selectMode ? tr("Select") : tr("Deselect"),
            tr("Mask:"),
            mask))
    {
        return;
    }

    auto *sel = m_treeView->selectionModel();
    const int n = m_model->rowCount();
    const int cols = qMax(0, m_model->columnCount() - 1);
    for (int r = 0; r < n; ++r)
    {
        const PanelRow *pr = m_model->rowAt(r);
        if (!pr || pr->isParentDotDot)
            continue;
        if (Z7Qt::matchesWildcardMask(mask, pr->name, Qt::CaseSensitive))
        {
            if (m_altSelectMode)
            {
                m_model->setAltSelected(r, selectMode);
            }
            else
            {
                QItemSelection rowSel(m_model->index(r, 0), m_model->index(r, cols));
                sel->select(rowSel, (selectMode ? QItemSelectionModel::Select : QItemSelectionModel::Deselect) | QItemSelectionModel::Rows);
            }
        }
    }
    updateStatusBar();
}

void PanelWidget::selectByType(bool selectMode)
{
    const PanelRow *cur = focusedPanelRow();
    if (!cur || cur->isParentDotDot)
        return;

    const bool targetDir = cur->isDir;
    const int dotPos = cur->name.lastIndexOf(QLatin1Char('.'));
    const QString targetExt = (dotPos >= 0) ? cur->name.mid(dotPos) : QString();

    auto *sel = m_treeView->selectionModel();
    const int n = m_model->rowCount();
    const int cols = qMax(0, m_model->columnCount() - 1);

    for (int r = 0; r < n; ++r)
    {
        const PanelRow *pr = m_model->rowAt(r);
        if (!pr || pr->isParentDotDot || pr->isDir != targetDir)
            continue;

        bool match = false;
        if (targetDir)
        {
            match = true;
        }
        else if (dotPos < 0)
        {
            match = (pr->name.lastIndexOf(QLatin1Char('.')) < 0);
        }
        else
        {
            match = Z7Qt::matchesWildcardMask(QLatin1Char('*') + targetExt, pr->name, Qt::CaseInsensitive);
        }

        if (match)
        {
            if (m_altSelectMode)
            {
                m_model->setAltSelected(r, selectMode);
            }
            else
            {
                QItemSelection rowSel(m_model->index(r, 0), m_model->index(r, cols));
                sel->select(rowSel, (selectMode ? QItemSelectionModel::Select : QItemSelectionModel::Deselect) | QItemSelectionModel::Rows);
            }
        }
    }
    updateStatusBar();
}

void PanelWidget::killSelection()
{
    selectAll(false);
}

void PanelWidget::sortByPropId(quint32 propId)
{
    m_model->sortByPropId(propId, true);
    syncTreeSortIndicator();
}

quint32 PanelWidget::sortPropId() const
{
    return m_model->sortPropId();
}

QList<int> PanelWidget::selectedRows() const
{
    if (m_altSelectMode)
        return m_model->altSelectedRows();

    QList<int> rows;
    const QModelIndexList idxs = m_treeView->selectionModel()->selectedRows(0);
    for (const QModelIndex &idx : idxs)
    {
        const PanelRow *pr = m_model->rowAt(idx.row());
        if (pr && !pr->isParentDotDot && !rows.contains(idx.row()))
            rows.append(idx.row());
    }
    if (rows.isEmpty())
    {
        const QModelIndexList anyIdxs = m_treeView->selectionModel()->selectedIndexes();
        for (const QModelIndex &idx : anyIdxs)
        {
            const PanelRow *pr = m_model->rowAt(idx.row());
            if (pr && !pr->isParentDotDot && !rows.contains(idx.row()))
                rows.append(idx.row());
        }
    }
    std::sort(rows.begin(), rows.end());
    return rows;
}

QList<int> PanelWidget::operatedRows() const
{
    QList<int> rows = selectedRows();
    if (!rows.isEmpty())
        return rows;

    const int cur = focusedRow();
    if (cur >= 0)
    {
        const PanelRow *pr = m_model->rowAt(cur);
        if (pr && !pr->isParentDotDot && m_treeView->selectionModel()->isSelected(m_model->index(cur, 0)))
            rows.append(cur);
    }
    return rows;
}

QList<int> PanelWidget::operatedSmartRows() const
{
    QList<int> rows = operatedRows();
    if (!rows.isEmpty())
        return rows;

    for (int r = 0; r < m_model->rowCount(); ++r)
    {
        const PanelRow *pr = m_model->rowAt(r);
        if (pr && !pr->isParentDotDot)
            rows.append(r);
    }
    return rows;
}

int PanelWidget::focusedRow() const
{
    const QModelIndex idx = m_treeView->selectionModel()->currentIndex();
    return idx.isValid() ? idx.row() : -1;
}

const PanelRow *PanelWidget::focusedPanelRow() const
{
    return m_model->rowAt(focusedRow());
}

QStringList PanelWidget::selectedFsPaths() const
{
    QStringList paths;
    for (int r : selectedRows())
    {
        if (const PanelRow *pr = m_model->rowAt(r))
        {
            if (!pr->fullPath.isEmpty())
                paths.append(pr->fullPath);
        }
    }
    return paths;
}

QStringList PanelWidget::operatedFsPaths() const
{
    QStringList paths;
    for (int r : operatedRows())
    {
        if (const PanelRow *pr = m_model->rowAt(r))
        {
            if (!pr->fullPath.isEmpty())
                paths.append(pr->fullPath);
        }
    }
    return paths;
}

QList<quint32> PanelWidget::operatedArchiveIndices(bool smartFallback, QStringList *virtualDirsOut) const
{
    QList<quint32> indices;
    if (!m_archiveSession)
        return indices;

    const QList<int> rows = smartFallback ? operatedSmartRows() : operatedRows();
    QList<Core::ArchiveItem> allItems;
    bool loadedAll = false;

    QSet<quint32> unique;
    for (int r : rows)
    {
        const PanelRow *pr = m_model->rowAt(r);
        if (!pr || pr->isParentDotDot)
            continue;
        if (pr->archiveIndex != UINT32_MAX)
        {
            unique.insert(pr->archiveIndex);
        }
        else if (pr->isDir)
        {
            if (virtualDirsOut && !pr->fullPath.isEmpty())
                virtualDirsOut->append(pr->fullPath);
            if (!loadedAll)
            {
                allItems = m_archiveSession->listAllItems();
                loadedAll = true;
            }
            const QString prefix = pr->fullPath + QLatin1Char('/');
            for (const Core::ArchiveItem &it : allItems)
            {
                if (!it.isDeleted && (it.path == pr->fullPath || it.path.startsWith(prefix)))
                    unique.insert(it.index);
            }
        }
    }
    indices = unique.values();
    std::sort(indices.begin(), indices.end());
    return indices;
}

QString PanelWidget::itemsSummaryText(const QList<int> &rows) const
{
    quint64 numDirs = 0;
    quint64 numFiles = 0;
    quint64 dirsSize = 0;
    quint64 filesSize = 0;

    for (int r : rows)
    {
        const PanelRow *pr = m_model->rowAt(r);
        if (!pr || pr->isParentDotDot)
            continue;
        if (pr->isDir)
        {
            ++numDirs;
            if (pr->calculatedSizeDefined)
                dirsSize += pr->calculatedSize;
            else if (pr->sizeDefined)
                dirsSize += pr->size;
        }
        else
        {
            ++numFiles;
            if (pr->sizeDefined)
                filesSize += pr->size;
        }
    }

    QStringList lines;
    if (numDirs > 0)
    {
        QString line = tr("Folders: %1").arg(numDirs);
        if (dirsSize > 0)
            line += QStringLiteral("  (%1)").arg(Z7Qt::formatSize(dirsSize));
        lines.append(line);
    }
    if (numFiles > 0)
        lines.append(tr("Files: %1  (%2 bytes)").arg(numFiles).arg(Z7Qt::formatSize(filesSize)));
    if (numDirs > 0 && numFiles > 0)
        lines.append(tr("Size: %1 bytes").arg(Z7Qt::formatSize(dirsSize + filesSize)));

    lines.append(QString());
    lines.append(currentPath());

    const int maxPreview = 6;
    for (int i = 0; i < rows.size() && i < maxPreview; ++i)
    {
        if (const PanelRow *pr = m_model->rowAt(rows.at(i)))
            lines.append(QStringLiteral("  %1%2").arg(pr->relativePath, pr->isDir ? QStringLiteral("/") : QString()));
    }
    if (rows.size() > maxPreview)
        lines.append(QStringLiteral("  ..."));
    return lines.join(QLatin1Char('\n'));
}

void PanelWidget::startInlineRename()
{
    if (isReadOnly())
    {
        UI::showErrorBox(this, tr("Operation is not supported."));
        return;
    }
    const int row = focusedRow();
    const PanelRow *pr = m_model->rowAt(row);
    if (!pr || pr->isParentDotDot || pr->isVirtualDir)
        return;
    const QModelIndex idx = m_model->index(row, 0);
    activeView()->setCurrentIndex(idx);
    activeView()->edit(idx);
}

void PanelWidget::calculateFocusedDirSize()
{
    if (m_mode != FolderMode::FileSystem)
        return;

    QList<int> rows = operatedRows();
    if (rows.isEmpty() && focusedRow() >= 0)
        rows.append(focusedRow());

    for (int r : rows)
    {
        const PanelRow *pr = m_model->rowAt(r);
        if (!pr || !pr->isDir || pr->isParentDotDot)
            continue;

        quint64 total = 0;
        QDirIterator it(pr->fullPath, QDir::Files | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
        while (it.hasNext())
        {
            it.next();
            const QFileInfo fi = it.fileInfo();
            if (!fi.isSymLink())
                total += static_cast<quint64>(fi.size());
        }
        m_model->setCalculatedDirSize(r, total);
    }
    updateStatusBar();
}

void PanelWidget::copySelectedNamesToClipboard()
{
    QStringList names;
    for (int r : operatedRows())
    {
        if (const PanelRow *pr = m_model->rowAt(r))
            names.append(pr->name);
    }
    if (!names.isEmpty())
    {
        if (QClipboard *cb = QApplication::clipboard())
            cb->setText(names.join(QLatin1Char('\n')));
    }
}

void PanelWidget::updateStatusBar()
{
    const SelectionSummary s = m_model->computeSummary(operatedRows(), focusedRow());
    m_statusCountLabel->setText(tr("%1 / %2 object(s) selected").arg(s.selectedCount).arg(s.totalCount));
    m_statusSelSizeLabel->setText(s.selectedCount > 0 ? Z7Qt::formatSize(s.selectedBytes) : QString());
    m_statusItemSizeLabel->setText(s.focusedHasSize ? Z7Qt::formatSize(s.focusedSize) : QString());
    m_statusItemDateLabel->setText(s.focusedMTime);
}

void PanelWidget::onUpClicked()
{
    openParentFolder();
    focusItemView();
}

void PanelWidget::onPathEntered(const QString &path)
{
    bindToPath(path);
    focusItemView();
}

void PanelWidget::onPathDropdownRequested()
{
    m_pathCombo->blockSignals(true);
    const QString curText = currentPath();
    m_pathCombo->clear();

    const bool dark = UI::AppTheme::isDarkActive();
    const QIcon dirIcon = UI::ModernIcons::navIcon(UI::NavActionIcon::Folder, dark);
    const QIcon compIcon = UI::ModernIcons::navIcon(UI::NavActionIcon::Computer, dark);
    const QIcon homeIcon = UI::ModernIcons::navIcon(UI::NavActionIcon::Home, dark);

    // Hierarchy breadcrumbs
    if (m_mode == FolderMode::FileSystem || m_mode == FolderMode::Archive)
    {
        const QString fsTarget = (m_mode == FolderMode::FileSystem) ? m_fsPath : m_archiveSession->archivePath();
        const QStringList parts = fsTarget.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        QString accum = QStringLiteral("/");
        m_pathCombo->addItem(dirIcon, QStringLiteral("/"), accum);
        for (int i = 0; i < parts.size(); ++i)
        {
            if (accum != QStringLiteral("/"))
                accum += QLatin1Char('/');
            accum += parts.at(i);
            m_pathCombo->addItem(dirIcon, QString(i + 1, QLatin1Char(' ')) + parts.at(i), accum);
        }
        if (m_mode == FolderMode::Archive && !m_archiveInternalDir.isEmpty())
        {
            const QStringList arcParts = m_archiveInternalDir.split(QLatin1Char('/'), Qt::SkipEmptyParts);
            for (int i = 0; i < arcParts.size(); ++i)
            {
                accum += QLatin1Char('/') + arcParts.at(i);
                m_pathCombo->addItem(dirIcon, QString(parts.size() + i + 1, QLatin1Char(' ')) + arcParts.at(i), accum);
            }
        }
    }

    m_pathCombo->insertSeparator(m_pathCombo->count());
    m_pathCombo->addItem(homeIcon, tr("Home (%1)").arg(QDir::homePath()), QDir::homePath());
    m_pathCombo->addItem(compIcon, tr("Computer"), QString::fromLatin1(kRootSentinel));

    const QList<Core::DriveEntry> drives = Core::FileSystemService::instance().listRootLocations();
    for (const Core::DriveEntry &de : drives)
    {
        if (de.path == QDir::homePath())
            continue;
        m_pathCombo->addItem(dirIcon, QStringLiteral("  %1 (%2)").arg(de.name, de.path), de.path);
    }

    m_pathCombo->setEditText(curText);
    m_pathCombo->blockSignals(false);
}

void PanelWidget::onPathComboActivated(int index)
{
    if (index < 0)
        return;
    const QString target = m_pathCombo->itemData(index).toString();
    if (!target.isEmpty())
    {
        bindToPath(target);
        focusItemView();
    }
}

void PanelWidget::onItemActivated(const QModelIndex &index)
{
    if (!index.isValid())
        return;
    const Qt::KeyboardModifiers mods = QApplication::keyboardModifiers();
    if (mods == Qt::AltModifier)
    {
        emit propertiesRequested(m_panelIndex);
        return;
    }
    const bool shift = mods.testFlag(Qt::ShiftModifier);
    openItemAtRow(index.row(), !shift || mods.testFlag(Qt::ControlModifier), true);
}

void PanelWidget::onItemClicked(const QModelIndex &index)
{
    updateStatusBar();
    if (m_singleClick && index.isValid() && QApplication::keyboardModifiers() == Qt::NoModifier)
        openItemAtRow(index.row(), true, true);
}

void PanelWidget::onViewSelectionChanged()
{
    updateStatusBar();
}

void PanelWidget::onViewContextMenu(const QPoint &pos)
{
    emit panelFocused(m_panelIndex);
    QPoint globalPos;
    if (pos.x() < 0 || pos.y() < 0)
    {
        const QModelIndex cur = activeView()->currentIndex();
        const QRect r = cur.isValid() ? activeView()->visualRect(cur) : QRect(0, 0, 20, 20);
        globalPos = activeView()->viewport()->mapToGlobal(r.center());
    }
    else
    {
        globalPos = activeView()->viewport()->mapToGlobal(pos);
    }
    emit contextMenuRequested(m_panelIndex, globalPos);
}

void PanelWidget::onHeaderContextMenu(const QPoint &pos)
{
    QMenu menu(this);
    const auto &cols = m_model->allColumns();
    for (const ColumnDef &col : cols)
    {
        QAction *act = menu.addAction(col.title);
        act->setCheckable(true);
        act->setChecked(col.visible);
        if (col.propId == kpidName)
            act->setEnabled(false);
        const quint32 pid = col.propId;
        const bool nextVis = !col.visible;
        connect(act, &QAction::triggered, this, [this, pid, nextVis]() {
            m_model->setColumnVisible(pid, nextVis);
            applyColumnWidthsToTree();
        });
    }
    menu.exec(m_treeView->header()->mapToGlobal(pos));
}

void PanelWidget::onRenameRequested(int row, const QString &newName)
{
    const PanelRow *pr = m_model->rowAt(row);
    if (!pr || pr->isParentDotDot || isReadOnly())
        return;

    if (newName == QLatin1String(".") || newName == QLatin1String("..") ||
        newName.contains(QLatin1Char('/')) || newName.contains(QLatin1Char('\\')))
    {
        UI::showErrorBox(this, tr("Invalid file or folder name."));
        return;
    }

    if (m_mode == FolderMode::FileSystem)
    {
        QString err;
        if (!Core::FileSystemService::instance().renameItem(pr->fullPath, newName, &err))
        {
            UI::showErrorBox(this, err.isEmpty() ? tr("Error Renaming File or Folder") : err);
            return;
        }
        refresh(newName);
        return;
    }

    if (m_mode == FolderMode::Archive && m_archiveSession)
    {
        const quint32 itemIdx = pr->archiveIndex;
        const QString oldPath = pr->fullPath;
        const Core::OperationResult res = UI::ProgressDialog::runTask(
            this,
            tr("Renaming..."),
            false,
            [this, itemIdx, oldPath, newName](const Core::ProgressCallback &pcb,
                                              const Core::PasswordCallback &pwcb,
                                              const Core::OverwriteCallback &,
                                              const Core::CancelToken &cancel) {
                return m_archiveSession->renameItem(itemIdx, oldPath, newName, pcb, pwcb, cancel);
            });
        if (!res.ok && !res.cancelled)
            UI::showErrorBox(this, res.errorMessage.isEmpty() ? tr("Error Renaming File or Folder") : res.errorMessage);
        refresh(newName);
    }
}

void PanelWidget::onViewKeyAction(QKeyEvent *event)
{
    event->ignore();
    const int key = event->key();
    const Qt::KeyboardModifiers mods = event->modifiers();
    const bool alt = mods.testFlag(Qt::AltModifier);
    const bool ctrl = mods.testFlag(Qt::ControlModifier);
    const bool shift = mods.testFlag(Qt::ShiftModifier);
    const bool keypad = mods.testFlag(Qt::KeypadModifier);

    if ((key == Qt::Key_Tab || key == Qt::Key_Backtab) && !ctrl && !alt)
    {
        event->accept();
        emit switchTabRequested();
        return;
    }

    if (alt && !ctrl && !shift && (key == Qt::Key_F1 || key == Qt::Key_F2))
    {
        event->accept();
        focusPathBar(true);
        return;
    }

    if (alt && !ctrl && key >= Qt::Key_0 && key <= Qt::Key_9)
    {
        event->accept();
        const int idx = key - Qt::Key_0;
        if (shift)
            emit setBookmarkRequested(idx);
        else
            emit openBookmarkRequested(idx);
        return;
    }

    if (key == Qt::Key_F2 && !alt && !ctrl && !shift)
    {
        event->accept();
        startInlineRename();
        return;
    }
    if (key == Qt::Key_F3 && !alt && !ctrl && !shift)
    {
        event->accept();
        const PanelRow *pr = focusedPanelRow();
        if (pr && pr->isDir && m_mode == FolderMode::FileSystem)
            calculateFocusedDirSize();
        else if (pr && !pr->isDir)
            emit viewItemRequested(m_panelIndex, focusedRow());
        return;
    }
    if (key == Qt::Key_F4 && !alt && !ctrl)
    {
        event->accept();
        if (shift)
            emit createFileRequested(m_panelIndex);
        else if (focusedPanelRow() && !focusedPanelRow()->isDir)
            emit editItemRequested(m_panelIndex, focusedRow());
        return;
    }
    if (key == Qt::Key_F5 && !alt && !ctrl)
    {
        event->accept();
        emit copyRequested(m_panelIndex, false, shift);
        return;
    }
    if (key == Qt::Key_F6 && !alt && !ctrl)
    {
        event->accept();
        emit copyRequested(m_panelIndex, true, shift);
        return;
    }
    if (key == Qt::Key_F7 && !alt && !ctrl && !shift)
    {
        event->accept();
        emit createFolderRequested(m_panelIndex);
        return;
    }
    if (key == Qt::Key_F12 && alt && !ctrl && !shift)
    {
        event->accept();
        emit foldersHistoryRequested(m_panelIndex);
        return;
    }

    if (ctrl && !alt && !shift)
    {
        switch (key)
        {
        case Qt::Key_F3: event->accept(); sortByPropId(kpidName); return;
        case Qt::Key_F4: event->accept(); sortByPropId(kpidExtension); return;
        case Qt::Key_F5: event->accept(); sortByPropId(kpidMTime); return;
        case Qt::Key_F6: event->accept(); sortByPropId(kpidSize); return;
        case Qt::Key_F7: event->accept(); sortByPropId(kpidNoProperty); return;
        case Qt::Key_1: event->accept(); setListViewMode(0); return;
        case Qt::Key_2: event->accept(); setListViewMode(1); return;
        case Qt::Key_3: event->accept(); setListViewMode(2); return;
        case Qt::Key_4: event->accept(); setListViewMode(3); return;
        case Qt::Key_A: event->accept(); selectAll(true); return;
        case Qt::Key_C:
        case Qt::Key_Insert:
            event->accept();
            copySelectedNamesToClipboard();
            return;
        case Qt::Key_V: event->accept(); emit pasteRequested(m_panelIndex); return;
        case Qt::Key_N: event->accept(); emit createFileRequested(m_panelIndex); return;
        case Qt::Key_R: event->accept(); refresh(); return;
        case Qt::Key_Z: event->accept(); emit commentRequested(m_panelIndex); return;
        case Qt::Key_PageDown: event->accept(); openFocusedAsArchive(); return;
        case Qt::Key_PageUp: event->accept(); openParentFolder(); return;
        default: break;
        }
    }

    if (key == Qt::Key_Delete && !ctrl && !alt)
    {
        event->accept();
        emit deleteRequested(m_panelIndex, !shift);
        return;
    }

    if (key == Qt::Key_Insert && !alt)
    {
        if (shift && !ctrl)
        {
            event->accept();
            emit pasteRequested(m_panelIndex);
            return;
        }
        if (!shift && !ctrl && m_altSelectMode)
        {
            event->accept();
            const int cur = focusedRow();
            if (cur >= 0)
            {
                m_model->toggleAltSelected(cur);
                const int next = qMin(cur + 1, m_model->rowCount() - 1);
                setFocusToRow(next, true);
                updateStatusBar();
            }
            return;
        }
    }

    if (key == Qt::Key_Backspace && !ctrl && !alt && !shift)
    {
        event->accept();
        openParentFolder();
        return;
    }

    if ((key == Qt::Key_Backslash || key == Qt::Key_Slash) && !ctrl && !alt)
    {
        event->accept();
        openRootFolder();
        return;
    }

    if (key == Qt::Key_Return || key == Qt::Key_Enter)
    {
        event->accept();
        if (alt && !ctrl && !shift)
            emit propertiesRequested(m_panelIndex);
        else if (shift && !ctrl && !alt)
            openSelectedItems(false);
        else
            openSelectedItems(true);
        return;
    }

    if (alt && !ctrl && !shift)
    {
        if (key == Qt::Key_Up)
        {
            event->accept();
            emit setOtherSameFolderRequested(m_panelIndex);
            return;
        }
        if (key == Qt::Key_Left || key == Qt::Key_Right)
        {
            event->accept();
            emit setOtherSubFolderRequested(m_panelIndex);
            return;
        }
    }

    if (key == Qt::Key_Plus && (keypad || alt || shift))
    {
        event->accept();
        if (alt)
            selectByType(true);
        else if (shift)
            selectAll(true);
        else
            selectByMask(true);
        return;
    }
    if (key == Qt::Key_Minus && (keypad || alt || shift))
    {
        event->accept();
        if (alt)
            selectByType(false);
        else if (shift)
            selectAll(false);
        else
            selectByMask(false);
        return;
    }
    if (key == Qt::Key_Asterisk && keypad)
    {
        event->accept();
        invertSelection();
        return;
    }

    if (m_altSelectMode && shift && !ctrl && !alt &&
        (key == Qt::Key_Up || key == Qt::Key_Down || key == Qt::Key_PageUp ||
         key == Qt::Key_PageDown || key == Qt::Key_Home || key == Qt::Key_End))
    {
        const int cur = focusedRow();
        if (cur >= 0)
            m_model->toggleAltSelected(cur);
        updateStatusBar();
    }
}

void PanelWidget::onViewMousePressed(const QModelIndex &index,
                                       Qt::KeyboardModifiers mods,
                                       Qt::MouseButton button)
{
    emit panelFocused(m_panelIndex);
    if (!m_altSelectMode || button != Qt::LeftButton || !index.isValid())
        return;

    const int row = index.row();
    if (mods.testFlag(Qt::ShiftModifier))
    {
        const int lo = qMin(m_altAnchorRow, row);
        const int hi = qMax(m_altAnchorRow, row);
        for (int r = lo; r <= hi; ++r)
            m_model->setAltSelected(r, true);
    }
    else
    {
        m_altAnchorRow = row;
        if (mods.testFlag(Qt::ControlModifier))
            m_model->toggleAltSelected(row);
    }
    updateStatusBar();
}

void PanelWidget::onViewDrop(const QMimeData *mimeData,
                             const QModelIndex &targetIdx,
                             Qt::DropAction action,
                             Qt::MouseButtons buttons,
                             const QPoint &globalPos)
{
    DropPayload payload;
    payload.targetPanelId = m_panelIndex;
    payload.suggestedAction = action;
    payload.isRightButtonDrag = s_internalDragRightButton || buttons.testFlag(Qt::RightButton);
    payload.globalPos = globalPos;

    if (targetIdx.isValid())
    {
        if (const PanelRow *tr = m_model->rowAt(targetIdx.row()))
        {
            if (tr->isDir && !tr->isParentDotDot)
                payload.targetSubDir = tr->fullPath;
        }
    }

    if (mimeData->hasFormat(QString::fromLatin1(PanelModel::kMimeTypeInternalDrag)))
    {
        payload.fromInternal = true;
        QByteArray raw = mimeData->data(QString::fromLatin1(PanelModel::kMimeTypeInternalDrag));
        QDataStream ds(&raw, QIODevice::ReadOnly);
        int srcModeInt = 0;
        int count = 0;
        ds >> payload.sourcePanelId >> srcModeInt >> payload.sourceDirPath >> count;
        payload.sourceMode = static_cast<FolderMode>(srcModeInt);
        for (int i = 0; i < count; ++i)
        {
            quint32 arcIdx = 0;
            QString name, fullPath, relPath;
            bool isDir = false;
            ds >> arcIdx >> name >> fullPath >> relPath >> isDir;
            if (arcIdx != UINT32_MAX)
                payload.sourceArchiveIndices.append(arcIdx);
            if (!fullPath.isEmpty())
                payload.sourcePaths.append(fullPath);
        }
    }
    else if (mimeData->hasUrls())
    {
        for (const QUrl &url : mimeData->urls())
        {
            if (url.isLocalFile())
                payload.sourcePaths.append(url.toLocalFile());
        }
    }

    if (!payload.sourcePaths.isEmpty() || !payload.sourceArchiveIndices.isEmpty())
        emit dropReceived(payload);
}

void PanelWidget::onFsDirectoryChanged()
{
    if (!m_autoRefresh || m_autoRefreshPaused || m_mode != FolderMode::FileSystem || m_flatMode)
        return;
    m_fsRefreshTimer->start();
}

void PanelWidget::onAutoRefreshTimeout()
{
    if (!m_autoRefresh || m_autoRefreshPaused || m_mode != FolderMode::FileSystem || m_flatMode)
        return;
    refresh();
}

void PanelWidget::applyColumnWidthsToTree()
{
    const auto &vis = m_model->visibleColumns();
    for (int i = 0; i < vis.size(); ++i)
        m_treeView->setColumnWidth(i, vis.at(i).width);
}

void PanelWidget::syncTreeSortIndicator()
{
    const QSignalBlocker blocker(m_treeView->header());
    const int sortCol = m_model->sortColumnIndex();
    m_treeView->header()->setSortIndicatorShown(sortCol >= 0);
    if (sortCol >= 0)
    {
        m_treeView->header()->setSortIndicator(
            sortCol,
            m_model->sortAscending() ? Qt::AscendingOrder : Qt::DescendingOrder);
    }
}

void PanelWidget::updateHeaderBar()
{
    m_upButton->setEnabled(m_mode != FolderMode::Root);
    if (m_homeButton)
        m_homeButton->setEnabled(true);

    m_pathCombo->blockSignals(true);
    m_pathCombo->setEditText(currentPath());
    m_pathCombo->blockSignals(false);

    if (m_modeBadge)
    {
        QString badgeText = tr("Local");
        QString modeType = QStringLiteral("fs");
        if (m_mode == FolderMode::Root)
        {
            badgeText = tr("Computer");
        }
        else if (m_mode == FolderMode::Archive)
        {
            modeType = QStringLiteral("archive");
            QString ext;
            if (m_archiveSession)
                ext = QFileInfo(m_archiveSession->archivePath()).suffix().toUpper();
            badgeText = ext.isEmpty() ? tr("Archive") : ext;
            if (m_flatMode)
                badgeText += tr(" · Flat");
        }
        else if (m_flatMode)
        {
            badgeText = tr("Local · Flat");
        }
        m_modeBadge->setText(badgeText);
        m_modeBadge->setProperty("modeType", modeType);
        UI::AppTheme::repolish(m_modeBadge);
    }
}

void PanelWidget::updateFsWatcher()
{
    if (!m_fsWatcher->directories().isEmpty())
        m_fsWatcher->removePaths(m_fsWatcher->directories());
    if (m_autoRefresh && m_mode == FolderMode::FileSystem && !m_flatMode && !m_fsPath.isEmpty())
        m_fsWatcher->addPath(m_fsPath);
}

void PanelWidget::setFocusToRow(int row, bool selectRow)
{
    if (m_model->rowCount() <= 0)
        return;
    const int clamped = qBound(0, row, m_model->rowCount() - 1);
    const QModelIndex idx = m_model->index(clamped, 0);
    auto *sel = m_treeView->selectionModel();
    const QItemSelectionModel::SelectionFlags flags =
        selectRow ? (QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows)
                  : QItemSelectionModel::NoUpdate;
    sel->setCurrentIndex(idx, flags);
    activeView()->scrollTo(idx);
}

} // namespace FM
} // namespace SevenZip
