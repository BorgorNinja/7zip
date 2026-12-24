#include "PropertiesDialog.h"
#include "DialogUtils.h"
#include "EditDialog.h"

#include "common/FormatHelpers.h"
#include "common/PropertyNames.h"

#include <QDialogButtonBox>
#include <QHeaderView>
#include <QPushButton>
#include <QShortcut>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace SevenZip {
namespace UI {

PropertiesDialog::PropertiesDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Properties"));
    setModal(true);
    resize(720, 460);
    setMinimumSize(680, 400);
    applySevenZipIcon(this);

    auto *layout = new QVBoxLayout(this);

    m_tree = new QTreeWidget(this);
    m_tree->setColumnCount(2);
    m_tree->setHeaderLabels({tr("Property"), tr("Value")});
    m_tree->setRootIsDecorated(false);
    m_tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_tree->setAllColumnsShowFocus(true);
    m_tree->setAlternatingRowColors(true);
    m_tree->header()->setStretchLastSection(true);
    layout->addWidget(m_tree, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    QPushButton *copyAllBtn = buttons->addButton(tr("Copy"), QDialogButtonBox::ActionRole);
    connect(copyAllBtn, &QPushButton::clicked, this, [this]() {
        copyTreeRowsToClipboard(m_tree, true);
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::accept);
    layout->addWidget(buttons);

    connect(m_tree, &QTreeWidget::itemActivated, this, &PropertiesDialog::onItemActivated);

    auto *copyShortcut = new QShortcut(QKeySequence::Copy, m_tree);
    connect(copyShortcut, &QShortcut::activated, this, [this]() {
        copyTreeRowsToClipboard(m_tree, false);
    });
    auto *selectAllShortcut = new QShortcut(QKeySequence::SelectAll, m_tree);
    connect(selectAllShortcut, &QShortcut::activated, this, [this]() {
        m_tree->selectAll();
    });
}

void PropertiesDialog::setTitle(const QString &title)
{
    setWindowTitle(title);
}

void PropertiesDialog::clear()
{
    m_tree->clear();
}

void PropertiesDialog::addProperty(const QString &name, const QString &value)
{
    auto *item = new QTreeWidgetItem(m_tree);
    item->setText(0, name);
    QString display = value;
    if (display.size() > 1024)
        display = display.left(1024) + QStringLiteral(" ...");
    display.replace(QStringLiteral("\r\n"), QStringLiteral(" "));
    display.replace(QLatin1Char('\n'), QLatin1Char(' '));
    item->setText(1, display);
    item->setData(1, Qt::UserRole, value);
    m_tree->resizeColumnToContents(0);
    if (m_tree->columnWidth(0) < 160)
        m_tree->setColumnWidth(0, 160);
}

void PropertiesDialog::addSeparator()
{
    if (m_tree->topLevelItemCount() == 0)
        return;
    addProperty(QStringLiteral("----------------------------------------"), QString());
}

void PropertiesDialog::setProperties(const QList<Core::ArchiveProperty> &properties)
{
    clear();
    for (const Core::ArchiveProperty &prop : properties)
    {
        const QString key = prop.name.isEmpty()
                                ? Z7Qt::propertyName(prop.propId)
                                : prop.name;
        addProperty(key, prop.value);
    }
}

void PropertiesDialog::setArchiveInfo(const Core::ArchiveInfo &info,
                                      const QList<Core::ArchiveProperty> &itemProperties)
{
    clear();
    if (!itemProperties.isEmpty())
    {
        for (const Core::ArchiveProperty &prop : itemProperties)
        {
            const QString key = prop.name.isEmpty()
                                    ? Z7Qt::propertyName(prop.propId)
                                    : prop.name;
            addProperty(key, prop.value);
        }
        addSeparator();
    }
    addArchiveInfoSection(info);
}

void PropertiesDialog::setArchiveItem(const Core::ArchiveItem &item,
                                      const QList<Core::ArchiveProperty> &extraProperties,
                                      const Core::ArchiveInfo *archiveInfo)
{
    clear();
    addProperty(tr("Path"), item.path.isEmpty() ? item.name : item.path);
    addProperty(tr("Folder"), item.isDir ? QStringLiteral("+") : QStringLiteral("-"));
    if (item.sizeDefined)
        addProperty(tr("Size"), formatDetailedBytes(item.size));
    if (item.packedSizeDefined)
        addProperty(tr("Packed Size"), formatDetailedBytes(item.packedSize));
    if (item.mTimeDefined && item.mTime.isValid())
        addProperty(tr("Modified"), Z7Qt::formatDateTime(item.mTime));
    if (item.cTimeDefined && item.cTime.isValid())
        addProperty(tr("Created"), Z7Qt::formatDateTime(item.cTime));
    if (item.aTimeDefined && item.aTime.isValid())
        addProperty(tr("Accessed"), Z7Qt::formatDateTime(item.aTime));
    if (item.attributesDefined)
        addProperty(tr("Attributes"), Z7Qt::formatAttributes(item.attributes));
    if (item.posixAttributesDefined)
        addProperty(tr("Mode"), Z7Qt::formatPosixMode(item.posixAttributes));
    if (item.isEncrypted)
        addProperty(tr("Encrypted"), QStringLiteral("+"));
    if (!item.method.isEmpty())
        addProperty(tr("Method"), item.method);
    if (item.crcDefined)
        addProperty(tr("CRC"), Z7Qt::formatCrc32(item.crc));
    if (!item.hostOS.isEmpty())
        addProperty(tr("Host OS"), item.hostOS);
    if (!item.user.isEmpty())
        addProperty(tr("User"), item.user);
    if (!item.group.isEmpty())
        addProperty(tr("Group"), item.group);
    if (!item.symLinkTarget.isEmpty())
        addProperty(tr("Symbolic Link"), item.symLinkTarget);
    if (!item.hardLinkTarget.isEmpty())
        addProperty(tr("Hard Link"), item.hardLinkTarget);
    if (!item.comment.isEmpty())
        addProperty(tr("Comment"), item.comment);

    if (!extraProperties.isEmpty())
    {
        addSeparator();
        for (const Core::ArchiveProperty &p : extraProperties)
        {
            const QString key = p.name.isEmpty() ? Z7Qt::propertyName(p.propId) : p.name;
            addProperty(key, p.value);
        }
    }
    if (archiveInfo)
    {
        addSeparator();
        addArchiveInfoSection(*archiveInfo);
    }
}

void PropertiesDialog::addArchiveInfoSection(const Core::ArchiveInfo &info)
{
    if (!info.filePath.isEmpty())
        addProperty(tr("Path"), info.filePath);
    if (!info.formatName.isEmpty())
        addProperty(tr("Type"), info.formatName);
    if (info.physicalSize > 0)
        addProperty(tr("Physical Size"), Z7Qt::formatSize(info.physicalSize));
    if (info.headersSize > 0)
        addProperty(tr("Headers Size"), Z7Qt::formatSize(info.headersSize));
    if (info.offset > 0)
        addProperty(tr("Offset"), Z7Qt::formatSize(info.offset));
    if (!info.method.isEmpty())
        addProperty(tr("Method"), info.method);
    addProperty(tr("Solid"), info.isSolid ? QStringLiteral("+") : QStringLiteral("-"));
    if (info.numVolumes > 1)
        addProperty(tr("Volumes"), QString::number(info.numVolumes));
    if (!info.warningMessage.isEmpty())
        addProperty(tr("Warning"), info.warningMessage);
    if (!info.errorMessage.isEmpty())
        addProperty(tr("Error"), info.errorMessage);

    for (const Core::ArchiveProperty &p : info.properties)
    {
        const QString key = p.name.isEmpty() ? Z7Qt::propertyName(p.propId) : p.name;
        addProperty(key, p.value);
    }
    for (const auto &lvlProps : info.levelProperties)
    {
        addSeparator();
        for (const Core::ArchiveProperty &p : lvlProps)
        {
            const QString key = p.name.isEmpty() ? Z7Qt::propertyName(p.propId) : p.name;
            addProperty(key, p.value);
        }
    }
}

void PropertiesDialog::setLocalFileEntry(const Core::LocalFileEntry &entry,
                                         const QList<Core::ArchiveProperty> &extraProperties)
{
    clear();
    addProperty(tr("Name"), entry.name);
    addProperty(tr("Path"), entry.fullPath);
    addProperty(tr("Folder"), entry.isDir ? QStringLiteral("+") : QStringLiteral("-"));
    if (!entry.isDir)
        addProperty(tr("Size"), formatDetailedBytes(entry.size));
    if (entry.allocatedSize > 0)
        addProperty(tr("Packed Size"), formatDetailedBytes(entry.allocatedSize));
    if (entry.mTime.isValid())
        addProperty(tr("Modified"), Z7Qt::formatDateTime(entry.mTime));
    if (entry.cTime.isValid())
        addProperty(tr("Created"), Z7Qt::formatDateTime(entry.cTime));
    if (entry.aTime.isValid())
        addProperty(tr("Accessed"), Z7Qt::formatDateTime(entry.aTime));
    if (!entry.permissionsString.isEmpty())
        addProperty(tr("Mode"), entry.permissionsString);
    else if (entry.posixMode != 0)
        addProperty(tr("Mode"), Z7Qt::formatPosixMode(entry.posixMode));
    if (!entry.ownerName.isEmpty())
        addProperty(tr("User"), entry.ownerName);
    if (!entry.groupName.isEmpty())
        addProperty(tr("Group"), entry.groupName);
    if (entry.isSymLink && !entry.symLinkTarget.isEmpty())
        addProperty(tr("Symbolic Link"), entry.symLinkTarget);
    if (!entry.mimeType.isEmpty())
        addProperty(tr("MIME Type"), entry.mimeType);
    if (entry.inode != 0)
        addProperty(tr("INode"), Z7Qt::formatINode(entry.inode));
    if (entry.numLinks > 1)
        addProperty(tr("Links"), QString::number(entry.numLinks));

    if (!extraProperties.isEmpty())
    {
        addSeparator();
        for (const Core::ArchiveProperty &p : extraProperties)
        {
            const QString key = p.name.isEmpty() ? Z7Qt::propertyName(p.propId) : p.name;
            addProperty(key, p.value);
        }
    }
}

void PropertiesDialog::setMultiSelectionSummary(int selectedCount,
                                                quint64 numDirs,
                                                quint64 numFiles,
                                                quint64 unpackedSize,
                                                quint64 packedSize,
                                                bool hasPackedSize)
{
    clear();
    addProperty(QString(), tr("%1 object(s) selected").arg(selectedCount));
    if (numDirs > 0)
        addProperty(tr("Folders"), Z7Qt::formatSize(numDirs));
    if (numFiles > 0)
        addProperty(tr("Files"), Z7Qt::formatSize(numFiles));
    addProperty(tr("Size"), formatDetailedBytes(unpackedSize));
    if (hasPackedSize)
        addProperty(tr("Packed Size"), formatDetailedBytes(packedSize));
}

void PropertiesDialog::onItemActivated(QTreeWidgetItem *item, int /*column*/)
{
    if (!item)
        return;
    const QString fullVal = item->data(1, Qt::UserRole).isValid()
                                ? item->data(1, Qt::UserRole).toString()
                                : item->text(1);
    if (item->text(0).startsWith(QStringLiteral("---")) && fullVal.isEmpty())
        return;
    EditDialog dlg(this);
    dlg.setTitle(item->text(0));
    dlg.setText(fullVal);
    dlg.exec();
}

} // namespace UI
} // namespace SevenZip
