#include "MemDialog.h"
#include "DialogUtils.h"

#include "core/BenchmarkService.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace SevenZip {
namespace UI {

MemDialog::MemDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Memory usage request"));
    setModal(true);
    setMinimumWidth(460);
    applySevenZipIcon(this);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(10);

    m_messageLabel = new QLabel(this);
    m_messageLabel->setWordWrap(true);
    m_messageLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_messageLabel);

    m_saveLimitCheck = new QCheckBox(tr("Change allowed limit for next operations"), this);
    layout->addWidget(m_saveLimitCheck);

    auto *spinRow = new QHBoxLayout();
    spinRow->addSpacing(16);
    m_limitSpin = new QSpinBox(this);
    m_limitSpin->setMinimum(1);
    m_limitSpin->setMaximum(16384);
    m_limitSpin->setEnabled(false);
    spinRow->addWidget(m_limitSpin);
    m_ramLabel = new QLabel(tr("GB"), this);
    spinRow->addWidget(m_ramLabel);
    spinRow->addStretch(1);
    layout->addLayout(spinRow);

    auto *actionGroup = new QGroupBox(tr("Action"), this);
    auto *actionLayout = new QVBoxLayout(actionGroup);
    m_allowRadio = new QRadioButton(tr("&Allow archive unpacking"), actionGroup);
    m_skipRadio = new QRadioButton(tr("&Skip archive unpacking"), actionGroup);
    m_rememberCheck = new QCheckBox(tr("&Repeat selected action for current operation"), actionGroup);

    actionLayout->addWidget(m_allowRadio);
    actionLayout->addWidget(m_skipRadio);

    auto *remRow = new QHBoxLayout();
    remRow->addSpacing(16);
    remRow->addWidget(m_rememberCheck);
    actionLayout->addLayout(remRow);
    layout->addWidget(actionGroup);

    auto *buttons = new QDialogButtonBox(this);
    QPushButton *contBtn = buttons->addButton(tr("&Continue"), QDialogButtonBox::AcceptRole);
    contBtn->setDefault(true);
    buttons->addButton(QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(m_saveLimitCheck, &QCheckBox::toggled, m_limitSpin, &QSpinBox::setEnabled);
}

void MemDialog::setParameters(quint32 requiredGB,
                              quint32 limitGB,
                              const QString &arcPath,
                              const QString &filePath,
                              bool testMode,
                              bool showRemember)
{
    const quint64 ramBytes = Core::BenchmarkService::totalRamBytes();
    const bool ramDefined = (ramBytes > 0);
    quint32 ramGB = ramDefined ? static_cast<quint32>((ramBytes + (1ULL << 29)) >> 30) : 8;
    if (ramGB == 0)
        ramGB = 1;

    const bool isAllowed = (!ramDefined || ramBytes > (static_cast<quint64>(requiredGB) << 30));

    QStringList lines;
    if (!isAllowed)
        lines << tr("ERROR: Not enough memory.");
    lines << tr("The operation requires a large amount of memory:");
    lines << tr("    %1 GB : Required memory size").arg(requiredGB);
    lines << tr("    %1 GB : Current memory limit").arg(limitGB);
    if (!isAllowed)
        lines << tr("    %1 GB : RAM size").arg(ramGB);
    if (!filePath.isEmpty())
        lines << tr("File: %1").arg(filePath);
    if (!arcPath.isEmpty())
        lines << QStringLiteral("%1: %2").arg(testMode ? tr("Testing") : tr("Extracting"), arcPath);

    m_messageLabel->setText(lines.join(QLatin1Char('\n')));

    if (ramDefined)
        m_ramLabel->setText(tr("GB / %1 GB (RAM)").arg(ramGB));
    else
        m_ramLabel->setText(tr("GB"));

    int maxVal = 64;
    if (ramDefined)
        maxVal = (ramGB >= 16384) ? 16384 : (ramGB > 1 ? static_cast<int>(ramGB) - 1 : 1);
    m_limitSpin->setRange(1, qMax(1, maxVal));
    m_limitSpin->setValue(static_cast<int>(qMax<quint32>(1, requiredGB)));

    if (isAllowed)
        m_allowRadio->setChecked(true);
    else
        m_skipRadio->setChecked(true);

    m_rememberCheck->setVisible(showRemember);
}

bool MemDialog::remember() const
{
    return m_rememberCheck->isChecked();
}

bool MemDialog::needSave() const
{
    return m_saveLimitCheck->isChecked();
}

bool MemDialog::skipArchive() const
{
    return m_skipRadio->isChecked();
}

quint32 MemDialog::newLimitGB() const
{
    return static_cast<quint32>(m_limitSpin->value());
}

} // namespace UI
} // namespace SevenZip
