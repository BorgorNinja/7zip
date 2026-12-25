// SPDX-License-Identifier: LGPL-2.1-or-later
// Copyright (C) 1999-2026 Igor Pavlov and Qt6 Linux Port contributors
// Modified 2026-12-24 / 2026-12-25: Qt6 GUI modernization, theming, and UI fixes.

#include "common/QtStringUtils.h"
#include "core/ArchiveService.h"
#include "dialogs/AppTheme.h"
#include "dialogs/DialogUtils.h"
#include "fm/MainWindow.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QMessageBox>
#include <QStringList>

#include <cstdio>

int main(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i)
    {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        if (arg == QLatin1String("-h") || arg == QLatin1String("--help") || arg == QLatin1String("-?"))
        {
            std::printf("Usage: 7zFM [path] [-t<format>]\n");
            return 0;
        }
    }

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("7-Zip File Manager"));
    app.setApplicationDisplayName(QStringLiteral("7-Zip File Manager"));
    app.setOrganizationName(QStringLiteral("7-Zip"));
    SevenZip::UI::AppTheme::applySavedTheme(app);
    app.setWindowIcon(SevenZip::UI::sevenZipWindowIcon());

    const QString local7zSo = QCoreApplication::applicationDirPath() + QStringLiteral("/7z.so");
    if (QFileInfo::exists(local7zSo))
        SevenZip::Core::ArchiveService::instance().setSevenZipLibraryPath(local7zSo);

    QString initError;
    if (!SevenZip::Core::ArchiveService::instance().initialize(&initError))
    {
        std::fprintf(stderr, "7zFM init error: %s\n", initError.toUtf8().constData());
        QMessageBox::critical(nullptr, QStringLiteral("7-Zip"), initError);
        return 1;
    }

    QString initialPath;
    QString initialFormat;
    const QStringList args = app.arguments();
    for (int i = 1; i < args.size(); ++i)
    {
        const QString &arg = args.at(i);
        if (arg == QLatin1String("-h") || arg == QLatin1String("--help") || arg == QLatin1String("-?"))
        {
            std::printf("Usage: 7zFM [path] [-t<format>]\n");
            return 0;
        }
        if (arg.startsWith(QStringLiteral("-t"), Qt::CaseInsensitive) && arg.size() > 2)
        {
            initialFormat = arg.mid(2);
            continue;
        }
        if (initialPath.isEmpty())
            initialPath = arg;
    }

    SevenZip::FM::MainWindow win(initialPath, initialFormat);
    win.show();
    return app.exec();
}
