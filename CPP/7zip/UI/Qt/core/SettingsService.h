// SPDX-License-Identifier: LGPL-2.1-or-later
// Copyright (C) 1999-2026 Igor Pavlov and Qt6 Linux Port contributors
// Modified 2026-12-24 / 2026-12-25: Qt6 GUI modernization, theming, and UI fixes.

#pragma once

#include "CoreTypes.h"

#include <QByteArray>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

#include <memory>

namespace SevenZip {
namespace Core {

struct ColumnState
{
    quint32 propId = 0;
    bool visible = true;
    quint32 width = 120;
};

struct ListViewColumnsState
{
    quint32 sortPropId = 0;
    bool ascending = true;
    bool loaded = false;
    QList<ColumnState> columns;
};

struct FmViewSettings
{
    bool showDots = false;
    bool showRealFileIcons = true;
    bool fullRowSelect = true;
    bool showGrid = false;
    bool singleClick = false;
    bool alternativeSelection = false;
    bool showSystemMenu = false;
    bool showHidden = true;
    bool largePages = false;
    quint32 extractMemLimitGB = 0;
    int uiTheme = 0; // 0 = Auto (system), 1 = Light, 2 = Dark
};

struct WindowLayoutSettings
{
    QByteArray geometry;
    QByteArray state;
    bool maximized = false;
    int numPanels = 2;
    int activePanel = 0;
    int splitterPos = 0;
    bool defined = false;
};

struct FoldersSettings
{
    enum class WorkDirMode
    {
        System = 0,
        Current = 1,
        Specified = 2
    };

    WorkDirMode workDirMode = WorkDirMode::System;
    QString workDirPath;
    bool forRemovableOnly = true;
};

struct EditorSettings
{
    QString viewerPath;
    QString editorPath;
    QString diffPath;
};

struct SystemSettings
{
    QStringList associatedExtensions;
    QString language;
    bool contextMenuCascaded = true;
    bool contextMenuIcons = true;
    bool contextMenuElimDup = true;
};

struct ExtractSettings
{
    ExtractPathMode pathMode = ExtractPathMode::CurPaths;
    OverwriteMode overwriteMode = OverwriteMode::Ask;
    bool pathModeForce = false;
    bool overwriteModeForce = false;
    bool splitDest = true;
    bool elimDup = true;
    bool ntSecurity = false;
    bool showPassword = false;
    QStringList pathHistory;
};

struct CompressFormatSettings
{
    QString formatName;
    int level = -1;
    quint64 dictionarySize = 0;
    quint32 wordSize = 0;
    quint64 solidBlockSize = 0;
    bool solidSpecified = false;
    quint32 numThreads = 0;
    QString method;
    QString options;
    QString encryptionMethod;
    QString memUse;
    int timePrec = -1;
    bool saveMTime = true;
    bool saveATime = false;
    bool saveCTime = false;
    bool setArcMTime = false;
};

struct CompressSettings
{
    QString formatName = QStringLiteral("7z");
    int level = 5;
    bool showPassword = false;
    bool encryptHeaders = false;
    bool ntSecurity = false;
    bool altStreams = false;
    bool hardLinks = false;
    bool symLinks = false;
    bool preserveATime = false;
    QStringList archiveHistory;
    QMap<QString, CompressFormatSettings> formats;
};

enum ToolbarMaskFlags : quint32
{
    Toolbar_Archive = 1u << 0,
    Toolbar_Standard = 1u << 1,
    Toolbar_LargeButtons = 1u << 2,
    Toolbar_ShowText = 1u << 3
};

class SettingsService
{
public:
    explicit SettingsService(const QString &iniFilePath = QString());
    ~SettingsService();

    static SettingsService &instance();

    QString settingsFilePath() const;
    void sync();

    FmViewSettings fmSettings() const;
    void setFmSettings(const FmViewSettings &settings);

    WindowLayoutSettings windowLayout() const;
    void setWindowLayout(const WindowLayoutSettings &layout);

    quint32 toolbarsMask() const;
    void setToolbarsMask(quint32 mask);

    int panelListMode(int panelIndex) const;
    void setPanelListMode(int panelIndex, int mode);

    bool panelFlatView(int panelIndex) const;
    void setPanelFlatView(int panelIndex, bool flat);

    QString panelPath(int panelIndex) const;
    void setPanelPath(int panelIndex, const QString &path);

    ListViewColumnsState listViewState(const QString &viewId) const;
    void setListViewState(const QString &viewId, const ListViewColumnsState &state);

    FoldersSettings foldersSettings() const;
    void setFoldersSettings(const FoldersSettings &settings);
    QString resolveWorkingDir(const QString &archivePath) const;

    EditorSettings editorSettings() const;
    void setEditorSettings(const EditorSettings &settings);

    SystemSettings systemSettings() const;
    void setSystemSettings(const SystemSettings &settings);

    ExtractSettings extractSettings() const;
    void setExtractSettings(const ExtractSettings &settings);

    CompressSettings compressSettings() const;
    void setCompressSettings(const CompressSettings &settings);

    QStringList folderHistory() const;
    void addFolderHistory(const QString &path, int maxEntries = 20);
    void clearFolderHistory();

    QStringList copyHistory() const;
    void addCopyHistory(const QString &path, int maxEntries = 20);

    QStringList compressArchiveHistory() const;
    void addCompressArchiveHistory(const QString &path, int maxEntries = 20);

    QStringList extractPathHistory() const;
    void addExtractPathHistory(const QString &path, int maxEntries = 16);

    QStringList splitPathHistory() const;
    void addSplitPathHistory(const QString &path, int maxEntries = 16);

    QStringList favorites() const;
    void setFavorites(const QStringList &paths);
    QString favorite(int index) const;
    void setFavorite(int index, const QString &path);
    void addFavorite(const QString &path);
    void removeFavorite(int index);

private:
    struct Impl;
    std::unique_ptr<Impl> d;
};

} // namespace Core
} // namespace SevenZip
