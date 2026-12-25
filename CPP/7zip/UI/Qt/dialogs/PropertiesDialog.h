#pragma once

#include "core/CoreTypes.h"

#include <QDialog>
#include <QList>
#include <QString>

class QTreeWidget;
class QTreeWidgetItem;

namespace SevenZip {
namespace UI {

/// Item/archive/file Properties dialog matching upstream CPanel::Properties() behavior.
class PropertiesDialog : public QDialog
{
    Q_OBJECT

public:
    explicit PropertiesDialog(QWidget *parent = nullptr);
    ~PropertiesDialog() override = default;

    void setTitle(const QString &title);
    void clear();

    void addProperty(const QString &name, const QString &value);
    void addSeparator();

    void setProperties(const QList<Core::ArchiveProperty> &properties);
    void setArchiveInfo(const Core::ArchiveInfo &info,
                        const QList<Core::ArchiveProperty> &itemProperties = {});
    void appendArchiveInfo(const Core::ArchiveInfo &info);
    void setArchiveItem(const Core::ArchiveItem &item,
                        const QList<Core::ArchiveProperty> &extraProperties = {},
                        const Core::ArchiveInfo *archiveInfo = nullptr);
    void setLocalFileEntry(const Core::LocalFileEntry &entry,
                           const QList<Core::ArchiveProperty> &extraProperties = {});
    void setMultiSelectionSummary(int selectedCount,
                                  quint64 numDirs,
                                  quint64 numFiles,
                                  quint64 unpackedSize,
                                  quint64 packedSize = 0,
                                  bool hasPackedSize = false);

private slots:
    void onItemActivated(QTreeWidgetItem *item, int column);

private:
    void addArchiveInfoSection(const Core::ArchiveInfo &info);

    QTreeWidget *m_tree = nullptr;
};

} // namespace UI
} // namespace SevenZip
