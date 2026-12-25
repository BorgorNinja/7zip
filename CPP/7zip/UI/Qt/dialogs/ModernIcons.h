// SPDX-License-Identifier: LGPL-2.1-or-later
// Copyright (C) 2026 7-Zip Qt6 Linux Port contributors
// Added 2026-12-24: Pure-Qt6Gui QPainter vector icon rendering.

#pragma once

#include <QIcon>
#include <QPixmap>
#include <QString>

namespace SevenZip {
namespace UI {

enum class ToolbarActionIcon
{
    Add = 0,
    Extract,
    Test,
    Copy,
    Move,
    Delete,
    Info
};

enum class NavActionIcon
{
    Up = 0,
    Home,
    Computer,
    Refresh,
    Folder,
    DriveRoot,
    DriveDisk,
    DriveRemovable,
    DualPane,
    SinglePane,
    ThemeAuto,
    ThemeLight,
    ThemeDark,
    Lock,
    Benchmark,
    Options,
    Search,
    Warning,
    Check
};

class ModernIcons
{
public:
    static QPixmap sevenZipEmblemPixmap(int logicalSize, bool dark = false);
    static QIcon sevenZipAppIcon(bool dark = false);

    static QIcon toolbarIcon(ToolbarActionIcon action, bool dark = false);
    static QIcon navIcon(NavActionIcon action, bool dark = false);
    static QIcon fileTypeIcon(const QString &extension,
                              bool isDir,
                              bool isSymLink,
                              bool isEncrypted,
                              bool dark = false);
};

} // namespace UI
} // namespace SevenZip
