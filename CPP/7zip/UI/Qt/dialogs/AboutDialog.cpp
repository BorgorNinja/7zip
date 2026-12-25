// SPDX-License-Identifier: LGPL-2.1-or-later
// Copyright (C) 1999-2026 Igor Pavlov and Qt6 Linux Port contributors
// Modified 2026-12-24 / 2026-12-25: Qt6 GUI modernization, theming, and UI fixes.

#include "AboutDialog.h"
#include "AppTheme.h"
#include "DialogUtils.h"
#include "ModernIcons.h"

#include "core/ArchiveService.h"

#include "C/7zVersion.h"

#include <QDesktopServices>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>

namespace SevenZip {
namespace UI {

AboutDialog::AboutDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("About 7-Zip"));
    setModal(true);
    setMinimumWidth(420);
    applySevenZipIcon(this);

    const bool dark = AppTheme::isDarkActive();

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(12);

    auto *heroCard = new QFrame(this);
    heroCard->setObjectName(QStringLiteral("dialogHeroCard"));
    auto *heroLayout = new QHBoxLayout(heroCard);
    heroLayout->setContentsMargins(14, 14, 14, 14);
    heroLayout->setSpacing(14);

    auto *logoLabel = new QLabel(heroCard);
    logoLabel->setPixmap(ModernIcons::sevenZipEmblemPixmap(64, dark));
    logoLabel->setAlignment(Qt::AlignCenter);
    logoLabel->setFixedSize(64, 64);
    heroLayout->addWidget(logoLabel, 0, Qt::AlignTop);

    auto *metaCol = new QVBoxLayout();
    metaCol->setSpacing(4);

    QString versionStr = Core::ArchiveService::instance().engineVersion();
    if (versionStr.isEmpty())
        versionStr = QStringLiteral("7-Zip " MY_VERSION);
    else if (!versionStr.startsWith(QStringLiteral("7-Zip")))
        versionStr.prepend(QStringLiteral("7-Zip "));

    auto *verLabel = new QLabel(versionStr, heroCard);
    QFont titleFont = verLabel->font();
    titleFont.setPointSize(titleFont.pointSize() + 3);
    titleFont.setBold(true);
    verLabel->setFont(titleFont);
    metaCol->addWidget(verLabel);

    auto *dateLabel = new QLabel(tr("Release %1").arg(QStringLiteral(MY_DATE)), heroCard);
    dateLabel->setProperty("muted", true);
    metaCol->addWidget(dateLabel);

    QString copyright = Core::ArchiveService::instance().engineCopyright();
    if (copyright.isEmpty())
        copyright = QStringLiteral(MY_COPYRIGHT_CR);
    auto *copyLabel = new QLabel(copyright, heroCard);
    copyLabel->setProperty("muted", true);
    copyLabel->setWordWrap(true);
    metaCol->addWidget(copyLabel);
    metaCol->addStretch(1);

    heroLayout->addLayout(metaCol, 1);
    layout->addWidget(heroCard);

    auto *infoLabel = new QLabel(
        tr("Unofficial Qt6 Linux port of 7-Zip (LGPL-2.1+ / BSD / unRAR restriction). "
           "Distributed AS IS without warranty; not endorsed by upstream authors."),
        this);
    infoLabel->setProperty("muted", true);
    infoLabel->setWordWrap(true);
    layout->addWidget(infoLabel);

    auto *btnRow = new QHBoxLayout();
    auto *homeBtn = new QPushButton(QStringLiteral("www.7-zip.org"), this);
    connect(homeBtn, &QPushButton::clicked, this, []() {
        QDesktopServices::openUrl(QUrl(QStringLiteral("https://www.7-zip.org/")));
    });
    btnRow->addWidget(homeBtn);
    btnRow->addStretch(1);

    auto *okBtn = new QPushButton(tr("OK"), this);
    okBtn->setDefault(true);
    AppTheme::markPrimaryButton(okBtn);
    connect(okBtn, &QPushButton::clicked, this, &QDialog::accept);
    btnRow->addWidget(okBtn);

    layout->addLayout(btnRow);
}

} // namespace UI
} // namespace SevenZip
