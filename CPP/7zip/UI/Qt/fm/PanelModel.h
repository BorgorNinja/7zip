// SPDX-License-Identifier: LGPL-2.1-or-later
// Copyright (C) 1999-2026 Igor Pavlov and Qt6 Linux Port contributors
// Modified 2026-12-24 / 2026-12-25: Qt6 GUI modernization, theming, and UI fixes.

#ifndef Z7FM_PANEL_MODEL_H
#define Z7FM_PANEL_MODEL_H

#include "CoreTypes.h"
#include "FormatHelpers.h"
#include "SettingsService.h"

#include <QAbstractTableModel>
#include <QFileIconProvider>
#include <QHash>
#include <QIcon>
#include <QMimeData>
#include <QMimeDatabase>
#include <QVector>

namespace SevenZip {
namespace FM {

enum class FolderMode
{
    Root = 0,
    FileSystem,
    Archive
};

struct PanelRow
{
    bool isParentDotDot = false;
    bool isDir = false;
    bool isDeleted = false;
    bool isEncrypted = false;
    bool isSymLink = false;
    bool isHardLink = false;
    bool isVirtualDir = false;
    bool isAnti = false;
    bool isAltStream = false;

    quint32 archiveIndex = 0;
    int originalIndex = 0;

    QString name;
    QString fullPath;
    QString relativePath;
    QString prefix;
    QString extension;

    quint64 size = 0;
    bool sizeDefined = false;
    quint64 packedSize = 0;
    bool packedSizeDefined = false;

    QDateTime mTime;
    QDateTime cTime;
    QDateTime aTime;

    quint32 crc = 0;
    bool crcDefined = false;
    quint32 attributes = 0;
    bool attributesDefined = false;
    quint32 posixAttributes = 0;
    bool posixAttributesDefined = false;

    QString method;
    QString hostOS;
    QString user;
    QString group;
    QString comment;
    QString symLinkTarget;
    QString hardLinkTarget;

    quint64 offset = 0;
    quint64 blockIndex = 0;
    quint32 volumeIndex = 0;
    quint64 inode = 0;
    quint64 numLinks = 0;
    quint32 numSubDirs = 0;
    quint32 numSubFiles = 0;

    // Root/drive fields
    QString driveDevice;
    QString driveFsType;
    QString driveLabel;
    quint64 driveTotalBytes = 0;
    quint64 driveFreeBytes = 0;
    bool driveIsReadOnly = false;
    bool driveIsRemovable = false;
    bool driveIsRoot = false;

    // Calculated size (e.g., F3 on a directory)
    bool calculatedSizeDefined = false;
    quint64 calculatedSize = 0;

    // Alternative selection state
    bool altSelected = false;
};

struct ColumnDef
{
    quint32 propId = 0;
    QString title;
    bool visible = true;
    int width = 100;
    int order = 0;
    Qt::Alignment alignment = Qt::AlignLeft | Qt::AlignVCenter;
};

struct SelectionSummary
{
    int selectedCount = 0;
    int totalCount = 0;
    quint64 selectedBytes = 0;
    bool focusedHasSize = false;
    quint64 focusedSize = 0;
    QString focusedMTime;
};

class PanelModel : public QAbstractTableModel
{
    Q_OBJECT

public:
    static constexpr const char *kMimeTypeInternalDrag = "application/x-7zfm-panel-items";

    explicit PanelModel(QObject *parent = nullptr);
    ~PanelModel() override = default;

    // QAbstractItemModel interface
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    bool setData(const QModelIndex &index, const QVariant &value, int role = Qt::EditRole) override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override;

    QStringList mimeTypes() const override;
    QMimeData *mimeData(const QModelIndexList &indexes) const override;
    Qt::DropActions supportedDragActions() const override;

    // Population
    void setSourcePanelId(int panelId);
    int sourcePanelId() const { return m_sourcePanelId; }

    void loadRoot(const QList<Core::DriveEntry> &drives);
    void loadFileSystem(const QString &dirPath,
                        const QList<Core::LocalFileEntry> &entries,
                        bool showDots,
                        bool flatMode);
    void loadArchive(const QString &archiveTypeId,
                     const QString &archiveDirPath,
                     const QList<Core::ArchiveItem> &items,
                     bool showDots,
                     bool flatMode);

    FolderMode folderMode() const { return m_mode; }
    QString viewTypeId() const { return m_viewTypeId; }
    bool isFlatMode() const { return m_flatMode; }

    const PanelRow *rowAt(int row) const;
    int rowCountExcludingDotDot() const;
    int findRowByNameOrRelPath(const QString &target) const;
    void setCalculatedDirSize(int row, quint64 totalBytes);

    // Display settings
    void setTimestampPrecision(Z7Qt::TimestampPrecision precision);
    Z7Qt::TimestampPrecision timestampPrecision() const { return m_timePrecision; }

    void setShowUtc(bool showUtc);
    bool showUtc() const { return m_showUtc; }

    void setShowRealFileIcons(bool showReal);
    bool showRealFileIcons() const { return m_showRealFileIcons; }
    void invalidateIcons();

    void setAlternativeSelection(bool enabled);
    bool isAlternativeSelection() const { return m_alternativeSelection; }

    // Alternative selection manipulation
    void setAltSelected(int row, bool selected);
    void toggleAltSelected(int row);
    void clearAltSelection();
    void selectAllAlt(bool selected);
    void invertAltSelection();
    QList<int> altSelectedRows() const;

    // Column management
    const QList<ColumnDef> &allColumns() const { return m_allColumns; }
    const QList<ColumnDef> &visibleColumns() const { return m_visibleColumns; }
    void setColumnVisible(quint32 propId, bool visible);
    void updateColumnLayoutFromView(int visibleIdx, int width, int visualOrder);
    void saveColumnState() const;

    // Sorting
    void sortByPropId(quint32 propId, bool toggleIfSame = true);
    quint32 sortPropId() const { return m_sortPropId; }
    bool sortAscending() const { return m_sortAscending; }
    int sortColumnIndex() const;

    // Summary helper
    SelectionSummary computeSummary(const QList<int> &selectedRows, int focusedRow) const;

    static int compareNaturalNames(const QString &a, const QString &b);

signals:
    void renameRequested(int row, const QString &newName);

private:
    void setupColumnsForMode(const QString &viewTypeId, const QList<quint32> &propIds);
    void rebuildVisibleColumns();
    void applySort();
    QString formatCellText(const PanelRow &row, quint32 propId) const;
    QIcon iconForRow(const PanelRow &row) const;
    int compareRowsByProp(const PanelRow &a, const PanelRow &b, quint32 propId) const;

    int m_sourcePanelId = 0;
    FolderMode m_mode = FolderMode::FileSystem;
    QString m_viewTypeId;
    QString m_currentDirPath;
    bool m_flatMode = false;

    QList<PanelRow> m_rows;
    QList<ColumnDef> m_allColumns;
    QList<ColumnDef> m_visibleColumns;
    bool m_needSaveColumns = false;

    quint32 m_sortPropId = 4; // kpidName
    bool m_sortAscending = true;

    Z7Qt::TimestampPrecision m_timePrecision = Z7Qt::TimestampPrecision::Minute;
    bool m_showUtc = false;
    bool m_showRealFileIcons = true;
    bool m_alternativeSelection = false;

    mutable QFileIconProvider m_iconProvider;
    mutable QMimeDatabase m_mimeDb;
    mutable QHash<QString, QIcon> m_iconCache;
};

} // namespace FM
} // namespace SevenZip

#endif // Z7FM_PANEL_MODEL_H
