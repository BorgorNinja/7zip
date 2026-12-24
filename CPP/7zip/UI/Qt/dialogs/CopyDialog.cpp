#include "CopyDialog.h"
#include "DialogUtils.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace SevenZip {
namespace UI {

CopyDialog::CopyDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Copy"));
    setModal(true);
    setMinimumSize(480, 220);
    applySevenZipIcon(this);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(8);

    m_promptLabel = new QLabel(tr("Copy to:"), this);
    layout->addWidget(m_promptLabel);

    auto *pathRow = new QHBoxLayout();
    m_pathCombo = new QComboBox(this);
    m_pathCombo->setEditable(true);
    m_pathCombo->setInsertPolicy(QComboBox::NoInsert);
    m_promptLabel->setBuddy(m_pathCombo);
    pathRow->addWidget(m_pathCombo, 1);

    auto *browseBtn = new QPushButton(QStringLiteral("..."), this);
    browseBtn->setFixedWidth(36);
    browseBtn->setToolTip(tr("Browse for destination folder"));
    pathRow->addWidget(browseBtn);
    layout->addLayout(pathRow);

    m_infoLabel = new QLabel(this);
    m_infoLabel->setTextFormat(Qt::PlainText);
    m_infoLabel->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    m_infoLabel->setWordWrap(true);
    m_infoLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(m_infoLabel, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(browseBtn, &QPushButton::clicked, this, &CopyDialog::onBrowse);
}

void CopyDialog::setTitle(const QString &title)
{
    setWindowTitle(title);
}

void CopyDialog::setPrompt(const QString &prompt)
{
    m_promptLabel->setText(prompt);
}

void CopyDialog::setValue(const QString &value)
{
    m_pathCombo->setEditText(value);
}

QString CopyDialog::value() const
{
    return m_pathCombo->currentText();
}

void CopyDialog::setHistory(const QStringList &history)
{
    populateComboHistory(m_pathCombo, m_pathCombo->currentText(), history);
}

void CopyDialog::setInfoText(const QString &info)
{
    m_infoLabel->setText(info);
}

void CopyDialog::onBrowse()
{
    QString chosen;
    if (browseExistingDirectory(this, tr("Specify a location"), m_pathCombo->currentText(), chosen))
    {
        m_pathCombo->setCurrentIndex(-1);
        m_pathCombo->setEditText(chosen);
    }
}

} // namespace UI
} // namespace SevenZip
