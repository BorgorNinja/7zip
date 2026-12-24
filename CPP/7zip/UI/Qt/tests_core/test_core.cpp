#include "core/ArchiveService.h"
#include "core/BenchmarkService.h"
#include "core/CoreTypes.h"
#include "core/FileSystemService.h"
#include "core/HashService.h"
#include "core/SettingsService.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QtTest/QtTest>

using namespace SevenZip::Core;

namespace {

bool writeBytes(const QString &path, const QByteArray &data)
{
    QFileInfo fi(path);
    if (!fi.dir().exists() && !QDir().mkpath(fi.absolutePath()))
        return false;
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    if (f.write(data) != data.size())
        return false;
    f.close();
    return true;
}

QByteArray readBytes(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return f.readAll();
}

QByteArray makePseudoRandomData(int bytes)
{
    QByteArray out(bytes, Qt::Uninitialized);
    QRandomGenerator rng(0x72697037U);
    for (int i = 0; i < bytes; ++i)
        out[i] = static_cast<char>((rng.generate() & 0xFF) ^ ((i * 13) & 0x3F));
    return out;
}

QString find7zzBinary()
{
    const QString candidate = QDir(QCoreApplication::applicationDirPath())
        .filePath(QStringLiteral("../../Bundles/Alone2/_o/7zz"));
    if (QFileInfo::exists(candidate))
        return QFileInfo(candidate).canonicalFilePath();
    return QString();
}

} // namespace

class TestCore : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QString err;
        const bool ok = ArchiveService::instance().initialize(&err);
        QVERIFY2(ok, qPrintable(err));
        QVERIFY(ArchiveService::instance().isLoaded());
        QVERIFY(!ArchiveService::instance().loadedLibraryPath().isEmpty());
        qDebug() << "Loaded 7z.so:" << ArchiveService::instance().loadedLibraryPath()
                 << "version:" << ArchiveService::instance().engineVersion();
    }

    void testEngineDiscovery()
    {
        auto &svc = ArchiveService::instance();
        QCOMPARE(svc.engineVersion(), QStringLiteral("26.06"));
        QVERIFY(svc.engineCopyright().contains(QStringLiteral("Igor Pavlov")));

        const auto formats = svc.supportedFormats();
        QVERIFY(formats.size() >= 20);

        QStringList fmtNames;
        for (const auto &f : formats)
            fmtNames.append(f.name.toLower());
        QVERIFY(fmtNames.contains(QStringLiteral("7z")));
        QVERIFY(fmtNames.contains(QStringLiteral("zip")));
        QVERIFY(fmtNames.contains(QStringLiteral("tar")));
        QVERIFY(fmtNames.contains(QStringLiteral("gzip")));
        QVERIFY(fmtNames.contains(QStringLiteral("bzip2")));
        QVERIFY(fmtNames.contains(QStringLiteral("xz")));

        const auto codecs = svc.supportedCodecs();
        QVERIFY(codecs.size() >= 10);
        QStringList codecNames;
        for (const auto &c : codecs)
            codecNames.append(c.name);
        QVERIFY(codecNames.contains(QStringLiteral("LZMA2")));
        QVERIFY(codecNames.contains(QStringLiteral("LZMA")));
        QVERIFY(codecNames.contains(QStringLiteral("Deflate")));

        const auto hashes = svc.supportedHashMethods();
        QVERIFY(hashes.contains(QStringLiteral("CRC32")));
        QVERIFY(hashes.contains(QStringLiteral("CRC64")));
        QVERIFY(hashes.contains(QStringLiteral("SHA1")));
        QVERIFY(hashes.contains(QStringLiteral("SHA256")));
        QVERIFY(hashes.contains(QStringLiteral("BLAKE2sp")));
        QVERIFY(hashes.contains(QStringLiteral("XXH64")));

        QVERIFY(svc.formatSupportsUpdate(QStringLiteral("7z")));
        QVERIFY(svc.formatSupportsUpdate(QStringLiteral("zip")));
        QVERIFY(!svc.formatSupportsUpdate(QStringLiteral("rar")));
        QCOMPARE(svc.detectFormatForPath(QStringLiteral("/tmp/foo.7z")).toLower(), QStringLiteral("7z"));

        const auto cap7z = svc.formatCapabilities(QStringLiteral("7z"));
        QVERIFY(cap7z.supportsSolid);
        QVERIFY(cap7z.supportsEncryptFileNames);
        QVERIFY(cap7z.compressionMethods.contains(QStringLiteral("LZMA2")));

        CompressOptions memOpts;
        memOpts.formatName = QStringLiteral("7z");
        memOpts.method = QStringLiteral("LZMA2");
        memOpts.dictionarySize = 16ULL * 1024ULL * 1024ULL;
        memOpts.level = 5;
        memOpts.numThreads = 2;
        quint64 compMem = 0, decMem = 0;
        QVERIFY(ArchiveService::estimateCompressionMemory(memOpts, compMem, decMem));
        QVERIFY(compMem > decMem);
        QVERIFY(decMem >= 16ULL * 1024ULL * 1024ULL);
    }

    void testRoundtripsFormats()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        const QString srcDir = tmp.filePath(QStringLiteral("src"));
        const QByteArray dataA = makePseudoRandomData(8192);
        const QByteArray dataB("Hello Qt6 7-Zip Port!\nLine 2\n");
        const QByteArray dataC(4096, 'Z');
        QVERIFY(writeBytes(srcDir + QStringLiteral("/alpha.bin"), dataA));
        QVERIFY(writeBytes(srcDir + QStringLiteral("/sub/beta.txt"), dataB));
        QVERIFY(writeBytes(srcDir + QStringLiteral("/sub/deep/gamma.dat"), dataC));

        auto &svc = ArchiveService::instance();
        const QStringList multiFileFormats = {
            QStringLiteral("7z"),
            QStringLiteral("zip"),
            QStringLiteral("tar")
        };

        for (const QString &fmt : multiFileFormats)
        {
            const QString arcPath = tmp.filePath(QStringLiteral("roundtrip.%1").arg(fmt));
            CompressOptions copts;
            copts.archivePath = arcPath;
            copts.formatName = fmt;
            copts.level = 5;
            copts.baseDir = srcDir;

            bool sawProgress = false;
            const auto cres = svc.compress(
                copts,
                {srcDir + QStringLiteral("/alpha.bin"), srcDir + QStringLiteral("/sub")},
                [&](const ProgressSnapshot &snap) {
                    Q_UNUSED(snap);
                    sawProgress = true;
                    return true;
                });
            QVERIFY2(cres.ok, qPrintable(QStringLiteral("%1 compress failed: %2").arg(fmt, cres.errorMessage)));
            QVERIFY(sawProgress);
            QVERIFY(QFileInfo::exists(arcPath));

            // Test integrity
            const auto tres = svc.test(arcPath);
            QVERIFY2(tres.ok, qPrintable(tres.errorMessage));

            // Open session & browse folder + flat
            QString openErr;
            ArchiveOpenOptions oopts;
            oopts.archivePath = arcPath;
            auto session = svc.openArchive(oopts, {}, {}, {}, &openErr);
            QVERIFY2(session && session->isOpen(), qPrintable(openErr));
            QCOMPARE(session->info().formatName.toLower(), fmt);
            QVERIFY(!session->archiveProperties().isEmpty());

            const auto rootItems = session->listDirectory(QString(), false);
            QStringList rootNames;
            for (const auto &it : rootItems)
                rootNames.append(it.name);
            QVERIFY(rootNames.contains(QStringLiteral("alpha.bin")));
            QVERIFY(rootNames.contains(QStringLiteral("sub")));

            const auto flatItems = session->listDirectory(QString(), true);
            QStringList flatPaths;
            for (const auto &it : flatItems)
            {
                if (!it.isDir)
                    flatPaths.append(it.path);
            }
            QVERIFY(flatPaths.contains(QStringLiteral("alpha.bin")));
            QVERIFY(flatPaths.contains(QStringLiteral("sub/beta.txt")));
            QVERIFY(flatPaths.contains(QStringLiteral("sub/deep/gamma.dat")));

            // Item properties
            for (const auto &it : flatItems)
            {
                if (it.path == QStringLiteral("alpha.bin"))
                {
                    const auto props = session->itemProperties(it.index);
                    QVERIFY(!props.isEmpty());
                }
            }

            // Extract and verify bytes
            const QString outDir = tmp.filePath(QStringLiteral("out_%1").arg(fmt));
            ExtractOptions eopts;
            eopts.outputDir = outDir;
            eopts.pathMode = ExtractPathMode::FullPaths;
            eopts.overwriteMode = OverwriteMode::Overwrite;
            const auto eres = session->extract(eopts);
            QVERIFY2(eres.ok, qPrintable(eres.errorMessage));
            QCOMPARE(readBytes(outDir + QStringLiteral("/alpha.bin")), dataA);
            QCOMPARE(readBytes(outDir + QStringLiteral("/sub/beta.txt")), dataB);
            QCOMPARE(readBytes(outDir + QStringLiteral("/sub/deep/gamma.dat")), dataC);

            if (fmt == QStringLiteral("7z"))
            {
                const QString wildDir = tmp.filePath(QStringLiteral("out_wild_txt"));
                ExtractOptions wopts;
                wopts.outputDir = wildDir;
                wopts.pathMode = ExtractPathMode::FullPaths;
                wopts.overwriteMode = OverwriteMode::Overwrite;
                wopts.includeWildcards = {QStringLiteral("*.txt")};
                const auto wres = session->extract(wopts);
                QVERIFY2(wres.ok, qPrintable(wres.errorMessage));
                QVERIFY(QFileInfo::exists(wildDir + QStringLiteral("/sub/beta.txt")));
                QVERIFY(!QFileInfo::exists(wildDir + QStringLiteral("/alpha.bin")));
                QVERIFY(!QFileInfo::exists(wildDir + QStringLiteral("/sub/deep/gamma.dat")));

                const QString subDirOut = tmp.filePath(QStringLiteral("out_wild_sub"));
                ExtractOptions sopts;
                sopts.outputDir = subDirOut;
                sopts.pathMode = ExtractPathMode::FullPaths;
                sopts.overwriteMode = OverwriteMode::Overwrite;
                sopts.includeWildcards = {QStringLiteral("sub")};
                const auto sres = session->extract(sopts);
                QVERIFY2(sres.ok, qPrintable(sres.errorMessage));
                QVERIFY(!QFileInfo::exists(subDirOut + QStringLiteral("/alpha.bin")));
                QVERIFY(QFileInfo::exists(subDirOut + QStringLiteral("/sub/beta.txt")));
                QVERIFY(QFileInfo::exists(subDirOut + QStringLiteral("/sub/deep/gamma.dat")));
            }

            // Cross-check with upstream 7zz CLI if present
            const QString sevenZipCli = find7zzBinary();
            if (!sevenZipCli.isEmpty())
            {
                QProcess proc;
                proc.start(sevenZipCli, {QStringLiteral("t"), arcPath});
                QVERIFY(proc.waitForFinished(10000));
                QCOMPARE(proc.exitCode(), 0);
            }
        }

        // Single-file formats: gzip, bzip2 & xz
        const QString singleSrc = srcDir + QStringLiteral("/alpha.bin");
        for (const QString &fmt : {QStringLiteral("gzip"), QStringLiteral("bzip2"), QStringLiteral("xz")})
        {
            QString ext = QStringLiteral("xz");
            if (fmt == QStringLiteral("gzip"))
                ext = QStringLiteral("gz");
            else if (fmt == QStringLiteral("bzip2"))
                ext = QStringLiteral("bz2");
            const QString arcPath = tmp.filePath(QStringLiteral("alpha.bin.%1").arg(ext));
            CompressOptions copts;
            copts.archivePath = arcPath;
            copts.formatName = fmt;
            copts.level = 5;
            const auto cres = svc.compress(copts, {singleSrc});
            QVERIFY2(cres.ok, qPrintable(cres.errorMessage));

            const QString outDir = tmp.filePath(QStringLiteral("out_%1").arg(ext));
            ExtractOptions eopts;
            eopts.outputDir = outDir;
            eopts.overwriteMode = OverwriteMode::Overwrite;
            const auto eres = svc.extract(arcPath, eopts);
            QVERIFY2(eres.ok, qPrintable(eres.errorMessage));
            QCOMPARE(readBytes(outDir + QStringLiteral("/alpha.bin")), dataA);
        }
    }

    void testEncrypted7zAndZip()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        const QString srcFile = tmp.filePath(QStringLiteral("secret.txt"));
        const QByteArray payload("Top secret data for AES-256 and ZipCrypto tests!\n");
        QVERIFY(writeBytes(srcFile, payload));

        auto &svc = ArchiveService::instance();

        // 1) 7z with encrypted headers (-mhe=on)
        const QString arc7z = tmp.filePath(QStringLiteral("enc.7z"));
        {
            CompressOptions copts;
            copts.archivePath = arc7z;
            copts.formatName = QStringLiteral("7z");
            copts.password = QStringLiteral("S3cret!Pass");
            copts.encryptHeaders = true;
            const auto res = svc.compress(copts, {srcFile});
            QVERIFY2(res.ok, qPrintable(res.errorMessage));
        }

        // Opening without password or wrong password must fail
        {
            ArchiveOpenOptions oopts;
            oopts.archivePath = arc7z;
            oopts.password = QStringLiteral("WrongPass");
            QString err;
            auto bad = svc.openArchive(oopts, {}, {}, {}, &err);
            QVERIFY(!bad);
        }

        // Opening via PasswordCallback & extracting must succeed
        {
            bool callbackInvoked = false;
            ArchiveOpenOptions oopts;
            oopts.archivePath = arc7z;
            QString err;
            auto sess = svc.openArchive(oopts, {}, [&](PasswordRequest &req) {
                callbackInvoked = true;
                req.password = QStringLiteral("S3cret!Pass");
                return true;
            }, {}, &err);
            QVERIFY2(sess && sess->isOpen(), qPrintable(err));
            QVERIFY(callbackInvoked);

            ExtractOptions eopts;
            eopts.outputDir = tmp.filePath(QStringLiteral("out_7z_enc"));
            eopts.overwriteMode = OverwriteMode::Overwrite;
            const auto exRes = sess->extract(eopts);
            QVERIFY2(exRes.ok, qPrintable(exRes.errorMessage));
            QCOMPARE(readBytes(eopts.outputDir + QStringLiteral("/secret.txt")), payload);
        }

        // 2) Zip with AES-256
        const QString arcZip = tmp.filePath(QStringLiteral("enc.zip"));
        {
            CompressOptions copts;
            copts.archivePath = arcZip;
            copts.formatName = QStringLiteral("zip");
            copts.password = QStringLiteral("ZipPass#42");
            copts.encryptionMethod = QStringLiteral("AES256");
            const auto res = svc.compress(copts, {srcFile});
            QVERIFY2(res.ok, qPrintable(res.errorMessage));
        }
        {
            ExtractOptions eopts;
            eopts.outputDir = tmp.filePath(QStringLiteral("out_zip_bad"));
            eopts.password = QStringLiteral("Nope");
            eopts.overwriteMode = OverwriteMode::Overwrite;
            const auto badRes = svc.extract(arcZip, eopts);
            QVERIFY(!badRes.ok);

            ExtractOptions goodOpts;
            goodOpts.outputDir = tmp.filePath(QStringLiteral("out_zip_good"));
            goodOpts.overwriteMode = OverwriteMode::Overwrite;
            const auto goodRes = svc.extract(arcZip, goodOpts, {}, [&](PasswordRequest &req) {
                req.password = QStringLiteral("ZipPass#42");
                return true;
            });
            QVERIFY2(goodRes.ok, qPrintable(goodRes.errorMessage));
            QCOMPARE(readBytes(goodOpts.outputDir + QStringLiteral("/secret.txt")), payload);
        }
    }

    void testSplitVolumesAndCombine()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        const QByteArray payload = makePseudoRandomData(65 * 1024);
        const QString bigFile = tmp.filePath(QStringLiteral("big.bin"));
        QVERIFY(writeBytes(bigFile, payload));

        // 1) Archive split volumes (.7z.001, .7z.002, ...)
        auto &svc = ArchiveService::instance();
        const QString volBase = tmp.filePath(QStringLiteral("split_arc.7z"));
        CompressOptions copts;
        copts.archivePath = volBase;
        copts.formatName = QStringLiteral("7z");
        copts.level = 1;
        copts.volumeSizes = {16ULL * 1024ULL};
        const auto cres = svc.compress(copts, {bigFile});
        QVERIFY2(cres.ok, qPrintable(cres.errorMessage));
        QVERIFY(QFileInfo::exists(volBase + QStringLiteral(".001")));
        QVERIFY(QFileInfo::exists(volBase + QStringLiteral(".002")));

        const QString extractDir = tmp.filePath(QStringLiteral("split_out"));
        ExtractOptions eopts;
        eopts.outputDir = extractDir;
        eopts.overwriteMode = OverwriteMode::Overwrite;
        const auto eres = svc.extract(volBase + QStringLiteral(".001"), eopts);
        QVERIFY2(eres.ok, qPrintable(eres.errorMessage));
        QCOMPARE(readBytes(extractDir + QStringLiteral("/big.bin")), payload);

        // 2) FileSystemService split & combine
        auto &fs = FileSystemService::instance();
        SplitOptions sopts;
        sopts.inputFilePath = bigFile;
        sopts.outputDir = tmp.filePath(QStringLiteral("fs_split"));
        sopts.volumeSizes = FileSystemService::parseVolumeSizes(QStringLiteral("20K"));
        QCOMPARE(sopts.volumeSizes, QList<quint64>{20ULL * 1024ULL});
        const auto sres = fs.splitFile(sopts);
        QVERIFY2(sres.ok, qPrintable(sres.errorMessage));
        QVERIFY(QFileInfo::exists(sopts.outputDir + QStringLiteral("/big.bin.001")));
        QVERIFY(QFileInfo::exists(sopts.outputDir + QStringLiteral("/big.bin.004")));

        CombineOptions combOpts;
        combOpts.firstVolumePath = sopts.outputDir + QStringLiteral("/big.bin.001");
        combOpts.outputFilePath = tmp.filePath(QStringLiteral("recombined.bin"));
        const auto combRes = fs.combineFiles(combOpts);
        QVERIFY2(combRes.ok, qPrintable(combRes.errorMessage));
        QCOMPARE(readBytes(combOpts.outputFilePath), payload);
    }

    void testInArchiveEditDeleteRenameMkdir()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        const QString srcDir = tmp.filePath(QStringLiteral("src"));
        QVERIFY(writeBytes(srcDir + QStringLiteral("/one.txt"), QByteArray("file one")));
        QVERIFY(writeBytes(srcDir + QStringLiteral("/dirA/two.txt"), QByteArray("file two")));
        QVERIFY(writeBytes(srcDir + QStringLiteral("/dirA/three.txt"), QByteArray("file three")));
        QVERIFY(writeBytes(srcDir + QStringLiteral("/extra.txt"), QByteArray("extra payload")));
        QVERIFY(writeBytes(srcDir + QStringLiteral("/one_updated.txt"), QByteArray("file one UPDATED!")));

        const QString arcPath = tmp.filePath(QStringLiteral("mutable.7z"));
        auto &svc = ArchiveService::instance();
        CompressOptions copts;
        copts.archivePath = arcPath;
        copts.formatName = QStringLiteral("7z");
        copts.baseDir = srcDir;
        QVERIFY(svc.compress(copts, {srcDir + QStringLiteral("/one.txt"), srcDir + QStringLiteral("/dirA")}).ok);

        QString err;
        ArchiveOpenOptions openOpts;
        openOpts.archivePath = arcPath;
        auto session = svc.openArchive(openOpts, {}, {}, {}, &err);
        QVERIFY2(session && session->isOpen(), qPrintable(err));
        QVERIFY(session->canUpdate());

        // Create directory inside archive
        const auto mkdirRes = session->createDirectory(QString(), QStringLiteral("newFolder"));
        QVERIFY2(mkdirRes.ok, qPrintable(mkdirRes.errorMessage));

        // Add file into subdir inside archive
        CompressOptions addSubOpts;
        addSubOpts.formatName = QStringLiteral("7z");
        addSubOpts.archiveSubDir = QStringLiteral("newFolder");
        const auto addRes = session->addFiles({srcDir + QStringLiteral("/extra.txt")}, addSubOpts);
        QVERIFY2(addRes.ok, qPrintable(addRes.errorMessage));

        // Rename one.txt -> renamed.txt
        const auto renFileRes = session->renameItem(UINT32_MAX, QStringLiteral("one.txt"), QStringLiteral("renamed.txt"));
        QVERIFY2(renFileRes.ok, qPrintable(renFileRes.errorMessage));

        // Rename dirA -> dirB (must rename children too)
        const auto renDirRes = session->renameItem(UINT32_MAX, QStringLiteral("dirA"), QStringLiteral("dirB"));
        QVERIFY2(renDirRes.ok, qPrintable(renDirRes.errorMessage));

        // Update renamed.txt from local file
        const auto updRes = session->updateItemFromFile(
            UINT32_MAX, QStringLiteral("renamed.txt"), srcDir + QStringLiteral("/one_updated.txt"));
        QVERIFY2(updRes.ok, qPrintable(updRes.errorMessage));

        // Delete dirB/three.txt
        QList<quint32> delIndices;
        for (const auto &it : session->listAllItems())
        {
            if (it.path == QStringLiteral("dirB/three.txt"))
                delIndices.append(it.index);
        }
        QCOMPARE(delIndices.size(), 1);
        const auto delRes = session->deleteItems(delIndices);
        QVERIFY2(delRes.ok, qPrintable(delRes.errorMessage));

        const auto allAfter = session->listAllItems();
        QStringList pathsAfter;
        for (const auto &it : allAfter)
            pathsAfter.append(it.path);

        QVERIFY(pathsAfter.contains(QStringLiteral("renamed.txt")));
        QVERIFY(pathsAfter.contains(QStringLiteral("dirB/two.txt")));
        QVERIFY(pathsAfter.contains(QStringLiteral("newFolder/extra.txt")));
        QVERIFY(!pathsAfter.contains(QStringLiteral("one.txt")));
        QVERIFY(!pathsAfter.contains(QStringLiteral("dirA/two.txt")));
        QVERIFY(!pathsAfter.contains(QStringLiteral("dirB/three.txt")));

        const QString verifyDir = tmp.filePath(QStringLiteral("verify_mut"));
        ExtractOptions eopts;
        eopts.outputDir = verifyDir;
        eopts.overwriteMode = OverwriteMode::Overwrite;
        QVERIFY(session->extract(eopts).ok);
        QCOMPARE(readBytes(verifyDir + QStringLiteral("/renamed.txt")), QByteArray("file one UPDATED!"));
        QCOMPARE(readBytes(verifyDir + QStringLiteral("/dirB/two.txt")), QByteArray("file two"));
        QCOMPARE(readBytes(verifyDir + QStringLiteral("/newFolder/extra.txt")), QByteArray("extra payload"));
    }

    void testNestedArchives()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        const QString innerTxt = tmp.filePath(QStringLiteral("inner_doc.txt"));
        const QByteArray innerData("Nested archive content!\n");
        QVERIFY(writeBytes(innerTxt, innerData));

        auto &svc = ArchiveService::instance();
        const QString innerZip = tmp.filePath(QStringLiteral("inner.zip"));
        CompressOptions zipOpts;
        zipOpts.archivePath = innerZip;
        zipOpts.formatName = QStringLiteral("zip");
        QVERIFY(svc.compress(zipOpts, {innerTxt}).ok);

        const QString outer7z = tmp.filePath(QStringLiteral("outer.7z"));
        CompressOptions outerOpts;
        outerOpts.archivePath = outer7z;
        outerOpts.formatName = QStringLiteral("7z");
        QVERIFY(svc.compress(outerOpts, {innerZip}).ok);

        QString err;
        ArchiveOpenOptions openOpts;
        openOpts.archivePath = outer7z;
        auto session = svc.openArchive(openOpts, {}, {}, {}, &err);
        QVERIFY2(session && session->isOpen(), qPrintable(err));
        QCOMPARE(session->nestedDepth(), 1);
        QVERIFY(session->openNestedByPath(QStringLiteral("inner.zip"), {}, &err));
        QCOMPARE(session->nestedDepth(), 2);
        QCOMPARE(session->info().formatName.toLower(), QStringLiteral("zip"));

        const auto items = session->listDirectory(QString());
        QCOMPARE(items.size(), 1);
        QCOMPARE(items.first().name, QStringLiteral("inner_doc.txt"));

        const QString outDir = tmp.filePath(QStringLiteral("nested_out"));
        ExtractOptions eopts;
        eopts.outputDir = outDir;
        eopts.overwriteMode = OverwriteMode::Overwrite;
        QVERIFY(session->extract(eopts).ok);
        QCOMPARE(readBytes(outDir + QStringLiteral("/inner_doc.txt")), innerData);

        QVERIFY(session->closeNested());
        QCOMPARE(session->nestedDepth(), 1);
    }

    void testOverwriteAndCancellation()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        const QString srcFile = tmp.filePath(QStringLiteral("note.txt"));
        QVERIFY(writeBytes(srcFile, QByteArray("NEW CONTENT")));
        const QString arcPath = tmp.filePath(QStringLiteral("ow.7z"));
        CompressOptions copts;
        copts.archivePath = arcPath;
        copts.formatName = QStringLiteral("7z");
        QVERIFY(ArchiveService::instance().compress(copts, {srcFile}).ok);

        const QString outDir = tmp.filePath(QStringLiteral("ow_out"));
        QVERIFY(writeBytes(outDir + QStringLiteral("/note.txt"), QByteArray("OLD CONTENT")));

        // Skip mode keeps OLD CONTENT
        {
            ExtractOptions eopts;
            eopts.outputDir = outDir;
            eopts.overwriteMode = OverwriteMode::Skip;
            QVERIFY(ArchiveService::instance().extract(arcPath, eopts).ok);
            QCOMPARE(readBytes(outDir + QStringLiteral("/note.txt")), QByteArray("OLD CONTENT"));
        }

        // OverwriteCallback AutoRename keeps OLD CONTENT and writes renamed new file
        {
            bool asked = false;
            bool sawExisting = false;
            ExtractOptions eopts;
            eopts.outputDir = outDir;
            eopts.overwriteMode = OverwriteMode::Ask;
            const auto res = ArchiveService::instance().extract(
                arcPath,
                eopts,
                {},
                {},
                [&](const OverwriteRequest &req) -> OverwriteResponse {
                    asked = true;
                    sawExisting = !req.existingPath.isEmpty();
                    OverwriteResponse resp;
                    resp.decision = OverwriteDecision::AutoRename;
                    return resp;
                });
            QVERIFY(res.ok);
            QVERIFY(asked);
            QVERIFY(sawExisting);
            QCOMPARE(readBytes(outDir + QStringLiteral("/note.txt")), QByteArray("OLD CONTENT"));
            QVERIFY(QFileInfo::exists(outDir + QStringLiteral("/note_1.txt")));
        }

        // Pre-cancelled CancelToken aborts cleanly
        {
            CancelToken cancel;
            cancel.cancel();
            ExtractOptions eopts;
            eopts.outputDir = tmp.filePath(QStringLiteral("cancel_out"));
            const auto res = ArchiveService::instance().extract(arcPath, eopts, {}, {}, {}, cancel);
            QVERIFY(!res.ok);
            QVERIFY(res.cancelled);
        }
    }

    void testFileSystemService()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        auto &fs = FileSystemService::instance();

        const auto roots = fs.listRootLocations();
        QVERIFY(!roots.isEmpty());
        QCOMPARE(roots.first().path, QStringLiteral("/"));

        const QString work = tmp.filePath(QStringLiteral("fs_work"));
        QVERIFY(fs.createDirectory(tmp.path(), QStringLiteral("fs_work")));
        QVERIFY(fs.createDirectory(work, QStringLiteral("sub")));
        QVERIFY(fs.createEmptyFile(work + QStringLiteral("/sub"), QStringLiteral("empty.txt")));
        QVERIFY(writeBytes(work + QStringLiteral("/hello.txt"), QByteArray("hello fs")));
        QVERIFY(fs.setPermissions(work + QStringLiteral("/hello.txt"), 0640));

        LocalFileEntry entry;
        QVERIFY(fs.getEntryInfo(work + QStringLiteral("/hello.txt"), entry));
        QCOMPARE(entry.size, 8ULL);
        QVERIFY(!entry.isDir);
        QVERIFY((entry.posixMode & 0777) == 0640);

        const auto props = fs.getFileProperties(work + QStringLiteral("/hello.txt"));
        QVERIFY(props.size() >= 6);

        QVERIFY(fs.createLink(work + QStringLiteral("/hello.sym"), work + QStringLiteral("/hello.txt"), true));
        LocalFileEntry symEntry;
        QVERIFY(fs.getEntryInfo(work + QStringLiteral("/hello.sym"), symEntry));
        QVERIFY(symEntry.isSymLink);

        const QString copyDest = tmp.filePath(QStringLiteral("fs_copy"));
        QVERIFY(fs.copyItems({work + QStringLiteral("/hello.txt"), work + QStringLiteral("/sub")}, copyDest, OverwriteMode::Overwrite).ok);
        QCOMPARE(readBytes(copyDest + QStringLiteral("/hello.txt")), QByteArray("hello fs"));
        QVERIFY(QFileInfo::exists(copyDest + QStringLiteral("/sub/empty.txt")));

        QVERIFY(fs.renameItem(copyDest + QStringLiteral("/hello.txt"), QStringLiteral("hello_ren.txt")));
        QVERIFY(QFileInfo::exists(copyDest + QStringLiteral("/hello_ren.txt")));
        QVERIFY(fs.renameItem(copyDest + QStringLiteral("/sub/"), QStringLiteral("sub_ren")));
        QVERIFY(QFileInfo(copyDest + QStringLiteral("/sub_ren")).isDir());
        QVERIFY(QFileInfo::exists(copyDest + QStringLiteral("/sub_ren/empty.txt")));
        QVERIFY(!QFileInfo::exists(copyDest + QStringLiteral("/sub")));

        const QString moveDest = tmp.filePath(QStringLiteral("fs_move"));
        QVERIFY(fs.moveItems({copyDest + QStringLiteral("/hello_ren.txt")}, moveDest, OverwriteMode::Overwrite).ok);
        QVERIFY(!QFileInfo::exists(copyDest + QStringLiteral("/hello_ren.txt")));
        QCOMPARE(readBytes(moveDest + QStringLiteral("/hello_ren.txt")), QByteArray("hello fs"));

        const auto flat = fs.listDirectory(work, true, true);
        QVERIFY(flat.size() >= 4);

        QVERIFY(fs.deleteItems({work, copyDest, moveDest}, false).ok);
        QVERIFY(!QFileInfo::exists(work));
    }

    void testHashing()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        const QByteArray data("123456789");
        const QString file = tmp.filePath(QStringLiteral("hash_test.bin"));
        QVERIFY(writeBytes(file, data));

        auto &hs = HashService::instance();
        // Standard CRC32 of "123456789" is CBF43926
        const HashResult crcRes = hs.computeDataHash(data, QStringLiteral("CRC32"));
        QCOMPARE(crcRes.hexDigest.toUpper(), QStringLiteral("CBF43926"));

        const HashSummary summary = hs.computeHashes(
            {file},
            {QStringLiteral("CRC32"), QStringLiteral("CRC64"), QStringLiteral("SHA1"),
             QStringLiteral("SHA256"), QStringLiteral("BLAKE2sp"), QStringLiteral("XXH64")});
        QCOMPARE(summary.numErrors, 0ULL);
        QCOMPARE(summary.numFiles, 1ULL);
        QCOMPARE(summary.files.size(), 1);
        QCOMPARE(summary.files.first().hashes.size(), 6);

        QMap<QString, QString> byAlg;
        for (const auto &hr : summary.files.first().hashes)
            byAlg.insert(hr.algorithm, hr.hexDigest);

        QCOMPARE(byAlg.value(QStringLiteral("CRC32")).toUpper(), QStringLiteral("CBF43926"));
        QCOMPARE(byAlg.value(QStringLiteral("SHA1")).toLower(),
                 QStringLiteral("cbf43926").isEmpty() ? QString() : QStringLiteral("f7c3bc1d808e04732adf679965ccc34ca7ae3441"));
        QCOMPARE(byAlg.value(QStringLiteral("SHA256")).toLower(),
                 QStringLiteral("15e2b0d3c33891ebb0f1ef609ec419420c20e320ce94c65fbc8c3312448eb225"));
        QVERIFY(!byAlg.value(QStringLiteral("CRC64")).isEmpty());
        QVERIFY(!byAlg.value(QStringLiteral("BLAKE2sp")).isEmpty());
        QVERIFY(!byAlg.value(QStringLiteral("XXH64")).isEmpty());
        QVERIFY(!summary.formattedReport.isEmpty());
    }

    void testBenchmark()
    {
        BenchmarkOptions bopts;
        bopts.dictionarySize = 1ULL * 1024ULL * 1024ULL;
        bopts.numThreads = qMin<quint32>(2, BenchmarkService::hardwareThreadCount());
        bopts.numPasses = 1;
        bopts.timeLimitMs = 200;

        BenchStats stats;
        bool sawInterim = false;
        const auto res = BenchmarkService::instance().runBenchmark(
            bopts,
            stats,
            [&](const BenchStats &) {
                sawInterim = true;
            });
        QVERIFY2(res.ok, qPrintable(res.errorMessage));
        QVERIFY(stats.finished);
        QVERIFY(sawInterim);
        QVERIFY(stats.passesCompleted >= 1);
        QVERIFY(stats.compSpeedKBps > 0.0);
        QVERIFY(stats.decompSpeedKBps > 0.0);
        QVERIFY(stats.compRatingMips > 0.0);
        QVERIFY(stats.decompRatingMips > 0.0);
        QVERIFY(stats.totalRatingMips > 0.0);
        QVERIFY(!stats.cpuName.isEmpty());
        QVERIFY(BenchmarkService::totalRamBytes() > 0);
    }

    void testSettingsService()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString ini = tmp.filePath(QStringLiteral("settings.ini"));

        {
            SettingsService s(ini);
            FmViewSettings fm;
            fm.showDots = true;
            fm.showGrid = true;
            fm.singleClick = true;
            fm.extractMemLimitGB = 8;
            s.setFmSettings(fm);

            WindowLayoutSettings wl;
            wl.numPanels = 1;
            wl.activePanel = 1;
            wl.splitterPos = 420;
            wl.maximized = true;
            s.setWindowLayout(wl);

            s.setToolbarsMask(Toolbar_Archive | Toolbar_LargeButtons);
            s.setPanelListMode(0, 2);
            s.setPanelFlatView(1, true);
            s.setPanelPath(0, QStringLiteral("/tmp/test_panel"));

            FoldersSettings fs;
            fs.workDirMode = FoldersSettings::WorkDirMode::Specified;
            fs.workDirPath = QStringLiteral("/tmp/work");
            fs.forRemovableOnly = false;
            s.setFoldersSettings(fs);

            EditorSettings ed;
            ed.viewerPath = QStringLiteral("/usr/bin/less");
            ed.editorPath = QStringLiteral("/usr/bin/nano");
            ed.diffPath = QStringLiteral("/usr/bin/diff");
            s.setEditorSettings(ed);

            ExtractSettings ex;
            ex.pathMode = ExtractPathMode::NoPaths;
            ex.pathModeForce = true;
            ex.overwriteMode = OverwriteMode::Skip;
            ex.overwriteModeForce = true;
            ex.elimDup = false;
            s.setExtractSettings(ex);

            CompressSettings cs;
            cs.formatName = QStringLiteral("zip");
            cs.level = 7;
            cs.encryptHeaders = true;
            CompressFormatSettings zfmt;
            zfmt.formatName = QStringLiteral("zip");
            zfmt.method = QStringLiteral("Deflate");
            zfmt.level = 7;
            cs.formats.insert(QStringLiteral("zip"), zfmt);
            s.setCompressSettings(cs);

            s.addFolderHistory(QStringLiteral("/a"));
            s.addFolderHistory(QStringLiteral("/b"));
            s.addFolderHistory(QStringLiteral("/a"));
            s.setFavorites({QStringLiteral("/home"), QStringLiteral("/tmp")});
        }

        SettingsService s2(ini);
        QVERIFY(s2.fmSettings().showDots);
        QVERIFY(s2.fmSettings().showGrid);
        QCOMPARE(s2.fmSettings().extractMemLimitGB, 8U);
        QCOMPARE(s2.windowLayout().numPanels, 1);
        QCOMPARE(s2.windowLayout().splitterPos, 420);
        QCOMPARE(s2.toolbarsMask(), static_cast<quint32>(Toolbar_Archive | Toolbar_LargeButtons));
        QCOMPARE(s2.panelListMode(0), 2);
        QVERIFY(s2.panelFlatView(1));
        QCOMPARE(s2.panelPath(0), QStringLiteral("/tmp/test_panel"));
        QCOMPARE(s2.resolveWorkingDir(QStringLiteral("/any/arc.7z")), QStringLiteral("/tmp/work"));
        QCOMPARE(s2.editorSettings().editorPath, QStringLiteral("/usr/bin/nano"));
        QCOMPARE(s2.extractSettings().pathMode, ExtractPathMode::NoPaths);
        QCOMPARE(s2.compressSettings().formatName, QStringLiteral("zip"));
        QCOMPARE(s2.compressSettings().formats.value(QStringLiteral("zip")).method, QStringLiteral("Deflate"));
        QCOMPARE(s2.folderHistory(), QStringList({QStringLiteral("/a"), QStringLiteral("/b")}));
        QCOMPARE(s2.favorites(), QStringList({QStringLiteral("/home"), QStringLiteral("/tmp")}));
    }
};

QTEST_MAIN(TestCore)
#include "test_core.moc"
