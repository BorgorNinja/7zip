// SPDX-License-Identifier: LGPL-2.1-or-later
// Copyright (C) 1999-2026 Igor Pavlov and Qt6 Linux Port contributors
// Modified 2026-12-24 / 2026-12-25: Qt6 GUI modernization, theming, and UI fixes.

#include "PanelModel.h"

#include "PropID.h"
#include "PropertyNames.h"
#include "dialogs/AppTheme.h"
#include "dialogs/ModernIcons.h"

#include <QApplication>
#include <QBrush>
#include <QColor>
#include <QDataStream>
#include <QDir>
#include <QFileInfo>
#include <QStyle>
#include <QUrl>

#include <algorithm>

namespace SevenZip {
namespace FM {

namespace {

QString extensionPart(const QString &name)
{
    const int dot = name.lastIndexOf(QLatin1Char('.'));
    if (dot < 0)
        return QString();
    return name.mid(dot);
}

QList<quint32> rootPropIds()
{
    return {
        kpidName,
        kpidType,
        kpidTotalSize,
        kpidFreeSpace,
        kpidFileSystem,
        kpidVolumeName,
        kpidLocalName
    };
}

QList<quint32> fsPropIds()
{
    return {
        kpidName,
        kpidSize,
        kpidMTime,
        kpidCTime,
        kpidATime,
        kpidChangeTime,
        kpidPosixAttrib,
        kpidUser,
        kpidGroup,
        kpidAttrib,
        kpidPackSize,
        kpidINode,
        kpidLinks,
        kpidNtReparse,
        kpidPrefix
    };
}

QList<quint32> archivePropIds()
{
    return {
        kpidName,
        kpidSize,
        kpidPackSize,
        kpidMTime,
        kpidCTime,
        kpidATime,
        kpidAttrib,
        kpidPosixAttrib,
        kpidCRC,
        kpidMethod,
        kpidEncrypted,
        kpidSolid,
        kpidComment,
        kpidHostOS,
        kpidUser,
        kpidGroup,
        kpidSymLink,
        kpidHardLink,
        kpidOffset,
        kpidBlock,
        kpidVolumeIndex,
        kpidPrefix
    };
}

bool defaultArchiveColumnVisible(quint32 propId, bool flatMode)
{
    switch (propId)
    {
    case kpidName:
    case kpidSize:
    case kpidPackSize:
    case kpidMTime:
    case kpidAttrib:
        return true;
    case kpidPrefix:
        return flatMode;
    default:
        return false;
    }
}

bool defaultColumnVisibleForMode(FolderMode mode, quint32 propId, bool flatMode)
{
    if (propId == kpidName)
        return true;
    if (mode == FolderMode::Root)
        return true;
    if (mode == FolderMode::FileSystem)
    {
        if (propId == kpidPrefix)
            return flatMode;
        if (propId == kpidPosixAttrib)
            return true;
        if (propId == kpidUser || propId == kpidGroup || propId == kpidCTime)
            return false;
        return Z7Qt::defaultFsColumnVisible(propId);
    }
    return defaultArchiveColumnVisible(propId, flatMode);
}

Qt::Alignment alignmentForProp(quint32 propId)
{
    return Z7Qt::isRightAlignedProperty(propId)
               ? (Qt::AlignRight | Qt::AlignVCenter)
               : (Qt::AlignLeft | Qt::AlignVCenter);
}

} // namespace

PanelModel::PanelModel(QObject *parent)
    : QAbstractTableModel(parent)
{
    setupColumnsForMode(QStringLiteral("FSFolder"), fsPropIds());
}

int PanelModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;
    return m_rows.size();
}

int PanelModel::columnCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;
    return m_visibleColumns.size();
}

QVariant PanelModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size()
        || index.column() < 0 || index.column() >= m_visibleColumns.size())
        return {};

    const PanelRow &row = m_rows.at(index.row());
    const ColumnDef &col = m_visibleColumns.at(index.column());

    switch (role)
    {
    case Qt::DisplayRole:
        return formatCellText(row, col.propId);
    case Qt::EditRole:
        if (col.propId == kpidName)
            return row.name;
        return {};
    case Qt::TextAlignmentRole:
        return static_cast<int>(col.alignment);
    case Qt::DecorationRole:
        if (index.column() == 0)
            return iconForRow(row);
        return {};
    case Qt::ForegroundRole:
        if (row.isDeleted)
            return QBrush(UI::AppTheme::isDarkActive() ? QColor(QStringLiteral("#F87171"))
                                                       : QColor(QStringLiteral("#DC2626")));
        return {};
    case Qt::BackgroundRole:
        if (m_alternativeSelection && row.altSelected && !row.isParentDotDot)
            return QBrush(UI::AppTheme::isDarkActive() ? QColor(QStringLiteral("#4C1D24"))
                                                       : QColor(QStringLiteral("#FEE2E2")));
        return {};
    case Qt::ToolTipRole:
        if (row.isParentDotDot)
            return QStringLiteral("Up one level");
        if (row.isSymLink && !row.symLinkTarget.isEmpty())
            return QStringLiteral("%1 -> %2").arg(row.name, row.symLinkTarget);
        return row.fullPath;
    default:
        return {};
    }
}

bool PanelModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    if (role != Qt::EditRole || !index.isValid())
        return false;
    if (index.column() != 0 || index.row() < 0 || index.row() >= m_rows.size())
        return false;

    const PanelRow &row = m_rows.at(index.row());
    if (row.isParentDotDot || m_mode == FolderMode::Root)
        return false;

    const QString newName = value.toString();
    if (newName.isEmpty() || newName == row.name)
        return false;

    emit renameRequested(index.row(), newName);
    return false;
}

QVariant PanelModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || section < 0 || section >= m_visibleColumns.size())
        return {};
    const ColumnDef &col = m_visibleColumns.at(section);
    if (role == Qt::DisplayRole)
        return col.title;
    if (role == Qt::TextAlignmentRole)
        return static_cast<int>(col.alignment);
    return {};
}

Qt::ItemFlags PanelModel::flags(const QModelIndex &index) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size())
        return Qt::ItemIsDropEnabled;

    const PanelRow &row = m_rows.at(index.row());
    Qt::ItemFlags f = Qt::ItemIsEnabled | Qt::ItemIsSelectable;

    if (!row.isParentDotDot)
    {
        f |= Qt::ItemIsDragEnabled;
        if (row.isDir)
            f |= Qt::ItemIsDropEnabled;
        if (index.column() == 0 && m_mode != FolderMode::Root && !row.isVirtualDir)
            f |= Qt::ItemIsEditable;
    }
    return f;
}

void PanelModel::sort(int column, Qt::SortOrder order)
{
    if (column < 0 || column >= m_visibleColumns.size())
        return;

    m_sortPropId = m_visibleColumns.at(column).propId;
    m_sortAscending = (order == Qt::AscendingOrder);
    m_needSaveColumns = true;

    emit layoutAboutToBeChanged();
    applySort();
    emit layoutChanged();
}

QStringList PanelModel::mimeTypes() const
{
    return {
        QStringLiteral("text/uri-list"),
        QString::fromLatin1(kMimeTypeInternalDrag)
    };
}

QMimeData *PanelModel::mimeData(const QModelIndexList &indexes) const
{
    QList<int> rows;
    for (const QModelIndex &idx : indexes)
    {
        if (idx.isValid() && idx.column() == 0 && idx.row() >= 0 && idx.row() < m_rows.size())
        {
            if (!m_rows.at(idx.row()).isParentDotDot && !rows.contains(idx.row()))
                rows.append(idx.row());
        }
    }
    if (rows.isEmpty())
        return nullptr;

    auto *mime = new QMimeData();
    QList<QUrl> urls;
    QByteArray payload;
    QDataStream ds(&payload, QIODevice::WriteOnly);
    ds << m_sourcePanelId << static_cast<int>(m_mode) << m_currentDirPath << static_cast<int>(rows.size());

    for (int r : rows)
    {
        const PanelRow &pr = m_rows.at(r);
        ds << pr.archiveIndex << pr.name << pr.fullPath << pr.relativePath << pr.isDir;
        if (m_mode == FolderMode::FileSystem || m_mode == FolderMode::Root)
        {
            if (!pr.fullPath.isEmpty())
                urls.append(QUrl::fromLocalFile(pr.fullPath));
        }
    }

    if (!urls.isEmpty())
        mime->setUrls(urls);
    mime->setData(QString::fromLatin1(kMimeTypeInternalDrag), payload);
    return mime;
}

Qt::DropActions PanelModel::supportedDragActions() const
{
    if (m_mode == FolderMode::FileSystem)
        return Qt::CopyAction | Qt::MoveAction;
    return Qt::CopyAction;
}

void PanelModel::setSourcePanelId(int panelId)
{
    m_sourcePanelId = panelId;
}

void PanelModel::loadRoot(const QList<Core::DriveEntry> &drives)
{
    saveColumnState();
    beginResetModel();

    m_mode = FolderMode::Root;
    m_currentDirPath.clear();
    m_flatMode = false;
    m_rows.clear();

    setupColumnsForMode(QStringLiteral("RootFolder"), rootPropIds());

    int idx = 0;
    for (const Core::DriveEntry &de : drives)
    {
        PanelRow row;
        row.originalIndex = idx++;
        row.isDir = true;
        row.name = de.name.isEmpty() ? de.path : de.name;
        row.fullPath = de.path;
        row.relativePath = de.path;
        row.driveDevice = de.device;
        row.driveFsType = de.fileSystemType;
        row.driveLabel = de.volumeLabel;
        row.driveTotalBytes = de.totalBytes;
        row.driveFreeBytes = de.freeBytes;
        row.driveIsReadOnly = de.isReadOnly;
        row.driveIsRemovable = de.isRemovable;
        row.driveIsRoot = de.isRoot;
        row.size = de.totalBytes;
        row.sizeDefined = de.totalBytes > 0;
        m_rows.append(row);
    }

    endResetModel();
}

void PanelModel::loadFileSystem(const QString &dirPath,
                                const QList<Core::LocalFileEntry> &entries,
                                bool showDots,
                                bool flatMode)
{
    saveColumnState();
    beginResetModel();

    m_mode = FolderMode::FileSystem;
    m_currentDirPath = dirPath;
    m_flatMode = flatMode;
    m_rows.clear();

    setupColumnsForMode(QStringLiteral("FSFolder"), fsPropIds());

    // Ensure Prefix visibility tracks flatMode unless user explicitly customized it
    for (ColumnDef &col : m_allColumns)
    {
        if (col.propId == kpidPrefix)
            col.visible = flatMode;
    }
    rebuildVisibleColumns();

    int origIdx = 0;
    if (showDots)
    {
        PanelRow dotRow;
        dotRow.isParentDotDot = true;
        dotRow.isDir = true;
        dotRow.name = QStringLiteral("..");
        dotRow.originalIndex = -1;
        m_rows.append(dotRow);
    }

    m_rows.reserve(m_rows.size() + entries.size());
    for (const Core::LocalFileEntry &e : entries)
    {
        PanelRow row;
        row.originalIndex = origIdx++;
        row.isDir = e.isDir;
        row.isSymLink = e.isSymLink;
        row.name = e.name;
        row.fullPath = e.fullPath;
        row.relativePath = e.relativePath.isEmpty() ? e.name : e.relativePath;
        if (flatMode && row.relativePath.size() > row.name.size())
        {
            const int cut = row.relativePath.size() - row.name.size();
            row.prefix = row.relativePath.left(cut);
        }
        row.extension = e.extension;
        row.size = e.size;
        row.sizeDefined = !e.isDir;
        row.packedSize = e.allocatedSize;
        row.packedSizeDefined = !e.isDir && e.allocatedSize > 0;
        row.mTime = e.mTime;
        row.cTime = e.cTime;
        row.aTime = e.aTime;
        row.posixAttributes = e.posixMode;
        row.posixAttributesDefined = e.posixMode != 0;
        row.user = e.ownerName;
        row.group = e.groupName;
        row.symLinkTarget = e.symLinkTarget;
        row.inode = e.inode;
        row.numLinks = e.numLinks;
        m_rows.append(row);
    }

    applySort();
    endResetModel();
}

void PanelModel::loadArchive(const QString &archiveTypeId,
                             const QString &archiveDirPath,
                             const QList<Core::ArchiveItem> &items,
                             bool showDots,
                             bool flatMode)
{
    saveColumnState();
    beginResetModel();

    m_mode = FolderMode::Archive;
    m_currentDirPath = archiveDirPath;
    m_flatMode = flatMode;
    m_rows.clear();

    const QString viewId = archiveTypeId.isEmpty()
                               ? QStringLiteral("7-Zip.Archive")
                               : QStringLiteral("7-Zip.%1").arg(archiveTypeId);
    setupColumnsForMode(viewId, archivePropIds());

    for (ColumnDef &col : m_allColumns)
    {
        if (col.propId == kpidPrefix)
            col.visible = flatMode;
    }
    rebuildVisibleColumns();

    int origIdx = 0;
    if (showDots)
    {
        PanelRow dotRow;
        dotRow.isParentDotDot = true;
        dotRow.isDir = true;
        dotRow.name = QStringLiteral("..");
        dotRow.originalIndex = -1;
        m_rows.append(dotRow);
    }

    m_rows.reserve(m_rows.size() + items.size());
    for (const Core::ArchiveItem &it : items)
    {
        PanelRow row;
        row.originalIndex = origIdx++;
        row.archiveIndex = it.index;
        row.isDir = it.isDir;
        row.isDeleted = it.isDeleted;
        row.isEncrypted = it.isEncrypted;
        row.isSymLink = it.isSymLink;
        row.isHardLink = it.isHardLink;
        row.isVirtualDir = it.isVirtualDir;
        row.isAnti = it.isAnti;
        row.isAltStream = it.isAltStream;

        row.name = it.name;
        row.fullPath = it.path;
        row.relativePath = it.path;
        if (flatMode)
        {
            QString rel = it.path;
            if (!archiveDirPath.isEmpty())
            {
                QString pfx = archiveDirPath;
                if (!pfx.endsWith(QLatin1Char('/')))
                    pfx += QLatin1Char('/');
                if (rel.startsWith(pfx))
                    rel = rel.mid(pfx.size());
            }
            row.relativePath = rel;
            const int slash = rel.lastIndexOf(QLatin1Char('/'));
            if (slash >= 0)
                row.prefix = rel.left(slash + 1);
        }
        row.extension = it.extension;
        row.size = it.size;
        row.sizeDefined = it.sizeDefined;
        row.packedSize = it.packedSize;
        row.packedSizeDefined = it.packedSizeDefined;
        row.mTime = it.mTimeDefined ? it.mTime : QDateTime();
        row.cTime = it.cTimeDefined ? it.cTime : QDateTime();
        row.aTime = it.aTimeDefined ? it.aTime : QDateTime();
        row.crc = it.crc;
        row.crcDefined = it.crcDefined;
        row.attributes = it.attributes;
        row.attributesDefined = it.attributesDefined;
        row.posixAttributes = it.posixAttributes;
        row.posixAttributesDefined = it.posixAttributesDefined;
        row.method = it.method;
        row.hostOS = it.hostOS;
        row.user = it.user;
        row.group = it.group;
        row.comment = it.comment;
        row.symLinkTarget = it.symLinkTarget;
        row.hardLinkTarget = it.hardLinkTarget;
        row.offset = it.offset;
        row.blockIndex = it.blockIndex;
        row.volumeIndex = it.volumeIndex;
        row.numSubDirs = it.numSubDirs;
        row.numSubFiles = it.numSubFiles;
        m_rows.append(row);
    }

    applySort();
    endResetModel();
}

const PanelRow *PanelModel::rowAt(int row) const
{
    if (row < 0 || row >= m_rows.size())
        return nullptr;
    return &m_rows.at(row);
}

int PanelModel::rowCountExcludingDotDot() const
{
    if (!m_rows.isEmpty() && m_rows.first().isParentDotDot)
        return m_rows.size() - 1;
    return m_rows.size();
}

int PanelModel::findRowByNameOrRelPath(const QString &target) const
{
    if (target.isEmpty())
        return -1;
    for (int i = 0; i < m_rows.size(); ++i)
    {
        const PanelRow &r = m_rows.at(i);
        if (r.relativePath == target || r.name == target || r.fullPath == target)
            return i;
    }
    return -1;
}

void PanelModel::setCalculatedDirSize(int row, quint64 totalBytes)
{
    if (row < 0 || row >= m_rows.size())
        return;
    PanelRow &r = m_rows[row];
    r.calculatedSizeDefined = true;
    r.calculatedSize = totalBytes;
    const int sizeCol = [&]() {
        for (int c = 0; c < m_visibleColumns.size(); ++c)
            if (m_visibleColumns.at(c).propId == kpidSize)
                return c;
        return -1;
    }();
    if (sizeCol >= 0)
    {
        const QModelIndex idx = index(row, sizeCol);
        emit dataChanged(idx, idx, {Qt::DisplayRole});
    }
}

void PanelModel::setTimestampPrecision(Z7Qt::TimestampPrecision precision)
{
    if (m_timePrecision == precision)
        return;
    m_timePrecision = precision;
    if (!m_rows.isEmpty() && !m_visibleColumns.isEmpty())
        emit dataChanged(index(0, 0), index(m_rows.size() - 1, m_visibleColumns.size() - 1), {Qt::DisplayRole});
}

void PanelModel::setShowUtc(bool showUtc)
{
    if (m_showUtc == showUtc)
        return;
    m_showUtc = showUtc;
    if (!m_rows.isEmpty() && !m_visibleColumns.isEmpty())
        emit dataChanged(index(0, 0), index(m_rows.size() - 1, m_visibleColumns.size() - 1), {Qt::DisplayRole});
}

void PanelModel::setShowRealFileIcons(bool showReal)
{
    if (m_showRealFileIcons == showReal)
        return;
    m_showRealFileIcons = showReal;
    m_iconCache.clear();
    if (!m_rows.isEmpty())
        emit dataChanged(index(0, 0), index(m_rows.size() - 1, 0), {Qt::DecorationRole});
}

void PanelModel::setAlternativeSelection(bool enabled)
{
    if (m_alternativeSelection == enabled)
        return;
    m_alternativeSelection = enabled;
    if (!m_rows.isEmpty() && !m_visibleColumns.isEmpty())
        emit dataChanged(index(0, 0), index(m_rows.size() - 1, m_visibleColumns.size() - 1), {Qt::BackgroundRole});
}

void PanelModel::setAltSelected(int row, bool selected)
{
    if (row < 0 || row >= m_rows.size() || m_rows.at(row).isParentDotDot)
        return;
    if (m_rows[row].altSelected == selected)
        return;
    m_rows[row].altSelected = selected;
    if (!m_visibleColumns.isEmpty())
        emit dataChanged(index(row, 0), index(row, m_visibleColumns.size() - 1), {Qt::BackgroundRole});
}

void PanelModel::toggleAltSelected(int row)
{
    if (row < 0 || row >= m_rows.size() || m_rows.at(row).isParentDotDot)
        return;
    setAltSelected(row, !m_rows.at(row).altSelected);
}

void PanelModel::clearAltSelection()
{
    selectAllAlt(false);
}

void PanelModel::selectAllAlt(bool selected)
{
    bool changed = false;
    for (int i = 0; i < m_rows.size(); ++i)
    {
        if (m_rows.at(i).isParentDotDot)
            continue;
        if (m_rows[i].altSelected != selected)
        {
            m_rows[i].altSelected = selected;
            changed = true;
        }
    }
    if (changed && !m_rows.isEmpty() && !m_visibleColumns.isEmpty())
        emit dataChanged(index(0, 0), index(m_rows.size() - 1, m_visibleColumns.size() - 1), {Qt::BackgroundRole});
}

void PanelModel::invertAltSelection()
{
    for (int i = 0; i < m_rows.size(); ++i)
    {
        if (!m_rows.at(i).isParentDotDot)
            m_rows[i].altSelected = !m_rows.at(i).altSelected;
    }
    if (!m_rows.isEmpty() && !m_visibleColumns.isEmpty())
        emit dataChanged(index(0, 0), index(m_rows.size() - 1, m_visibleColumns.size() - 1), {Qt::BackgroundRole});
}

QList<int> PanelModel::altSelectedRows() const
{
    QList<int> res;
    for (int i = 0; i < m_rows.size(); ++i)
    {
        if (!m_rows.at(i).isParentDotDot && m_rows.at(i).altSelected)
            res.append(i);
    }
    return res;
}

void PanelModel::setColumnVisible(quint32 propId, bool visible)
{
    if (propId == kpidName)
        return; // Name column is always visible

    bool changed = false;
    for (ColumnDef &col : m_allColumns)
    {
        if (col.propId == propId && col.visible != visible)
        {
            col.visible = visible;
            changed = true;
            break;
        }
    }
    if (!changed)
        return;

    m_needSaveColumns = true;
    if (!visible && m_sortPropId == propId)
    {
        m_sortPropId = kpidName;
        m_sortAscending = true;
    }

    beginResetModel();
    rebuildVisibleColumns();
    applySort();
    endResetModel();
}

void PanelModel::updateColumnLayoutFromView(int visibleIdx, int width, int visualOrder)
{
    if (visibleIdx < 0 || visibleIdx >= m_visibleColumns.size())
        return;
    const quint32 propId = m_visibleColumns.at(visibleIdx).propId;
    m_visibleColumns[visibleIdx].width = qMax(24, width);
    m_visibleColumns[visibleIdx].order = visualOrder;
    for (ColumnDef &col : m_allColumns)
    {
        if (col.propId == propId)
        {
            col.width = qMax(24, width);
            col.order = visualOrder;
            break;
        }
    }
    m_needSaveColumns = true;
}

void PanelModel::saveColumnState() const
{
    if (!m_needSaveColumns || m_viewTypeId.isEmpty())
        return;

    Core::ListViewColumnsState st;
    st.loaded = true;
    st.sortPropId = m_sortPropId;
    st.ascending = m_sortAscending;

    QList<ColumnDef> sorted = m_allColumns;
    std::sort(sorted.begin(), sorted.end(), [](const ColumnDef &a, const ColumnDef &b) {
        if (a.visible != b.visible)
            return a.visible > b.visible;
        return a.order < b.order;
    });

    for (const ColumnDef &col : sorted)
    {
        Core::ColumnState cs;
        cs.propId = col.propId;
        cs.visible = col.visible;
        cs.width = static_cast<quint32>(qMax(24, col.width));
        st.columns.append(cs);
    }
    Core::SettingsService::instance().setListViewState(m_viewTypeId, st);
}

void PanelModel::sortByPropId(quint32 propId, bool toggleIfSame)
{
    if (propId == m_sortPropId && toggleIfSame)
    {
        m_sortAscending = !m_sortAscending;
    }
    else
    {
        m_sortPropId = propId;
        switch (propId)
        {
        case kpidSize:
        case kpidPackSize:
        case kpidCTime:
        case kpidATime:
        case kpidMTime:
        case kpidChangeTime:
        case kpidTotalSize:
        case kpidFreeSpace:
            m_sortAscending = false;
            break;
        default:
            m_sortAscending = true;
            break;
        }
    }
    m_needSaveColumns = true;

    emit layoutAboutToBeChanged();
    applySort();
    emit layoutChanged();
}

int PanelModel::sortColumnIndex() const
{
    for (int i = 0; i < m_visibleColumns.size(); ++i)
    {
        if (m_visibleColumns.at(i).propId == m_sortPropId)
            return i;
    }
    return -1;
}

SelectionSummary PanelModel::computeSummary(const QList<int> &selectedRows, int focusedRow) const
{
    SelectionSummary sum;
    sum.totalCount = rowCountExcludingDotDot();

    for (int r : selectedRows)
    {
        if (r < 0 || r >= m_rows.size())
            continue;
        const PanelRow &row = m_rows.at(r);
        if (row.isParentDotDot)
            continue;
        sum.selectedCount++;
        if (row.calculatedSizeDefined)
            sum.selectedBytes += row.calculatedSize;
        else if (row.sizeDefined)
            sum.selectedBytes += row.size;
    }

    if (focusedRow >= 0 && focusedRow < m_rows.size())
    {
        const PanelRow &frow = m_rows.at(focusedRow);
        if (!frow.isParentDotDot)
        {
            if (frow.calculatedSizeDefined)
            {
                sum.focusedHasSize = true;
                sum.focusedSize = frow.calculatedSize;
            }
            else if (frow.sizeDefined)
            {
                sum.focusedHasSize = true;
                sum.focusedSize = frow.size;
            }
            if (frow.mTime.isValid())
                sum.focusedMTime = Z7Qt::formatDateTime(frow.mTime, m_timePrecision, m_showUtc);
        }
    }

    return sum;
}

int PanelModel::compareNaturalNames(const QString &a, const QString &b)
{
    int ia = 0;
    int ib = 0;
    const int na = a.size();
    const int nb = b.size();

    while (ia < na || ib < nb)
    {
        const QChar ca = (ia < na) ? a.at(ia) : QChar();
        const QChar cb = (ib < nb) ? b.at(ib) : QChar();

        const bool da = (ca >= QLatin1Char('0') && ca <= QLatin1Char('9'));
        const bool db = (cb >= QLatin1Char('0') && cb <= QLatin1Char('9'));
        if (da && db)
        {
            while (ia < na && a.at(ia) == QLatin1Char('0'))
                ++ia;
            while (ib < nb && b.at(ib) == QLatin1Char('0'))
                ++ib;

            int lenA = 0;
            while (ia + lenA < na && a.at(ia + lenA) >= QLatin1Char('0') && a.at(ia + lenA) <= QLatin1Char('9'))
                ++lenA;
            int lenB = 0;
            while (ib + lenB < nb && b.at(ib + lenB) >= QLatin1Char('0') && b.at(ib + lenB) <= QLatin1Char('9'))
                ++lenB;

            if (lenA != lenB)
                return (lenA < lenB) ? -1 : 1;

            for (int k = 0; k < lenA; ++k)
            {
                const QChar d1 = a.at(ia + k);
                const QChar d2 = b.at(ib + k);
                if (d1 != d2)
                    return (d1 < d2) ? -1 : 1;
            }
            ia += lenA;
            ib += lenB;
            continue;
        }

        if (ia >= na)
            return -1;
        if (ib >= nb)
            return 1;

        ++ia;
        ++ib;
        if (ca != cb)
        {
            const QChar ua = ca.toUpper();
            const QChar ub = cb.toUpper();
            if (ua != ub)
                return (ua < ub) ? -1 : 1;
        }
    }
    return 0;
}

void PanelModel::setupColumnsForMode(const QString &viewTypeId, const QList<quint32> &propIds)
{
    m_viewTypeId = viewTypeId;
    m_allColumns.clear();
    m_needSaveColumns = false;

    const Core::ListViewColumnsState saved = Core::SettingsService::instance().listViewState(viewTypeId);

    int order = 0;
    for (quint32 pid : propIds)
    {
        ColumnDef def;
        def.propId = pid;
        def.title = Z7Qt::propertyName(pid);
        def.visible = defaultColumnVisibleForMode(m_mode, pid, m_flatMode);
        def.width = Z7Qt::defaultColumnWidth(pid);
        if (pid == kpidName)
            def.width = (m_mode == FolderMode::Archive) ? 162 : 205;
        else if (pid == kpidSize)
            def.width = (m_mode == FolderMode::Archive) ? 76 : 88;
        else if (pid == kpidPackSize)
            def.width = 104;
        else if (Z7Qt::isTimeProperty(pid))
            def.width = 134;
        else if (pid == kpidPosixAttrib || pid == kpidAttrib)
            def.width = 92;
        def.order = order++;
        def.alignment = alignmentForProp(pid);
        m_allColumns.append(def);
    }

    if (saved.loaded)
    {
        int savedOrder = 0;
        for (const Core::ColumnState &cs : saved.columns)
        {
            for (ColumnDef &def : m_allColumns)
            {
                if (def.propId == cs.propId)
                {
                    def.visible = (cs.propId == kpidName) ? true : cs.visible;
                    if (cs.width >= 24)
                        def.width = static_cast<int>(cs.width);
                    def.order = savedOrder++;
                    break;
                }
            }
        }
        m_sortPropId = saved.sortPropId;
        m_sortAscending = saved.ascending;
    }
    else
    {
        m_sortPropId = (m_mode == FolderMode::Root) ? kpidNoProperty : kpidName;
        m_sortAscending = true;
    }

    rebuildVisibleColumns();
}

void PanelModel::rebuildVisibleColumns()
{
    m_visibleColumns.clear();
    for (const ColumnDef &col : m_allColumns)
    {
        if (col.visible)
            m_visibleColumns.append(col);
    }
    std::sort(m_visibleColumns.begin(), m_visibleColumns.end(), [](const ColumnDef &a, const ColumnDef &b) {
        if (a.propId == kpidName && b.propId != kpidName)
            return true;
        if (b.propId == kpidName && a.propId != kpidName)
            return false;
        return a.order < b.order;
    });
}

void PanelModel::applySort()
{
    if (m_rows.size() <= 1)
        return;

    std::sort(m_rows.begin(), m_rows.end(), [this](const PanelRow &a, const PanelRow &b) {
        if (a.isParentDotDot != b.isParentDotDot)
            return a.isParentDotDot;

        if (m_mode != FolderMode::Root && a.isDir != b.isDir)
            return a.isDir;

        int cmp = 0;
        if (m_sortPropId == kpidNoProperty)
        {
            cmp = (a.originalIndex < b.originalIndex) ? -1 : (a.originalIndex > b.originalIndex ? 1 : 0);
        }
        else
        {
            cmp = compareRowsByProp(a, b, m_sortPropId);
            if (cmp == 0 && m_sortPropId != kpidName)
                cmp = compareNaturalNames(a.name, b.name);
            if (cmp == 0 && m_sortPropId != kpidPrefix)
                cmp = compareNaturalNames(a.prefix, b.prefix);
            if (cmp == 0)
                cmp = (a.originalIndex < b.originalIndex) ? -1 : (a.originalIndex > b.originalIndex ? 1 : 0);
        }
        return m_sortAscending ? (cmp < 0) : (cmp > 0);
    });
}

int PanelModel::compareRowsByProp(const PanelRow &a, const PanelRow &b, quint32 propId) const
{
    auto cmpU64 = [](quint64 x, quint64 y) -> int {
        return (x < y) ? -1 : (x > y ? 1 : 0);
    };
    auto cmpDt = [](const QDateTime &x, const QDateTime &y) -> int {
        if (x.isValid() != y.isValid())
            return x.isValid() ? 1 : -1;
        if (!x.isValid())
            return 0;
        const qint64 mx = x.toMSecsSinceEpoch();
        const qint64 my = y.toMSecsSinceEpoch();
        return (mx < my) ? -1 : (mx > my ? 1 : 0);
    };

    switch (propId)
    {
    case kpidName:
        return compareNaturalNames(a.name, b.name);
    case kpidExtension:
        return compareNaturalNames(extensionPart(a.name), extensionPart(b.name));
    case kpidSize:
        return cmpU64(a.calculatedSizeDefined ? a.calculatedSize : a.size,
                      b.calculatedSizeDefined ? b.calculatedSize : b.size);
    case kpidPackSize:
        return cmpU64(a.packedSize, b.packedSize);
    case kpidMTime:
        return cmpDt(a.mTime, b.mTime);
    case kpidCTime:
        return cmpDt(a.cTime, b.cTime);
    case kpidATime:
    case kpidChangeTime:
        return cmpDt(a.aTime, b.aTime);
    case kpidPosixAttrib:
        return cmpU64(a.posixAttributes, b.posixAttributes);
    case kpidAttrib:
        return cmpU64(a.attributes, b.attributes);
    case kpidCRC:
        return cmpU64(a.crc, b.crc);
    case kpidEncrypted:
        return (a.isEncrypted == b.isEncrypted) ? 0 : (a.isEncrypted ? 1 : -1);
    case kpidMethod:
        return compareNaturalNames(a.method, b.method);
    case kpidHostOS:
        return compareNaturalNames(a.hostOS, b.hostOS);
    case kpidUser:
        return compareNaturalNames(a.user, b.user);
    case kpidGroup:
        return compareNaturalNames(a.group, b.group);
    case kpidComment:
        return compareNaturalNames(a.comment, b.comment);
    case kpidPrefix:
        return compareNaturalNames(a.prefix, b.prefix);
    case kpidINode:
        return cmpU64(a.inode, b.inode);
    case kpidLinks:
        return cmpU64(a.numLinks, b.numLinks);
    case kpidOffset:
        return cmpU64(a.offset, b.offset);
    case kpidBlock:
        return cmpU64(a.blockIndex, b.blockIndex);
    case kpidVolumeIndex:
        return cmpU64(a.volumeIndex, b.volumeIndex);
    case kpidTotalSize:
        return cmpU64(a.driveTotalBytes, b.driveTotalBytes);
    case kpidFreeSpace:
        return cmpU64(a.driveFreeBytes, b.driveFreeBytes);
    case kpidFileSystem:
        return compareNaturalNames(a.driveFsType, b.driveFsType);
    case kpidVolumeName:
        return compareNaturalNames(a.driveLabel, b.driveLabel);
    case kpidLocalName:
        return compareNaturalNames(a.fullPath, b.fullPath);
    case kpidType:
        return compareNaturalNames(a.driveFsType, b.driveFsType);
    default:
        return compareNaturalNames(a.name, b.name);
    }
}

QString PanelModel::formatCellText(const PanelRow &row, quint32 propId) const
{
    if (row.isParentDotDot)
        return (propId == kpidName) ? QStringLiteral("..") : QString();

    if (m_mode == FolderMode::Root)
    {
        switch (propId)
        {
        case kpidName:
            return row.name;
        case kpidType:
            if (row.driveIsRoot)
                return QStringLiteral("Root");
            if (row.driveIsRemovable)
                return QStringLiteral("Removable");
            return row.driveFsType.isEmpty() ? QStringLiteral("Directory") : row.driveFsType;
        case kpidTotalSize:
            return row.driveTotalBytes > 0 ? Z7Qt::formatSize(row.driveTotalBytes) : QString();
        case kpidFreeSpace:
            return row.driveFreeBytes > 0 ? Z7Qt::formatSize(row.driveFreeBytes) : QString();
        case kpidFileSystem:
            return row.driveFsType;
        case kpidVolumeName:
            return row.driveLabel;
        case kpidLocalName:
            return row.fullPath;
        default:
            return {};
        }
    }

    switch (propId)
    {
    case kpidName:
        return Z7Qt::sanitizeDisplayName(row.name);
    case kpidExtension:
        return row.extension;
    case kpidSize:
        if (row.calculatedSizeDefined)
            return Z7Qt::formatSize(row.calculatedSize);
        if (row.isDir && !row.sizeDefined)
            return {};
        return row.sizeDefined ? Z7Qt::formatSize(row.size) : QString();
    case kpidPackSize:
        return row.packedSizeDefined ? Z7Qt::formatSize(row.packedSize) : QString();
    case kpidMTime:
        return Z7Qt::formatDateTime(row.mTime, m_timePrecision, m_showUtc);
    case kpidCTime:
        return Z7Qt::formatDateTime(row.cTime, m_timePrecision, m_showUtc);
    case kpidATime:
        return Z7Qt::formatDateTime(row.aTime, m_timePrecision, m_showUtc);
    case kpidChangeTime:
        return Z7Qt::formatDateTime(row.cTime, m_timePrecision, m_showUtc);
    case kpidPosixAttrib:
        return row.posixAttributesDefined ? Z7Qt::formatPosixMode(row.posixAttributes) : QString();
    case kpidAttrib:
        return row.attributesDefined ? Z7Qt::formatAttributes(row.attributes) : QString();
    case kpidCRC:
        return row.crcDefined ? Z7Qt::formatCrc32(row.crc) : QString();
    case kpidMethod:
        return row.method;
    case kpidEncrypted:
        return row.isEncrypted ? QStringLiteral("+") : QString();
    case kpidSolid:
        return QString();
    case kpidHostOS:
        return row.hostOS;
    case kpidUser:
        return row.user;
    case kpidGroup:
        return row.group;
    case kpidComment:
        return row.comment;
    case kpidSymLink:
    case kpidNtReparse:
        return row.symLinkTarget;
    case kpidHardLink:
        return row.hardLinkTarget;
    case kpidOffset:
        return row.offset > 0 ? Z7Qt::formatSize(row.offset) : QString();
    case kpidBlock:
        return (row.blockIndex > 0 && row.blockIndex != quint64(-1))
                   ? QString::number(row.blockIndex)
                   : QString();
    case kpidVolumeIndex:
        return row.volumeIndex > 0 ? QString::number(row.volumeIndex) : QString();
    case kpidINode:
        return row.inode > 0 ? Z7Qt::formatINode(row.inode) : QString();
    case kpidLinks:
        return row.numLinks > 0 ? Z7Qt::formatSize(row.numLinks) : QString();
    case kpidPrefix:
        return row.prefix;
    default:
        return {};
    }
}

void PanelModel::invalidateIcons()
{
    m_iconCache.clear();
    if (!m_rows.isEmpty())
    {
        emit dataChanged(index(0, 0),
                         index(m_rows.size() - 1, 0),
                         {Qt::DecorationRole, Qt::ForegroundRole, Qt::BackgroundRole});
    }
}

QIcon PanelModel::iconForRow(const PanelRow &row) const
{
    const bool dark = UI::AppTheme::isDarkActive();
    const QString themeTag = dark ? QStringLiteral("d:") : QStringLiteral("l:");

    if (row.isParentDotDot)
    {
        const QString key = themeTag + QStringLiteral("__dotdot__");
        auto it = m_iconCache.constFind(key);
        if (it != m_iconCache.constEnd())
            return it.value();
        QIcon ic = UI::ModernIcons::navIcon(UI::NavActionIcon::Up, dark);
        m_iconCache.insert(key, ic);
        return ic;
    }

    if (m_mode == FolderMode::Root)
    {
        UI::NavActionIcon nav = UI::NavActionIcon::DriveDisk;
        QString keySuffix = QStringLiteral("__drive_hd__");
        if (row.driveIsRoot)
        {
            nav = UI::NavActionIcon::DriveRoot;
            keySuffix = QStringLiteral("__drive_root__");
        }
        else if (row.fullPath == QDir::homePath())
        {
            nav = UI::NavActionIcon::Home;
            keySuffix = QStringLiteral("__drive_home__");
        }
        else if (row.driveIsRemovable)
        {
            nav = UI::NavActionIcon::DriveRemovable;
            keySuffix = QStringLiteral("__drive_rem__");
        }

        const QString key = themeTag + keySuffix;
        auto it = m_iconCache.constFind(key);
        if (it != m_iconCache.constEnd())
            return it.value();
        QIcon ic = UI::ModernIcons::navIcon(nav, dark);
        m_iconCache.insert(key, ic);
        return ic;
    }

    const QString ext = row.extension.toLower();
    const QString key = QStringLiteral("%1%2:%3:%4:%5")
                            .arg(themeTag,
                                 row.isDir ? QStringLiteral("D") : QStringLiteral("F"),
                                 row.isSymLink ? QStringLiteral("L") : QStringLiteral("-"),
                                 row.isEncrypted ? QStringLiteral("E") : QStringLiteral("-"),
                                 ext);
    auto it = m_iconCache.constFind(key);
    if (it != m_iconCache.constEnd())
        return it.value();

    QIcon ic = UI::ModernIcons::fileTypeIcon(ext, row.isDir, row.isSymLink, row.isEncrypted, dark);
    m_iconCache.insert(key, ic);
    return ic;
}

} // namespace FM
} // namespace SevenZip
