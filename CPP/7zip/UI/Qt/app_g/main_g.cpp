// SPDX-License-Identifier: LGPL-2.1-or-later
// Copyright (C) 1999-2026 Igor Pavlov and Qt6 Linux Port contributors
// Modified 2026-12-24 / 2026-12-25: Qt6 GUI modernization, theming, and UI fixes.

#include "common/FormatHelpers.h"
#include "common/QtStringUtils.h"
#include "core/ArchiveService.h"
#include "core/BenchmarkService.h"
#include "core/FileSystemService.h"
#include "core/HashService.h"
#include "dialogs/AppTheme.h"
#include "dialogs/BenchmarkDialog.h"
#include "dialogs/CompressDialog.h"
#include "dialogs/DialogUtils.h"
#include "dialogs/ExtractDialog.h"
#include "dialogs/HashDialog.h"
#include "dialogs/PasswordDialog.h"
#include "dialogs/ProgressDialog.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QTextStream>

#include <cstdio>

namespace {

enum ExitCode {
    ExitSuccess = 0,
    ExitWarning = 1,
    ExitFatalError = 2,
    ExitUserError = 7,
    ExitMemoryError = 8,
    ExitUserBreak = 255
};

enum class CommandType {
    None,
    Add,
    Update,
    Delete,
    Test,
    Extract,
    ExtractFull,
    Benchmark,
    Hash,
    Rename
};

struct ParsedCli {
    CommandType command = CommandType::None;
    bool helpMode = false;
    bool showDialog = false;
    bool assumeYes = false;
    bool passwordFlag = false;
    bool sfxMode = false;
    bool deleteAfter = false;
    bool openShareForWrite = false;
    bool setArcMTime = false;
    bool storeSymLinks = false;
    bool storeHardLinks = false;
    bool storeAltStreams = false;
    bool storeNtSecurity = false;
    bool elimDupSet = false;
    bool elimDupVal = true;
    bool overwriteForce = false;
    SevenZip::Core::OverwriteMode overwriteMode = SevenZip::Core::OverwriteMode::Ask;
    bool pathModeForce = false;
    SevenZip::Core::ExtractPathMode extractPathMode = SevenZip::Core::ExtractPathMode::FullPaths;
    SevenZip::Core::CompressPathMode compressPathMode = SevenZip::Core::CompressPathMode::Relative;
    SevenZip::Core::ExtractOutDirMode outDirMode = SevenZip::Core::ExtractOutDirMode::Direct;

    QString archiveName;
    QString outputDir;
    QString workingDir;
    QString formatType;
    QString password;
    QString sfxModule;
    QStringList hashMethods;
    QStringList includeWildcards;
    QStringList inputFiles;
    QStringList volumeStrings;
    QStringList rawMethodProps;
    quint64 extractMemLimit = 0;
    quint32 benchPasses = 1;
    bool benchPassesSet = false;
};

static QString usageText()
{
    return QStringLiteral(
        "7-Zip Qt6 GUI (7zG)\n\n"
        "Usage: 7zG <command> [<switches>...] <archive_name> [<file_names>...]\n\n"
        "Commands:\n"
        "  a : Add files to archive\n"
        "  u : Update files to archive\n"
        "  x : eXtract files with full paths\n"
        "  e : Extract files from archive (without directory names)\n"
        "  t : Test integrity of archive\n"
        "  d : Delete files from archive\n"
        "  rn: Rename files in archive\n"
        "  b : Benchmark\n"
        "  h : Calculate hash values for files\n\n"
        "Switches:\n"
        "  -ad       : Show dialog (Add / Extract)\n"
        "  -o{dir}   : Set output directory\n"
        "  -p{pass}  : Set password\n"
        "  -t{type}  : Set type of archive (7z, zip, tar, gz, bz2, xz, ...)\n"
        "  -m{param} : Set compression method parameter (-mx9, -m0=lzma2, -mhe=on, -mmt=4, ...)\n"
        "  -v{size}  : Create volumes (e.g. -v10m)\n"
        "  -ao{a|s|u|t} : Overwrite mode (all, skip, auto rename, rename existing)\n"
        "  -y        : Assume Yes on all queries\n"
        "  -sfx      : Create SFX archive\n"
        "  -sdel     : Delete files after compression\n"
        "  -scrc{m}  : Set hash function (CRC32, CRC64, SHA1, SHA256, BLAKE2sp, XXH64, *)\n"
        "  -spe      : Eliminate duplication of root folder (-spe- to disable)\n"
        "  -spf[2]   : Use fully qualified file paths\n"
        "  -h / -?   : Show this help\n");
}

static bool parseSizeBytes(const QString &spec, quint64 &outBytes)
{
    bool ok = false;
    const QList<quint64> list = SevenZip::Core::FileSystemService::parseVolumeSizes(spec, &ok);
    if (!ok || list.isEmpty())
        return false;
    outBytes = list.first();
    return true;
}

static bool expandListFile(const QString &listPath, QStringList &outItems, QString &errorMsg)
{
    QFile f(listPath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        errorMsg = QStringLiteral("Cannot open listfile: %1").arg(listPath);
        return false;
    }
    QTextStream ts(&f);
    while (!ts.atEnd())
    {
        const QString line = ts.readLine().trimmed();
        if (!line.isEmpty())
            outItems.append(line);
    }
    return true;
}

static bool parseCli(const QStringList &args, ParsedCli &out, QString &errorMsg)
{
    QStringList positional;
    bool stopSwitches = false;

    for (int i = 1; i < args.size(); ++i)
    {
        const QString &arg = args.at(i);
        if (!stopSwitches && arg == QLatin1String("--"))
        {
            stopSwitches = true;
            continue;
        }
        if (!stopSwitches && arg.startsWith(QLatin1Char('-')) && arg.size() > 1)
        {
            const QString sw = arg.mid(1);
            const QString swLow = sw.toLower();

            if (swLow == QLatin1String("h") || swLow == QLatin1String("?") || swLow == QLatin1String("-help"))
            {
                out.helpMode = true;
                continue;
            }
            if (swLow == QLatin1String("ad"))
            {
                out.showDialog = true;
                continue;
            }
            if (swLow == QLatin1String("y"))
            {
                out.assumeYes = true;
                continue;
            }
            if (swLow.startsWith(QLatin1Char('o')))
            {
                out.outputDir = sw.mid(1);
                continue;
            }
            if (swLow.startsWith(QLatin1Char('w')))
            {
                out.workingDir = sw.mid(1);
                continue;
            }
            if (swLow.startsWith(QLatin1Char('p')))
            {
                out.passwordFlag = true;
                out.password = sw.mid(1);
                continue;
            }
            if (swLow.startsWith(QLatin1Char('t')))
            {
                out.formatType = sw.mid(1);
                continue;
            }
            if (swLow.startsWith(QLatin1Char('m')))
            {
                out.rawMethodProps.append(sw.mid(1));
                continue;
            }
            if (swLow.startsWith(QLatin1Char('v')))
            {
                out.volumeStrings.append(sw.mid(1));
                continue;
            }
            if (swLow.startsWith(QLatin1String("ao")))
            {
                const QString sub = swLow.mid(2);
                if (sub == QLatin1String("a")) out.overwriteMode = SevenZip::Core::OverwriteMode::Overwrite;
                else if (sub == QLatin1String("s")) out.overwriteMode = SevenZip::Core::OverwriteMode::Skip;
                else if (sub == QLatin1String("u")) out.overwriteMode = SevenZip::Core::OverwriteMode::Rename;
                else if (sub == QLatin1String("t")) out.overwriteMode = SevenZip::Core::OverwriteMode::RenameExisting;
                else
                {
                    errorMsg = QStringLiteral("Unsupported switch: %1").arg(arg);
                    return false;
                }
                out.overwriteForce = true;
                continue;
            }
            if (swLow == QLatin1String("spe"))
            {
                out.elimDupSet = true;
                out.elimDupVal = true;
                continue;
            }
            if (swLow == QLatin1String("spe-"))
            {
                out.elimDupSet = true;
                out.elimDupVal = false;
                continue;
            }
            if (swLow == QLatin1String("spf"))
            {
                out.pathModeForce = true;
                out.extractPathMode = SevenZip::Core::ExtractPathMode::AbsPaths;
                out.compressPathMode = SevenZip::Core::CompressPathMode::Absolute;
                continue;
            }
            if (swLow == QLatin1String("spf2"))
            {
                out.pathModeForce = true;
                out.extractPathMode = SevenZip::Core::ExtractPathMode::FullPaths;
                out.compressPathMode = SevenZip::Core::CompressPathMode::Full;
                continue;
            }
            if (swLow.startsWith(QLatin1String("spo")))
            {
                const QString sub = swLow.mid(3);
                if (sub == QLatin1String("d")) out.outDirMode = SevenZip::Core::ExtractOutDirMode::Direct;
                else if (sub == QLatin1String("c")) out.outDirMode = SevenZip::Core::ExtractOutDirMode::AddArchiveName;
                else if (sub == QLatin1String("r")) out.outDirMode = SevenZip::Core::ExtractOutDirMode::ReplaceAsterisk;
                continue;
            }
            if (swLow.startsWith(QLatin1String("sfx")))
            {
                out.sfxMode = true;
                out.sfxModule = sw.mid(3);
                continue;
            }
            if (swLow == QLatin1String("sdel")) { out.deleteAfter = true; continue; }
            if (swLow == QLatin1String("ssw"))  { out.openShareForWrite = true; continue; }
            if (swLow == QLatin1String("stl"))  { out.setArcMTime = true; continue; }
            if (swLow == QLatin1String("snl"))  { out.storeSymLinks = true; continue; }
            if (swLow == QLatin1String("snl-")) { out.storeSymLinks = false; continue; }
            if (swLow == QLatin1String("snh"))  { out.storeHardLinks = true; continue; }
            if (swLow == QLatin1String("sns"))  { out.storeAltStreams = true; continue; }
            if (swLow == QLatin1String("sni"))  { out.storeNtSecurity = true; continue; }
            if (swLow.startsWith(QLatin1String("scrc")))
            {
                const QString method = sw.mid(4);
                out.hashMethods.append(method.isEmpty() ? QStringLiteral("CRC32") : method);
                continue;
            }
            if (swLow.startsWith(QLatin1String("smemx")))
            {
                quint64 lim = 0;
                if (!parseSizeBytes(sw.mid(5), lim))
                {
                    errorMsg = QStringLiteral("Unsupported -smemx switch: %1").arg(arg);
                    return false;
                }
                out.extractMemLimit = lim;
                continue;
            }
            if (swLow.startsWith(QLatin1String("i!")))
            {
                out.includeWildcards.append(sw.mid(2));
                continue;
            }
            if (swLow.startsWith(QLatin1String("i@")))
            {
                if (!expandListFile(sw.mid(2), out.includeWildcards, errorMsg))
                    return false;
                continue;
            }
            if (swLow.startsWith(QLatin1String("r")) || swLow.startsWith(QLatin1String("ba"))
                || swLow.startsWith(QLatin1String("bd")) || swLow.startsWith(QLatin1String("bt"))
                || swLow.startsWith(QLatin1String("bb")) || swLow.startsWith(QLatin1String("bs"))
                || swLow.startsWith(QLatin1String("sc")) || swLow.startsWith(QLatin1String("sa"))
                || swLow.startsWith(QLatin1String("sl")) || swLow.startsWith(QLatin1String("st")))
            {
                // Accepted compatibility switches
                continue;
            }
            errorMsg = QStringLiteral("Unsupported switch: %1").arg(arg);
            return false;
        }
        positional.append(arg);
    }

    if (out.helpMode)
        return true;

    if (positional.isEmpty())
    {
        errorMsg = QStringLiteral("Specify command");
        return false;
    }

    const QString cmd = positional.first().toLower();
    if (cmd == QLatin1String("a")) out.command = CommandType::Add;
    else if (cmd == QLatin1String("u")) out.command = CommandType::Update;
    else if (cmd == QLatin1String("d")) out.command = CommandType::Delete;
    else if (cmd == QLatin1String("rn")) out.command = CommandType::Rename;
    else if (cmd == QLatin1String("t")) out.command = CommandType::Test;
    else if (cmd == QLatin1String("x")) out.command = CommandType::ExtractFull;
    else if (cmd == QLatin1String("e")) out.command = CommandType::Extract;
    else if (cmd == QLatin1String("b")) out.command = CommandType::Benchmark;
    else if (cmd == QLatin1String("h")) out.command = CommandType::Hash;
    else
    {
        errorMsg = QStringLiteral("Unsupported command: %1").arg(positional.first());
        return false;
    }

    int idx = 1;
    if (out.command == CommandType::Benchmark)
    {
        if (idx < positional.size())
        {
            bool ok = false;
            const quint32 passes = positional.at(idx).toUInt(&ok);
            if (!ok)
            {
                errorMsg = QStringLiteral("Incorrect number of benchmark iterations: %1").arg(positional.at(idx));
                return false;
            }
            out.benchPasses = passes;
            out.benchPassesSet = true;
            ++idx;
        }
        return true;
    }

    if (out.command == CommandType::Hash)
    {
        for (; idx < positional.size(); ++idx)
        {
            const QString &p = positional.at(idx);
            if (p.startsWith(QLatin1Char('@')))
            {
                if (!expandListFile(p.mid(1), out.inputFiles, errorMsg))
                    return false;
            }
            else
            {
                out.inputFiles.append(p);
            }
        }
        if (out.inputFiles.isEmpty())
            out.inputFiles.append(QStringLiteral("."));
        return true;
    }

    if (idx >= positional.size())
    {
        errorMsg = QStringLiteral("Cannot find archive name");
        return false;
    }
    out.archiveName = positional.at(idx++);

    for (; idx < positional.size(); ++idx)
    {
        const QString &p = positional.at(idx);
        if (p.startsWith(QLatin1Char('@')))
        {
            if (!expandListFile(p.mid(1), out.inputFiles, errorMsg))
                return false;
        }
        else
        {
            out.inputFiles.append(p);
        }
    }

    return true;
}

static void applyMethodProps(const QStringList &rawProps, SevenZip::Core::CompressOptions &opts)
{
    QStringList passthrough;
    for (const QString &p : rawProps)
    {
        const QString low = p.toLower();
        if (low.startsWith(QLatin1String("x=")))
        {
            bool ok = false;
            const int lvl = low.mid(2).toInt(&ok);
            if (ok) opts.level = lvl;
        }
        else if (low.startsWith(QLatin1Char('x')) && low.size() == 2 && low.at(1).isDigit())
        {
            opts.level = low.at(1).digitValue();
        }
        else if (low.startsWith(QLatin1String("0=")) || low.startsWith(QLatin1String("m=")))
        {
            opts.method = p.mid(2);
        }
        else if (low.startsWith(QLatin1String("he=")))
        {
            opts.encryptHeaders = (low.mid(3) == QLatin1String("on") || low.mid(3) == QLatin1String("1"));
        }
        else if (low == QLatin1String("he"))
        {
            opts.encryptHeaders = true;
        }
        else if (low.startsWith(QLatin1String("em=")))
        {
            opts.encryptionMethod = p.mid(3);
        }
        else if (low.startsWith(QLatin1String("mt=")))
        {
            bool ok = false;
            const quint32 t = low.mid(3).toUInt(&ok);
            if (ok) opts.numThreads = t;
        }
        else if (low.startsWith(QLatin1String("d=")) || low.startsWith(QLatin1String("0d=")))
        {
            const int eq = p.indexOf(QLatin1Char('='));
            quint64 sz = 0;
            if (parseSizeBytes(p.mid(eq + 1), sz))
                opts.dictionarySize = sz;
        }
        else if (low.startsWith(QLatin1String("s=")))
        {
            const QString val = low.mid(2);
            opts.solidSpecified = true;
            if (val == QLatin1String("off") || val == QLatin1String("0"))
                opts.solidBlockSize = 0;
            else if (val == QLatin1String("on"))
                opts.solidBlockSize = static_cast<quint64>(-1);
            else
            {
                quint64 sz = 0;
                if (parseSizeBytes(val, sz))
                    opts.solidBlockSize = sz;
            }
        }
        else if (low.startsWith(QLatin1String("memuse=")))
        {
            opts.memUsage = p.mid(7);
        }
        else
        {
            passthrough.append(p);
        }
    }
    if (!passthrough.isEmpty())
        opts.customParameters = passthrough.join(QLatin1Char(' '));
}

static void applyBenchmarkProps(const QStringList &rawProps, SevenZip::Core::BenchmarkOptions &opts)
{
    for (const QString &p : rawProps)
    {
        const QString low = p.toLower();
        if (low.startsWith(QLatin1String("mt=")))
        {
            bool ok = false;
            const quint32 t = low.mid(3).toUInt(&ok);
            if (ok) opts.numThreads = t;
        }
        else if (low.startsWith(QLatin1String("mt")) && low.size() > 2)
        {
            bool ok = false;
            const quint32 t = low.mid(2).toUInt(&ok);
            if (ok) opts.numThreads = t;
        }
        else if (low.startsWith(QLatin1String("d=")))
        {
            quint64 sz = 0;
            if (parseSizeBytes(p.mid(2), sz))
                opts.dictionarySize = sz;
        }
        else if (low.startsWith(QLatin1Char('d')) && low.size() > 1)
        {
            quint64 sz = 0;
            if (parseSizeBytes(p.mid(1), sz))
                opts.dictionarySize = sz;
        }
    }
}

static int exitCodeFromResult(const SevenZip::Core::OperationResult &res)
{
    if (!res.ok && !res.errorMessage.isEmpty())
        std::fprintf(stderr, "7zG: %s\n", res.errorMessage.toUtf8().constData());
    if (res.cancelled)
        return ExitUserBreak;
    if (res.ok)
        return res.warnings.isEmpty() ? ExitSuccess : ExitWarning;
    if (res.exitCode != 0)
        return res.exitCode;
    return ExitFatalError;
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("7-Zip"));
    app.setApplicationDisplayName(QStringLiteral("7-Zip"));
    app.setOrganizationName(QStringLiteral("7-Zip"));
    SevenZip::UI::AppTheme::applySavedTheme(app);
    app.setWindowIcon(SevenZip::UI::sevenZipWindowIcon());

    // Locate bundled 7z.so beside 7zG executable if available
    const QString local7zSo = QCoreApplication::applicationDirPath() + QStringLiteral("/7z.so");
    if (QFileInfo::exists(local7zSo))
        SevenZip::Core::ArchiveService::instance().setSevenZipLibraryPath(local7zSo);

    ParsedCli cli;
    QString parseError;
    if (!parseCli(app.arguments(), cli, parseError))
    {
        std::fprintf(stderr, "7zG: %s\n", parseError.toUtf8().constData());
        QMessageBox::critical(nullptr, QStringLiteral("7-Zip"), parseError + QStringLiteral("\n\n") + usageText());
        return ExitUserError;
    }

    if (cli.helpMode)
    {
        std::printf("%s\n", usageText().toUtf8().constData());
        if (!cli.assumeYes)
            QMessageBox::information(nullptr, QStringLiteral("7-Zip"), usageText());
        return ExitSuccess;
    }

    QString initError;
    if (!SevenZip::Core::ArchiveService::instance().initialize(&initError))
    {
        if (!cli.assumeYes)
            QMessageBox::critical(nullptr, QStringLiteral("7-Zip"), initError);
        std::fprintf(stderr, "7zG init error: %s\n", initError.toUtf8().constData());
        return ExitFatalError;
    }

    if (cli.command == CommandType::Benchmark)
    {
        SevenZip::Core::BenchmarkOptions bOpts;
        if (cli.benchPassesSet)
            bOpts.numPasses = cli.benchPasses;
        applyBenchmarkProps(cli.rawMethodProps, bOpts);

        SevenZip::UI::BenchmarkDialog dlg;
        dlg.setInitialOptions(bOpts);
        dlg.exec();
        return ExitSuccess;
    }

    if (cli.command == CommandType::Hash)
    {
        QStringList algos = cli.hashMethods;
        if (algos.isEmpty())
            algos << QStringLiteral("CRC32");
        else if (algos.contains(QStringLiteral("*")))
            algos = SevenZip::Core::HashService::instance().availableAlgorithms();

        if (cli.assumeYes)
        {
            SevenZip::Core::HashSummary summary;
            const SevenZip::Core::OperationResult res = SevenZip::UI::ProgressDialog::runTask(
                nullptr,
                QObject::tr("Calculating checksum..."),
                false,
                [&](const SevenZip::Core::ProgressCallback &pcb,
                    const SevenZip::Core::PasswordCallback &,
                    const SevenZip::Core::OverwriteCallback &,
                    const SevenZip::Core::CancelToken &cancel) {
                    summary = SevenZip::Core::HashService::instance().computeHashes(cli.inputFiles, algos, pcb, cancel);
                    SevenZip::Core::OperationResult r;
                    r.cancelled = cancel.isCancelled();
                    r.ok = (summary.numErrors == 0 && !r.cancelled);
                    r.warnings = summary.errors;
                    return r;
                },
                true);
            std::printf("%s\n", SevenZip::Core::HashService::formatHashReport(summary).toUtf8().constData());
            return exitCodeFromResult(res);
        }

        const SevenZip::Core::OperationResult res =
            SevenZip::UI::HashDialog::computeAndShow(nullptr, cli.inputFiles, algos);
        return exitCodeFromResult(res);
    }

    if (cli.command == CommandType::Test
        || cli.command == CommandType::Extract
        || cli.command == CommandType::ExtractFull)
    {
        SevenZip::Core::ExtractOptions eo;
        eo.testMode = (cli.command == CommandType::Test);
        eo.outputDir = cli.outputDir.isEmpty() ? QDir::currentPath() : cli.outputDir;
        eo.pathMode = cli.pathModeForce
                          ? cli.extractPathMode
                          : ((cli.command == CommandType::Extract)
                                 ? SevenZip::Core::ExtractPathMode::NoPaths
                                 : SevenZip::Core::ExtractPathMode::FullPaths);
        eo.overwriteMode = cli.overwriteForce
                               ? cli.overwriteMode
                               : (cli.assumeYes
                                      ? SevenZip::Core::OverwriteMode::Overwrite
                                      : SevenZip::Core::OverwriteMode::Ask);
        eo.outDirMode = cli.outDirMode;
        eo.elimDup = cli.elimDupSet ? cli.elimDupVal : true;
        eo.assumeYes = cli.assumeYes;
        eo.password = cli.password;
        eo.includeWildcards = cli.includeWildcards + cli.inputFiles;
        eo.memLimitBytes = cli.extractMemLimit;

        if (!eo.testMode && cli.showDialog)
        {
            SevenZip::UI::ExtractDialog dlg;
            dlg.setArchivePath(cli.archiveName);
            dlg.setForcePathMode(cli.pathModeForce);
            dlg.setForceOverwriteMode(cli.overwriteForce);
            dlg.setOptions(eo);
            if (dlg.exec() != QDialog::Accepted)
                return ExitUserBreak;
            eo = dlg.options();
        }

        if (cli.passwordFlag && eo.password.isEmpty() && !cli.assumeYes)
        {
            if (!SevenZip::UI::PasswordDialog::getPassword(nullptr, eo.password))
                return ExitUserBreak;
        }

        const QString title = eo.testMode ? QObject::tr("Testing") : QObject::tr("Extracting");
        SevenZip::Core::OperationResult opRes = SevenZip::UI::ProgressDialog::runTask(
            nullptr,
            title,
            true,
            [&](const SevenZip::Core::ProgressCallback &pcb,
                const SevenZip::Core::PasswordCallback &pwcb,
                const SevenZip::Core::OverwriteCallback &owcb,
                const SevenZip::Core::CancelToken &cancel) {
                if (eo.testMode)
                    return SevenZip::Core::ArchiveService::instance().test(cli.archiveName, eo, pcb, pwcb, cancel);
                return SevenZip::Core::ArchiveService::instance().extract(cli.archiveName, eo, pcb, pwcb, owcb, cancel);
            },
            cli.assumeYes);

        if (eo.testMode && opRes.ok && !opRes.cancelled && !cli.assumeYes)
        {
            QMessageBox::information(
                nullptr,
                title,
                QObject::tr("Archive: %1\nFiles: %2\nSize: %3\n\nNo errors.")
                    .arg(cli.archiveName,
                         Z7Qt::formatSize(opRes.processedFiles),
                         Z7Qt::formatSize(opRes.processedBytes)));
        }

        return exitCodeFromResult(opRes);
    }

    if (cli.command == CommandType::Add || cli.command == CommandType::Update)
    {
        SevenZip::Core::CompressOptions co;
        co.archivePath = cli.archiveName;
        if (!cli.formatType.isEmpty())
            co.formatName = cli.formatType;
        else
            co.formatName = SevenZip::Core::ArchiveService::instance().detectFormatForPath(cli.archiveName);
        if (co.formatName.isEmpty())
            co.formatName = QStringLiteral("7z");

        co.updateMode = (cli.command == CommandType::Update)
                            ? SevenZip::Core::UpdateMode::Update
                            : SevenZip::Core::UpdateMode::Add;
        co.pathMode = cli.compressPathMode;
        co.password = cli.password;
        co.sfxMode = cli.sfxMode;
        co.sfxModulePath = cli.sfxModule;
        co.deleteAfterCompression = cli.deleteAfter;
        co.openShareForWrite = cli.openShareForWrite;
        co.setArchiveMTime = cli.setArcMTime;
        co.storeSymLinks = cli.storeSymLinks;
        co.storeHardLinks = cli.storeHardLinks;
        co.storeAltStreams = cli.storeAltStreams;
        co.storeNtSecurity = cli.storeNtSecurity;
        co.workingDir = cli.workingDir;

        for (const QString &vs : cli.volumeStrings)
        {
            bool ok = false;
            const QList<quint64> sizes = SevenZip::Core::FileSystemService::parseVolumeSizes(vs, &ok);
            if (!ok || sizes.isEmpty())
            {
                const QString msg = QStringLiteral("Incorrect volume size: %1").arg(vs);
                if (!cli.assumeYes)
                    QMessageBox::critical(nullptr, QStringLiteral("7-Zip"), msg);
                return ExitUserError;
            }
            co.volumeSizes.append(sizes);
        }

        applyMethodProps(cli.rawMethodProps, co);

        QStringList inputs = cli.inputFiles;
        if (inputs.isEmpty())
            inputs.append(QStringLiteral("*"));

        if (cli.showDialog)
        {
            SevenZip::UI::CompressDialog dlg;
            if (inputs.size() == 1)
            {
                const QFileInfo fi(inputs.first());
                if (fi.exists() && !fi.isDir())
                    dlg.setSingleFileMode(true, fi.fileName());
            }
            dlg.setOptions(co);
            if (dlg.exec() != QDialog::Accepted)
                return ExitUserBreak;
            co = dlg.options();
        }
        else if (cli.passwordFlag && co.password.isEmpty() && !cli.assumeYes)
        {
            if (!SevenZip::UI::PasswordDialog::getPassword(nullptr, co.password))
                return ExitUserBreak;
        }

        const SevenZip::Core::OperationResult opRes = SevenZip::UI::ProgressDialog::runTask(
            nullptr,
            QObject::tr("Compressing"),
            true,
            [&](const SevenZip::Core::ProgressCallback &pcb,
                const SevenZip::Core::PasswordCallback &pwcb,
                const SevenZip::Core::OverwriteCallback &,
                const SevenZip::Core::CancelToken &cancel) {
                return SevenZip::Core::ArchiveService::instance().compress(co, inputs, pcb, pwcb, cancel);
            },
            cli.assumeYes);

        return exitCodeFromResult(opRes);
    }

    if (cli.command == CommandType::Delete)
    {
        if (cli.inputFiles.isEmpty())
        {
            if (!cli.assumeYes)
                QMessageBox::critical(nullptr, QStringLiteral("7-Zip"), QStringLiteral("Specify items to delete"));
            return ExitUserError;
        }
        const SevenZip::Core::OperationResult opRes = SevenZip::UI::ProgressDialog::runTask(
            nullptr,
            QObject::tr("Deleting..."),
            false,
            [&](const SevenZip::Core::ProgressCallback &pcb,
                const SevenZip::Core::PasswordCallback &pwcb,
                const SevenZip::Core::OverwriteCallback &,
                const SevenZip::Core::CancelToken &cancel) {
                SevenZip::Core::ArchiveOpenOptions openOpts;
                openOpts.archivePath = cli.archiveName;
                openOpts.formatOverride = cli.formatType;
                openOpts.password = cli.password;
                QString openErr;
                auto session = SevenZip::Core::ArchiveService::instance().openArchive(
                    openOpts, pcb, pwcb, cancel, &openErr);
                if (!session || !session->isOpen())
                {
                    SevenZip::Core::OperationResult r;
                    r.ok = false;
                    r.cancelled = cancel.isCancelled();
                    r.errorMessage = openErr.isEmpty() ? QObject::tr("Cannot open archive") : openErr;
                    return r;
                }
                QList<quint32> indices;
                const QList<SevenZip::Core::ArchiveItem> items = session->listAllItems();
                for (const SevenZip::Core::ArchiveItem &it : items)
                {
                    for (const QString &wc : cli.inputFiles)
                    {
                        if (Z7Qt::matchesWildcardMask(wc, it.path) || Z7Qt::matchesWildcardMask(wc, it.name)
                            || it.path == wc || it.path.startsWith(wc + QLatin1Char('/')))
                        {
                            indices.append(it.index);
                            break;
                        }
                    }
                }
                if (indices.isEmpty())
                {
                    SevenZip::Core::OperationResult r;
                    r.ok = true;
                    return r;
                }
                return session->deleteItems(indices, {}, pcb, pwcb, cancel);
            },
            cli.assumeYes);
        return exitCodeFromResult(opRes);
    }

    if (cli.command == CommandType::Rename)
    {
        if (cli.inputFiles.size() < 2 || (cli.inputFiles.size() % 2) != 0)
        {
            const QString msg = QStringLiteral("Rename command requires old/new path pairs");
            if (!cli.assumeYes)
                QMessageBox::critical(nullptr, QStringLiteral("7-Zip"), msg);
            return ExitUserError;
        }
        const SevenZip::Core::OperationResult opRes = SevenZip::UI::ProgressDialog::runTask(
            nullptr,
            QObject::tr("Renaming..."),
            false,
            [&](const SevenZip::Core::ProgressCallback &pcb,
                const SevenZip::Core::PasswordCallback &pwcb,
                const SevenZip::Core::OverwriteCallback &,
                const SevenZip::Core::CancelToken &cancel) {
                SevenZip::Core::ArchiveOpenOptions openOpts;
                openOpts.archivePath = cli.archiveName;
                openOpts.formatOverride = cli.formatType;
                openOpts.password = cli.password;
                QString openErr;
                auto session = SevenZip::Core::ArchiveService::instance().openArchive(
                    openOpts, pcb, pwcb, cancel, &openErr);
                if (!session || !session->isOpen())
                {
                    SevenZip::Core::OperationResult r;
                    r.ok = false;
                    r.cancelled = cancel.isCancelled();
                    r.errorMessage = openErr.isEmpty() ? QObject::tr("Cannot open archive") : openErr;
                    return r;
                }
                const QList<SevenZip::Core::ArchiveItem> items = session->listAllItems();
                SevenZip::Core::OperationResult lastRes;
                for (int i = 0; i + 1 < cli.inputFiles.size(); i += 2)
                {
                    const QString &oldPath = cli.inputFiles.at(i);
                    const QString &newPath = cli.inputFiles.at(i + 1);
                    quint32 foundIdx = static_cast<quint32>(-1);
                    for (const SevenZip::Core::ArchiveItem &it : items)
                    {
                        if (it.path == oldPath || it.name == oldPath)
                        {
                            foundIdx = it.index;
                            break;
                        }
                    }
                    if (foundIdx == static_cast<quint32>(-1))
                    {
                        lastRes.ok = false;
                        lastRes.errorMessage = QObject::tr("Item not found in archive: %1").arg(oldPath);
                        return lastRes;
                    }
                    lastRes = session->renameItem(foundIdx, oldPath, newPath, pcb, pwcb, cancel);
                    if (!lastRes.ok)
                        return lastRes;
                }
                return lastRes;
            },
            cli.assumeYes);
        return exitCodeFromResult(opRes);
    }

    QMessageBox::warning(nullptr, QStringLiteral("7-Zip"), QStringLiteral("Unsupported command in GUI mode"));
    return ExitUserError;
}
