// SPDX-License-Identifier: LGPL-2.1-or-later
// Copyright (C) 1999-2026 Igor Pavlov and Qt6 Linux Port contributors
// Modified 2026-12-24 / 2026-12-25: Qt6 GUI modernization, theming, and UI fixes.

#include "OverwriteDialog.h"
#include "AppTheme.h"
#include "DialogUtils.h"
#include "ModernIcons.h"

#include "common/FormatHelpers.h"

#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace SevenZip {
namespace UI {

OverwriteDialog::OverwriteDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Confirm File Replace"));
    setModal(true);
    setMinimumWidth(600);
    applySevenZipIcon(this);

    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(16, 16, 16, 16);
    mainLayout->setSpacing(12);

    auto *titleRow = new QHBoxLayout();
    titleRow->setSpacing(10);
    auto *warnIcon = new QLabel(this);
    warnIcon->setPixmap(ModernIcons::navIcon(NavActionIcon::Warning, AppTheme::isDarkActive()).pixmap(22, 22));
    warnIcon->setFixedSize(24, 24);
    titleRow->addWidget(warnIcon, 0, Qt::AlignTop);

    auto *titleCol = new QVBoxLayout();
    titleCol->setSpacing(2);
    auto *headerLabel = new QLabel(tr("Destination folder already contains this file."), this);
    QFont hf = headerLabel->font();
    hf.setBold(true);
    headerLabel->setFont(hf);
    auto *subLabel = new QLabel(tr("Would you like to replace the existing file with the incoming file?"), this);
    subLabel->setProperty("muted", true);
    subLabel->setWordWrap(true);
    titleCol->addWidget(headerLabel);
    titleCol->addWidget(subLabel);
    titleRow->addLayout(titleCol, 1);
    mainLayout->addLayout(titleRow);

    auto *cardsRow = new QHBoxLayout();
    cardsRow->setSpacing(12);

    auto makeCard = [this](const QString &eyebrow, QLabel *&iconOut, QLabel *&infoOut) {
        auto *card = new QFrame(this);
        card->setObjectName(QStringLiteral("compareCard"));
        auto *cardLay = new QVBoxLayout(card);
        cardLay->setContentsMargins(12, 10, 12, 12);
        cardLay->setSpacing(8);

        auto *topLbl = new QLabel(eyebrow, card);
        topLbl->setProperty("muted", true);
        QFont ef = topLbl->font();
        ef.setWeight(QFont::DemiBold);
        topLbl->setFont(ef);
        cardLay->addWidget(topLbl);

        auto *row = new QHBoxLayout();
        row->setSpacing(10);
        iconOut = new QLabel(card);
        iconOut->setFixedSize(40, 40);
        iconOut->setAlignment(Qt::AlignCenter);
        infoOut = new QLabel(card);
        infoOut->setTextFormat(Qt::PlainText);
        infoOut->setTextInteractionFlags(Qt::TextSelectableByMouse);
        infoOut->setWordWrap(true);
        row->addWidget(iconOut, 0, Qt::AlignTop);
        row->addWidget(infoOut, 1);
        cardLay->addLayout(row, 1);
        return card;
    };

    cardsRow->addWidget(makeCard(tr("Existing File"), m_oldIconLabel, m_oldInfoLabel), 1);
    cardsRow->addWidget(makeCard(tr("Incoming File"), m_newIconLabel, m_newInfoLabel), 1);
    mainLayout->addLayout(cardsRow);

    auto *btnGrid = new QGridLayout();
    btnGrid->setSpacing(8);

    m_yesBtn = new QPushButton(tr("&Yes"), this);
    m_yesAllBtn = new QPushButton(tr("Yes to &All"), this);
    m_autoRenameBtn = new QPushButton(tr("A&uto Rename"), this);
    m_noBtn = new QPushButton(tr("&No"), this);
    m_noAllBtn = new QPushButton(tr("No to A&ll"), this);
    m_cancelBtn = new QPushButton(tr("&Cancel"), this);

    m_yesBtn->setDefault(true);
    AppTheme::markPrimaryButton(m_yesBtn);

    btnGrid->addWidget(m_yesBtn, 0, 0);
    btnGrid->addWidget(m_yesAllBtn, 0, 1);
    btnGrid->addWidget(m_autoRenameBtn, 0, 2);
    btnGrid->addWidget(m_noBtn, 1, 0);
    btnGrid->addWidget(m_noAllBtn, 1, 1);
    btnGrid->addWidget(m_cancelBtn, 1, 2);

    auto *btnOuter = new QHBoxLayout();
    btnOuter->addStretch(1);
    btnOuter->addLayout(btnGrid);
    mainLayout->addLayout(btnOuter);

    connect(m_yesBtn, &QPushButton::clicked, this, [this]() {
        finishWithDecision(Core::OverwriteDecision::Yes);
    });
    connect(m_yesAllBtn, &QPushButton::clicked, this, [this]() {
        finishWithDecision(Core::OverwriteDecision::YesToAll);
    });
    connect(m_autoRenameBtn, &QPushButton::clicked, this, [this]() {
        finishWithDecision(Core::OverwriteDecision::AutoRename);
    });
    connect(m_noBtn, &QPushButton::clicked, this, [this]() {
        finishWithDecision(Core::OverwriteDecision::No);
    });
    connect(m_noAllBtn, &QPushButton::clicked, this, [this]() {
        finishWithDecision(Core::OverwriteDecision::NoToAll);
    });
    connect(m_cancelBtn, &QPushButton::clicked, this, [this]() {
        finishWithDecision(Core::OverwriteDecision::Cancel);
    });
}

OverwriteDialog::OverwriteDialog(const Core::OverwriteRequest &request, QWidget *parent)
    : OverwriteDialog(parent)
{
    setRequest(request);
}

void OverwriteDialog::setRequest(const Core::OverwriteRequest &request)
{
    populateInfo(request.existingPath,
                 request.existingSize,
                 request.existingSizeDefined,
                 request.existingMTime,
                 request.existingMTimeDefined,
                 request.isFolder,
                 true,
                 m_oldIconLabel,
                 m_oldInfoLabel);

    populateInfo(request.newPath,
                 request.newSize,
                 request.newSizeDefined,
                 request.newMTime,
                 request.newMTimeDefined,
                 request.isFolder,
                 false,
                 m_newIconLabel,
                 m_newInfoLabel);
}

void OverwriteDialog::setShowExtraButtons(bool show)
{
    m_yesAllBtn->setVisible(show);
    m_noAllBtn->setVisible(show);
    m_autoRenameBtn->setVisible(show);
}

void OverwriteDialog::setDefaultButtonIsNo(bool defaultNo)
{
    m_yesBtn->setDefault(!defaultNo);
    m_noBtn->setDefault(defaultNo);
    m_yesBtn->setProperty("primary", !defaultNo);
    m_noBtn->setProperty("primary", defaultNo);
    AppTheme::repolish(m_yesBtn);
    AppTheme::repolish(m_noBtn);
    if (defaultNo)
        m_noBtn->setFocus();
    else
        m_yesBtn->setFocus();
}

void OverwriteDialog::populateInfo(const QString &path,
                                   quint64 size,
                                   bool sizeDefined,
                                   const QDateTime &mtime,
                                   bool mtimeDefined,
                                   bool isFolder,
                                   bool /*isExistingFile*/,
                                   QLabel *iconLabel,
                                   QLabel *infoLabel)
{
    const int slashPos = path.lastIndexOf(QLatin1Char('/'));
    const QString dirPart = (slashPos >= 0) ? path.left(slashPos + 1) : QString();
    const QString filePart = (slashPos >= 0) ? path.mid(slashPos + 1) : path;

    QStringList lines;
    if (!filePart.isEmpty())
        lines << reduceDisplayString(filePart);
    if (!dirPart.isEmpty())
        lines << reduceDisplayString(dirPart);
    lines << (sizeDefined ? formatDetailedBytes(size) : QString());
    if (mtimeDefined && mtime.isValid())
    {
        lines << (tr("Modified: ")
                  + Z7Qt::formatDateTime(mtime, Z7Qt::TimestampPrecision::Seconds));
    }
    infoLabel->setText(lines.join(QLatin1Char('\n')));

    const QString ext = QFileInfo(path).suffix();
    const QIcon icon = ModernIcons::fileTypeIcon(ext, isFolder, false, false, AppTheme::isDarkActive());
    iconLabel->setPixmap(icon.pixmap(40, 40));
}

void OverwriteDialog::finishWithDecision(Core::OverwriteDecision decision)
{
    m_decision = decision;
    if (decision == Core::OverwriteDecision::Cancel)
        reject();
    else
        accept();
}

Core::OverwriteDecision OverwriteDialog::ask(QWidget *parent,
                                             const Core::OverwriteRequest &request,
                                             bool showExtraButtons,
                                             bool defaultButtonIsNo)
{
    OverwriteDialog dlg(request, parent);
    dlg.setShowExtraButtons(showExtraButtons);
    dlg.setDefaultButtonIsNo(defaultButtonIsNo);
    if (dlg.exec() != QDialog::Accepted)
        return Core::OverwriteDecision::Cancel;
    return dlg.decision();
}

} // namespace UI
} // namespace SevenZip
