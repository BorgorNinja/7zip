// SPDX-License-Identifier: LGPL-2.1-or-later
// Copyright (C) 1999-2026 Igor Pavlov and Qt6 Linux Port contributors
// Modified 2026-12-24 / 2026-12-25: Qt6 GUI modernization, theming, and UI fixes.

#include "CompressDialog.h"
#include "AppTheme.h"
#include "DialogUtils.h"

#include "common/FormatHelpers.h"
#include "core/ArchiveService.h"
#include "core/BenchmarkService.h"
#include "core/FileSystemService.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QThread>
#include <QVBoxLayout>

namespace SevenZip {
namespace UI {

namespace {

enum MethodId {
    MethodCopy = 0,
    MethodLZMA,
    MethodLZMA2,
    MethodPPMd,
    MethodBZip2,
    MethodDeflate,
    MethodDeflate64,
    MethodPPMdZip,
    MethodGnu,
    MethodPosix,
    MethodExternalBase = 100
};

static const char *const kMethodNames[] = {
    "Copy",
    "LZMA",
    "LZMA2",
    "PPMd",
    "BZip2",
    "Deflate",
    "Deflate64",
    "PPMd",
    "GNU",
    "POSIX"
};

static const MethodId k7zMethods[] = { MethodLZMA2, MethodLZMA, MethodPPMd, MethodBZip2 };
static const MethodId k7zSfxMethods[] = { MethodCopy, MethodLZMA, MethodLZMA2, MethodPPMd };
static const MethodId kZipMethods[] = { MethodDeflate, MethodDeflate64, MethodBZip2, MethodLZMA, MethodPPMdZip };
static const MethodId kGZipMethods[] = { MethodDeflate };
static const MethodId kBZip2Methods[] = { MethodBZip2 };
static const MethodId kXzMethods[] = { MethodLZMA2 };
static const MethodId kTarMethods[] = { MethodGnu, MethodPosix };

enum FormatFlags : quint32 {
    FF_Filter           = 1u << 0,
    FF_Solid            = 1u << 1,
    FF_MultiThread      = 1u << 2,
    FF_Encrypt          = 1u << 3,
    FF_EncryptFileNames = 1u << 4,
    FF_MemUse           = 1u << 5,
    FF_SFX              = 1u << 6
};

struct StaticFormatDef {
    const char *name;
    quint32 levelsMask;
    int numMethods;
    const MethodId *methods;
    quint32 flags;
};

static const StaticFormatDef kStaticFormats[] = {
    { "",      (1u << 10) - 1, 0, nullptr, FF_MultiThread | FF_MemUse },
    { "7z",    (1u << 10) - 1, 4, k7zMethods,
      FF_Filter | FF_Solid | FF_MultiThread | FF_Encrypt | FF_EncryptFileNames | FF_MemUse | FF_SFX },
    { "Zip",   (1u << 0) | (1u << 1) | (1u << 3) | (1u << 5) | (1u << 7) | (1u << 9), 5, kZipMethods,
      FF_MultiThread | FF_Encrypt | FF_MemUse },
    { "GZip",  (1u << 1) | (1u << 5) | (1u << 7) | (1u << 9), 1, kGZipMethods, FF_MemUse },
    { "BZip2", (1u << 1) | (1u << 3) | (1u << 5) | (1u << 7) | (1u << 9), 1, kBZip2Methods, FF_MultiThread | FF_MemUse },
    { "xz",    ((1u << 10) - 1) - (1u << 0), 1, kXzMethods, FF_Solid | FF_MultiThread | FF_MemUse },
    { "Tar",   (1u << 0), 2, kTarMethods, 0 },
    { "wim",   (1u << 0), 0, nullptr, 0 }
};

static QString levelDisplayName(int level)
{
    switch (level)
    {
        case 0: return QStringLiteral("0 - Store");
        case 1: return QStringLiteral("1 - Fastest");
        case 3: return QStringLiteral("3 - Fast");
        case 5: return QStringLiteral("5 - Normal");
        case 7: return QStringLiteral("7 - Maximum");
        case 9: return QStringLiteral("9 - Ultra");
        default: return QString::number(level);
    }
}

static bool isMethodSupportedBySfx(int methodId)
{
    for (MethodId m : k7zSfxMethods)
    {
        if (methodId == m)
            return true;
    }
    return false;
}

static QString formatBytesLabel(quint64 val)
{
    char unit = '\0';
    int shift = 0;
    if (val > 0 && (val & 0x3FFFFFFFULL) == 0) { shift = 30; unit = 'G'; }
    else if (val > 0 && (val & 0xFFFFFULL) == 0) { shift = 20; unit = 'M'; }
    else if (val > 0 && (val & 0x3FFULL) == 0) { shift = 10; unit = 'K'; }
    QString s = QString::number(val >> shift) + QLatin1Char(' ');
    if (unit != '\0')
        s += QLatin1Char(unit);
    s += QLatin1Char('B');
    return s;
}

static QString formatMemSizeSpec(quint64 bytes, QString &outRegistrySpec)
{
    int shift = 20;
    QChar unit = QLatin1Char('M');
    if (bytes >= (1ULL << 31) && (bytes & 0x3FFFFFFFULL) == 0)
    {
        shift = 30;
        unit = QLatin1Char('G');
    }
    const quint64 val = bytes >> shift;
    outRegistrySpec = QString::number(val) + unit;
    return QStringLiteral("%1 %2B").arg(val).arg(unit);
}

static bool parseMemUseSpec(const QString &spec, bool &isPercent, quint64 &val)
{
    isPercent = false;
    val = 0;
    QString s = spec.trimmed();
    if (s.isEmpty())
        return false;
    if (s.startsWith(QLatin1Char('p'), Qt::CaseInsensitive))
    {
        bool ok = false;
        val = s.mid(1).toULongLong(&ok);
        isPercent = ok;
        return ok;
    }
    if (s.endsWith(QLatin1Char('%')))
    {
        bool ok = false;
        val = s.left(s.size() - 1).toULongLong(&ok);
        isPercent = ok;
        return ok;
    }
    QChar suffix;
    if (s.endsWith(QLatin1Char('b'), Qt::CaseInsensitive) && s.size() >= 2)
    {
        const QChar prev = s.at(s.size() - 2);
        if (prev.isLetter())
            s.chop(1);
    }
    if (!s.isEmpty() && s.back().isLetter())
    {
        suffix = s.back().toLower();
        s.chop(1);
    }
    bool ok = false;
    const quint64 num = s.toULongLong(&ok);
    if (!ok)
        return false;
    int shift = 0;
    if (suffix == QLatin1Char('k')) shift = 10;
    else if (suffix == QLatin1Char('m')) shift = 20;
    else if (suffix == QLatin1Char('g')) shift = 30;
    else if (suffix == QLatin1Char('t')) shift = 40;
    else if (!suffix.isNull() && suffix != QLatin1Char('b')) return false;
    val = (shift > 0) ? (num << shift) : num;
    return true;
}

static quint64 lzma2ChunkSize(quint64 dict)
{
    quint64 cs = dict << 2;
    const quint64 kMin = (1ULL << 20);
    const quint64 kMax = (1ULL << 28);
    if (cs < kMin) cs = kMin;
    if (cs > kMax) cs = kMax;
    if (cs < dict) cs = dict;
    cs = (cs + kMin - 1) & ~(kMin - 1);
    return cs;
}

static int extDotPos(const QString &path)
{
    const int dot = path.lastIndexOf(QLatin1Char('.'));
    const int sep = path.lastIndexOf(QLatin1Char('/'));
    return (dot > sep + 1) ? dot : -1;
}

static bool isAsciiOnly(const QString &s)
{
    for (QChar ch : s)
    {
        const ushort code = ch.unicode();
        if (code < 0x20 || code > 0x7F)
            return false;
    }
    return true;
}

static QList<Core::ArchiveFormatInfo> fallbackFormats()
{
    auto makeFmt = [](int idx, const char *name, const char *ext, bool sym, bool hard, bool ntsec) {
        Core::ArchiveFormatInfo f;
        f.formatIndex = idx;
        f.name = QLatin1String(name);
        f.primaryExtension = QLatin1String(ext);
        f.extensions = QStringList{f.primaryExtension};
        f.updateEnabled = true;
        f.supportsSymLinks = sym;
        f.supportsHardLinks = hard;
        f.supportsNtSecurity = ntsec;
        return f;
    };
    return {
        makeFmt(0, "7z", "7z", true, false, true),
        makeFmt(1, "zip", "zip", true, false, false),
        makeFmt(2, "tar", "tar", true, true, false),
        makeFmt(3, "gzip", "gz", false, false, false),
        makeFmt(4, "bzip2", "bz2", false, false, false),
        makeFmt(5, "xz", "xz", false, false, false),
        makeFmt(6, "wim", "wim", true, true, true)
    };
}

} // namespace

/// Sub-dialog matching upstream COptionsDialog in CompressDialog.cpp / CompressOptionsDialog.rc.
class CompressOptionsDialog : public QDialog
{
public:
    explicit CompressOptionsDialog(CompressDialog *cd, QWidget *parent = nullptr)
        : QDialog(parent ? parent : cd)
        , m_cd(cd)
    {
        setWindowTitle(tr("Options"));
        setModal(true);
        setMinimumWidth(420);
        applySevenZipIcon(this);

        auto *layout = new QVBoxLayout(this);
        layout->setSpacing(10);

        const Core::ArchiveFormatInfo fmt = m_cd->currentFormatInfo();
        const Core::CompressFormatSettings &fs = m_cd->ensureFormatSettings(fmt.name);

        // File metadata / NTFS group
        m_metaGroup = new QGroupBox(tr("File Metadata / NTFS"), this);
        auto *metaLayout = new QVBoxLayout(m_metaGroup);
        m_symLinksCheck = new QCheckBox(tr("Store symbolic links"), m_metaGroup);
        m_hardLinksCheck = new QCheckBox(tr("Store hard links"), m_metaGroup);
        m_altStreamsCheck = new QCheckBox(tr("Store alternate data streams"), m_metaGroup);
        m_ntSecurityCheck = new QCheckBox(tr("Store file security"), m_metaGroup);

        m_symLinksCheck->setChecked(m_cd->m_options.storeSymLinks);
        m_hardLinksCheck->setChecked(m_cd->m_options.storeHardLinks);
        m_altStreamsCheck->setChecked(m_cd->m_options.storeAltStreams);
        m_ntSecurityCheck->setChecked(m_cd->m_options.storeNtSecurity);

        m_symLinksCheck->setVisible(fmt.supportsSymLinks);
        m_hardLinksCheck->setVisible(fmt.supportsHardLinks);
        m_altStreamsCheck->setVisible(fmt.supportsAltStreams);
        m_ntSecurityCheck->setVisible(fmt.supportsNtSecurity);

        metaLayout->addWidget(m_symLinksCheck);
        metaLayout->addWidget(m_hardLinksCheck);
        metaLayout->addWidget(m_altStreamsCheck);
        metaLayout->addWidget(m_ntSecurityCheck);
        m_metaGroup->setVisible(fmt.supportsSymLinks || fmt.supportsHardLinks
                               || fmt.supportsAltStreams || fmt.supportsNtSecurity);
        layout->addWidget(m_metaGroup);

        m_typeInfoLabel = new QLabel(tr("Type: %1").arg(fmt.name), this);
        layout->addWidget(m_typeInfoLabel);

        // Time group
        auto *timeGroup = new QGroupBox(tr("Time"), this);
        auto *timeGrid = new QGridLayout(timeGroup);

        m_precSetCheck = new QCheckBox(tr("Set"), timeGroup);
        auto *precLabel = new QLabel(tr("Timestamp precision:"), timeGroup);
        m_precCombo = new QComboBox(timeGroup);
        m_precCombo->addItem(tr("100 ns : Windows"), 0);
        m_precCombo->addItem(tr("1 sec : Unix"), 1);
        m_precCombo->addItem(tr("2 sec : DOS"), 2);
        m_precCombo->addItem(tr("1 ns : Linux"), 3);

        int defaultPrec = 0;
        if (fmt.name.compare(QStringLiteral("zip"), Qt::CaseInsensitive) == 0)
            defaultPrec = 2;
        else if (fmt.name.compare(QStringLiteral("tar"), Qt::CaseInsensitive) == 0
                 || fmt.name.compare(QStringLiteral("gzip"), Qt::CaseInsensitive) == 0)
            defaultPrec = 1;

        const bool precIsSet = (fs.timePrec >= 0);
        m_precSetCheck->setChecked(precIsSet);
        const int selPrec = precIsSet ? fs.timePrec : defaultPrec;
        const int pIdx = m_precCombo->findData(selPrec);
        m_precCombo->setCurrentIndex(pIdx >= 0 ? pIdx : 0);
        m_precCombo->setEnabled(precIsSet);

        timeGrid->addWidget(m_precSetCheck, 0, 0);
        timeGrid->addWidget(precLabel, 0, 1);
        timeGrid->addWidget(m_precCombo, 0, 2);

        m_mtimeSetCheck = new QCheckBox(tr("Set"), timeGroup);
        m_mtimeCheck = new QCheckBox(tr("Store modification time"), timeGroup);
        m_mtimeSetCheck->setChecked(true);
        m_mtimeCheck->setChecked(fs.saveMTime);

        m_ctimeSetCheck = new QCheckBox(tr("Set"), timeGroup);
        m_ctimeCheck = new QCheckBox(tr("Store creation time"), timeGroup);
        m_ctimeSetCheck->setChecked(fs.saveCTime);
        m_ctimeCheck->setChecked(fs.saveCTime);
        m_ctimeCheck->setEnabled(m_ctimeSetCheck->isChecked());

        m_atimeSetCheck = new QCheckBox(tr("Set"), timeGroup);
        m_atimeCheck = new QCheckBox(tr("Store last access time"), timeGroup);
        m_atimeSetCheck->setChecked(fs.saveATime);
        m_atimeCheck->setChecked(fs.saveATime);
        m_atimeCheck->setEnabled(m_atimeSetCheck->isChecked());

        m_ztimeSetCheck = new QCheckBox(tr("Set"), timeGroup);
        m_ztimeCheck = new QCheckBox(tr("Set archive time to latest file time"), timeGroup);
        m_ztimeSetCheck->setChecked(fs.setArcMTime);
        m_ztimeCheck->setChecked(fs.setArcMTime);
        m_ztimeCheck->setEnabled(m_ztimeSetCheck->isChecked());

        m_preserveAtimeCheck = new QCheckBox(tr("Do not change source files last access time"), timeGroup);
        m_preserveAtimeCheck->setChecked(m_cd->m_options.preserveATime);

        timeGrid->addWidget(m_mtimeSetCheck, 1, 0);
        timeGrid->addWidget(m_mtimeCheck, 1, 1, 1, 2);
        timeGrid->addWidget(m_ctimeSetCheck, 2, 0);
        timeGrid->addWidget(m_ctimeCheck, 2, 1, 1, 2);
        timeGrid->addWidget(m_atimeSetCheck, 3, 0);
        timeGrid->addWidget(m_atimeCheck, 3, 1, 1, 2);
        timeGrid->addWidget(m_ztimeSetCheck, 4, 0);
        timeGrid->addWidget(m_ztimeCheck, 4, 1, 1, 2);
        timeGrid->addWidget(m_preserveAtimeCheck, 5, 0, 1, 3);

        layout->addWidget(timeGroup);

        auto *buttons = new QDialogButtonBox(
            QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Help,
            this);
        AppTheme::markPrimaryButton(buttons->button(QDialogButtonBox::Ok));
        connect(buttons, &QDialogButtonBox::accepted, this, &CompressOptionsDialog::onAccepted);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(buttons->button(QDialogButtonBox::Help), &QPushButton::clicked, this, [this]() {
            showHelpTopic(this, QStringLiteral("fm/plugins/7-zip/add.htm#options"));
        });
        layout->addWidget(buttons);

        connect(m_precSetCheck, &QCheckBox::toggled, m_precCombo, &QComboBox::setEnabled);
        connect(m_mtimeSetCheck, &QCheckBox::toggled, m_mtimeCheck, &QCheckBox::setEnabled);
        connect(m_ctimeSetCheck, &QCheckBox::toggled, m_ctimeCheck, &QCheckBox::setEnabled);
        connect(m_atimeSetCheck, &QCheckBox::toggled, m_atimeCheck, &QCheckBox::setEnabled);
        connect(m_ztimeSetCheck, &QCheckBox::toggled, m_ztimeCheck, &QCheckBox::setEnabled);
    }

private:
    void onAccepted()
    {
        m_cd->m_options.storeSymLinks = m_symLinksCheck->isChecked();
        m_cd->m_options.storeHardLinks = m_hardLinksCheck->isChecked();
        m_cd->m_options.storeAltStreams = m_altStreamsCheck->isChecked();
        m_cd->m_options.storeNtSecurity = m_ntSecurityCheck->isChecked();
        m_cd->m_options.preserveATime = m_preserveAtimeCheck->isChecked();

        const Core::ArchiveFormatInfo fmt = m_cd->currentFormatInfo();
        Core::CompressFormatSettings &fs = m_cd->ensureFormatSettings(fmt.name);
        fs.timePrec = m_precSetCheck->isChecked() ? m_precCombo->currentData().toInt() : -1;
        fs.saveMTime = m_mtimeSetCheck->isChecked() ? m_mtimeCheck->isChecked() : true;
        fs.saveCTime = m_ctimeSetCheck->isChecked() && m_ctimeCheck->isChecked();
        fs.saveATime = m_atimeSetCheck->isChecked() && m_atimeCheck->isChecked();
        fs.setArcMTime = m_ztimeSetCheck->isChecked() && m_ztimeCheck->isChecked();

        m_cd->m_options.timePrecision = fs.timePrec;
        m_cd->m_options.saveMTime = fs.saveMTime;
        m_cd->m_options.saveCTime = fs.saveCTime;
        m_cd->m_options.saveATime = fs.saveATime;
        m_cd->m_options.setArchiveMTime = fs.setArcMTime;
        accept();
    }

    CompressDialog *m_cd = nullptr;
    QGroupBox *m_metaGroup = nullptr;
    QCheckBox *m_symLinksCheck = nullptr;
    QCheckBox *m_hardLinksCheck = nullptr;
    QCheckBox *m_altStreamsCheck = nullptr;
    QCheckBox *m_ntSecurityCheck = nullptr;
    QLabel *m_typeInfoLabel = nullptr;
    QCheckBox *m_precSetCheck = nullptr;
    QComboBox *m_precCombo = nullptr;
    QCheckBox *m_mtimeSetCheck = nullptr;
    QCheckBox *m_mtimeCheck = nullptr;
    QCheckBox *m_ctimeSetCheck = nullptr;
    QCheckBox *m_ctimeCheck = nullptr;
    QCheckBox *m_atimeSetCheck = nullptr;
    QCheckBox *m_atimeCheck = nullptr;
    QCheckBox *m_ztimeSetCheck = nullptr;
    QCheckBox *m_ztimeCheck = nullptr;
    QCheckBox *m_preserveAtimeCheck = nullptr;
};

CompressDialog::CompressDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Add to Archive"));
    setModal(true);
    setMinimumWidth(840);
    applySevenZipIcon(this);

    m_ramSize = Core::BenchmarkService::totalRamBytes();
    m_ramDefined = (m_ramSize > 0);
    if (!m_ramDefined)
        m_ramSize = (1ULL << 32);
    m_ramSizeReduced = qMax<quint64>(m_ramSize, (1ULL << 26));
    m_ramUsageAuto = (m_ramSizeReduced * 80) / 100;

    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(14, 14, 14, 14);
    mainLayout->setSpacing(10);

    // Archive path header (m_archiveCombo remains first QComboBox in dialog)
    m_dirPrefixLabel = new QLabel(this);
    m_dirPrefixLabel->setProperty("muted", true);
    m_dirPrefixLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    mainLayout->addWidget(m_dirPrefixLabel);

    auto *arcRow = new QHBoxLayout();
    arcRow->setSpacing(8);
    auto *arcLabel = new QLabel(tr("&Archive:"), this);
    m_archiveCombo = new QComboBox(this);
    m_archiveCombo->setEditable(true);
    m_archiveCombo->setInsertPolicy(QComboBox::NoInsert);
    arcLabel->setBuddy(m_archiveCombo);
    m_browseArchiveBtn = new QPushButton(QStringLiteral("..."), this);
    m_browseArchiveBtn->setFixedWidth(36);
    arcRow->addWidget(arcLabel);
    arcRow->addWidget(m_archiveCombo, 1);
    arcRow->addWidget(m_browseArchiveBtn);
    mainLayout->addLayout(arcRow);

    // Two main columns
    auto *colsLayout = new QHBoxLayout();
    colsLayout->setSpacing(14);

    // Left column: Compression card + Splitting & Parameters card
    auto *leftLayout = new QVBoxLayout();
    leftLayout->setSpacing(10);

    auto *compGroup = new QGroupBox(tr("Compression"), this);
    auto *leftGrid = new QGridLayout(compGroup);
    leftGrid->setContentsMargins(10, 8, 10, 10);
    leftGrid->setHorizontalSpacing(10);
    leftGrid->setVerticalSpacing(6);
    leftGrid->setColumnStretch(0, 0);
    leftGrid->setColumnStretch(1, 1);

    auto addRow = [&](int row, const QString &labelText, QWidget *widget, QWidget *extra = nullptr) {
        auto *lbl = new QLabel(labelText, compGroup);
        lbl->setBuddy(widget);
        leftGrid->addWidget(lbl, row, 0);
        if (extra)
        {
            auto *h = new QHBoxLayout();
            h->setContentsMargins(0, 0, 0, 0);
            h->setSpacing(8);
            h->addWidget(widget, 1);
            h->addWidget(extra);
            leftGrid->addLayout(h, row, 1);
        }
        else
        {
            leftGrid->addWidget(widget, row, 1);
        }
    };

    m_formatCombo = new QComboBox(compGroup);
    m_levelCombo = new QComboBox(compGroup);
    m_methodCombo = new QComboBox(compGroup);
    m_dictCombo = new QComboBox(compGroup);
    m_orderCombo = new QComboBox(compGroup);
    m_solidCombo = new QComboBox(compGroup);
    m_threadsCombo = new QComboBox(compGroup);
    m_hwThreadsLabel = new QLabel(compGroup);
    m_hwThreadsLabel->setProperty("muted", true);
    m_memUseCombo = new QComboBox(compGroup);

    addRow(0, tr("Archive &format:"), m_formatCombo);
    addRow(1, tr("Compression &level:"), m_levelCombo);
    addRow(2, tr("Compression &method:"), m_methodCombo);
    addRow(3, tr("&Dictionary size:"), m_dictCombo);
    addRow(4, tr("&Word size:"), m_orderCombo);
    addRow(5, tr("&Solid Block size:"), m_solidCombo);
    addRow(6, tr("Number of CPU &threads:"), m_threadsCombo, m_hwThreadsLabel);

    auto *compMemTitle = new QLabel(tr("Memory usage for Compressing:"), compGroup);
    m_compMemLabel = new QLabel(compGroup);
    m_compMemLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_compMemLabel->setProperty("muted", true);
    leftGrid->addWidget(compMemTitle, 7, 0);
    leftGrid->addWidget(m_memUseCombo, 7, 1);
    leftGrid->addWidget(m_compMemLabel, 8, 0, 1, 2);

    auto *decompMemTitle = new QLabel(tr("Memory usage for Decompressing:"), compGroup);
    m_decompMemLabel = new QLabel(compGroup);
    m_decompMemLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_decompMemLabel->setProperty("muted", true);
    leftGrid->addWidget(decompMemTitle, 9, 0);
    leftGrid->addWidget(m_decompMemLabel, 9, 1);

    leftLayout->addWidget(compGroup);

    auto *splitGroup = new QGroupBox(tr("Splitting && Parameters"), this);
    auto *splitLayout = new QVBoxLayout(splitGroup);
    splitLayout->setContentsMargins(10, 8, 10, 10);
    splitLayout->setSpacing(6);

    auto *volLabel = new QLabel(tr("Split to &volumes, bytes:"), splitGroup);
    m_volumeCombo = new QComboBox(splitGroup);
    m_volumeCombo->setEditable(true);
    m_volumeCombo->setInsertPolicy(QComboBox::NoInsert);
    volLabel->setBuddy(m_volumeCombo);
    m_volumeCombo->addItem(QString());
    m_volumeCombo->addItems(Core::FileSystemService::presetVolumeSizeStrings());
    m_volumeCombo->setCurrentIndex(0);
    splitLayout->addWidget(volLabel);
    splitLayout->addWidget(m_volumeCombo);

    auto *paramsLabel = new QLabel(tr("Parameters:"), splitGroup);
    m_paramsEdit = new QLineEdit(splitGroup);
    paramsLabel->setBuddy(m_paramsEdit);
    splitLayout->addWidget(paramsLabel);
    splitLayout->addWidget(m_paramsEdit);

    auto *optBtnRow = new QHBoxLayout();
    m_optionsBtn = new QPushButton(tr("Options..."), splitGroup);
    m_optionsSummaryLabel = new QLabel(splitGroup);
    m_optionsSummaryLabel->setProperty("muted", true);
    m_optionsSummaryLabel->setWordWrap(true);
    optBtnRow->addWidget(m_optionsBtn);
    optBtnRow->addWidget(m_optionsSummaryLabel, 1);
    splitLayout->addLayout(optBtnRow);

    leftLayout->addWidget(splitGroup);
    leftLayout->addStretch(1);

    // Right column: Archive Modes, Options, Encryption cards
    auto *rightLayout = new QVBoxLayout();
    rightLayout->setSpacing(10);

    auto *modesGroup = new QGroupBox(tr("Archive Modes"), this);
    auto *modesGrid = new QGridLayout(modesGroup);
    modesGrid->setContentsMargins(10, 8, 10, 10);
    modesGrid->setHorizontalSpacing(10);
    modesGrid->setVerticalSpacing(6);

    auto *updLabel = new QLabel(tr("&Update mode:"), modesGroup);
    m_updateModeCombo = new QComboBox(modesGroup);
    m_updateModeCombo->addItem(tr("Add and replace files"), static_cast<int>(Core::UpdateMode::Add));
    m_updateModeCombo->addItem(tr("Update and add files"), static_cast<int>(Core::UpdateMode::Update));
    m_updateModeCombo->addItem(tr("Freshen existing files"), static_cast<int>(Core::UpdateMode::Fresh));
    m_updateModeCombo->addItem(tr("Synchronize files"), static_cast<int>(Core::UpdateMode::Sync));
    updLabel->setBuddy(m_updateModeCombo);

    auto *pathLabel = new QLabel(tr("Path mode:"), modesGroup);
    m_pathModeCombo = new QComboBox(modesGroup);
    m_pathModeCombo->addItem(tr("Relative pathnames"), static_cast<int>(Core::CompressPathMode::Relative));
    m_pathModeCombo->addItem(tr("Full pathnames"), static_cast<int>(Core::CompressPathMode::Full));
    m_pathModeCombo->addItem(tr("Absolute pathnames"), static_cast<int>(Core::CompressPathMode::Absolute));
    pathLabel->setBuddy(m_pathModeCombo);

    modesGrid->addWidget(updLabel, 0, 0);
    modesGrid->addWidget(m_updateModeCombo, 0, 1);
    modesGrid->addWidget(pathLabel, 1, 0);
    modesGrid->addWidget(m_pathModeCombo, 1, 1);
    modesGrid->setColumnStretch(1, 1);
    rightLayout->addWidget(modesGroup);

    auto *optsGroup = new QGroupBox(tr("Options"), this);
    auto *optsLayout = new QVBoxLayout(optsGroup);
    optsLayout->setContentsMargins(10, 8, 10, 10);
    m_sfxCheck = new QCheckBox(tr("Create SF&X archive"), optsGroup);
    m_sharedCheck = new QCheckBox(tr("Compress shared files"), optsGroup);
    m_deleteAfterCheck = new QCheckBox(tr("Delete files after compression"), optsGroup);
    optsLayout->addWidget(m_sfxCheck);
    optsLayout->addWidget(m_sharedCheck);
    optsLayout->addWidget(m_deleteAfterCheck);
    rightLayout->addWidget(optsGroup);

    m_encryptGroup = new QGroupBox(tr("Encryption"), this);
    auto *encLayout = new QVBoxLayout(m_encryptGroup);
    encLayout->setContentsMargins(10, 8, 10, 10);
    auto *pwd1Label = new QLabel(tr("Enter &password:"), m_encryptGroup);
    m_password1Edit = new QLineEdit(m_encryptGroup);
    m_password1Edit->setEchoMode(QLineEdit::Password);
    m_password1Edit->setPlaceholderText(tr("Leave empty for unencrypted"));
    pwd1Label->setBuddy(m_password1Edit);

    m_password2Label = new QLabel(tr("Reenter password:"), m_encryptGroup);
    m_password2Edit = new QLineEdit(m_encryptGroup);
    m_password2Edit->setEchoMode(QLineEdit::Password);
    m_password2Label->setBuddy(m_password2Edit);

    m_showPasswordCheck = new QCheckBox(tr("Show Password"), m_encryptGroup);

    auto *encMethodRow = new QHBoxLayout();
    m_encryptMethodLabel = new QLabel(tr("&Encryption method:"), m_encryptGroup);
    m_encryptMethodCombo = new QComboBox(m_encryptGroup);
    m_encryptMethodLabel->setBuddy(m_encryptMethodCombo);
    encMethodRow->addWidget(m_encryptMethodLabel);
    encMethodRow->addWidget(m_encryptMethodCombo, 1);

    m_encryptNamesCheck = new QCheckBox(tr("Encrypt file &names"), m_encryptGroup);

    encLayout->addWidget(pwd1Label);
    encLayout->addWidget(m_password1Edit);
    encLayout->addWidget(m_password2Label);
    encLayout->addWidget(m_password2Edit);
    encLayout->addWidget(m_showPasswordCheck);
    encLayout->addLayout(encMethodRow);
    encLayout->addWidget(m_encryptNamesCheck);
    rightLayout->addWidget(m_encryptGroup);
    rightLayout->addStretch(1);

    colsLayout->addLayout(leftLayout, 1);
    colsLayout->addLayout(rightLayout, 1);
    mainLayout->addLayout(colsLayout);

    auto *buttons = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Help,
        this);
    AppTheme::markPrimaryButton(buttons->button(QDialogButtonBox::Ok));
    connect(buttons, &QDialogButtonBox::accepted, this, &CompressDialog::onAccepted);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons->button(QDialogButtonBox::Help), &QPushButton::clicked, this, &CompressDialog::onHelp);
    mainLayout->addWidget(buttons);

    // Wire signals
    connect(m_browseArchiveBtn, &QPushButton::clicked, this, &CompressDialog::onBrowseArchive);
    connect(m_archiveCombo, QOverload<int>::of(&QComboBox::activated), this, &CompressDialog::onArchiveTextActivated);
    connect(m_archiveCombo, &QComboBox::editTextChanged, this, &CompressDialog::onArchiveEdited);
    connect(m_formatCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &CompressDialog::onFormatChanged);
    connect(m_levelCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &CompressDialog::onLevelChanged);
    connect(m_methodCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &CompressDialog::onMethodChanged);
    connect(m_dictCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &CompressDialog::onDictionaryChanged);
    connect(m_orderCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &CompressDialog::onOrderChanged);
    connect(m_solidCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &CompressDialog::onSolidChanged);
    connect(m_threadsCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &CompressDialog::onThreadsChanged);
    connect(m_memUseCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &CompressDialog::onMemUseChanged);
    connect(m_sfxCheck, &QCheckBox::toggled, this, &CompressDialog::onSfxToggled);
    connect(m_showPasswordCheck, &QCheckBox::toggled, this, &CompressDialog::onShowPasswordToggled);
    connect(m_optionsBtn, &QPushButton::clicked, this, &CompressDialog::onOptionsButtonClicked);

    m_settings = Core::SettingsService::instance().compressSettings();
    initFormatsAndCodecs();
    populateFormatCombo();
    setOptions(m_options);
}

void CompressDialog::initFormatsAndCodecs()
{
    Core::ArchiveService &svc = Core::ArchiveService::instance();
    if (!svc.isLoaded())
        svc.initialize();

    m_formats.clear();
    const QList<Core::ArchiveFormatInfo> loaded = svc.supportedFormats();
    for (const Core::ArchiveFormatInfo &f : loaded)
    {
        if (!f.updateEnabled || f.isHashHandler)
            continue;
        if (!m_singleFileMode && f.keepName)
            continue;
        m_formats.append(f);
    }
    if (m_formats.isEmpty())
        m_formats = fallbackFormats();

    m_externalMethods.clear();
    const QList<Core::CodecMethodInfo> codecs = svc.supportedCodecs();
    for (const Core::CodecMethodInfo &c : codecs)
    {
        if (!c.encoderAssigned || c.isFilter || c.numUnpackStreams != 1)
            continue;
        bool known = false;
        for (const char *n : kMethodNames)
        {
            if (c.name.compare(QLatin1String(n), Qt::CaseInsensitive) == 0)
            {
                known = true;
                break;
            }
        }
        if (!known && !c.name.isEmpty())
            m_externalMethods.append(c.name);
    }
}

void CompressDialog::setFormats(const QList<Core::ArchiveFormatInfo> &formats)
{
    m_formats = formats;
    if (m_formats.isEmpty())
        m_formats = fallbackFormats();
    populateFormatCombo();
    formatChanged(false);
}

void CompressDialog::setSingleFileMode(bool singleFile, const QString &originalFileName)
{
    m_singleFileMode = singleFile;
    m_keepName = !singleFile;
    m_originalFileName = originalFileName;
    initFormatsAndCodecs();
    populateFormatCombo();
    formatChanged(false);
}

void CompressDialog::populateFormatCombo()
{
    m_updatingUi = true;
    m_formatCombo->clear();

    QList<QPair<QString, int>> sorted;
    for (int i = 0; i < m_formats.size(); ++i)
        sorted.append({m_formats.at(i).name, i});
    std::sort(sorted.begin(), sorted.end(), [](const auto &a, const auto &b) {
        return a.first.compare(b.first, Qt::CaseInsensitive) < 0;
    });

    const QString targetFormat = !m_options.formatName.isEmpty()
                                     ? m_options.formatName
                                     : m_settings.formatName;

    int chosenRow = 0;
    for (int row = 0; row < sorted.size(); ++row)
    {
        m_formatCombo->addItem(sorted.at(row).first, sorted.at(row).second);
        if (sorted.at(row).first.compare(targetFormat, Qt::CaseInsensitive) == 0)
            chosenRow = row;
    }
    if (m_formatCombo->count() > 0)
        m_formatCombo->setCurrentIndex(chosenRow);
    m_prevFormatIdx = currentFormatIndex();
    m_updatingUi = false;
}

void CompressDialog::setOptions(const Core::CompressOptions &options)
{
    m_options = options;
    m_settings = Core::SettingsService::instance().compressSettings();

    m_updatingUi = true;

    m_password1Edit->setText(m_options.password);
    m_password2Edit->setText(m_options.password);
    m_showPasswordCheck->setChecked(m_settings.showPassword);
    m_encryptNamesCheck->setChecked(m_options.encryptHeaders || m_settings.encryptHeaders);

    if (!m_options.formatName.isEmpty())
    {
        for (int i = 0; i < m_formatCombo->count(); ++i)
        {
            if (m_formatCombo->itemText(i).compare(m_options.formatName, Qt::CaseInsensitive) == 0)
            {
                m_formatCombo->setCurrentIndex(i);
                break;
            }
        }
    }
    m_prevFormatIdx = currentFormatIndex();

    m_sfxCheck->setChecked(m_options.sfxMode);
    m_sharedCheck->setChecked(m_options.openShareForWrite);
    m_deleteAfterCheck->setChecked(m_options.deleteAfterCompression);

    const int updIdx = m_updateModeCombo->findData(static_cast<int>(m_options.updateMode));
    if (updIdx >= 0)
        m_updateModeCombo->setCurrentIndex(updIdx);
    const int pathIdx = m_pathModeCombo->findData(static_cast<int>(m_options.pathMode));
    if (pathIdx >= 0)
        m_pathModeCombo->setCurrentIndex(pathIdx);

    if (!m_options.storeSymLinks && m_settings.symLinks)
        m_options.storeSymLinks = true;
    if (!m_options.storeHardLinks && m_settings.hardLinks)
        m_options.storeHardLinks = true;
    if (!m_options.storeAltStreams && m_settings.altStreams)
        m_options.storeAltStreams = true;
    if (!m_options.storeNtSecurity && m_settings.ntSecurity)
        m_options.storeNtSecurity = true;
    if (!m_options.preserveATime && m_settings.preserveATime)
        m_options.preserveATime = true;

    QString arcName;
    const QString initialArc = m_options.archivePath.isEmpty()
                                   ? (QDir::currentPath() + QStringLiteral("/Archive"))
                                   : m_options.archivePath;
    setArcPathFields(initialArc, arcName, true);
    m_startDirPrefix = m_dirPrefix;

    const QStringList history = Core::SettingsService::instance().compressArchiveHistory();
    populateComboHistory(m_archiveCombo, arcName, history, 20);

    m_updatingUi = false;

    onShowPasswordToggled(m_showPasswordCheck->isChecked());
    setArchiveName(arcName);
    formatChanged(false);
}

int CompressDialog::currentFormatIndex() const
{
    if (m_formatCombo->count() == 0)
        return 0;
    return qBound(0, m_formatCombo->currentData().toInt(), m_formats.size() - 1);
}

Core::ArchiveFormatInfo CompressDialog::currentFormatInfo() const
{
    if (m_formats.isEmpty())
        return {};
    return m_formats.at(currentFormatIndex());
}

int CompressDialog::currentStaticFormatIndex() const
{
    const QString name = currentFormatInfo().name;
    for (int i = 0; i < static_cast<int>(sizeof(kStaticFormats) / sizeof(kStaticFormats[0])); ++i)
    {
        if (name.compare(QLatin1String(kStaticFormats[i].name), Qt::CaseInsensitive) == 0)
            return i;
    }
    return 0;
}

Core::CompressFormatSettings &CompressDialog::ensureFormatSettings(const QString &formatName)
{
    const QString key = formatName.toLower();
    if (!m_settings.formats.contains(key))
    {
        Core::CompressFormatSettings fs;
        fs.formatName = formatName;
        m_settings.formats.insert(key, fs);
    }
    return m_settings.formats[key];
}

const Core::CompressFormatSettings *CompressDialog::findFormatSettings(const QString &formatName) const
{
    for (auto it = m_settings.formats.constBegin(); it != m_settings.formats.constEnd(); ++it)
    {
        if (it.key().compare(formatName, Qt::CaseInsensitive) == 0
            || it.value().formatName.compare(formatName, Qt::CaseInsensitive) == 0)
        {
            return &it.value();
        }
    }
    return nullptr;
}

bool CompressDialog::setArcPathFields(const QString &path, QString &outName, bool always)
{
    const QFileInfo fi(path);
    if (fi.isAbsolute() || path.contains(QLatin1Char('/')))
    {
        const int slash = path.lastIndexOf(QLatin1Char('/'));
        if (slash >= 0)
        {
            m_dirPrefix = path.left(slash + 1);
            outName = path.mid(slash + 1);
        }
        else if (always)
        {
            m_dirPrefix.clear();
            outName = path;
        }
    }
    else
    {
        if (!always)
            return false;
        m_dirPrefix = QDir::currentPath() + QLatin1Char('/');
        outName = path;
    }
    m_dirPrefixLabel->setText(m_dirPrefix);
    m_archiveCombo->setEditText(outName);
    return true;
}

QString CompressDialog::finalArchivePath() const
{
    const QString name = m_archiveCombo->currentText().trimmed();
    if (name.isEmpty())
        return QString();
    if (QFileInfo(name).isAbsolute())
        return QDir::cleanPath(name);
    const QString prefix = !m_dirPrefix.isEmpty() ? m_dirPrefix : m_startDirPrefix;
    if (prefix.isEmpty())
        return QDir::cleanPath(QDir::currentPath() + QLatin1Char('/') + name);
    return QDir::cleanPath(prefix + name);
}

void CompressDialog::setArchiveName(const QString &name)
{
    const Core::ArchiveFormatInfo ai = currentFormatInfo();
    m_prevFormatIdx = currentFormatIndex();

    QString fileName = ai.keepName && !m_originalFileName.isEmpty() ? m_originalFileName : name;
    if (!ai.keepName && !m_keepName)
    {
        const int dot = extDotPos(fileName);
        if (dot >= 0)
            fileName.truncate(dot);
    }
    else if (!ai.keepName && m_keepName)
    {
        // Only strip known extension in setArchiveNameForFormat; if already has dot from user keep it
    }

    if (m_sfxCheck->isEnabled() && m_sfxCheck->isChecked())
    {
        const int dot = extDotPos(fileName);
        if (dot >= 0 && fileName.mid(dot).compare(QStringLiteral(".exe"), Qt::CaseInsensitive) == 0)
            fileName.truncate(dot);
        fileName += QStringLiteral(".exe");
    }
    else if (!ai.primaryExtension.isEmpty())
    {
        const int dot = extDotPos(fileName);
        const QString curExt = (dot >= 0) ? fileName.mid(dot + 1) : QString();
        bool matchesExt = false;
        for (const QString &e : ai.extensions)
        {
            if (curExt.compare(e, Qt::CaseInsensitive) == 0)
            {
                matchesExt = true;
                break;
            }
        }
        if (!matchesExt)
        {
            if (!fileName.endsWith(QLatin1Char('.')))
                fileName += QLatin1Char('.');
            fileName += ai.primaryExtension;
        }
    }

    m_updatingUi = true;
    m_archiveCombo->setEditText(fileName);
    m_updatingUi = false;
}

void CompressDialog::setArchiveNameForFormat(bool prevWasSfx)
{
    QString fileName = m_archiveCombo->currentText();
    if (m_prevFormatIdx >= 0 && m_prevFormatIdx < m_formats.size())
    {
        const Core::ArchiveFormatInfo &prevInfo = m_formats.at(m_prevFormatIdx);
        if (prevInfo.keepName || m_keepName)
        {
            const QString prevExt = prevWasSfx
                                        ? QStringLiteral(".exe")
                                        : (QLatin1Char('.') + prevInfo.primaryExtension);
            if (!prevInfo.primaryExtension.isEmpty()
                && fileName.endsWith(prevExt, Qt::CaseInsensitive))
            {
                fileName.chop(prevExt.size());
            }
        }
    }
    setArchiveName(fileName);
}

void CompressDialog::syncFormatFromPath(const QString &path)
{
    const int dot = extDotPos(path);
    if (dot < 0)
        return;
    const QString ext = path.mid(dot + 1);
    const Core::ArchiveFormatInfo cur = currentFormatInfo();
    for (const QString &e : cur.extensions)
    {
        if (ext.compare(e, Qt::CaseInsensitive) == 0)
            return;
    }

    for (int i = 0; i < m_formatCombo->count(); ++i)
    {
        const Core::ArchiveFormatInfo &f = m_formats.at(m_formatCombo->itemData(i).toInt());
        for (const QString &e : f.extensions)
        {
            if (ext.compare(e, Qt::CaseInsensitive) == 0)
            {
                saveFormatOptionsInMemory();
                m_updatingUi = true;
                m_formatCombo->setCurrentIndex(i);
                m_updatingUi = false;
                formatChanged(true);
                return;
            }
        }
    }
}

void CompressDialog::formatChanged(bool isUserChange)
{
    m_updatingUi = true;
    populateLevels();
    populateMethods(-1);
    populateSolidSizes();
    if (const Core::CompressFormatSettings *fs = findFormatSettings(currentFormatInfo().name))
        m_paramsEdit->setText(fs->options);
    else
        m_paramsEdit->clear();
    populateMemUse();
    populateThreads();
    m_updatingUi = false;

    const StaticFormatDef &sf = kStaticFormats[currentStaticFormatIndex()];
    updateSfxControls();

    const bool encrypt = (sf.flags & FF_Encrypt) != 0;
    m_encryptGroup->setEnabled(encrypt);
    m_encryptNamesCheck->setVisible((sf.flags & FF_EncryptFileNames) != 0);
    m_encryptNamesCheck->setEnabled((sf.flags & FF_EncryptFileNames) != 0);

    if (!isUserChange && !m_options.customParameters.isEmpty())
        m_paramsEdit->setText(m_options.customParameters);

    populateEncryptionMethods();
    updateOptionsSummary();
    updateMemoryUsageDisplay();
}

void CompressDialog::populateLevels()
{
    m_levelCombo->clear();
    const StaticFormatDef &sf = kStaticFormats[currentStaticFormatIndex()];
    const Core::ArchiveFormatInfo ai = currentFormatInfo();

    int level = (m_options.level >= 0 && m_options.level <= 9) ? m_options.level : 5;
    if (const Core::CompressFormatSettings *fs = findFormatSettings(ai.name))
    {
        if (fs->level >= 0 && fs->level <= 9)
            level = fs->level;
    }

    for (int i = 0; i <= 9; ++i)
    {
        if ((sf.levelsMask >> i) & 1u)
            m_levelCombo->addItem(levelDisplayName(i), i);
    }

    int sel = 0;
    for (int i = m_levelCombo->count() - 1; i >= 0; --i)
    {
        if (m_levelCombo->itemData(i).toInt() <= level)
        {
            sel = i;
            break;
        }
    }
    if (m_levelCombo->count() > 0)
        m_levelCombo->setCurrentIndex(sel);
    m_levelCombo->setEnabled(m_levelCombo->count() > 1);
}

int CompressDialog::currentLevel() const
{
    if (m_levelCombo->count() == 0)
        return 5;
    return m_levelCombo->currentData().toInt();
}

void CompressDialog::populateMethods(int keepMethodId)
{
    m_methodCombo->clear();
    m_autoMethodId = -1;

    const StaticFormatDef &sf = kStaticFormats[currentStaticFormatIndex()];
    const Core::ArchiveFormatInfo ai = currentFormatInfo();
    const bool isTar = (ai.name.compare(QStringLiteral("tar"), Qt::CaseInsensitive) == 0);
    if (currentLevel() == 0 && !isTar)
    {
        m_methodCombo->setEnabled(false);
        methodChanged();
        return;
    }

    QString defaultMethod = m_options.method;
    if (defaultMethod.isEmpty())
    {
        if (const Core::CompressFormatSettings *fs = findFormatSettings(ai.name))
            defaultMethod = fs->method;
    }

    const bool isSfx = m_sfxCheck->isEnabled() && m_sfxCheck->isChecked();
    const bool is7z = (ai.name.compare(QStringLiteral("7z"), Qt::CaseInsensitive) == 0);
    bool keepMatched = false;

    const int totalCount = sf.numMethods + (is7z ? m_externalMethods.size() : 0);
    for (int idx = 0; idx < totalCount; ++idx)
    {
        int methodId = -1;
        QString name;
        if (idx < sf.numMethods)
        {
            methodId = sf.methods[idx];
            name = QLatin1String(kMethodNames[methodId]);
        }
        else
        {
            const int extIdx = idx - sf.numMethods;
            methodId = MethodExternalBase + extIdx;
            name = m_externalMethods.at(extIdx);
        }

        if (isSfx && !isMethodSupportedBySfx(methodId))
            continue;

        QString label = name;
        int itemData = methodId;
        if (m_methodCombo->count() == 0)
        {
            m_autoMethodId = methodId;
            itemData = -1;
            label.prepend(QStringLiteral("*  "));
        }
        m_methodCombo->addItem(label, itemData);
        const int addedRow = m_methodCombo->count() - 1;

        if (keepMethodId >= 0 && keepMethodId == methodId)
        {
            m_methodCombo->setCurrentIndex(addedRow);
            keepMatched = true;
        }
        else if (!keepMatched && !defaultMethod.isEmpty()
                 && defaultMethod.compare(name, Qt::CaseInsensitive) == 0)
        {
            m_methodCombo->setCurrentIndex(addedRow);
        }
    }

    m_methodCombo->setEnabled(m_methodCombo->count() > 1);
    methodChanged();
}

int CompressDialog::currentMethodIdRaw() const
{
    if (m_methodCombo->count() == 0)
        return -1;
    return m_methodCombo->currentData().toInt();
}

int CompressDialog::currentMethodId() const
{
    const int raw = currentMethodIdRaw();
    return (raw < 0) ? m_autoMethodId : raw;
}

QString CompressDialog::currentMethodSpec(QString *estimatedNameOut) const
{
    if (estimatedNameOut)
        estimatedNameOut->clear();
    if (m_methodCombo->count() == 0)
        return QString();

    const int raw = currentMethodIdRaw();
    const int id = (raw < 0) ? m_autoMethodId : raw;
    QString est;
    if (id >= 0 && id < MethodExternalBase)
        est = QLatin1String(kMethodNames[id]);
    else if (id >= MethodExternalBase && (id - MethodExternalBase) < m_externalMethods.size())
        est = m_externalMethods.at(id - MethodExternalBase);

    if (estimatedNameOut)
        *estimatedNameOut = est;
    return (raw >= 0) ? est : QString();
}

bool CompressDialog::isCurrentMethodEqualTo(const QString &methodName) const
{
    QString est;
    const QString explicitSpec = currentMethodSpec(&est);
    if (methodName.isEmpty())
        return explicitSpec.isEmpty();
    return methodName.compare(est, Qt::CaseInsensitive) == 0;
}

void CompressDialog::methodChanged()
{
    populateDictionaries();
    populateOrders();
}

void CompressDialog::populateDictionaries()
{
    m_dictCombo->clear();
    m_autoDict = static_cast<quint64>(-1);

    const Core::ArchiveFormatInfo ai = currentFormatInfo();
    quint64 defaultDict = static_cast<quint64>(-1);
    if (const Core::CompressFormatSettings *fs = findFormatSettings(ai.name))
    {
        if (isCurrentMethodEqualTo(fs->method) && fs->dictionarySize > 0)
            defaultDict = fs->dictionarySize;
    }
    if (m_options.dictionarySize > 0)
        defaultDict = m_options.dictionarySize;

    const int methodId = currentMethodId();
    const int level = currentLevel();
    if (methodId < 0)
    {
        m_dictCombo->setEnabled(false);
        return;
    }

    auto addDictItem = [this](quint64 realSize, quint64 showSize, bool isAuto) {
        QString label = formatBytesLabel(showSize);
        if (isAuto)
            label.prepend(QStringLiteral("*  "));
        m_dictCombo->addItem(label, isAuto ? QVariant::fromValue<qulonglong>(static_cast<qulonglong>(-1))
                                           : QVariant::fromValue<qulonglong>(realSize));
        return m_dictCombo->count() - 1;
    };

    switch (methodId)
    {
        case MethodLZMA:
        case MethodLZMA2:
        {
            if (level <= 4)
                m_autoDict = 1ULL << (level * 2 + 16);
            else if (level <= 8)
                m_autoDict = 1ULL << (level + 20);
            else
                m_autoDict = 1ULL << 28;

            const quint64 kMaxDict = (15ULL << 28); // 3840 MB
            const quint64 kMaxDictUp = (1ULL << 32);
            int curSel = addDictItem(0, m_autoDict, true);

            for (unsigned i = (16 - 1) * 2; i <= (32 - 1) * 2; ++i)
            {
                if (i < (20 - 1) * 2 && i != (16 - 1) * 2 && i != (18 - 1) * 2)
                    continue;
                if (i == (20 - 1) * 2 + 1)
                    continue;
                const quint64 dictUp = (2ULL + (i & 1u)) << (i / 2);
                const quint64 dict = (dictUp >= kMaxDict) ? kMaxDict : dictUp;
                const int idx = addDictItem(dict, dict, false);
                if (defaultDict != static_cast<quint64>(-1) && (dict <= defaultDict || curSel <= 0))
                    curSel = idx;
                if (dictUp >= kMaxDictUp)
                    break;
            }
            m_dictCombo->setCurrentIndex(curSel);
            break;
        }
        case MethodPPMd:
        {
            m_autoDict = 1ULL << (level + 19);
            const quint64 kPpmd4G = (1ULL << 32) - (1ULL << 10);
            const quint64 kPpmdMaxUp = (1ULL << 31);
            int curSel = addDictItem(0, m_autoDict, true);
            for (unsigned i = (20 - 1) * 2; i <= (32 - 1) * 2; ++i)
            {
                if (i == (20 - 1) * 2 + 1)
                    continue;
                const quint64 dictUp = (2ULL + (i & 1u)) << (i / 2);
                const quint64 dict = (dictUp >= kPpmd4G) ? kPpmd4G : dictUp;
                const int idx = addDictItem(dict, dictUp, false);
                if (defaultDict != static_cast<quint64>(-1) && (dict <= defaultDict || curSel <= 0))
                    curSel = idx;
                if (dictUp >= kPpmdMaxUp)
                    break;
            }
            m_dictCombo->setCurrentIndex(curSel);
            break;
        }
        case MethodPPMdZip:
        {
            m_autoDict = 1ULL << (level + 19);
            int curSel = addDictItem(0, m_autoDict, true);
            for (unsigned i = 20; i <= 28; ++i)
            {
                const quint64 dict = 1ULL << i;
                const int idx = addDictItem(dict, dict, false);
                if (defaultDict != static_cast<quint64>(-1) && (dict <= defaultDict || curSel <= 0))
                    curSel = idx;
            }
            m_dictCombo->setCurrentIndex(curSel);
            break;
        }
        case MethodDeflate:
        case MethodDeflate64:
        {
            m_autoDict = (methodId == MethodDeflate) ? (1ULL << 15) : (1ULL << 16);
            addDictItem(0, m_autoDict, true);
            m_dictCombo->setCurrentIndex(0);
            break;
        }
        case MethodBZip2:
        {
            if (level >= 5) m_autoDict = 900ULL << 10;
            else if (level >= 3) m_autoDict = 500ULL << 10;
            else m_autoDict = 100ULL << 10;
            int curSel = addDictItem(0, m_autoDict, true);
            for (unsigned i = 1; i <= 9; ++i)
            {
                const quint64 dict = (static_cast<quint64>(i) * 100ULL) << 10;
                const int idx = addDictItem(dict, dict, false);
                if (defaultDict != static_cast<quint64>(-1) && (dict <= defaultDict || curSel <= 0))
                    curSel = idx;
            }
            m_dictCombo->setCurrentIndex(curSel);
            break;
        }
        case MethodCopy:
        {
            m_autoDict = 0;
            addDictItem(0, 0, false);
            m_dictCombo->setCurrentIndex(0);
            break;
        }
        default:
            break;
    }

    m_dictCombo->setEnabled(m_dictCombo->count() > 1);
}

quint64 CompressDialog::currentDictSpec() const
{
    if (m_dictCombo->count() <= 1)
        return static_cast<quint64>(-1);
    return m_dictCombo->currentData().toULongLong();
}

quint64 CompressDialog::currentDictEffective() const
{
    const quint64 spec = currentDictSpec();
    return (spec == static_cast<quint64>(-1)) ? m_autoDict : spec;
}

void CompressDialog::populateOrders()
{
    m_orderCombo->clear();
    m_autoOrder = 1;

    const Core::ArchiveFormatInfo ai = currentFormatInfo();
    quint32 defaultOrder = static_cast<quint32>(-1);
    if (const Core::CompressFormatSettings *fs = findFormatSettings(ai.name))
    {
        if (isCurrentMethodEqualTo(fs->method) && fs->wordSize > 0)
            defaultOrder = fs->wordSize;
    }
    if (m_options.wordSize > 0)
        defaultOrder = m_options.wordSize;

    const int methodId = currentMethodId();
    const int level = currentLevel();

    auto addAuto = [this]() {
        m_orderCombo->addItem(QStringLiteral("*  %1").arg(m_autoOrder),
                              static_cast<quint32>(-1));
        return m_orderCombo->count() - 1;
    };

    switch (methodId)
    {
        case MethodLZMA:
        case MethodLZMA2:
        {
            m_autoOrder = (level < 7) ? 32 : 64;
            int curSel = addAuto();
            for (unsigned i = 4; i < 16; ++i)
            {
                quint32 ord = (2u + (i & 1u)) << (i / 2);
                if (ord > 256)
                    ord = 273;
                m_orderCombo->addItem(QString::number(ord), ord);
                const int idx = m_orderCombo->count() - 1;
                if (defaultOrder != static_cast<quint32>(-1) && (ord <= defaultOrder || curSel <= 0))
                    curSel = idx;
            }
            m_orderCombo->setCurrentIndex(curSel);
            break;
        }
        case MethodDeflate:
        case MethodDeflate64:
        {
            if (level >= 9) m_autoOrder = 128;
            else if (level >= 7) m_autoOrder = 64;
            else m_autoOrder = 32;
            int curSel = addAuto();
            for (unsigned i = 4; i < 16; ++i)
            {
                quint32 ord = (2u + (i & 1u)) << (i / 2);
                if (ord > 256)
                    ord = (methodId == MethodDeflate64) ? 257 : 258;
                m_orderCombo->addItem(QString::number(ord), ord);
                const int idx = m_orderCombo->count() - 1;
                if (defaultOrder != static_cast<quint32>(-1) && (ord <= defaultOrder || curSel <= 0))
                    curSel = idx;
            }
            m_orderCombo->setCurrentIndex(curSel);
            break;
        }
        case MethodPPMd:
        {
            if (level >= 9) m_autoOrder = 32;
            else if (level >= 7) m_autoOrder = 16;
            else if (level >= 5) m_autoOrder = 6;
            else m_autoOrder = 4;
            int curSel = addAuto();
            for (unsigned i = 0;; ++i)
            {
                const quint32 ord = (i < 2) ? (i + 2) : ((4u + ((i - 2u) & 3u)) << ((i - 2u) / 4u));
                m_orderCombo->addItem(QString::number(ord), ord);
                const int idx = m_orderCombo->count() - 1;
                if (defaultOrder != static_cast<quint32>(-1) && (ord <= defaultOrder || curSel <= 0))
                    curSel = idx;
                if (ord >= 32)
                    break;
            }
            m_orderCombo->setCurrentIndex(curSel);
            break;
        }
        case MethodPPMdZip:
        {
            m_autoOrder = static_cast<quint32>(level + 3);
            int curSel = addAuto();
            for (quint32 i = 2; i <= 16; ++i)
            {
                m_orderCombo->addItem(QString::number(i), i);
                const int idx = m_orderCombo->count() - 1;
                if (defaultOrder != static_cast<quint32>(-1) && (i <= defaultOrder || curSel <= 0))
                    curSel = idx;
            }
            m_orderCombo->setCurrentIndex(curSel);
            break;
        }
        default:
            break;
    }

    m_orderCombo->setEnabled(m_orderCombo->count() > 1);
}

quint32 CompressDialog::currentOrderSpec() const
{
    if (m_orderCombo->count() <= 1)
        return static_cast<quint32>(-1);
    return m_orderCombo->currentData().toUInt();
}

bool CompressDialog::currentOrderMode() const
{
    const int id = currentMethodId();
    return (id == MethodPPMd || id == MethodPPMdZip);
}

void CompressDialog::populateSolidSizes()
{
    m_solidCombo->clear();
    m_autoSolid = (1ULL << 20);

    const StaticFormatDef &sf = kStaticFormats[currentStaticFormatIndex()];
    if ((sf.flags & FF_Solid) == 0 || currentLevel() == 0)
    {
        m_solidCombo->setEnabled(false);
        return;
    }

    quint64 dict = currentDictEffective();
    if (dict == static_cast<quint64>(-1))
        dict = (1ULL << 25);

    const Core::ArchiveFormatInfo ai = currentFormatInfo();
    const bool is7z = (ai.name.compare(QStringLiteral("7z"), Qt::CaseInsensitive) == 0);

    quint32 defaultBlockLog = static_cast<quint32>(-1);
    if (const Core::CompressFormatSettings *fs = findFormatSettings(ai.name))
    {
        if (isCurrentMethodEqualTo(fs->method) && fs->solidSpecified)
        {
            if (fs->solidBlockSize == 0)
                defaultBlockLog = 0;
            else if (fs->solidBlockSize == static_cast<quint64>(-1))
                defaultBlockLog = 64;
            else
            {
                for (unsigned b = 20; b <= 36; ++b)
                {
                    if ((1ULL << b) >= fs->solidBlockSize)
                    {
                        defaultBlockLog = b;
                        break;
                    }
                }
            }
        }
    }

    const quint64 cs = lzma2ChunkSize(dict);
    quint64 blockSize = cs;
    if (is7z)
    {
        quint64 maxSize = (1ULL << 32);
        const int methodId = currentMethodId();
        if (methodId == MethodLZMA2)
        {
            blockSize = cs << 6;
            maxSize = (1ULL << 34);
        }
        else
        {
            quint64 d2 = dict;
            if (methodId == MethodBZip2)
            {
                d2 = qMax<quint64>(1, d2 / 100000ULL) * 100000ULL;
            }
            blockSize = d2 << 7;
        }
        blockSize = qBound<quint64>(1ULL << 24, blockSize, maxSize);
    }
    m_autoSolid = blockSize;

    m_solidCombo->addItem(QStringLiteral("*  %1").arg(formatBytesLabel(m_autoSolid)),
                          static_cast<quint32>(-1));
    int curSel = 0;

    if (is7z)
    {
        m_solidCombo->addItem(tr("Non-solid"), 0u);
        if (defaultBlockLog == 0u)
            curSel = m_solidCombo->count() - 1;
    }

    for (unsigned b = 20; b <= 36; ++b)
    {
        m_solidCombo->addItem(formatBytesLabel(1ULL << b), b);
        const int idx = m_solidCombo->count() - 1;
        if (defaultBlockLog != static_cast<quint32>(-1) && (b <= defaultBlockLog || idx <= 1))
            curSel = idx;
    }

    m_solidCombo->addItem(tr("Solid"), 64u);
    if (defaultBlockLog == 64u)
        curSel = m_solidCombo->count() - 1;

    m_solidCombo->setCurrentIndex(curSel);
    m_solidCombo->setEnabled(m_solidCombo->count() > 1);
}

quint32 CompressDialog::currentSolidLogSpec() const
{
    if (m_solidCombo->count() <= 1)
        return static_cast<quint32>(-1);
    return m_solidCombo->currentData().toUInt();
}

void CompressDialog::populateThreads()
{
    m_autoThreads = 1;
    m_threadsCombo->clear();

    const StaticFormatDef &sf = kStaticFormats[currentStaticFormatIndex()];
    if ((sf.flags & FF_MultiThread) == 0)
    {
        m_hwThreadsLabel->clear();
        m_threadsCombo->setEnabled(false);
        return;
    }

    const quint32 hwThreads = qMax<quint32>(1, Core::BenchmarkService::hardwareThreadCount());
    m_hwThreadsLabel->setText(QStringLiteral("/ %1").arg(hwThreads));

    quint32 defaultThreads = hwThreads;
    bool useAuto = true;
    const Core::ArchiveFormatInfo ai = currentFormatInfo();
    if (const Core::CompressFormatSettings *fs = findFormatSettings(ai.name))
    {
        if (isCurrentMethodEqualTo(fs->method) && fs->numThreads > 0)
        {
            defaultThreads = fs->numThreads;
            useAuto = false;
        }
    }
    if (m_options.numThreads > 0)
    {
        defaultThreads = m_options.numThreads;
        useAuto = false;
    }

    const int methodId = currentMethodId();
    const bool isZip = (ai.name.compare(QStringLiteral("zip"), Qt::CaseInsensitive) == 0);
    const bool isXz = (ai.name.compare(QStringLiteral("xz"), Qt::CaseInsensitive) == 0);

    quint32 algoMax = hwThreads * 2;
    if (isZip)
        algoMax = 128;
    else if (isXz || methodId == MethodLZMA2)
        algoMax = 512;
    else
    {
        switch (methodId)
        {
            case MethodLZMA: algoMax = 2; break;
            case MethodBZip2: algoMax = 64; break;
            case MethodCopy:
            case MethodPPMd:
            case MethodDeflate:
            case MethodDeflate64:
            case MethodPPMdZip:
                algoMax = 1;
                break;
            default:
                break;
        }
    }

    quint32 autoT = qMin(hwThreads, algoMax);
    const quint64 memLimit = currentMemUseLimitBytes();
    if (m_ramDefined && autoT > 1)
    {
        const quint64 dict64 = currentDictEffective();
        if (isZip)
        {
            for (; autoT > 1; --autoT)
            {
                quint64 comp = 0, decomp = 0;
                if (estimateMemory(autoT, dict64, comp, decomp) && comp <= memLimit)
                    break;
            }
        }
        else if (methodId == MethodLZMA2)
        {
            const quint32 sub = (currentLevel() >= 5) ? 2 : 1;
            quint32 blocks = qMax<quint32>(1, autoT / sub);
            for (; blocks > 1; --blocks)
            {
                quint64 comp = 0, decomp = 0;
                if (estimateMemory(blocks * sub, dict64, comp, decomp) && comp <= memLimit)
                    break;
            }
            autoT = blocks * sub;
        }
    }

    m_autoThreads = qMax<quint32>(1, autoT);
    m_threadsCombo->addItem(QStringLiteral("*  %1").arg(m_autoThreads), static_cast<quint32>(-1));
    int curSel = useAuto ? 0 : -1;

    if (algoMax != m_autoThreads || m_autoThreads != 1)
    {
        const quint32 maxList = qMin(hwThreads * 2, algoMax);
        for (quint32 t = 1; t <= maxList; ++t)
        {
            m_threadsCombo->addItem(QString::number(t), t);
            const int idx = m_threadsCombo->count() - 1;
            if (!useAuto && t == defaultThreads)
                curSel = idx;
        }
    }
    if (curSel < 0)
        curSel = 0;
    m_threadsCombo->setCurrentIndex(curSel);
    m_threadsCombo->setEnabled(m_threadsCombo->count() > 1);
}

quint32 CompressDialog::currentNumThreadsSpec() const
{
    if (m_threadsCombo->count() <= 1)
        return static_cast<quint32>(-1);
    return m_threadsCombo->currentData().toUInt();
}

quint32 CompressDialog::currentNumThreadsEffective() const
{
    const quint32 spec = currentNumThreadsSpec();
    return (spec == static_cast<quint32>(-1)) ? m_autoThreads : spec;
}

void CompressDialog::populateMemUse()
{
    m_memUseSpecs.clear();
    m_memUseCombo->clear();

    const StaticFormatDef &sf = kStaticFormats[currentStaticFormatIndex()];
    const bool enable = (sf.flags & FF_MemUse) != 0;
    m_memUseCombo->setVisible(enable);
    m_memUseCombo->setEnabled(enable);
    m_compMemLabel->setVisible(enable);
    m_decompMemLabel->setVisible(enable);
    if (!enable)
        return;

    bool needPct = false;
    bool needBytes = false;
    quint64 curPct = 0;
    quint64 curBytes = 0;
    if (const Core::CompressFormatSettings *fs = findFormatSettings(currentFormatInfo().name))
    {
        if (!fs->memUse.isEmpty())
        {
            bool pct = false;
            quint64 val = 0;
            if (parseMemUseSpec(fs->memUse, pct, val))
            {
                if (pct) { needPct = true; curPct = val; }
                else { needBytes = true; curBytes = val; }
            }
        }
    }

    m_memUseSpecs.append(QString());
    m_memUseCombo->addItem(QStringLiteral("*  80%"), 0);
    int curSel = 0;

    for (quint64 p = 10; p <= 100; p += 10)
    {
        if (needPct && curPct <= p)
        {
            const int dataIdx = m_memUseSpecs.size();
            const QString spec = QStringLiteral("%1%").arg(curPct);
            m_memUseSpecs.append(spec);
            m_memUseCombo->addItem(spec, dataIdx);
            curSel = m_memUseCombo->count() - 1;
            needPct = false;
            if (curPct == p)
                continue;
        }
        const int dataIdx = m_memUseSpecs.size();
        const QString spec = QStringLiteral("%1%").arg(p);
        m_memUseSpecs.append(spec);
        m_memUseCombo->addItem(spec, dataIdx);
    }

    for (unsigned i = 27 * 2;; ++i)
    {
        quint64 sz = (2ULL + (i & 1u)) << (i / 2);
        if (i > (20 + 8 * 3 - 1) * 2)
            sz = static_cast<quint64>(-1);
        if (needBytes && curBytes <= sz)
        {
            QString spec;
            const QString label = formatMemSizeSpec(curBytes, spec);
            const int dataIdx = m_memUseSpecs.size();
            m_memUseSpecs.append(spec);
            m_memUseCombo->addItem(label, dataIdx);
            curSel = m_memUseCombo->count() - 1;
            needBytes = false;
            if (curBytes == sz)
                continue;
        }
        if (sz == static_cast<quint64>(-1))
            break;
        QString spec;
        const QString label = formatMemSizeSpec(sz, spec);
        const int dataIdx = m_memUseSpecs.size();
        m_memUseSpecs.append(spec);
        m_memUseCombo->addItem(label, dataIdx);
    }

    m_memUseCombo->setCurrentIndex(curSel);
}

QString CompressDialog::currentMemUseSpec() const
{
    if (m_memUseCombo->count() == 0)
        return QString();
    const int idx = m_memUseCombo->currentData().toInt();
    if (idx < 0 || idx >= m_memUseSpecs.size())
        return QString();
    return m_memUseSpecs.at(idx);
}

quint64 CompressDialog::currentMemUseLimitBytes() const
{
    const QString spec = currentMemUseSpec();
    bool pct = false;
    quint64 val = 0;
    if (parseMemUseSpec(spec, pct, val))
        return pct ? (m_ramSizeReduced * val) / 100 : val;
    return m_ramUsageAuto;
}

bool CompressDialog::estimateMemory(quint32 threads,
                                    quint64 dictBytes,
                                    quint64 &outCompressMem,
                                    quint64 &outDecompressMem) const
{
    outCompressMem = static_cast<quint64>(-1);
    outDecompressMem = static_cast<quint64>(-1);

    const int level = currentLevel();
    if (level == 0)
    {
        outCompressMem = (1ULL << 20);
        outDecompressMem = (1ULL << 20);
        return true;
    }

    quint64 size = 0;
    const StaticFormatDef &sf = kStaticFormats[currentStaticFormatIndex()];
    if ((sf.flags & FF_Filter) && level >= 9)
        size += (12ULL << 20) * 2 + (5ULL << 20);

    const Core::ArchiveFormatInfo ai = currentFormatInfo();
    const bool isZip = (ai.name.compare(QStringLiteral("zip"), Qt::CaseInsensitive) == 0);
    const bool isXz = (ai.name.compare(QStringLiteral("xz"), Qt::CaseInsensitive) == 0);
    const int methodId = currentMethodId();

    quint32 mainZipThreads = 1;
    if (isZip)
    {
        const quint32 sub = (methodId == MethodLZMA && threads > 1 && level >= 5) ? 2 : 1;
        mainZipThreads = qMax<quint32>(1, threads / sub);
        if (mainZipThreads > 1)
            size += static_cast<quint64>(mainZipThreads) * (sizeof(size_t) << 23);
    }

    if (dictBytes == static_cast<quint64>(-1))
        return false;

    switch (methodId)
    {
        case MethodLZMA:
        case MethodLZMA2:
        {
            const quint64 maxD = (15ULL << 28);
            const quint32 dict = (dictBytes >= maxD) ? static_cast<quint32>(maxD) : static_cast<quint32>(dictBytes);
            quint32 hs = dict - 1;
            hs |= (hs >> 1);
            hs |= (hs >> 2);
            hs |= (hs >> 4);
            hs |= (hs >> 8);
            hs >>= 1;
            if (hs >= (1u << 24))
                hs >>= 1;
            hs |= (1u << 16) - 1;
            if (level < 5)
                hs |= (256u << 10) - 1;
            hs++;
            quint64 size1 = static_cast<quint64>(hs) * 4ULL + static_cast<quint64>(dict) * 4ULL;
            if (level >= 5)
                size1 += static_cast<quint64>(dict) * 4ULL;
            size1 += (2ULL << 20);

            quint32 t1 = 1;
            if (threads > 1 && level >= 5)
            {
                size1 += (6ULL << 20);
                t1 = 2;
            }
            quint32 blockThreads = qMax<quint32>(1, threads / t1);
            quint64 chunkSize = 0;
            if (methodId != MethodLZMA && blockThreads != 1)
            {
                chunkSize = lzma2ChunkSize(dict);
                if (isXz)
                {
                    const quint32 bLog = currentSolidLogSpec();
                    if (bLog != static_cast<quint32>(-1))
                    {
                        if (bLog == 64u)
                        {
                            blockThreads = 1;
                            chunkSize = 0;
                        }
                        else if (bLog != 0u)
                        {
                            chunkSize = (1ULL << bLog);
                        }
                    }
                }
            }

            if (chunkSize == 0)
            {
                quint64 bs = static_cast<quint64>(dict) + (1ULL << 16) + (t1 > 1 ? (1ULL << 20) : 0ULL);
                bs += (bs >> (bs < (1ULL << 30) ? 1 : 2));
                const quint64 maxBs = 0xFFFF0000ULL;
                if (bs >= maxBs)
                    bs = maxBs;
                size += static_cast<quint64>(blockThreads) * (size1 + bs);
            }
            else
            {
                size += static_cast<quint64>(blockThreads) * (size1 + chunkSize);
                const quint32 packChunks = blockThreads + (blockThreads / 8) + 1;
                size += static_cast<quint64>(packChunks) * chunkSize;
            }
            outCompressMem = size;
            outDecompressMem = static_cast<quint64>(dict) + (2ULL << 20);
            return true;
        }
        case MethodPPMd:
            outDecompressMem = dictBytes + (2ULL << 20);
            outCompressMem = size + outDecompressMem;
            return true;
        case MethodDeflate:
        case MethodDeflate64:
            outCompressMem = size + (4ULL << 20) * mainZipThreads;
            outDecompressMem = (2ULL << 20);
            return true;
        case MethodBZip2:
            outDecompressMem = (7ULL << 20);
            outCompressMem = size + (10ULL << 20) * qMax<quint32>(1, threads);
            return true;
        case MethodPPMdZip:
            outDecompressMem = dictBytes + (2ULL << 20);
            outCompressMem = size + outDecompressMem * qMax<quint32>(1, threads);
            return true;
        default:
        {
            Core::CompressOptions opt;
            opt.formatName = ai.name;
            opt.level = level;
            opt.method = currentMethodSpec();
            opt.dictionarySize = dictBytes;
            opt.numThreads = threads;
            return Core::ArchiveService::estimateCompressionMemory(opt, outCompressMem, outDecompressMem);
        }
    }
}

void CompressDialog::updateMemoryUsageDisplay()
{
    quint64 comp = 0, decomp = 0;
    if (estimateMemory(currentNumThreadsEffective(), currentDictEffective(), comp, decomp))
    {
        QString compStr = formatMemorySize(comp);
        if (comp != static_cast<quint64>(-1))
        {
            compStr += QStringLiteral(" / ") + formatMemorySize(currentMemUseLimitBytes());
            if (m_ramDefined)
                compStr += QStringLiteral(" / ") + formatMemorySize(m_ramSize);
        }
        m_compMemLabel->setText(compStr);
        m_decompMemLabel->setText(formatMemorySize(decomp));
    }
    else
    {
        m_compMemLabel->setText(QStringLiteral("?"));
        m_decompMemLabel->setText(QStringLiteral("?"));
    }
}

void CompressDialog::populateEncryptionMethods()
{
    m_encryptMethodCombo->clear();
    m_defaultEncryptIdx = -1;

    const Core::ArchiveFormatInfo ai = currentFormatInfo();
    if (ai.name.compare(QStringLiteral("7z"), Qt::CaseInsensitive) == 0)
    {
        m_encryptMethodCombo->addItem(QStringLiteral("AES-256"));
        m_encryptMethodCombo->setCurrentIndex(0);
        m_defaultEncryptIdx = 0;
    }
    else if (ai.name.compare(QStringLiteral("zip"), Qt::CaseInsensitive) == 0)
    {
        QString savedMethod = m_options.encryptionMethod;
        if (savedMethod.isEmpty())
        {
            if (const Core::CompressFormatSettings *fs = findFormatSettings(ai.name))
                savedMethod = fs->encryptionMethod;
        }
        m_encryptMethodCombo->addItem(QStringLiteral("ZipCrypto"));
        m_encryptMethodCombo->addItem(QStringLiteral("AES-256"));
        m_defaultEncryptIdx = 0;
        const int sel = savedMethod.startsWith(QStringLiteral("aes"), Qt::CaseInsensitive) ? 1 : 0;
        m_encryptMethodCombo->setCurrentIndex(sel);
    }
}

QString CompressDialog::currentEncryptionMethodSpec() const
{
    if (m_encryptMethodCombo->count() == 0 || m_encryptMethodCombo->currentIndex() == m_defaultEncryptIdx)
        return QString();
    QString s = m_encryptMethodCombo->currentText();
    s.remove(QLatin1Char('-'));
    return s;
}

void CompressDialog::updateSfxControls()
{
    const StaticFormatDef &sf = kStaticFormats[currentStaticFormatIndex()];
    bool enable = (sf.flags & FF_SFX) != 0;
    if (enable)
    {
        const int methodId = currentMethodId();
        enable = (methodId == -1 || isMethodSupportedBySfx(methodId));
    }
    if (!enable)
        m_sfxCheck->setChecked(false);
    m_sfxCheck->setEnabled(enable);
}

void CompressDialog::checkSfxNameChange()
{
    const bool wasSfx = m_sfxCheck->isEnabled() && m_sfxCheck->isChecked();
    updateSfxControls();
    const bool nowSfx = m_sfxCheck->isEnabled() && m_sfxCheck->isChecked();
    if (wasSfx != nowSfx)
        setArchiveNameForFormat(wasSfx);
}

void CompressDialog::updateOptionsSummary()
{
    const Core::CompressFormatSettings *fs = findFormatSettings(currentFormatInfo().name);
    QStringList parts;
    if (fs)
    {
        if (fs->timePrec >= 0)
            parts << QStringLiteral("tp%1").arg(fs->timePrec);
        if (!fs->saveMTime)
            parts << QStringLiteral("tm-");
        if (fs->saveCTime)
            parts << QStringLiteral("tc");
        if (fs->saveATime)
            parts << QStringLiteral("ta");
        if (fs->setArcMTime)
            parts << QStringLiteral("-stl");
    }
    const Core::ArchiveFormatInfo fmt = currentFormatInfo();
    if (fmt.supportsSymLinks && m_options.storeSymLinks) parts << QStringLiteral("SL");
    if (fmt.supportsHardLinks && m_options.storeHardLinks) parts << QStringLiteral("HL");
    if (fmt.supportsAltStreams && m_options.storeAltStreams) parts << QStringLiteral("AS");
    if (fmt.supportsNtSecurity && m_options.storeNtSecurity) parts << QStringLiteral("Sec");

    m_optionsSummaryLabel->setText(parts.join(QLatin1Char(' ')));
}

void CompressDialog::saveFormatOptionsInMemory()
{
    if (m_prevFormatIdx < 0 || m_prevFormatIdx >= m_formats.size())
        return;
    const Core::ArchiveFormatInfo &ai = m_formats.at(m_prevFormatIdx);
    Core::CompressFormatSettings &fs = ensureFormatSettings(ai.name);

    fs.options = m_paramsEdit->text().trimmed();
    fs.level = currentLevel();
    const quint64 dictSpec = currentDictSpec();
    fs.dictionarySize = (dictSpec == static_cast<quint64>(-1)) ? 0 : dictSpec;
    const quint32 ordSpec = currentOrderSpec();
    fs.wordSize = (ordSpec == static_cast<quint32>(-1)) ? 0 : ordSpec;
    fs.method = currentMethodSpec();
    fs.encryptionMethod = currentEncryptionMethodSpec();
    const quint32 tSpec = currentNumThreadsSpec();
    fs.numThreads = (tSpec == static_cast<quint32>(-1)) ? 0 : tSpec;
    const quint32 sLog = currentSolidLogSpec();
    if (sLog == static_cast<quint32>(-1))
    {
        fs.solidSpecified = false;
        fs.solidBlockSize = 0;
    }
    else
    {
        fs.solidSpecified = true;
        fs.solidBlockSize = (sLog == 0) ? 0 : (sLog >= 64 ? static_cast<quint64>(-1) : (1ULL << sLog));
    }
    fs.memUse = currentMemUseSpec();
}

void CompressDialog::onBrowseArchive()
{
    const QString path = finalArchivePath();
    if (path.isEmpty())
    {
        showErrorBox(this, tr("Incorrect archive path"));
        return;
    }

    QStringList filters;
    const bool isSfx = m_sfxCheck->isEnabled() && m_sfxCheck->isChecked();
    int selectedFilterIdx = 0;
    if (isSfx)
    {
        filters << QStringLiteral("exe (*.exe)");
    }
    else
    {
        selectedFilterIdx = m_formatCombo->currentIndex();
        for (int i = 0; i < m_formatCombo->count(); ++i)
        {
            const Core::ArchiveFormatInfo &f = m_formats.at(m_formatCombo->itemData(i).toInt());
            QStringList masks;
            for (const QString &e : f.extensions)
                masks << (QStringLiteral("*.") + e);
            filters << QStringLiteral("%1 (%2)").arg(f.name, masks.join(QLatin1Char(' ')));
        }
    }
    filters << tr("All Files (*)");

    QString chosenFilter = (selectedFilterIdx >= 0 && selectedFilterIdx < filters.size())
                               ? filters.at(selectedFilterIdx)
                               : filters.last();

    const QString chosen = QFileDialog::getSaveFileName(
        this,
        tr("Browse"),
        path,
        filters.join(QStringLiteral(";;")),
        &chosenFilter);

    if (chosen.isEmpty())
        return;

    QString newPath = chosen;
    const int filterPos = filters.indexOf(chosenFilter);
    if (isSfx)
    {
        const int dot = extDotPos(newPath);
        if (dot >= 0)
            newPath.truncate(dot);
        newPath += QStringLiteral(".exe");
    }
    else if (filterPos >= 0 && filterPos < m_formatCombo->count())
    {
        const Core::ArchiveFormatInfo &f = m_formats.at(m_formatCombo->itemData(filterPos).toInt());
        const int dot = extDotPos(newPath);
        const QString curExt = (dot >= 0) ? newPath.mid(dot + 1) : QString();
        bool hasKnown = false;
        for (const QString &e : f.extensions)
        {
            if (curExt.compare(e, Qt::CaseInsensitive) == 0)
            {
                hasKnown = true;
                break;
            }
        }
        if (!hasKnown && !f.primaryExtension.isEmpty())
        {
            if (!newPath.endsWith(QLatin1Char('.')))
                newPath += QLatin1Char('.');
            newPath += f.primaryExtension;
        }
    }

    QString dummyName;
    setArcPathFields(newPath, dummyName, true);
    if (!isSfx && filterPos >= 0 && filterPos < m_formatCombo->count()
        && filterPos != m_formatCombo->currentIndex())
    {
        saveFormatOptionsInMemory();
        m_updatingUi = true;
        m_formatCombo->setCurrentIndex(filterPos);
        m_updatingUi = false;
        formatChanged(true);
    }
    else
    {
        syncFormatFromPath(newPath);
    }
}

void CompressDialog::onArchiveTextActivated(int index)
{
    if (m_updatingUi || index < 0)
        return;
    const QString text = m_archiveCombo->itemText(index);
    QString dummy;
    setArcPathFields(text, dummy, true);
    syncFormatFromPath(text);
}

void CompressDialog::onArchiveEdited(const QString &text)
{
    if (m_updatingUi)
        return;
    syncFormatFromPath(text);
}

void CompressDialog::onFormatChanged(int /*index*/)
{
    if (m_updatingUi)
        return;
    const bool prevWasSfx = m_sfxCheck->isEnabled() && m_sfxCheck->isChecked();
    saveFormatOptionsInMemory();
    formatChanged(true);
    setArchiveNameForFormat(prevWasSfx);
}

void CompressDialog::onLevelChanged(int /*index*/)
{
    if (m_updatingUi)
        return;
    m_updatingUi = true;
    populateMethods(-1);
    populateSolidSizes();
    populateThreads();
    m_updatingUi = false;
    checkSfxNameChange();
    updateMemoryUsageDisplay();
}

void CompressDialog::onMethodChanged(int /*index*/)
{
    if (m_updatingUi)
        return;
    m_updatingUi = true;
    methodChanged();
    populateSolidSizes();
    populateThreads();
    m_updatingUi = false;
    checkSfxNameChange();
    updateMemoryUsageDisplay();
}

void CompressDialog::onDictionaryChanged(int /*index*/)
{
    if (m_updatingUi)
        return;
    m_updatingUi = true;
    populateSolidSizes();
    populateThreads();
    m_updatingUi = false;
    updateMemoryUsageDisplay();
}

void CompressDialog::onOrderChanged(int /*index*/)
{
    if (!m_updatingUi)
        updateMemoryUsageDisplay();
}

void CompressDialog::onSolidChanged(int /*index*/)
{
    if (!m_updatingUi)
        updateMemoryUsageDisplay();
}

void CompressDialog::onThreadsChanged(int /*index*/)
{
    if (!m_updatingUi)
        updateMemoryUsageDisplay();
}

void CompressDialog::onMemUseChanged(int /*index*/)
{
    if (m_updatingUi)
        return;
    m_updatingUi = true;
    populateThreads();
    m_updatingUi = false;
    updateMemoryUsageDisplay();
}

void CompressDialog::onSfxToggled(bool /*checked*/)
{
    if (m_updatingUi)
        return;
    const int prevMethod = currentMethodId();
    m_updatingUi = true;
    populateMethods(prevMethod);
    m_updatingUi = false;
    setArchiveNameForFormat(!m_sfxCheck->isChecked());
    updateMemoryUsageDisplay();
}

void CompressDialog::onShowPasswordToggled(bool checked)
{
    const QLineEdit::EchoMode mode = checked ? QLineEdit::Normal : QLineEdit::Password;
    m_password1Edit->setEchoMode(mode);
    m_password2Edit->setEchoMode(mode);
    m_password2Label->setVisible(!checked);
    m_password2Edit->setVisible(!checked);
}

void CompressDialog::onOptionsButtonClicked()
{
    CompressOptionsDialog dlg(this, this);
    if (dlg.exec() == QDialog::Accepted)
        updateOptionsSummary();
}

void CompressDialog::onHelp()
{
    showHelpTopic(this, QStringLiteral("fm/plugins/7-zip/add.htm"));
}

void CompressDialog::onAccepted()
{
    const QString pwd1 = m_password1Edit->text();
    const bool isZip = (currentFormatInfo().name.compare(QStringLiteral("zip"), Qt::CaseInsensitive) == 0);
    if (isZip && !pwd1.isEmpty())
    {
        if (!isAsciiOnly(pwd1))
        {
            showErrorBox(this, tr("Use only English letters, numbers and special characters (!, #, $, ...) for password."));
            return;
        }
        const QString encMethod = currentEncryptionMethodSpec();
        if (encMethod.startsWith(QStringLiteral("aes"), Qt::CaseInsensitive) && pwd1.size() > 99)
        {
            showErrorBox(this, tr("Password is too long"));
            return;
        }
    }
    if (!m_showPasswordCheck->isChecked() && m_password2Edit->text() != pwd1)
    {
        showErrorBox(this, tr("Passwords do not match"));
        return;
    }

    quint64 compMem = 0, decompMem = 0;
    if (estimateMemory(currentNumThreadsEffective(), currentDictEffective(), compMem, decompMem)
        && compMem != static_cast<quint64>(-1))
    {
        const quint64 limit = currentMemUseLimitBytes();
        if (compMem > limit)
        {
            const QString msg = tr(
                "The operation was blocked by 7-Zip.\n"
                "The operation requires a large amount of memory:\n\n"
                "%1 : Memory usage for Compressing\n"
                "%2 : RAM size\n"
                "%3 : Memory usage limit set by 7-Zip")
                .arg(formatMemorySize(compMem),
                     formatMemorySize(m_ramSize),
                     formatMemorySize(limit));
            showErrorBox(this, msg);
            return;
        }
    }

    const QString finalPath = finalArchivePath();
    if (finalPath.isEmpty())
    {
        showErrorBox(this, tr("Incorrect archive path"));
        return;
    }

    const QString volStr = m_volumeCombo->currentText().trimmed();
    QList<quint64> volumes;
    if (!volStr.isEmpty())
    {
        bool ok = false;
        volumes = Core::FileSystemService::parseVolumeSizes(volStr, &ok);
        if (!ok || volumes.isEmpty())
        {
            showErrorBox(this, tr("Incorrect volume size"));
            return;
        }
        if (volumes.last() < (100ULL << 10))
        {
            const auto ans = QMessageBox::question(
                this,
                QStringLiteral("7-Zip"),
                tr("Specified volume size: %1 bytes.\nAre you sure you want to split archive into such volumes?")
                    .arg(volumes.last()),
                QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel);
            if (ans != QMessageBox::Yes)
                return;
        }
    }

    saveFormatOptionsInMemory();

    const Core::ArchiveFormatInfo fmt = currentFormatInfo();
    const StaticFormatDef &sf = kStaticFormats[currentStaticFormatIndex()];
    const Core::CompressFormatSettings &fs = ensureFormatSettings(fmt.name);

    m_options.archivePath = finalPath;
    m_options.formatName = fmt.name;
    m_options.level = currentLevel();
    m_options.method = currentMethodSpec();
    const quint64 dictSpec = currentDictSpec();
    m_options.dictionarySize = (dictSpec == static_cast<quint64>(-1)) ? 0 : dictSpec;
    const quint32 ordSpec = currentOrderSpec();
    m_options.wordSize = (ordSpec == static_cast<quint32>(-1)) ? 0 : ordSpec;
    m_options.solidSpecified = (sf.flags & FF_Solid) != 0 && currentLevel() > 0;
    const quint32 solidLog = currentSolidLogSpec();
    if (solidLog == static_cast<quint32>(-1))
        m_options.solidBlockSize = 0;
    else if (solidLog == 0)
        m_options.solidBlockSize = 0;
    else if (solidLog >= 64)
        m_options.solidBlockSize = static_cast<quint64>(-1);
    else
        m_options.solidBlockSize = (1ULL << solidLog);
    const quint32 tSpec = currentNumThreadsSpec();
    m_options.numThreads = (tSpec == static_cast<quint32>(-1)) ? 0 : tSpec;
    m_options.memUsage = currentMemUseSpec();
    m_options.customParameters = m_paramsEdit->text().trimmed();
    m_options.password = pwd1;
    m_options.encryptionMethod = currentEncryptionMethodSpec();
    m_options.encryptHeaders = (sf.flags & FF_EncryptFileNames) && m_encryptNamesCheck->isChecked();
    m_options.sfxMode = m_sfxCheck->isEnabled() && m_sfxCheck->isChecked();
    m_options.openShareForWrite = m_sharedCheck->isChecked();
    m_options.deleteAfterCompression = m_deleteAfterCheck->isChecked();
    m_options.updateMode = static_cast<Core::UpdateMode>(m_updateModeCombo->currentData().toInt());
    m_options.pathMode = static_cast<Core::CompressPathMode>(m_pathModeCombo->currentData().toInt());
    m_options.volumeSizes = volumes;

    m_options.timePrecision = fs.timePrec;
    m_options.saveMTime = fs.saveMTime;
    m_options.saveCTime = fs.saveCTime;
    m_options.saveATime = fs.saveATime;
    m_options.setArchiveMTime = fs.setArcMTime;

    m_settings.formatName = fmt.name;
    m_settings.level = m_options.level;
    m_settings.showPassword = m_showPasswordCheck->isChecked();
    m_settings.encryptHeaders = m_options.encryptHeaders;
    m_settings.symLinks = m_options.storeSymLinks;
    m_settings.hardLinks = m_options.storeHardLinks;
    m_settings.altStreams = m_options.storeAltStreams;
    m_settings.ntSecurity = m_options.storeNtSecurity;
    m_settings.preserveATime = m_options.preserveATime;

    Core::SettingsService &svc = Core::SettingsService::instance();
    svc.setCompressSettings(m_settings);
    svc.addCompressArchiveHistory(finalPath, 20);

    accept();
}

} // namespace UI
} // namespace SevenZip
