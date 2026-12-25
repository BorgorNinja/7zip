// SPDX-License-Identifier: LGPL-2.1-or-later
// Copyright (C) 1999-2026 Igor Pavlov and Qt6 Linux Port contributors
// Modified 2026-12-24 / 2026-12-25: Qt6 GUI modernization, theming, and UI fixes.

#include "common/FormatHelpers.h"
#include "common/PropertyNames.h"
#include "common/QtStringUtils.h"
#include "core/ArchiveService.h"
#include "core/BenchmarkService.h"
#include "core/CoreTypes.h"
#include "core/FileSystemService.h"
#include "core/HashService.h"
#include "core/SettingsService.h"
#include "dialogs/AboutDialog.h"
#include "dialogs/BenchmarkDialog.h"
#include "dialogs/CompressDialog.h"
#include "dialogs/ExtractDialog.h"
#include "dialogs/HashDialog.h"
#include "dialogs/OptionsDialog.h"
#include "dialogs/OverwriteDialog.h"
#include "dialogs/PasswordDialog.h"
#include "dialogs/ProgressDialog.h"
#include "dialogs/PropertiesDialog.h"
#include "dialogs/SplitDialog.h"
#include "fm/MainWindow.h"
#include "fm/PanelModel.h"
#include "fm/PanelWidget.h"
#include "fm/TempFileWatcher.h"
#include "fm/TextViewerEditorDialog.h"
#include "PropID.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGroupBox>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QProcess>
#include <QProcessEnvironment>
#include <QProgressBar>
#include <QPushButton>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeView>
#include <QTreeWidget>
#include <QtTest/QtTest>

#include <atomic>
#include <cstring>

using namespace SevenZip::Core;
using namespace SevenZip::UI;
using namespace SevenZip::FM;

namespace {

bool writeBytes(const QString &path, const QByteArray &data)
{
    QFileInfo fi(path);
    if (!fi.dir().exists() && !QDir().mkpath(fi.absolutePath()))
        return false;
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    const bool ok = (f.write(data) == data.size());
    f.close();
    return ok;
}

QByteArray readBytes(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return f.readAll();
}

QByteArray makePseudoRandomData(int bytes, quint32 seed = 0x72697037U)
{
    QByteArray out(bytes, Qt::Uninitialized);
    QRandomGenerator rng(seed);
    for (int i = 0; i < bytes; ++i)
        out[i] = static_cast<char>((rng.generate() & 0xFF) ^ ((i * 29) & 0x5F));
    return out;
}

struct TarEntrySpec
{
    QByteArray name;
    char typeFlag = '0'; // '0' regular file, '5' dir, '2' symlink
    QByteArray linkName;
    QByteArray content;
    quint32 mode = 0644;
};

QByteArray buildPosixTar(const QList<TarEntrySpec> &entries)
{
    QByteArray out;
    for (const TarEntrySpec &e : entries)
    {
        QByteArray hdr(512, '\0');
        std::memcpy(hdr.data(), e.name.constData(), qMin(e.name.size(), 100));

        auto writeOctal = [&hdr](int offset, int width, quint64 val) {
            QByteArray oct = QByteArray::number(val, 8).rightJustified(width - 1, '0');
            if (oct.size() > width - 1)
                oct = oct.right(width - 1);
            std::memcpy(hdr.data() + offset, oct.constData(), oct.size());
            hdr[offset + oct.size()] = '\0';
        };

        writeOctal(100, 8, (e.typeFlag == '5') ? 0755 : e.mode);
        writeOctal(108, 8, 1000);
        writeOctal(116, 8, 1000);
        writeOctal(124, 12, (e.typeFlag == '0') ? static_cast<quint64>(e.content.size()) : 0ULL);
        writeOctal(136, 12, 1700000000ULL);
        std::memset(hdr.data() + 148, ' ', 8);
        hdr[156] = e.typeFlag;
        if (!e.linkName.isEmpty())
            std::memcpy(hdr.data() + 157, e.linkName.constData(), qMin(e.linkName.size(), 100));
        std::memcpy(hdr.data() + 257, "ustar", 6);
        hdr[263] = '0';
        hdr[264] = '0';

        quint32 csum = 0;
        for (int i = 0; i < 512; ++i)
            csum += static_cast<unsigned char>(hdr.at(i));
        QByteArray sumOct = QByteArray::number(csum, 8).rightJustified(6, '0');
        std::memcpy(hdr.data() + 148, sumOct.constData(), 6);
        hdr[154] = '\0';
        hdr[155] = ' ';

        out.append(hdr);
        if (e.typeFlag == '0' && !e.content.isEmpty())
        {
            out.append(e.content);
            const int rem = e.content.size() % 512;
            if (rem != 0)
                out.append(QByteArray(512 - rem, '\0'));
        }
    }
    out.append(QByteArray(1024, '\0'));
    return out;
}

quint32 simpleCrc32(const QByteArray &data)
{
    quint32 crc = 0xFFFFFFFFu;
    for (unsigned char b : data)
    {
        crc ^= b;
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
    }
    return crc ^ 0xFFFFFFFFu;
}

struct ZipEntrySpec
{
    QByteArray name;
    QByteArray content;
};

QByteArray buildStoredZip(const QList<ZipEntrySpec> &entries)
{
    QByteArray out;
    QByteArray cd;

    auto put16 = [](QByteArray &buf, quint16 v) {
        buf.append(static_cast<char>(v & 0xFF));
        buf.append(static_cast<char>((v >> 8) & 0xFF));
    };
    auto put32 = [](QByteArray &buf, quint32 v) {
        buf.append(static_cast<char>(v & 0xFF));
        buf.append(static_cast<char>((v >> 8) & 0xFF));
        buf.append(static_cast<char>((v >> 16) & 0xFF));
        buf.append(static_cast<char>((v >> 24) & 0xFF));
    };

    for (const ZipEntrySpec &e : entries)
    {
        const quint32 localOff = static_cast<quint32>(out.size());
        const quint32 crc = simpleCrc32(e.content);
        const quint32 sz = static_cast<quint32>(e.content.size());
        const quint16 nameLen = static_cast<quint16>(e.name.size());

        out.append("PK\x03\x04", 4);
        put16(out, 20);
        put16(out, 0x0800); // UTF-8
        put16(out, 0);      // store
        put16(out, 0);
        put16(out, 0x5421);
        put32(out, crc);
        put32(out, sz);
        put32(out, sz);
        put16(out, nameLen);
        put16(out, 0);
        out.append(e.name);
        out.append(e.content);

        cd.append("PK\x01\x02", 4);
        put16(cd, 0x031E);
        put16(cd, 20);
        put16(cd, 0x0800);
        put16(cd, 0);
        put16(cd, 0);
        put16(cd, 0x5421);
        put32(cd, crc);
        put32(cd, sz);
        put32(cd, sz);
        put16(cd, nameLen);
        put16(cd, 0);
        put16(cd, 0);
        put16(cd, 0);
        put16(cd, 0);
        put32(cd, 0100644u << 16);
        put32(cd, localOff);
        cd.append(e.name);
    }

    const quint32 cdOff = static_cast<quint32>(out.size());
    out.append(cd);

    out.append("PK\x05\x06", 4);
    put16(out, 0);
    put16(out, 0);
    put16(out, static_cast<quint16>(entries.size()));
    put16(out, static_cast<quint16>(entries.size()));
    put32(out, static_cast<quint32>(cd.size()));
    put32(out, cdOff);
    put16(out, 0);
    return out;
}

struct CmdResult
{
    int exitCode = -1;
    QString stdoutText;
    QString stderrText;
    bool finished = false;
};

CmdResult runProcess(const QString &exe,
                     const QStringList &args,
                     const QString &workingDir = QString(),
                     bool forceOffscreenQt = false,
                     int timeoutMs = 20000)
{
    QProcess proc;
    if (!workingDir.isEmpty())
        proc.setWorkingDirectory(workingDir);
    if (forceOffscreenQt)
    {
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        env.insert(QStringLiteral("QT_QPA_PLATFORMTHEME"), QString());
        proc.setProcessEnvironment(env);
    }
    proc.start(exe, args);
    CmdResult res;
    if (!proc.waitForStarted(5000))
        return res;
    res.finished = proc.waitForFinished(timeoutMs);
    if (!res.finished)
    {
        proc.kill();
        proc.waitForFinished(2000);
        return res;
    }
    res.exitCode = proc.exitCode();
    res.stdoutText = QString::fromUtf8(proc.readAllStandardOutput());
    res.stderrText = QString::fromUtf8(proc.readAllStandardError());
    return res;
}

QMap<QString, QString> parse7zCliHashes(const QString &stdoutText)
{
    // Parses `7z h -scrc...` blocks per algorithm/file.
    // Example 7z 26.06 output prints table rows or summary lines:
    //   CRC32  for data:              1234ABCD
    // or per-file line under header `CRC32        Size  Name`.
    QMap<QString, QString> out;
    const QStringList lines = stdoutText.split(QLatin1Char('\n'));
    const QRegularExpression reForData(
        QStringLiteral("^([A-Za-z0-9-]+)\\s+for data:\\s+([0-9A-Fa-f]+)\\s*$"));
    for (const QString &raw : lines)
    {
        const QString line = raw.trimmed();
        const QRegularExpressionMatch m = reForData.match(line);
        if (m.hasMatch())
            out.insert(m.captured(1).toUpper(), m.captured(2).toUpper());
    }
    return out;
}

} // namespace

class TestE2E : public QObject
{
    Q_OBJECT

private:
    QString m_qtRootDir;
    QString m_binDir;
    QString m_7zGPath;
    QString m_7zFMPath;
    QString m_7zSoPath;
    QString m_upstream7zCli;
    QString m_shotDir;
    QTemporaryDir m_shotFallbackDir;

    void checkWidgetGeometryAndShot(QWidget *root, const QString &shotFileName)
    {
        QVERIFY(root != nullptr);
        root->show();
        QApplication::processEvents();
        QTest::qWait(40);
        QApplication::processEvents();

        QVERIFY(root->isVisible());
        QVERIFY2(root->width() >= 180 && root->height() >= 80,
                 qPrintable(QStringLiteral("%1 too small: %2x%3")
                                .arg(shotFileName)
                                .arg(root->width())
                                .arg(root->height())));

        const QRect rootRect = root->rect().adjusted(-3, -3, 3, 3);
        const QList<QWidget *> children = root->findChildren<QWidget *>();
        QList<QWidget *> checkedLeaves;

        for (QWidget *w : children)
        {
            if (!w || !w->isVisibleTo(root))
                continue;
            const QString cls = QString::fromLatin1(w->metaObject()->className());
            if (cls == QLatin1String("QScrollBar") || cls == QLatin1String("QHeaderView")
                || cls == QLatin1String("QTabBar"))
                continue;

            // Skip internal sub-controls inside QComboBox / QAbstractSpinBox / views
            QWidget *p = w->parentWidget();
            bool insideComposite = false;
            while (p && p != root)
            {
                if (qobject_cast<QComboBox *>(p) || qobject_cast<QAbstractSpinBox *>(p)
                    || qobject_cast<QAbstractItemView *>(p) || qobject_cast<QPlainTextEdit *>(p))
                {
                    insideComposite = true;
                    break;
                }
                p = p->parentWidget();
            }
            if (insideComposite)
                continue;

            const bool isInteractiveOrLabel =
                qobject_cast<QLabel *>(w) || qobject_cast<QAbstractButton *>(w)
                || qobject_cast<QLineEdit *>(w) || qobject_cast<QComboBox *>(w)
                || qobject_cast<QSpinBox *>(w) || qobject_cast<QProgressBar *>(w)
                || qobject_cast<QTreeView *>(w);
            if (!isInteractiveOrLabel)
                continue;

            const QRect mapped(w->mapTo(root, QPoint(0, 0)), w->size());
            QVERIFY2(mapped.width() > 0 && mapped.height() > 0,
                     qPrintable(QStringLiteral("Zero-sized %1 (%2) in %3")
                                    .arg(cls, w->objectName(), shotFileName)));
            QVERIFY2(rootRect.contains(mapped),
                     qPrintable(QStringLiteral("Clipped child %1 in %2: child=(%3,%4 %5x%6) root=(%7x%8)")
                                    .arg(cls, shotFileName)
                                    .arg(mapped.x()).arg(mapped.y())
                                    .arg(mapped.width()).arg(mapped.height())
                                    .arg(root->width()).arg(root->height())));
            checkedLeaves.append(w);
        }

        // Check no accidental overlap among siblings under the same parent
        for (int i = 0; i < checkedLeaves.size(); ++i)
        {
            QWidget *a = checkedLeaves.at(i);
            const QRect ra(a->mapTo(root, QPoint(0, 0)), a->size());
            for (int j = i + 1; j < checkedLeaves.size(); ++j)
            {
                QWidget *b = checkedLeaves.at(j);
                if (a->parentWidget() != b->parentWidget())
                    continue;
                const QRect rb(b->mapTo(root, QPoint(0, 0)), b->size());
                const QRect inter = ra.intersected(rb);
                QVERIFY2(inter.width() <= 4 || inter.height() <= 4,
                         qPrintable(QStringLiteral("Overlapping widgets in %1: %2 (%3,%4 %5x%6) vs %7 (%8,%9 %10x%11)")
                                        .arg(shotFileName,
                                             QString::fromLatin1(a->metaObject()->className()))
                                        .arg(ra.x()).arg(ra.y()).arg(ra.width()).arg(ra.height())
                                        .arg(QString::fromLatin1(b->metaObject()->className()))
                                        .arg(rb.x()).arg(rb.y()).arg(rb.width()).arg(rb.height())));
            }
        }

        const QPixmap pm = root->grab();
        QVERIFY(!pm.isNull());
        const QString outPath = QDir(m_shotDir).filePath(shotFileName);
        QVERIFY2(pm.save(outPath, "PNG"), qPrintable(QStringLiteral("Failed to save %1").arg(outPath)));
        QFileInfo outFi(outPath);
        QVERIFY(outFi.exists() && outFi.size() > 1024);
        QImage img(outPath);
        QVERIFY(!img.isNull());
        qInfo() << "Saved screenshot:" << outPath << img.size();
    }

private slots:
    void initTestCase()
    {
        m_qtRootDir = QStringLiteral(Z7QT_ROOT_DIR);
        m_binDir = QDir(m_qtRootDir).filePath(QStringLiteral("bin"));
        m_7zGPath = QDir(m_binDir).filePath(QStringLiteral("7zG"));
        m_7zFMPath = QDir(m_binDir).filePath(QStringLiteral("7zFM"));
        m_7zSoPath = QDir(m_binDir).filePath(QStringLiteral("7z.so"));

        QVERIFY2(QFileInfo::exists(m_7zSoPath), qPrintable(m_7zSoPath));
        QVERIFY2(QFileInfo(m_7zGPath).isExecutable(), qPrintable(m_7zGPath));
        QVERIFY2(QFileInfo(m_7zFMPath).isExecutable(), qPrintable(m_7zFMPath));

        m_upstream7zCli = QStandardPaths::findExecutable(QStringLiteral("7zz"));
        if (m_upstream7zCli.isEmpty() && QFileInfo(QStringLiteral("/usr/local/bin/7zz")).isExecutable())
            m_upstream7zCli = QStringLiteral("/usr/local/bin/7zz");
        if (m_upstream7zCli.isEmpty())
            m_upstream7zCli = QStandardPaths::findExecutable(QStringLiteral("7z"));
        QVERIFY2(!m_upstream7zCli.isEmpty(), "Neither 7zz nor 7z found in PATH for cross-verification");

        if (qEnvironmentVariableIsSet("Z7_E2E_SHOT_DIR"))
        {
            m_shotDir = qEnvironmentVariable("Z7_E2E_SHOT_DIR");
            QVERIFY(QDir().mkpath(m_shotDir));
        }
        else
        {
            QVERIFY(m_shotFallbackDir.isValid());
            m_shotDir = m_shotFallbackDir.path();
        }

        ArchiveService::instance().setSevenZipLibraryPath(m_7zSoPath);
        QString initErr;
        QVERIFY2(ArchiveService::instance().initialize(&initErr), qPrintable(initErr));
        QCOMPARE(ArchiveService::instance().engineVersion(), QStringLiteral("26.06"));
    }

    void testFormatsAndCliInterop()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        const QString srcDir = tmp.filePath(QStringLiteral("src"));
        const QByteArray payloadBin = makePseudoRandomData(24 * 1024);
        const QByteArray payloadTxt = QByteArray("Line 1 UTF-8: café résumé naïve\n").repeated(64);
        const QByteArray payloadEmpty;

        QVERIFY(writeBytes(srcDir + QStringLiteral("/café-résumé.txt"), payloadTxt));
        QVERIFY(writeBytes(srcDir + QStringLiteral("/sub/alpha.bin"), payloadBin));
        QVERIFY(writeBytes(srcDir + QStringLiteral("/sub/empty.txt"), payloadEmpty));

        auto &svc = ArchiveService::instance();

        // 1) Engine creates 7z, zip, tar -> upstream 7z CLI verifies, lists & extracts
        for (const QString &fmt : {QStringLiteral("7z"), QStringLiteral("zip"), QStringLiteral("tar")})
        {
            const QString arc = tmp.filePath(QStringLiteral("gui_made.%1").arg(fmt));
            CompressOptions co;
            co.archivePath = arc;
            co.formatName = fmt;
            co.level = 5;
            co.baseDir = srcDir;

            const auto cr = svc.compress(
                co,
                {srcDir + QStringLiteral("/café-résumé.txt"), srcDir + QStringLiteral("/sub")});
            QVERIFY2(cr.ok, qPrintable(cr.errorMessage));

            const CmdResult testRes = runProcess(m_upstream7zCli, {QStringLiteral("t"), arc});
            QVERIFY2(testRes.finished && testRes.exitCode == 0,
                     qPrintable(testRes.stdoutText + testRes.stderrText));

            const QString cliOut = tmp.filePath(QStringLiteral("cli_out_%1").arg(fmt));
            const CmdResult extRes = runProcess(
                m_upstream7zCli,
                {QStringLiteral("x"), QStringLiteral("-y"), QStringLiteral("-o") + cliOut, arc});
            QVERIFY2(extRes.finished && extRes.exitCode == 0,
                     qPrintable(extRes.stdoutText + extRes.stderrText));
            QCOMPARE(readBytes(cliOut + QStringLiteral("/café-résumé.txt")), payloadTxt);
            QCOMPARE(readBytes(cliOut + QStringLiteral("/sub/alpha.bin")), payloadBin);
            QVERIFY(QFileInfo::exists(cliOut + QStringLiteral("/sub/empty.txt")));
            QCOMPARE(QFileInfo(cliOut + QStringLiteral("/sub/empty.txt")).size(), 0LL);

            // Reverse direction: upstream 7z creates -> Qt ArchiveService browses & extracts
            const QString cliArc = tmp.filePath(QStringLiteral("cli_made.%1").arg(fmt));
            const CmdResult mkRes = runProcess(
                m_upstream7zCli,
                {QStringLiteral("a"), QStringLiteral("-t") + fmt, cliArc,
                 QStringLiteral("café-résumé.txt"), QStringLiteral("sub")},
                srcDir);
            QVERIFY2(mkRes.finished && mkRes.exitCode == 0,
                     qPrintable(mkRes.stdoutText + mkRes.stderrText));

            QString openErr;
            ArchiveOpenOptions oo;
            oo.archivePath = cliArc;
            auto sess = svc.openArchive(oo, {}, {}, {}, &openErr);
            QVERIFY2(sess && sess->isOpen(), qPrintable(openErr));
            QVERIFY(sess->test({}).ok);

            const QString guiOut = tmp.filePath(QStringLiteral("gui_out_%1").arg(fmt));
            ExtractOptions eo;
            eo.outputDir = guiOut;
            eo.pathMode = ExtractPathMode::FullPaths;
            eo.overwriteMode = OverwriteMode::Overwrite;
            const auto gr = sess->extract(eo);
            QVERIFY2(gr.ok, qPrintable(gr.errorMessage));
            QCOMPARE(readBytes(guiOut + QStringLiteral("/café-résumé.txt")), payloadTxt);
            QCOMPARE(readBytes(guiOut + QStringLiteral("/sub/alpha.bin")), payloadBin);
        }

        // 2) Single-file gzip, xz, bzip2 interop with 7z CLI
        struct SingleFmt { const char *fmt; const char *ext; };
        for (const auto &sf : QList<SingleFmt>{{"gzip", "gz"}, {"xz", "xz"}, {"bzip2", "bz2"}})
        {
            const QString arc = tmp.filePath(QStringLiteral("alpha.bin.%1").arg(QLatin1String(sf.ext)));
            CompressOptions co;
            co.archivePath = arc;
            co.formatName = QLatin1String(sf.fmt);
            co.level = 5;
            QVERIFY(svc.compress(co, {srcDir + QStringLiteral("/sub/alpha.bin")}).ok);

            const CmdResult tr = runProcess(m_upstream7zCli, {QStringLiteral("t"), arc});
            QCOMPARE(tr.exitCode, 0);

            const QString cliOut = tmp.filePath(QStringLiteral("cli_single_%1").arg(QLatin1String(sf.ext)));
            const CmdResult xr = runProcess(
                m_upstream7zCli, {QStringLiteral("x"), QStringLiteral("-y"), QStringLiteral("-o") + cliOut, arc});
            QCOMPARE(xr.exitCode, 0);
            QCOMPARE(readBytes(cliOut + QStringLiteral("/alpha.bin")), payloadBin);
        }
    }

    void testEncrypted7zAndZipCliInterop()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        const QString srcFile = tmp.filePath(QStringLiteral("vault.txt"));
        const QByteArray secret("Confidential verification payload #98765\n");
        QVERIFY(writeBytes(srcFile, secret));
        auto &svc = ArchiveService::instance();

        // 7z -mhe=on
        const QString arc7z = tmp.filePath(QStringLiteral("mhe.7z"));
        CompressOptions c7;
        c7.archivePath = arc7z;
        c7.formatName = QStringLiteral("7z");
        c7.password = QStringLiteral("P@ssw0rd!7z");
        c7.encryptHeaders = true;
        QVERIFY(svc.compress(c7, {srcFile}).ok);

        QCOMPARE(runProcess(m_upstream7zCli, {QStringLiteral("l"), QStringLiteral("-pWrong"), arc7z}).exitCode, 2);
        QCOMPARE(runProcess(m_upstream7zCli, {QStringLiteral("t"), QStringLiteral("-pP@ssw0rd!7z"), arc7z}).exitCode, 0);

        const QString out7z = tmp.filePath(QStringLiteral("out7z"));
        QCOMPARE(runProcess(m_upstream7zCli,
                            {QStringLiteral("x"), QStringLiteral("-y"),
                             QStringLiteral("-pP@ssw0rd!7z"),
                             QStringLiteral("-o") + out7z, arc7z}).exitCode,
                 0);
        QCOMPARE(readBytes(out7z + QStringLiteral("/vault.txt")), secret);

        // Zip AES-256 & ZipCrypto
        for (const QString &enc : {QStringLiteral("AES256"), QStringLiteral("ZipCrypto")})
        {
            const QString arcZip = tmp.filePath(QStringLiteral("enc_%1.zip").arg(enc));
            CompressOptions cz;
            cz.archivePath = arcZip;
            cz.formatName = QStringLiteral("zip");
            cz.password = QStringLiteral("ZipKey_99");
            cz.encryptionMethod = enc;
            const auto cr = svc.compress(cz, {srcFile});
            QVERIFY2(cr.ok, qPrintable(cr.errorMessage));

            const QString outZip = tmp.filePath(QStringLiteral("outzip_%1").arg(enc));
            const CmdResult xr = runProcess(
                m_upstream7zCli,
                {QStringLiteral("x"), QStringLiteral("-y"),
                 QStringLiteral("-pZipKey_99"), QStringLiteral("-o") + outZip, arcZip});
            QVERIFY2(xr.exitCode == 0, qPrintable(xr.stdoutText + xr.stderrText));
            QCOMPARE(readBytes(outZip + QStringLiteral("/vault.txt")), secret);
        }
    }

    void testMultiVolumeSplitsAndCliVerify()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        const QByteArray payload = makePseudoRandomData(96 * 1024, 0xCAFEBABEU);
        const QString src = tmp.filePath(QStringLiteral("blob.dat"));
        QVERIFY(writeBytes(src, payload));
        auto &svc = ArchiveService::instance();

        for (const QString &fmt : {QStringLiteral("7z"), QStringLiteral("zip")})
        {
            const QString base = tmp.filePath(QStringLiteral("vol.%1").arg(fmt));
            CompressOptions co;
            co.archivePath = base;
            co.formatName = fmt;
            co.level = 1;
            co.volumeSizes = {24ULL * 1024ULL};
            const auto cr = svc.compress(co, {src});
            QVERIFY2(cr.ok, qPrintable(cr.errorMessage));
            QVERIFY(QFileInfo::exists(base + QStringLiteral(".001")));
            QVERIFY(QFileInfo::exists(base + QStringLiteral(".002")));

            const CmdResult tr = runProcess(m_upstream7zCli, {QStringLiteral("t"), base + QStringLiteral(".001")});
            QVERIFY2(tr.exitCode == 0, qPrintable(tr.stdoutText + tr.stderrText));

            const QString outDir = tmp.filePath(QStringLiteral("vol_out_%1").arg(fmt));
            ExtractOptions eo;
            eo.outputDir = outDir;
            eo.overwriteMode = OverwriteMode::Overwrite;
            const auto er = svc.extract(base + QStringLiteral(".001"), eo);
            QVERIFY2(er.ok, qPrintable(er.errorMessage));
            QCOMPARE(readBytes(outDir + QStringLiteral("/blob.dat")), payload);
        }

        // FileSystem split & combine
        auto &fs = FileSystemService::instance();
        SplitOptions so;
        so.inputFilePath = src;
        so.outputDir = tmp.filePath(QStringLiteral("split_parts"));
        so.volumeSizes = FileSystemService::parseVolumeSizes(QStringLiteral("20K"));
        QVERIFY(fs.splitFile(so).ok);
        QVERIFY(QFileInfo::exists(so.outputDir + QStringLiteral("/blob.dat.005")));

        CombineOptions cbo;
        cbo.firstVolumePath = so.outputDir + QStringLiteral("/blob.dat.001");
        cbo.outputFilePath = tmp.filePath(QStringLiteral("combined.dat"));
        QVERIFY(fs.combineFiles(cbo).ok);
        QCOMPARE(readBytes(cbo.outputFilePath), payload);
    }

    void testChecksumsAgainstCli()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        const QString file = tmp.filePath(QStringLiteral("digest_target.bin"));
        QVERIFY(writeBytes(file, makePseudoRandomData(64 * 1024, 0x11223344U)));

        const QStringList guiAlgos = {
            QStringLiteral("CRC32"), QStringLiteral("CRC64"),
            QStringLiteral("SHA1"), QStringLiteral("SHA256"),
            QStringLiteral("BLAKE2sp"), QStringLiteral("XXH64")
        };
        const HashSummary guiSum = HashService::instance().computeHashes({file}, guiAlgos);
        QCOMPARE(guiSum.numErrors, 0ULL);
        QCOMPARE(guiSum.files.size(), 1);
        QCOMPARE(guiSum.files.first().hashes.size(), guiAlgos.size());

        QMap<QString, QString> guiMap;
        for (const auto &hr : guiSum.files.first().hashes)
        {
            QVERIFY(!hr.hexDigest.isEmpty());
            guiMap.insert(hr.algorithm.toUpper(), hr.hexDigest.toUpper());
        }

        // Cross-check every hasher supported by the system's installed 7z/7zz CLI
        // (e.g., 7zip 22.01 on Debian 12 and 23.01 on Ubuntu 24.04 predate XXH64 added in 24.01).
        const CmdResult infoRes = runProcess(m_upstream7zCli, {QStringLiteral("i")});
        const QString infoOut = infoRes.stdoutText.toUpper();
        QStringList cliAlgos = {
            QStringLiteral("CRC32"), QStringLiteral("CRC64"),
            QStringLiteral("SHA1"), QStringLiteral("SHA256")
        };
        for (const QString &opt : {QStringLiteral("BLAKE2SP"), QStringLiteral("XXH64")})
        {
            if (infoOut.contains(opt))
                cliAlgos << opt;
        }

        QStringList cliArgs = {QStringLiteral("h")};
        for (const QString &a : cliAlgos)
            cliArgs << (QStringLiteral("-scrc") + a);
        cliArgs << file;
        const CmdResult cliRes = runProcess(m_upstream7zCli, cliArgs);
        QVERIFY2(cliRes.exitCode == 0, qPrintable(cliRes.stdoutText + cliRes.stderrText));

        const QMap<QString, QString> cliMap = parse7zCliHashes(cliRes.stdoutText);
        for (const QString &a : cliAlgos)
        {
            const QString key = a.toUpper();
            QVERIFY2(cliMap.contains(key), qPrintable(cliRes.stdoutText));
            QCOMPARE(guiMap.value(key), cliMap.value(key));
        }
    }

    void testPathTraversalAndSymlinkSafety()
    {
        // Unit boundary checks
        QVERIFY(Z7Qt::isSafeRelativeArchivePath(QStringLiteral("dir/file.txt")));
        QVERIFY(!Z7Qt::isSafeRelativeArchivePath(QStringLiteral("../evil.txt")));
        QVERIFY(!Z7Qt::isSafeRelativeArchivePath(QStringLiteral("a/../../evil.txt")));
        QVERIFY(!Z7Qt::isSafeRelativeArchivePath(QStringLiteral("/etc/passwd")));
        QVERIFY(!Z7Qt::isSafeRelativeArchivePath(QStringLiteral("a\\..\\evil.txt")));

        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString destDir = tmp.filePath(QStringLiteral("sandbox_root/extract_here"));
        QVERIFY(QDir().mkpath(destDir));

        QString joined;
        QVERIFY(!Z7Qt::safeJoinUnderRoot(destDir, QStringLiteral("../outside.txt"), &joined));
        QVERIFY(Z7Qt::safeJoinUnderRoot(destDir, QStringLiteral("ok/sub.txt"), &joined));

        // Real crafted malicious TAR containing traversal & dangerous escaping symlink
        const QString evilTar = tmp.filePath(QStringLiteral("evil.tar"));
        const QByteArray tarBytes = buildPosixTar({
            {"safe/ok.txt", '0', {}, "safe content"},
            {"../tar_escaped.txt", '0', {}, "MUST NOT ESCAPE"},
            {"sub/../../tar_escaped2.txt", '0', {}, "MUST NOT ESCAPE 2"},
            {"escape_link", '2', tmp.filePath(QStringLiteral("sandbox_root")).toUtf8(), {}},
            {"escape_link/symlink_pwned.txt", '0', {}, "SYMLINK ESCAPE"},
        });
        QVERIFY(writeBytes(evilTar, tarBytes));

        ExtractOptions eo;
        eo.outputDir = destDir;
        eo.pathMode = ExtractPathMode::FullPaths;
        eo.overwriteMode = OverwriteMode::Overwrite;
        (void)ArchiveService::instance().extract(evilTar, eo);

        QVERIFY(QFileInfo::exists(destDir + QStringLiteral("/safe/ok.txt")));
        QVERIFY(!QFileInfo::exists(tmp.filePath(QStringLiteral("sandbox_root/tar_escaped.txt"))));
        QVERIFY(!QFileInfo::exists(tmp.filePath(QStringLiteral("sandbox_root/tar_escaped2.txt"))));
        QVERIFY(!QFileInfo::exists(tmp.filePath(QStringLiteral("sandbox_root/symlink_pwned.txt"))));
        QVERIFY(!QFileInfo::exists(tmp.filePath(QStringLiteral("tar_escaped2.txt"))));

        // Same check via 7zG CLI
        const QString destCli = tmp.filePath(QStringLiteral("sandbox_cli/extract_here"));
        QVERIFY(QDir().mkpath(destCli));
        (void)runProcess(
            m_7zGPath,
            {QStringLiteral("x"), QStringLiteral("-y"),
             QStringLiteral("-o") + destCli, evilTar},
            tmp.path(),
            true);
        QVERIFY(!QFileInfo::exists(tmp.filePath(QStringLiteral("sandbox_cli/tar_escaped.txt"))));
        QVERIFY(!QFileInfo::exists(tmp.filePath(QStringLiteral("sandbox_cli/symlink_pwned.txt"))));

        // Real crafted malicious ZIP containing `../zip_escaped.txt`
        const QString evilZip = tmp.filePath(QStringLiteral("evil.zip"));
        const QByteArray zipBytes = buildStoredZip({
            {"ok_zip.txt", "safe zip"},
            {"../zip_escaped.txt", "MUST NOT ESCAPE ZIP"},
        });
        QVERIFY(writeBytes(evilZip, zipBytes));

        const QString zipDest = tmp.filePath(QStringLiteral("zip_sandbox/inner"));
        QVERIFY(QDir().mkpath(zipDest));
        eo.outputDir = zipDest;
        (void)ArchiveService::instance().extract(evilZip, eo);
        QVERIFY(QFileInfo::exists(zipDest + QStringLiteral("/ok_zip.txt")));
        QVERIFY(!QFileInfo::exists(tmp.filePath(QStringLiteral("zip_sandbox/zip_escaped.txt"))));
    }

    void test7zGCliEndToEnd()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        const CmdResult helpRes = runProcess(m_7zGPath, {QStringLiteral("-h"), QStringLiteral("-y")}, tmp.path(), true);
        QCOMPARE(helpRes.exitCode, 0);
        QVERIFY(helpRes.stdoutText.contains(QStringLiteral("Usage:")));

        const QString srcDir = tmp.filePath(QStringLiteral("src"));
        const QByteArray dataA("7zG file A\n");
        const QByteArray dataB("7zG file B nested\n");
        const QByteArray dataC("7zG added later\n");
        QVERIFY(writeBytes(srcDir + QStringLiteral("/a.txt"), dataA));
        QVERIFY(writeBytes(srcDir + QStringLiteral("/sub/b.txt"), dataB));
        QVERIFY(writeBytes(tmp.filePath(QStringLiteral("c.txt")), dataC));

        // 7zG a (encrypted 7z with -mhe=on)
        const QString arc = tmp.filePath(QStringLiteral("cli_e2e.7z"));
        const CmdResult addRes = runProcess(
            m_7zGPath,
            {QStringLiteral("a"), QStringLiteral("-y"), QStringLiteral("-t7z"),
             QStringLiteral("-mx=5"), QStringLiteral("-pGPass#1"), QStringLiteral("-mhe=on"),
             arc, QStringLiteral("a.txt"), QStringLiteral("sub")},
            srcDir,
            true);
        QVERIFY2(addRes.exitCode == 0, qPrintable(addRes.stdoutText + addRes.stderrText));

        QCOMPARE(runProcess(m_upstream7zCli, {QStringLiteral("t"), QStringLiteral("-pGPass#1"), arc}).exitCode, 0);

        // 7zG u (update/add c.txt)
        const CmdResult updRes = runProcess(
            m_7zGPath,
            {QStringLiteral("u"), QStringLiteral("-y"), QStringLiteral("-pGPass#1"),
             arc, tmp.filePath(QStringLiteral("c.txt"))},
            tmp.path(),
            true);
        QCOMPARE(updRes.exitCode, 0);

        // 7zG rn (rename a.txt -> a_new.txt)
        const CmdResult rnRes = runProcess(
            m_7zGPath,
            {QStringLiteral("rn"), QStringLiteral("-y"), QStringLiteral("-pGPass#1"),
             arc, QStringLiteral("a.txt"), QStringLiteral("a_new.txt")},
            tmp.path(),
            true);
        QCOMPARE(rnRes.exitCode, 0);

        // 7zG d (delete c.txt)
        const CmdResult delRes = runProcess(
            m_7zGPath,
            {QStringLiteral("d"), QStringLiteral("-y"), QStringLiteral("-pGPass#1"),
             arc, QStringLiteral("c.txt")},
            tmp.path(),
            true);
        QCOMPARE(delRes.exitCode, 0);

        const CmdResult listRes = runProcess(
            m_upstream7zCli, {QStringLiteral("l"), QStringLiteral("-pGPass#1"), arc});
        QCOMPARE(listRes.exitCode, 0);
        QVERIFY(listRes.stdoutText.contains(QStringLiteral("a_new.txt")));
        QVERIFY(!listRes.stdoutText.contains(QStringLiteral("c.txt")));

        // 7zG t (pass vs wrong password)
        QCOMPARE(runProcess(m_7zGPath, {QStringLiteral("t"), QStringLiteral("-y"), QStringLiteral("-pGPass#1"), arc},
                            tmp.path(), true).exitCode,
                 0);
        QVERIFY(runProcess(m_7zGPath, {QStringLiteral("t"), QStringLiteral("-y"), QStringLiteral("-pWrong"), arc},
                           tmp.path(), true).exitCode != 0);

        // 7zG x vs 7zG e
        const QString xOut = tmp.filePath(QStringLiteral("x_out"));
        QCOMPARE(runProcess(m_7zGPath,
                            {QStringLiteral("x"), QStringLiteral("-y"), QStringLiteral("-pGPass#1"),
                             QStringLiteral("-o") + xOut, arc},
                            tmp.path(), true).exitCode,
                 0);
        QCOMPARE(readBytes(xOut + QStringLiteral("/a_new.txt")), dataA);
        QCOMPARE(readBytes(xOut + QStringLiteral("/sub/b.txt")), dataB);

        const QString eOut = tmp.filePath(QStringLiteral("e_out"));
        QCOMPARE(runProcess(m_7zGPath,
                            {QStringLiteral("e"), QStringLiteral("-y"), QStringLiteral("-pGPass#1"),
                             QStringLiteral("-o") + eOut, arc},
                            tmp.path(), true).exitCode,
                 0);
        QCOMPARE(readBytes(eOut + QStringLiteral("/b.txt")), dataB);

        // 7zG a -tzip -v16k (split zip)
        const QString bigSrc = tmp.filePath(QStringLiteral("split_src.bin"));
        QVERIFY(writeBytes(bigSrc, makePseudoRandomData(48 * 1024)));
        const QString splitZip = tmp.filePath(QStringLiteral("cli_split.zip"));
        QCOMPARE(runProcess(m_7zGPath,
                            {QStringLiteral("a"), QStringLiteral("-y"), QStringLiteral("-tzip"),
                             QStringLiteral("-v16k"), splitZip, bigSrc},
                            tmp.path(), true).exitCode,
                 0);
        QVERIFY(QFileInfo::exists(splitZip + QStringLiteral(".001")));
        QCOMPARE(runProcess(m_upstream7zCli, {QStringLiteral("t"), splitZip + QStringLiteral(".001")}).exitCode, 0);

        // 7zG h -y cross-check
        const CmdResult hRes = runProcess(
            m_7zGPath,
            {QStringLiteral("h"), QStringLiteral("-y"),
             QStringLiteral("-scrcCRC32"), QStringLiteral("-scrcSHA256"), QStringLiteral("-scrcBLAKE2sp"),
             srcDir + QStringLiteral("/a.txt")},
            tmp.path(),
            true);
        QCOMPARE(hRes.exitCode, 0);
        const HashSummary hs = HashService::instance().computeHashes(
            {srcDir + QStringLiteral("/a.txt")}, {QStringLiteral("SHA256"), QStringLiteral("BLAKE2sp")});
        for (const auto &hr : hs.files.first().hashes)
            QVERIFY2(hRes.stdoutText.toUpper().contains(hr.hexDigest.toUpper()), qPrintable(hRes.stdoutText));
    }

    void testDialogsHeadlessAndScreenshots()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        const QString sampleFile = tmp.filePath(QStringLiteral("sample.txt"));
        QVERIFY(writeBytes(sampleFile, QByteArray("Dialog test payload\n").repeated(32)));
        const QString sampleArc = tmp.filePath(QStringLiteral("sample.7z"));
        {
            CompressOptions co;
            co.archivePath = sampleArc;
            co.formatName = QStringLiteral("7z");
            QVERIFY(ArchiveService::instance().compress(co, {sampleFile}).ok);
        }

        // 1) CompressDialog: path-to-format sync + screenshot
        {
            CompressDialog dlg;
            CompressOptions initOpts;
            initOpts.archivePath = tmp.filePath(QStringLiteral("archive.7z"));
            initOpts.formatName = QStringLiteral("7z");
            dlg.setOptions(initOpts);
            checkWidgetGeometryAndShot(&dlg, QStringLiteral("e2e_compress_dialog.png"));

            // Edit path with '/' to confirm #12.3 fix syncs format to zip
            const auto combos = dlg.findChildren<QComboBox *>();
            QVERIFY(!combos.isEmpty());
            combos.first()->setEditText(tmp.filePath(QStringLiteral("sync_test.zip")));
            QApplication::processEvents();
            QTimer::singleShot(0, &dlg, [&dlg]() {
                if (auto *bb = dlg.findChild<QDialogButtonBox *>())
                    bb->button(QDialogButtonBox::Ok)->click();
            });
            QCOMPARE(dlg.exec(), static_cast<int>(QDialog::Accepted));
            QCOMPARE(dlg.options().formatName.toLower(), QStringLiteral("zip"));
        }

        // 2) ExtractDialog: UI + multi-dot archive double-nesting check
        {
            ExtractDialog dlg;
            const QString tarGzArc = tmp.filePath(QStringLiteral("archive.tar.gz"));
            dlg.setArchivePath(tarGzArc);
            ExtractOptions eo;
            eo.outputDir = tmp.filePath(QStringLiteral("out_dir/"));
            dlg.setOptions(eo);
            checkWidgetGeometryAndShot(&dlg, QStringLiteral("e2e_extract_dialog.png"));
            QTimer::singleShot(0, &dlg, [&dlg]() {
                if (auto *bb = dlg.findChild<QDialogButtonBox *>())
                    bb->button(QDialogButtonBox::Ok)->click();
            });
            QCOMPARE(dlg.exec(), static_cast<int>(QDialog::Accepted));
            QVERIFY(dlg.options().outputDir.startsWith(tmp.filePath(QStringLiteral("out_dir/"))));
        }

        // 3) BenchmarkDialog: quick run + screenshot + clean stop
        {
            BenchmarkDialog dlg;
            BenchmarkOptions bo;
            bo.dictionarySize = 1ULL * 1024ULL * 1024ULL;
            bo.numThreads = qMin<quint32>(2, BenchmarkService::hardwareThreadCount());
            bo.numPasses = 1;
            bo.timeLimitMs = 200;
            dlg.setInitialOptions(bo);
            dlg.setAutoStart(true);
            dlg.show();

            QElapsedTimer timer;
            timer.start();
            while (timer.elapsed() < 4000)
            {
                QApplication::processEvents();
                QTest::qWait(40);
                // Once resulting speed or pass updates, grab screenshot
                const auto labels = dlg.findChildren<QLabel *>();
                bool hasSpeed = false;
                for (QLabel *lbl : labels)
                {
                    if (lbl->text().contains(QStringLiteral("KB/s")) || lbl->text().contains(QStringLiteral("MB/s")))
                    {
                        hasSpeed = true;
                        break;
                    }
                }
                if (hasSpeed && timer.elapsed() >= 350)
                    break;
            }
            checkWidgetGeometryAndShot(&dlg, QStringLiteral("e2e_benchmark_dialog.png"));
            dlg.stopBenchmark();
            dlg.close();
            QApplication::processEvents();
        }

        // 4) OptionsDialog: inspect tabs + screenshots + apply Settings
        {
            OptionsDialog dlg;
            auto *tabs = dlg.findChild<QTabWidget *>();
            QVERIFY(tabs != nullptr);
            QCOMPARE(tabs->count(), 6);

            tabs->setCurrentIndex(0); // System
            checkWidgetGeometryAndShot(&dlg, QStringLiteral("e2e_options_system.png"));

            for (int i = 1; i < tabs->count(); ++i)
            {
                tabs->setCurrentIndex(i);
                QApplication::processEvents();
            }
            tabs->setCurrentIndex(4); // Settings
            checkWidgetGeometryAndShot(&dlg, QStringLiteral("e2e_options_settings.png"));
            dlg.reject();
        }

        // 5) ProgressDialog: live active progress + screenshot + cancel/close safety
        {
            ProgressDialog dlg;
            dlg.setTaskTitle(QStringLiteral("Compressing Archive"));
            dlg.setShowCompressionInfo(true);
            std::atomic<bool> shotCaptured{false};
            dlg.setTask([&shotCaptured](const ProgressCallback &pcb,
                                        const PasswordCallback &,
                                        const OverwriteCallback &,
                                        const CancelToken &cancel) -> OperationResult {
                for (int step = 1; step <= 6; ++step)
                {
                    if (cancel.isCancelled())
                    {
                        OperationResult r;
                        r.ok = false;
                        r.cancelled = true;
                        return r;
                    }
                    ProgressSnapshot snap;
                    snap.totalBytes = 1000000;
                    snap.completedBytes = static_cast<quint64>(step) * 100000ULL;
                    snap.unpackedBytes = snap.completedBytes;
                    snap.packedBytes = static_cast<quint64>(step) * 42000ULL;
                    snap.totalFiles = 12;
                    snap.completedFiles = static_cast<quint64>(step) * 2ULL;
                    snap.currentFile = QStringLiteral("project/assets/payload_0%1.bin").arg(step);
                    snap.currentOperation = QStringLiteral("Compressing");
                    pcb(snap);
                    if (step == 4)
                    {
                        int waitMs = 0;
                        while (!shotCaptured.load() && !cancel.isCancelled() && waitMs < 3000)
                        {
                            QThread::msleep(20);
                            waitMs += 20;
                        }
                    }
                    else
                    {
                        QThread::msleep(25);
                    }
                }
                OperationResult ok;
                ok.ok = true;
                return ok;
            });

            QTimer::singleShot(180, &dlg, [&]() {
                checkWidgetGeometryAndShot(&dlg, QStringLiteral("e2e_progress_dialog.png"));
                shotCaptured.store(true);
            });
            QCOMPARE(dlg.exec(), static_cast<int>(QDialog::Accepted));
            QVERIFY(dlg.operationResult().ok);
        }

        // 5b) ProgressDialog mid-task cancellation / close deadlock check (#12.1 regression)
        {
            ProgressDialog dlg;
            dlg.setTaskTitle(QStringLiteral("Cancellable Task"));
            dlg.setTask([](const ProgressCallback &pcb,
                           const PasswordCallback &,
                           const OverwriteCallback &,
                           const CancelToken &cancel) -> OperationResult {
                while (!cancel.isCancelled())
                {
                    ProgressSnapshot snap;
                    snap.totalBytes = 100;
                    snap.completedBytes = 25;
                    snap.currentFile = QStringLiteral("busy.bin");
                    pcb(snap);
                    QThread::msleep(15);
                }
                OperationResult r;
                r.ok = false;
                r.cancelled = true;
                return r;
            });
            QTimer::singleShot(80, &dlg, [&dlg]() {
                const auto btns = dlg.findChildren<QPushButton *>();
                if (!btns.isEmpty())
                    btns.last()->click();
            });
            QTimer *autoYesTimer = new QTimer(&dlg);
            autoYesTimer->setInterval(30);
            QObject::connect(autoYesTimer, &QTimer::timeout, &dlg, []() {
                if (auto *mb = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                {
                    if (auto *yesBtn = mb->button(QMessageBox::Yes))
                        yesBtn->click();
                }
            });
            autoYesTimer->start();
            dlg.exec();
            autoYesTimer->stop();
            QVERIFY(dlg.operationResult().cancelled);
        }

        // 5c) ProgressDialog window close (X / close()) during active task
        {
            ProgressDialog dlg;
            dlg.setTaskTitle(QStringLiteral("Close Cancel Task"));
            dlg.setTask([](const ProgressCallback &pcb,
                           const PasswordCallback &,
                           const OverwriteCallback &,
                           const CancelToken &cancel) -> OperationResult {
                while (!cancel.isCancelled())
                {
                    ProgressSnapshot snap;
                    snap.totalBytes = 100;
                    snap.completedBytes = 25;
                    snap.currentFile = QStringLiteral("busy.bin");
                    pcb(snap);
                    QThread::msleep(15);
                }
                OperationResult r;
                r.ok = false;
                r.cancelled = true;
                return r;
            });
            QTimer::singleShot(80, &dlg, [&dlg]() {
                dlg.close();
            });
            QTimer *autoYesTimer = new QTimer(&dlg);
            autoYesTimer->setInterval(30);
            QObject::connect(autoYesTimer, &QTimer::timeout, &dlg, []() {
                if (auto *mb = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
                {
                    if (auto *yesBtn = mb->button(QMessageBox::Yes))
                        yesBtn->click();
                }
            });
            autoYesTimer->start();
            dlg.exec();
            autoYesTimer->stop();
            QVERIFY(!dlg.operationResult().ok);
            QVERIFY(dlg.operationResult().cancelled);
        }

        // 6) HashDialog screenshot
        {
            const HashSummary sum = HashService::instance().computeHashes(
                {sampleFile},
                {QStringLiteral("CRC32"), QStringLiteral("CRC64"),
                 QStringLiteral("SHA256"), QStringLiteral("BLAKE2sp")});
            HashDialog dlg;
            dlg.setInputPaths({sampleFile}, {QStringLiteral("CRC32"), QStringLiteral("CRC64"),
                                             QStringLiteral("SHA256"), QStringLiteral("BLAKE2sp")});
            dlg.setSummary(sum);
            checkWidgetGeometryAndShot(&dlg, QStringLiteral("e2e_hash_dialog.png"));
        }

        // 7) OverwriteDialog screenshot
        {
            OverwriteRequest req;
            req.existingPath = sampleFile;
            req.existingSize = 640;
            req.existingSizeDefined = true;
            req.existingMTime = QDateTime::currentDateTime().addSecs(-3600);
            req.existingMTimeDefined = true;
            req.newPath = tmp.filePath(QStringLiteral("incoming/sample.txt"));
            req.newSize = 1024;
            req.newSizeDefined = true;
            req.newMTime = QDateTime::currentDateTime();
            req.newMTimeDefined = true;
            OverwriteDialog dlg(req);
            checkWidgetGeometryAndShot(&dlg, QStringLiteral("e2e_overwrite_dialog.png"));
        }

        // 8) PropertiesDialog screenshot
        {
            QString err;
            ArchiveOpenOptions oo;
            oo.archivePath = sampleArc;
            auto sess = ArchiveService::instance().openArchive(oo, {}, {}, {}, &err);
            QVERIFY(sess && sess->isOpen());
            const auto items = sess->listAllItems();
            QVERIFY(!items.isEmpty());
            PropertiesDialog dlg;
            const ArchiveInfo info = sess->info();
            dlg.setArchiveItem(items.first(), sess->itemProperties(items.first().index), &info);
            checkWidgetGeometryAndShot(&dlg, QStringLiteral("e2e_properties_dialog.png"));
        }

        // 9) AboutDialog screenshot
        {
            AboutDialog dlg;
            checkWidgetGeometryAndShot(&dlg, QStringLiteral("e2e_about_dialog.png"));
        }

        // 10) SplitDialog & PasswordDialog functional validation
        {
            SplitDialog sd;
            sd.setFilePath(sampleFile);
            sd.setOutputDir(tmp.path());
            QVERIFY(sd.outputDir() == tmp.path());

            PasswordDialog pd;
            pd.setPromptText(QStringLiteral("Enter archive password:"));
            pd.setPassword(QStringLiteral("MySecret123"));
            pd.setShowPassword(true);
            QCOMPARE(pd.password(), QStringLiteral("MySecret123"));
            QVERIFY(pd.showPassword());
        }
    }

    void test7zFMMainWindowE2EAndScreenshots()
    {
        // Verify 7zFM --help launches & exits 0
        const CmdResult fmHelp = runProcess(m_7zFMPath, {QStringLiteral("--help")}, m_qtRootDir, true);
        QCOMPARE(fmHelp.exitCode, 0);

        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        const QString leftDir = tmp.filePath(QStringLiteral("workspace"));
        const QString rightDir = tmp.filePath(QStringLiteral("dest"));
        QVERIFY(QDir().mkpath(rightDir));

        QVERIFY(writeBytes(leftDir + QStringLiteral("/docs/readme.txt"), QByteArray("Readme content\n")));
        QVERIFY(writeBytes(leftDir + QStringLiteral("/file1.txt"), QByteArray("1")));
        QVERIFY(writeBytes(leftDir + QStringLiteral("/file2.txt"), QByteArray("22")));
        QVERIFY(writeBytes(leftDir + QStringLiteral("/file10.txt"), QByteArray("1010")));

        // Build nested archive inside workspace: outer.7z -> {alpha.txt, sub/beta.txt, inner.zip -> {nested_hello.txt}}
        const QString innerTxt = tmp.filePath(QStringLiteral("nested_hello.txt"));
        QVERIFY(writeBytes(innerTxt, QByteArray("Hello from nested zip!\n")));
        const QString innerZip = tmp.filePath(QStringLiteral("inner.zip"));
        {
            CompressOptions co;
            co.archivePath = innerZip;
            co.formatName = QStringLiteral("zip");
            QVERIFY(ArchiveService::instance().compress(co, {innerTxt}).ok);
        }
        const QString outerStage = tmp.filePath(QStringLiteral("outer_stage"));
        QVERIFY(writeBytes(outerStage + QStringLiteral("/alpha.txt"), QByteArray("Alpha text\n")));
        QVERIFY(writeBytes(outerStage + QStringLiteral("/sub/beta.txt"), QByteArray("Beta nested\n")));
        QVERIFY(QFile::copy(innerZip, outerStage + QStringLiteral("/inner.zip")));

        const QString outer7z = leftDir + QStringLiteral("/outer.7z");
        {
            CompressOptions co;
            co.archivePath = outer7z;
            co.formatName = QStringLiteral("7z");
            co.baseDir = outerStage;
            QVERIFY(ArchiveService::instance().compress(
                co,
                {outerStage + QStringLiteral("/alpha.txt"),
                 outerStage + QStringLiteral("/sub"),
                 outerStage + QStringLiteral("/inner.zip")}).ok);
        }

        // Open 7zFM MainWindow in 2-pane mode
        MainWindow win(leftDir);
        win.setTwoPanels(true);
        QCOMPARE(win.numPanels(), 2);
        QVERIFY(!win.startupError());

        PanelWidget *p0 = win.panelAt(0);
        PanelWidget *p1 = win.panelAt(1);
        QVERIFY(p0->isFileSystemFolder());
        QVERIFY(p1->bindToPath(outer7z));
        QVERIFY(p1->isArchiveFolder());

        // Check initial ascending natural numeric sorting: file2.txt comes before file10.txt in Panel 0
        int r2 = p0->model()->findRowByNameOrRelPath(QStringLiteral("file2.txt"));
        int r10 = p0->model()->findRowByNameOrRelPath(QStringLiteral("file10.txt"));
        QVERIFY(r2 >= 0 && r10 >= 0 && r2 < r10);

        // Toggling sort by Name flips to descending and back to ascending
        p0->sortByPropId(kpidName);
        r2 = p0->model()->findRowByNameOrRelPath(QStringLiteral("file2.txt"));
        r10 = p0->model()->findRowByNameOrRelPath(QStringLiteral("file10.txt"));
        QVERIFY(r10 < r2);
        p0->sortByPropId(kpidName);
        r2 = p0->model()->findRowByNameOrRelPath(QStringLiteral("file2.txt"));
        r10 = p0->model()->findRowByNameOrRelPath(QStringLiteral("file10.txt"));
        QVERIFY(r2 < r10);

        checkWidgetGeometryAndShot(&win, QStringLiteral("e2e_7zfm_2pane.png"));

        // Exercise menu aboutToShow handlers cleanly
        for (QAction *menuAct : win.menuBar()->actions())
        {
            if (QMenu *m = menuAct->menu())
                emit m->aboutToShow();
        }
        QApplication::processEvents();

        // Navigate into nested inner.zip inside Panel 1
        QVERIFY(p1->bindToPath(outer7z + QStringLiteral("/inner.zip")));
        QVERIFY(p1->archiveSession() != nullptr);
        QCOMPARE(p1->archiveSession()->nestedDepth(), 2);
        QVERIFY(p1->model()->findRowByNameOrRelPath(QStringLiteral("nested_hello.txt")) >= 0);
        checkWidgetGeometryAndShot(&win, QStringLiteral("e2e_7zfm_nested.png"));

        // Up one level back to outer.7z, then up again back to FS
        p1->openParentFolder();
        QVERIFY(p1->isArchiveFolder());
        QCOMPARE(p1->archiveSession()->nestedDepth(), 1);
        p1->openParentFolder();
        QVERIFY(p1->isFileSystemFolder());

        // Test 1-pane toggle (F9), Large Icons mode, Flat View, selection & Root mounts
        win.toggleTwoPanels();
        QCOMPARE(win.numPanels(), 1);
        p0->setListViewMode(0); // Large Icons
        p0->setFlatMode(true);
        QVERIFY(p0->flatMode());
        QVERIFY(p0->model()->findRowByNameOrRelPath(QStringLiteral("docs/readme.txt")) >= 0);
        p0->selectAll(true);
        QVERIFY(p0->operatedRows().size() >= 4);
        p0->invertSelection();
        p0->killSelection();
        QCOMPARE(p0->operatedRows().size(), 0);
        p0->setListViewMode(3); // Details
        p0->setFlatMode(false);

        p0->openRootFolder();
        QVERIFY(p0->isRootFolder());
        QVERIFY(p0->model()->rowCount() >= 1);
        checkWidgetGeometryAndShot(&win, QStringLiteral("e2e_7zfm_root_1pane.png"));

        // Restore 2-pane mode and test live FS + archive panel mutations
        win.toggleTwoPanels();
        QCOMPARE(win.numPanels(), 2);
        QVERIFY(p0->bindToPath(rightDir));
        QVERIFY(FileSystemService::instance().createDirectory(rightDir, QStringLiteral("new_dir")));
        QVERIFY(FileSystemService::instance().createEmptyFile(rightDir, QStringLiteral("created.txt")));
        p0->refresh(QStringLiteral("created.txt"));
        QVERIFY(p0->model()->findRowByNameOrRelPath(QStringLiteral("new_dir")) >= 0);
        QVERIFY(p0->model()->findRowByNameOrRelPath(QStringLiteral("created.txt")) >= 0);

        // Verify opening archive directly via MainWindow(archivePath)
        {
            MainWindow arcWin(outer7z);
            QVERIFY(!arcWin.startupError());
            QVERIFY(arcWin.activePanel()->isArchiveFolder());
            QVERIFY(arcWin.activePanel()->model()->findRowByNameOrRelPath(QStringLiteral("alpha.txt")) >= 0);
        }

        // Verify TextViewerEditorDialog (View & Edit/Save) + TempFileWatcher change signal
        {
            const QString viewFile = tmp.filePath(QStringLiteral("viewed.txt"));
            QVERIFY(writeBytes(viewFile, QByteArray("Line one\nLine two\n")));

            TextViewerEditorDialog viewer(viewFile, false);
            checkWidgetGeometryAndShot(&viewer, QStringLiteral("e2e_text_viewer.png"));
            QVERIFY(!viewer.wasSaved());
            viewer.close();

            TextViewerEditorDialog editor(viewFile, true);
            editor.show();
            QApplication::processEvents();
            auto *edit = editor.findChild<QPlainTextEdit *>();
            QVERIFY(edit != nullptr);
            edit->setPlainText(QByteArray("Line one\nLine two UPDATED\n"));
            const auto btns = editor.findChildren<QPushButton *>();
            bool clickedSave = false;
            for (QPushButton *b : btns)
            {
                if (b->text().contains(QStringLiteral("Save")))
                {
                    b->click();
                    clickedSave = true;
                    break;
                }
            }
            QVERIFY(clickedSave);
            QVERIFY(editor.wasSaved());
            QCOMPARE(readBytes(viewFile), QByteArray("Line one\nLine two UPDATED\n"));

            // TempFileWatcher modification detection
            TempFileWatcher watcher;
            QString updatedArcPath;
            QObject::connect(&watcher, &TempFileWatcher::updateArchiveItemRequested,
                             [&updatedArcPath](const WatchedArchiveTempFile &w) {
                                 updatedArcPath = w.archiveItemPath;
                             });
            WatchedArchiveTempFile w;
            w.archiveItemPath = QStringLiteral("alpha.txt");
            w.localFilePath = viewFile;
            watcher.trackTempFile(w);
            QTest::qWait(50);
            QVERIFY(writeBytes(viewFile, QByteArray("Line one\nLine two WATCHED\n")));
            watcher.checkModifiedFiles();
            QCOMPARE(updatedArcPath, QStringLiteral("alpha.txt"));
            watcher.cleanupAll();
        }

        // Verify directory size calculation (F3 on directory) and selectByType
        QVERIFY(p0->bindToPath(leftDir));
        const int docsRow = p0->model()->findRowByNameOrRelPath(QStringLiteral("docs"));
        QVERIFY(docsRow >= 0);
        const auto rowsBefore = p0->model()->rowCount();
        QVERIFY(rowsBefore >= 5);
        p0->calculateFocusedDirSize();
        p0->selectByType(true);
        p0->killSelection();
    }

    void testMultiDotAndMultiArchiveExtractDialogParity()
    {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());

        // Regression check for MainWindow::onExtractArchives + ExtractDialog interaction:
        // Extracting foo.tar.gz or multiple archives (dir/*/) with splitDest=true
        // should NOT double-nest output into foo.tar/foo/ or */foo/.
        ExtractDialog singleTarGz;
        singleTarGz.setArchivePath(tmp.filePath(QStringLiteral("archive.tar.gz")));
        ExtractOptions eo1;
        eo1.outputDir = tmp.filePath(QStringLiteral("archive.tar/"));
        singleTarGz.setOptions(eo1);
        QTimer::singleShot(0, &singleTarGz, [&singleTarGz]() {
            if (auto *bb = singleTarGz.findChild<QDialogButtonBox *>())
                bb->button(QDialogButtonBox::Ok)->click();
        });
        QCOMPARE(singleTarGz.exec(), static_cast<int>(QDialog::Accepted));
        QCOMPARE(singleTarGz.options().outputDir, tmp.filePath(QStringLiteral("archive.tar/")));

        ExtractDialog multiArc;
        multiArc.setArchivePath(tmp.filePath(QStringLiteral("a.7z")));
        ExtractOptions eo2;
        eo2.outputDir = tmp.filePath(QStringLiteral("*/"));
        multiArc.setOptions(eo2);
        QTimer::singleShot(0, &multiArc, [&multiArc]() {
            if (auto *bb = multiArc.findChild<QDialogButtonBox *>())
                bb->button(QDialogButtonBox::Ok)->click();
        });
        QCOMPARE(multiArc.exec(), static_cast<int>(QDialog::Accepted));
        QCOMPARE(multiArc.options().outputDir, tmp.filePath(QStringLiteral("*/")));
    }
};

int main(int argc, char *argv[])
{
    QTemporaryDir isolatedConfigDir;
    if (isolatedConfigDir.isValid())
        qputenv("XDG_CONFIG_HOME", isolatedConfigDir.path().toUtf8());

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("7-Zip File Manager"));
    app.setOrganizationName(QStringLiteral("7-Zip"));

    TestE2E tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "test_e2e.moc"
