// SPDX-License-Identifier: LGPL-2.1-or-later
// Copyright (C) 1999-2026 Igor Pavlov and Qt6 Linux Port contributors
// Modified 2026-12-24 / 2026-12-25: Qt6 GUI modernization, theming, and UI fixes.

#include "PropertiesDialog.h"
#include "AppTheme.h"
#include "DialogUtils.h"
#include "EditDialog.h"

#include "common/FormatHelpers.h"
#include "common/PropertyNames.h"

#include <QBrush>
#include <QColor>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QPushButton>
#include <QSet>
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
    resize(740, 480);
    setMinimumSize(680, 400);
    applySevenZipIcon(this);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(10);

    m_tree = new QTreeWidget(this);
    m_tree->setColumnCount(2);
    m_tree->setHeaderLabels({tr("Property"), tr("Value")});
    m_tree->setRootIsDecorated(false);
    m_tree->setIndentation(0);
    m_tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_tree->setAllColumnsShowFocus(true);
    m_tree->setAlternatingRowColors(true);
    m_tree->header()->setStretchLastSection(true);
    layout->addWidget(m_tree, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    QPushButton *copyAllBtn = buttons->addButton(tr("Copy"), QDialogButtonBox::ActionRole);
    AppTheme::markPrimaryButton(buttons->button(QDialogButtonBox::Close));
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
    QFont keyFont = item->font(0);
    keyFont.setWeight(QFont::DemiBold);
    item->setFont(0, keyFont);

    QString display = value;
    if (display.size() > 1024)
        display = display.left(1024) + QStringLiteral(" ...");
    display.replace(QStringLiteral("\r\n"), QStringLiteral(" "));
    display.replace(QLatin1Char('\n'), QLatin1Char(' '));
    item->setText(1, display);
    item->setData(1, Qt::UserRole, value);
    m_tree->resizeColumnToContents(0);
    if (m_tree->columnWidth(0) < 165)
        m_tree->setColumnWidth(0, 165);
}

void PropertiesDialog::addSeparator()
{
    if (m_tree->topLevelItemCount() == 0)
        return;
    auto *sep = new QTreeWidgetItem(m_tree);
    sep->setFlags(Qt::NoItemFlags);
    sep->setFirstColumnSpanned(true);
    sep->setSizeHint(0, QSize(0, 8));
    const QColor tint = AppTheme::isDarkActive()
                            ? QColor(QStringLiteral("#2A303B"))
                            : QColor(QStringLiteral("#E2E8F0"));
    sep->setBackground(0, QBrush(tint));
    sep->setBackground(1, QBrush(tint));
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

void PropertiesDialog::appendArchiveInfo(const Core::ArchiveInfo &info)
{
    addArchiveInfoSection(info);
}

void PropertiesDialog::setArchiveItem(const Core::ArchiveItem &item,
                                      const QList<Core::ArchiveProperty> &extraProperties,
                                      const Core::ArchiveInfo *archiveInfo)
{
    clear();
    QSet<QString> seenKeys;
    auto addUnique = [&](const QString &name, const QString &value) {
        seenKeys.insert(name.toLower());
        addProperty(name, value);
    };

    addUnique(tr("Path"), item.path.isEmpty() ? item.name : item.path);
    addUnique(tr("Folder"), item.isDir ? QStringLiteral("+") : QStringLiteral("-"));
    if (item.sizeDefined)
        addUnique(tr("Size"), formatDetailedBytes(item.size));
    if (item.packedSizeDefined)
        addUnique(tr("Packed Size"), formatDetailedBytes(item.packedSize));
    if (item.mTimeDefined && item.mTime.isValid())
        addUnique(tr("Modified"), Z7Qt::formatDateTime(item.mTime));
    if (item.cTimeDefined && item.cTime.isValid())
        addUnique(tr("Created"), Z7Qt::formatDateTime(item.cTime));
    if (item.aTimeDefined && item.aTime.isValid())
        addUnique(tr("Accessed"), Z7Qt::formatDateTime(item.aTime));
    if (item.attributesDefined)
        addUnique(tr("Attributes"), Z7Qt::formatAttributes(item.attributes));
    if (item.posixAttributesDefined)
        addUnique(tr("Mode"), Z7Qt::formatPosixMode(item.posixAttributes));
    if (item.isEncrypted)
        addUnique(tr("Encrypted"), QStringLiteral("+"));
    if (!item.method.isEmpty())
        addUnique(tr("Method"), item.method);
    if (item.crcDefined)
        addUnique(tr("CRC"), Z7Qt::formatCrc32(item.crc));
    if (!item.hostOS.isEmpty())
        addUnique(tr("Host OS"), item.hostOS);
    if (!item.user.isEmpty())
        addUnique(tr("User"), item.user);
    if (!item.group.isEmpty())
        addUnique(tr("Group"), item.group);
    if (!item.symLinkTarget.isEmpty())
        addUnique(tr("Symbolic Link"), item.symLinkTarget);
    if (!item.hardLinkTarget.isEmpty())
        addUnique(tr("Hard Link"), item.hardLinkTarget);
    if (!item.comment.isEmpty())
        addUnique(tr("Comment"), item.comment);

    if (!extraProperties.isEmpty())
    {
        bool addedHeader = false;
        for (const Core::ArchiveProperty &p : extraProperties)
        {
            const QString key = p.name.isEmpty() ? Z7Qt::propertyName(p.propId) : p.name;
            if (key.isEmpty() || seenKeys.contains(key.toLower()))
                continue;
            if (!addedHeader)
            {
                addSeparator();
                addedHeader = true;
            }
            seenKeys.insert(key.toLower());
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
    QSet<QString> seenKeys;
    auto addUnique = [&](const QString &name, const QString &value) {
        seenKeys.insert(name.toLower());
        addProperty(name, value);
    };

    if (!info.filePath.isEmpty())
        addUnique(tr("Path"), info.filePath);
    if (!info.formatName.isEmpty())
        addUnique(tr("Type"), info.formatName);
    if (info.physicalSize > 0)
        addUnique(tr("Physical Size"), Z7Qt::formatSize(info.physicalSize));
    if (info.headersSize > 0)
        addUnique(tr("Headers Size"), Z7Qt::formatSize(info.headersSize));
    if (info.offset > 0)
        addUnique(tr("Offset"), Z7Qt::formatSize(info.offset));
    if (!info.method.isEmpty())
        addUnique(tr("Method"), info.method);
    addUnique(tr("Solid"), info.isSolid ? QStringLiteral("+") : QStringLiteral("-"));
    if (info.numVolumes > 1)
        addUnique(tr("Volumes"), QString::number(info.numVolumes));
    if (!info.warningMessage.isEmpty())
        addUnique(tr("Warning"), info.warningMessage);
    if (!info.errorMessage.isEmpty())
        addUnique(tr("Error"), info.errorMessage);

    for (const Core::ArchiveProperty &p : info.properties)
    {
        const QString key = p.name.isEmpty() ? Z7Qt::propertyName(p.propId) : p.name;
        if (key.isEmpty() || seenKeys.contains(key.toLower()))
            continue;
        seenKeys.insert(key.toLower());
        addProperty(key, p.value);
    }

    if (info.levelProperties.size() > 1)
    {
        for (int lvl = 0; lvl + 1 < info.levelProperties.size(); ++lvl)
        {
            const auto &lvlProps = info.levelProperties.at(lvl);
            if (lvlProps.isEmpty())
                continue;
            addSeparator();
            for (const Core::ArchiveProperty &p : lvlProps)
            {
                const QString key = p.name.isEmpty() ? Z7Qt::propertyName(p.propId) : p.name;
                if (!key.isEmpty())
                    addProperty(key, p.value);
            }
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
    if (!item || !(item->flags() & Qt::ItemIsSelectable))
        return;
    const QString fullVal = item->data(1, Qt::UserRole).isValid()
                                ? item->data(1, Qt::UserRole).toString()
                                : item->text(1);
    if (item->text(0).isEmpty() && fullVal.isEmpty())
        return;
    EditDialog dlg(this);
    dlg.setTitle(item->text(0));
    dlg.setText(fullVal);
    dlg.exec();
}

} // namespace UI
} // namespace SevenZip
