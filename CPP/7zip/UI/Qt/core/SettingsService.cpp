// SPDX-License-Identifier: LGPL-2.1-or-later
// Copyright (C) 1999-2026 Igor Pavlov and Qt6 Linux Port contributors
// Modified 2026-12-24 / 2026-12-25: Qt6 GUI modernization, theming, and UI fixes.

#include "SettingsService.h"

#include <QDir>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QSettings>
#include <QStorageInfo>

namespace SevenZip {
namespace Core {

namespace {

QStringList addUniqueToHead(QStringList list, const QString &value, int maxEntries)
{
    if (value.isEmpty())
        return list;
    for (int i = list.size() - 1; i >= 0; --i)
    {
        if (list.at(i) == value)
            list.removeAt(i);
    }
    list.prepend(value);
    while (maxEntries > 0 && list.size() > maxEntries)
        list.removeLast();
    return list;
}

} // namespace

struct SettingsService::Impl
{
    mutable QMutex mutex;
    std::unique_ptr<QSettings> settings;

    explicit Impl(const QString &iniPath)
    {
        if (!iniPath.isEmpty())
        {
            settings = std::make_unique<QSettings>(iniPath, QSettings::IniFormat);
        }
        else
        {
            settings = std::make_unique<QSettings>(
                QSettings::IniFormat,
                QSettings::UserScope,
                QStringLiteral("7-Zip"),
                QStringLiteral("7-Zip-Qt"));
        }
    }
};

SettingsService::SettingsService(const QString &iniFilePath)
    : d(std::make_unique<Impl>(iniFilePath))
{
}

SettingsService::~SettingsService() = default;

SettingsService &SettingsService::instance()
{
    static SettingsService inst;
    return inst;
}

QString SettingsService::settingsFilePath() const
{
    QMutexLocker locker(&d->mutex);
    return d->settings->fileName();
}

void SettingsService::sync()
{
    QMutexLocker locker(&d->mutex);
    d->settings->sync();
}

FmViewSettings SettingsService::fmSettings() const
{
    QMutexLocker locker(&d->mutex);
    FmViewSettings s;
    d->settings->beginGroup(QStringLiteral("FM"));
    s.showDots = d->settings->value(QStringLiteral("ShowDots"), false).toBool();
    s.showRealFileIcons = d->settings->value(QStringLiteral("ShowRealFileIcons"), true).toBool();
    s.fullRowSelect = d->settings->value(QStringLiteral("FullRow"), true).toBool();
    s.showGrid = d->settings->value(QStringLiteral("ShowGrid"), false).toBool();
    s.singleClick = d->settings->value(QStringLiteral("SingleClick"), false).toBool();
    s.alternativeSelection = d->settings->value(QStringLiteral("AlternativeSelection"), false).toBool();
    s.showSystemMenu = d->settings->value(QStringLiteral("ShowSystemMenu"), false).toBool();
    s.showHidden = d->settings->value(QStringLiteral("ShowHidden"), true).toBool();
    s.uiTheme = qBound(0, d->settings->value(QStringLiteral("Theme"), 0).toInt(), 2);
    d->settings->endGroup();

    s.largePages = d->settings->value(QStringLiteral("LargePages"), false).toBool();
    s.extractMemLimitGB = d->settings->value(QStringLiteral("Extraction/MemLimitGB"), 0).toUInt();
    return s;
}

void SettingsService::setFmSettings(const FmViewSettings &s)
{
    QMutexLocker locker(&d->mutex);
    d->settings->beginGroup(QStringLiteral("FM"));
    d->settings->setValue(QStringLiteral("ShowDots"), s.showDots);
    d->settings->setValue(QStringLiteral("ShowRealFileIcons"), s.showRealFileIcons);
    d->settings->setValue(QStringLiteral("FullRow"), s.fullRowSelect);
    d->settings->setValue(QStringLiteral("ShowGrid"), s.showGrid);
    d->settings->setValue(QStringLiteral("SingleClick"), s.singleClick);
    d->settings->setValue(QStringLiteral("AlternativeSelection"), s.alternativeSelection);
    d->settings->setValue(QStringLiteral("ShowSystemMenu"), s.showSystemMenu);
    d->settings->setValue(QStringLiteral("ShowHidden"), s.showHidden);
    d->settings->setValue(QStringLiteral("Theme"), qBound(0, s.uiTheme, 2));
    d->settings->endGroup();

    d->settings->setValue(QStringLiteral("LargePages"), s.largePages);
    if (s.extractMemLimitGB == 0)
        d->settings->remove(QStringLiteral("Extraction/MemLimitGB"));
    else
        d->settings->setValue(QStringLiteral("Extraction/MemLimitGB"), s.extractMemLimitGB);
    d->settings->sync();
}

WindowLayoutSettings SettingsService::windowLayout() const
{
    QMutexLocker locker(&d->mutex);
    WindowLayoutSettings w;
    d->settings->beginGroup(QStringLiteral("FM/Window"));
    w.defined = d->settings->value(QStringLiteral("Defined"), false).toBool();
    w.geometry = d->settings->value(QStringLiteral("Geometry")).toByteArray();
    w.state = d->settings->value(QStringLiteral("State")).toByteArray();
    w.maximized = d->settings->value(QStringLiteral("Maximized"), false).toBool();
    w.numPanels = d->settings->value(QStringLiteral("NumPanels"), 2).toInt();
    w.activePanel = d->settings->value(QStringLiteral("CurrentPanel"), 0).toInt();
    w.splitterPos = d->settings->value(QStringLiteral("SplitterPos"), 0).toInt();
    d->settings->endGroup();
    if (w.numPanels < 1 || w.numPanels > 2)
        w.numPanels = 2;
    if (w.activePanel < 0 || w.activePanel > 1)
        w.activePanel = 0;
    return w;
}

void SettingsService::setWindowLayout(const WindowLayoutSettings &layout)
{
    QMutexLocker locker(&d->mutex);
    d->settings->beginGroup(QStringLiteral("FM/Window"));
    d->settings->setValue(QStringLiteral("Defined"), true);
    d->settings->setValue(QStringLiteral("Geometry"), layout.geometry);
    d->settings->setValue(QStringLiteral("State"), layout.state);
    d->settings->setValue(QStringLiteral("Maximized"), layout.maximized);
    d->settings->setValue(QStringLiteral("NumPanels"), qBound(1, layout.numPanels, 2));
    d->settings->setValue(QStringLiteral("CurrentPanel"), qBound(0, layout.activePanel, 1));
    d->settings->setValue(QStringLiteral("SplitterPos"), layout.splitterPos);
    d->settings->endGroup();
    d->settings->sync();
}

quint32 SettingsService::toolbarsMask() const
{
    QMutexLocker locker(&d->mutex);
    const quint32 defMask = Toolbar_Archive | Toolbar_Standard | Toolbar_ShowText;
    return d->settings->value(QStringLiteral("FM/Toolbars"), defMask).toUInt();
}

void SettingsService::setToolbarsMask(quint32 mask)
{
    QMutexLocker locker(&d->mutex);
    d->settings->setValue(QStringLiteral("FM/Toolbars"), mask);
    d->settings->sync();
}

int SettingsService::panelListMode(int panelIndex) const
{
    QMutexLocker locker(&d->mutex);
    return d->settings->value(QStringLiteral("FM/ListMode_%1").arg(qBound(0, panelIndex, 1)), 3).toInt();
}

void SettingsService::setPanelListMode(int panelIndex, int mode)
{
    QMutexLocker locker(&d->mutex);
    d->settings->setValue(QStringLiteral("FM/ListMode_%1").arg(qBound(0, panelIndex, 1)), mode);
    d->settings->sync();
}

bool SettingsService::panelFlatView(int panelIndex) const
{
    QMutexLocker locker(&d->mutex);
    return d->settings->value(QStringLiteral("FM/FlatViewArc_%1").arg(qBound(0, panelIndex, 1)), false).toBool();
}

void SettingsService::setPanelFlatView(int panelIndex, bool flat)
{
    QMutexLocker locker(&d->mutex);
    d->settings->setValue(QStringLiteral("FM/FlatViewArc_%1").arg(qBound(0, panelIndex, 1)), flat);
    d->settings->sync();
}

QString SettingsService::panelPath(int panelIndex) const
{
    QMutexLocker locker(&d->mutex);
    const QString fallback = (panelIndex == 0) ? QDir::homePath() : QStringLiteral("/");
    return d->settings->value(QStringLiteral("FM/PanelPath_%1").arg(qBound(0, panelIndex, 1)), fallback).toString();
}

void SettingsService::setPanelPath(int panelIndex, const QString &path)
{
    QMutexLocker locker(&d->mutex);
    d->settings->setValue(QStringLiteral("FM/PanelPath_%1").arg(qBound(0, panelIndex, 1)), path);
    d->settings->sync();
}

ListViewColumnsState SettingsService::listViewState(const QString &viewId) const
{
    QMutexLocker locker(&d->mutex);
    ListViewColumnsState st;
    d->settings->beginGroup(QStringLiteral("FM/Columns/%1").arg(viewId));
    st.loaded = d->settings->value(QStringLiteral("Loaded"), false).toBool();
    st.sortPropId = d->settings->value(QStringLiteral("SortID"), 0).toUInt();
    st.ascending = d->settings->value(QStringLiteral("Ascending"), true).toBool();
    const int count = d->settings->beginReadArray(QStringLiteral("Cols"));
    for (int i = 0; i < count; ++i)
    {
        d->settings->setArrayIndex(i);
        ColumnState col;
        col.propId = d->settings->value(QStringLiteral("PropID"), 0).toUInt();
        col.visible = d->settings->value(QStringLiteral("Visible"), true).toBool();
        col.width = d->settings->value(QStringLiteral("Width"), 120).toUInt();
        st.columns.append(col);
    }
    d->settings->endArray();
    d->settings->endGroup();
    return st;
}

void SettingsService::setListViewState(const QString &viewId, const ListViewColumnsState &state)
{
    QMutexLocker locker(&d->mutex);
    d->settings->beginGroup(QStringLiteral("FM/Columns/%1").arg(viewId));
    d->settings->setValue(QStringLiteral("Loaded"), true);
    d->settings->setValue(QStringLiteral("SortID"), state.sortPropId);
    d->settings->setValue(QStringLiteral("Ascending"), state.ascending);
    d->settings->beginWriteArray(QStringLiteral("Cols"), state.columns.size());
    for (int i = 0; i < state.columns.size(); ++i)
    {
        d->settings->setArrayIndex(i);
        d->settings->setValue(QStringLiteral("PropID"), state.columns.at(i).propId);
        d->settings->setValue(QStringLiteral("Visible"), state.columns.at(i).visible);
        d->settings->setValue(QStringLiteral("Width"), state.columns.at(i).width);
    }
    d->settings->endArray();
    d->settings->endGroup();
    d->settings->sync();
}

FoldersSettings SettingsService::foldersSettings() const
{
    QMutexLocker locker(&d->mutex);
    FoldersSettings s;
    d->settings->beginGroup(QStringLiteral("Options"));
    const int modeVal = d->settings->value(QStringLiteral("WorkDirType"), 0).toInt();
    if (modeVal >= 0 && modeVal <= 2)
        s.workDirMode = static_cast<FoldersSettings::WorkDirMode>(modeVal);
    s.workDirPath = d->settings->value(QStringLiteral("WorkDirPath")).toString();
    if (s.workDirMode == FoldersSettings::WorkDirMode::Specified && s.workDirPath.isEmpty())
        s.workDirMode = FoldersSettings::WorkDirMode::System;
    s.forRemovableOnly = d->settings->value(QStringLiteral("TempRemovableOnly"), true).toBool();
    d->settings->endGroup();
    return s;
}

void SettingsService::setFoldersSettings(const FoldersSettings &s)
{
    QMutexLocker locker(&d->mutex);
    d->settings->beginGroup(QStringLiteral("Options"));
    d->settings->setValue(QStringLiteral("WorkDirType"), static_cast<int>(s.workDirMode));
    d->settings->setValue(QStringLiteral("WorkDirPath"), s.workDirPath);
    d->settings->setValue(QStringLiteral("TempRemovableOnly"), s.forRemovableOnly);
    d->settings->endGroup();
    d->settings->sync();
}

QString SettingsService::resolveWorkingDir(const QString &archivePath) const
{
    const FoldersSettings fs = foldersSettings();
    FoldersSettings::WorkDirMode effectiveMode = fs.workDirMode;
    if (fs.forRemovableOnly && !archivePath.isEmpty())
    {
        QStorageInfo storage(QFileInfo(archivePath).absolutePath());
        const QString fsType = QString::fromLatin1(storage.fileSystemType()).toLower();
        const QString rootPath = storage.rootPath();
        const bool looksRemovable = rootPath.startsWith(QStringLiteral("/media")) ||
                                    rootPath.startsWith(QStringLiteral("/run/media")) ||
                                    rootPath.startsWith(QStringLiteral("/mnt")) ||
                                    fsType == QStringLiteral("vfat") ||
                                    fsType == QStringLiteral("exfat") ||
                                    fsType == QStringLiteral("iso9660");
        if (!looksRemovable)
            effectiveMode = FoldersSettings::WorkDirMode::Current;
    }

    switch (effectiveMode)
    {
    case FoldersSettings::WorkDirMode::Current:
        if (!archivePath.isEmpty())
            return QFileInfo(archivePath).absolutePath();
        return QDir::tempPath();
    case FoldersSettings::WorkDirMode::Specified:
        if (!fs.workDirPath.isEmpty())
            return fs.workDirPath;
        return QDir::tempPath();
    case FoldersSettings::WorkDirMode::System:
    default:
        return QDir::tempPath();
    }
}

EditorSettings SettingsService::editorSettings() const
{
    QMutexLocker locker(&d->mutex);
    EditorSettings s;
    d->settings->beginGroup(QStringLiteral("FM/Edit"));
    s.viewerPath = d->settings->value(QStringLiteral("Viewer")).toString();
    s.editorPath = d->settings->value(QStringLiteral("Editor")).toString();
    s.diffPath = d->settings->value(QStringLiteral("Diff")).toString();
    d->settings->endGroup();
    return s;
}

void SettingsService::setEditorSettings(const EditorSettings &s)
{
    QMutexLocker locker(&d->mutex);
    d->settings->beginGroup(QStringLiteral("FM/Edit"));
    d->settings->setValue(QStringLiteral("Viewer"), s.viewerPath);
    d->settings->setValue(QStringLiteral("Editor"), s.editorPath);
    d->settings->setValue(QStringLiteral("Diff"), s.diffPath);
    d->settings->endGroup();
    d->settings->sync();
}

SystemSettings SettingsService::systemSettings() const
{
    QMutexLocker locker(&d->mutex);
    SystemSettings s;
    s.language = d->settings->value(QStringLiteral("Lang")).toString();
    d->settings->beginGroup(QStringLiteral("System"));
    s.associatedExtensions = d->settings->value(QStringLiteral("AssociatedExtensions")).toStringList();
    s.contextMenuCascaded = d->settings->value(QStringLiteral("CascadedMenu"), true).toBool();
    s.contextMenuIcons = d->settings->value(QStringLiteral("MenuIcons"), true).toBool();
    s.contextMenuElimDup = d->settings->value(QStringLiteral("ElimDupExtract"), true).toBool();
    d->settings->endGroup();
    return s;
}

void SettingsService::setSystemSettings(const SystemSettings &s)
{
    QMutexLocker locker(&d->mutex);
    d->settings->setValue(QStringLiteral("Lang"), s.language);
    d->settings->beginGroup(QStringLiteral("System"));
    d->settings->setValue(QStringLiteral("AssociatedExtensions"), s.associatedExtensions);
    d->settings->setValue(QStringLiteral("CascadedMenu"), s.contextMenuCascaded);
    d->settings->setValue(QStringLiteral("MenuIcons"), s.contextMenuIcons);
    d->settings->setValue(QStringLiteral("ElimDupExtract"), s.contextMenuElimDup);
    d->settings->endGroup();
    d->settings->sync();
}

ExtractSettings SettingsService::extractSettings() const
{
    QMutexLocker locker(&d->mutex);
    ExtractSettings s;
    d->settings->beginGroup(QStringLiteral("Extraction"));
    if (d->settings->contains(QStringLiteral("ExtractMode")))
    {
        const int pm = d->settings->value(QStringLiteral("ExtractMode"), 1).toInt();
        if (pm >= 0 && pm <= 3)
        {
            s.pathMode = static_cast<ExtractPathMode>(pm);
            s.pathModeForce = true;
        }
    }
    if (d->settings->contains(QStringLiteral("OverwriteMode")))
    {
        const int om = d->settings->value(QStringLiteral("OverwriteMode"), 0).toInt();
        if (om >= 0 && om <= 4)
        {
            s.overwriteMode = static_cast<OverwriteMode>(om);
            s.overwriteModeForce = true;
        }
    }
    s.splitDest = d->settings->value(QStringLiteral("SplitDest"), true).toBool();
    s.elimDup = d->settings->value(QStringLiteral("ElimDup"), true).toBool();
    s.ntSecurity = d->settings->value(QStringLiteral("Security"), false).toBool();
    s.showPassword = d->settings->value(QStringLiteral("ShowPassword"), false).toBool();
    s.pathHistory = d->settings->value(QStringLiteral("PathHistory")).toStringList();
    d->settings->endGroup();
    return s;
}

void SettingsService::setExtractSettings(const ExtractSettings &s)
{
    QMutexLocker locker(&d->mutex);
    d->settings->beginGroup(QStringLiteral("Extraction"));
    if (s.pathModeForce)
        d->settings->setValue(QStringLiteral("ExtractMode"), static_cast<int>(s.pathMode));
    if (s.overwriteModeForce)
        d->settings->setValue(QStringLiteral("OverwriteMode"), static_cast<int>(s.overwriteMode));
    d->settings->setValue(QStringLiteral("SplitDest"), s.splitDest);
    d->settings->setValue(QStringLiteral("ElimDup"), s.elimDup);
    d->settings->setValue(QStringLiteral("Security"), s.ntSecurity);
    d->settings->setValue(QStringLiteral("ShowPassword"), s.showPassword);
    d->settings->setValue(QStringLiteral("PathHistory"), s.pathHistory);
    d->settings->endGroup();
    d->settings->sync();
}

CompressSettings SettingsService::compressSettings() const
{
    QMutexLocker locker(&d->mutex);
    CompressSettings s;
    d->settings->beginGroup(QStringLiteral("Compression"));
    s.formatName = d->settings->value(QStringLiteral("Archiver"), QStringLiteral("7z")).toString();
    s.level = d->settings->value(QStringLiteral("Level"), 5).toInt();
    s.showPassword = d->settings->value(QStringLiteral("ShowPassword"), false).toBool();
    s.encryptHeaders = d->settings->value(QStringLiteral("EncryptHeaders"), false).toBool();
    s.ntSecurity = d->settings->value(QStringLiteral("Security"), false).toBool();
    s.altStreams = d->settings->value(QStringLiteral("AltStreams"), false).toBool();
    s.hardLinks = d->settings->value(QStringLiteral("HardLinks"), false).toBool();
    s.symLinks = d->settings->value(QStringLiteral("SymLinks"), false).toBool();
    s.preserveATime = d->settings->value(QStringLiteral("PreserveATime"), false).toBool();
    s.archiveHistory = d->settings->value(QStringLiteral("ArcHistory")).toStringList();

    d->settings->beginGroup(QStringLiteral("Options"));
    const QStringList fmtKeys = d->settings->childGroups();
    for (const QString &fmt : fmtKeys)
    {
        d->settings->beginGroup(fmt);
        CompressFormatSettings fo;
        fo.formatName = fmt;
        fo.level = d->settings->value(QStringLiteral("Level"), -1).toInt();
        fo.dictionarySize = d->settings->value(QStringLiteral("Dictionary"), 0).toULongLong();
        fo.wordSize = d->settings->value(QStringLiteral("Order"), 0).toUInt();
        fo.solidBlockSize = d->settings->value(QStringLiteral("BlockSize"), 0).toULongLong();
        fo.solidSpecified = d->settings->value(QStringLiteral("SolidSpecified"), false).toBool();
        fo.numThreads = d->settings->value(QStringLiteral("NumThreads"), 0).toUInt();
        fo.method = d->settings->value(QStringLiteral("Method")).toString();
        fo.options = d->settings->value(QStringLiteral("Options")).toString();
        fo.encryptionMethod = d->settings->value(QStringLiteral("EncryptionMethod")).toString();
        fo.memUse = d->settings->value(QStringLiteral("MemUse")).toString();
        fo.timePrec = d->settings->value(QStringLiteral("TimePrec"), -1).toInt();
        fo.saveMTime = d->settings->value(QStringLiteral("MTime"), true).toBool();
        fo.saveATime = d->settings->value(QStringLiteral("ATime"), false).toBool();
        fo.saveCTime = d->settings->value(QStringLiteral("CTime"), false).toBool();
        fo.setArcMTime = d->settings->value(QStringLiteral("SetArcMTime"), false).toBool();
        s.formats.insert(fmt, fo);
        d->settings->endGroup();
    }
    d->settings->endGroup();
    d->settings->endGroup();
    return s;
}

void SettingsService::setCompressSettings(const CompressSettings &s)
{
    QMutexLocker locker(&d->mutex);
    d->settings->beginGroup(QStringLiteral("Compression"));
    d->settings->setValue(QStringLiteral("Archiver"), s.formatName);
    d->settings->setValue(QStringLiteral("Level"), s.level);
    d->settings->setValue(QStringLiteral("ShowPassword"), s.showPassword);
    d->settings->setValue(QStringLiteral("EncryptHeaders"), s.encryptHeaders);
    d->settings->setValue(QStringLiteral("Security"), s.ntSecurity);
    d->settings->setValue(QStringLiteral("AltStreams"), s.altStreams);
    d->settings->setValue(QStringLiteral("HardLinks"), s.hardLinks);
    d->settings->setValue(QStringLiteral("SymLinks"), s.symLinks);
    d->settings->setValue(QStringLiteral("PreserveATime"), s.preserveATime);
    d->settings->setValue(QStringLiteral("ArcHistory"), s.archiveHistory);

    d->settings->remove(QStringLiteral("Options"));
    d->settings->beginGroup(QStringLiteral("Options"));
    for (auto it = s.formats.cbegin(); it != s.formats.cend(); ++it)
    {
        const CompressFormatSettings &fo = it.value();
        d->settings->beginGroup(it.key());
        d->settings->setValue(QStringLiteral("Level"), fo.level);
        d->settings->setValue(QStringLiteral("Dictionary"), fo.dictionarySize);
        d->settings->setValue(QStringLiteral("Order"), fo.wordSize);
        d->settings->setValue(QStringLiteral("BlockSize"), fo.solidBlockSize);
        d->settings->setValue(QStringLiteral("SolidSpecified"), fo.solidSpecified);
        d->settings->setValue(QStringLiteral("NumThreads"), fo.numThreads);
        d->settings->setValue(QStringLiteral("Method"), fo.method);
        d->settings->setValue(QStringLiteral("Options"), fo.options);
        d->settings->setValue(QStringLiteral("EncryptionMethod"), fo.encryptionMethod);
        d->settings->setValue(QStringLiteral("MemUse"), fo.memUse);
        d->settings->setValue(QStringLiteral("TimePrec"), fo.timePrec);
        d->settings->setValue(QStringLiteral("MTime"), fo.saveMTime);
        d->settings->setValue(QStringLiteral("ATime"), fo.saveATime);
        d->settings->setValue(QStringLiteral("CTime"), fo.saveCTime);
        d->settings->setValue(QStringLiteral("SetArcMTime"), fo.setArcMTime);
        d->settings->endGroup();
    }
    d->settings->endGroup();
    d->settings->endGroup();
    d->settings->sync();
}

QStringList SettingsService::folderHistory() const
{
    QMutexLocker locker(&d->mutex);
    return d->settings->value(QStringLiteral("FM/FolderHistory")).toStringList();
}

void SettingsService::addFolderHistory(const QString &path, int maxEntries)
{
    QMutexLocker locker(&d->mutex);
    auto list = d->settings->value(QStringLiteral("FM/FolderHistory")).toStringList();
    d->settings->setValue(QStringLiteral("FM/FolderHistory"), addUniqueToHead(list, path, maxEntries));
    d->settings->sync();
}

void SettingsService::clearFolderHistory()
{
    QMutexLocker locker(&d->mutex);
    d->settings->remove(QStringLiteral("FM/FolderHistory"));
    d->settings->sync();
}

QStringList SettingsService::copyHistory() const
{
    QMutexLocker locker(&d->mutex);
    return d->settings->value(QStringLiteral("FM/CopyHistory")).toStringList();
}

void SettingsService::addCopyHistory(const QString &path, int maxEntries)
{
    QMutexLocker locker(&d->mutex);
    auto list = d->settings->value(QStringLiteral("FM/CopyHistory")).toStringList();
    d->settings->setValue(QStringLiteral("FM/CopyHistory"), addUniqueToHead(list, path, maxEntries));
    d->settings->sync();
}

QStringList SettingsService::compressArchiveHistory() const
{
    QMutexLocker locker(&d->mutex);
    return d->settings->value(QStringLiteral("Compression/ArcHistory")).toStringList();
}

void SettingsService::addCompressArchiveHistory(const QString &path, int maxEntries)
{
    QMutexLocker locker(&d->mutex);
    auto list = d->settings->value(QStringLiteral("Compression/ArcHistory")).toStringList();
    d->settings->setValue(QStringLiteral("Compression/ArcHistory"), addUniqueToHead(list, path, maxEntries));
    d->settings->sync();
}

QStringList SettingsService::extractPathHistory() const
{
    QMutexLocker locker(&d->mutex);
    return d->settings->value(QStringLiteral("Extraction/PathHistory")).toStringList();
}

void SettingsService::addExtractPathHistory(const QString &path, int maxEntries)
{
    QMutexLocker locker(&d->mutex);
    auto list = d->settings->value(QStringLiteral("Extraction/PathHistory")).toStringList();
    d->settings->setValue(QStringLiteral("Extraction/PathHistory"), addUniqueToHead(list, path, maxEntries));
    d->settings->sync();
}

QStringList SettingsService::splitPathHistory() const
{
    QMutexLocker locker(&d->mutex);
    return d->settings->value(QStringLiteral("FM/SplitHistory")).toStringList();
}

void SettingsService::addSplitPathHistory(const QString &path, int maxEntries)
{
    QMutexLocker locker(&d->mutex);
    auto list = d->settings->value(QStringLiteral("FM/SplitHistory")).toStringList();
    d->settings->setValue(QStringLiteral("FM/SplitHistory"), addUniqueToHead(list, path, maxEntries));
    d->settings->sync();
}

QStringList SettingsService::favorites() const
{
    QMutexLocker locker(&d->mutex);
    return d->settings->value(QStringLiteral("FM/FolderShortcuts")).toStringList();
}

void SettingsService::setFavorites(const QStringList &paths)
{
    QMutexLocker locker(&d->mutex);
    d->settings->setValue(QStringLiteral("FM/FolderShortcuts"), paths);
    d->settings->sync();
}

QString SettingsService::favorite(int index) const
{
    const QStringList list = favorites();
    if (index >= 0 && index < list.size())
        return list.at(index);
    return QString();
}

void SettingsService::setFavorite(int index, const QString &path)
{
    if (index < 0 || index > 50)
        return;
    QStringList list = favorites();
    while (list.size() <= index)
        list.append(QString());
    list[index] = path;
    setFavorites(list);
}

void SettingsService::addFavorite(const QString &path)
{
    if (path.isEmpty())
        return;
    QStringList list = favorites();
    if (!list.contains(path))
        list.append(path);
    setFavorites(list);
}

void SettingsService::removeFavorite(int index)
{
    QStringList list = favorites();
    if (index >= 0 && index < list.size())
    {
        list.removeAt(index);
        setFavorites(list);
    }
}

} // namespace Core
} // namespace SevenZip
