#include "AboutDialog.h"
#include "DialogUtils.h"

#include "core/ArchiveService.h"

#include "C/7zVersion.h"

#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPixmap>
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
    setMinimumWidth(340);
    applySevenZipIcon(this);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(10);

    auto *logoLabel = new QLabel(this);
    QPixmap logo(QStringLiteral(":/icons/7zip_logo.png"));
    if (logo.isNull())
        logo = QPixmap(QStringLiteral(":/icons/7zip_48.png"));
    if (!logo.isNull())
        logoLabel->setPixmap(logo);
    layout->addWidget(logoLabel);

    QString versionStr = Core::ArchiveService::instance().engineVersion();
    if (versionStr.isEmpty())
        versionStr = QStringLiteral("7-Zip " MY_VERSION);
    else if (!versionStr.startsWith(QStringLiteral("7-Zip")))
        versionStr.prepend(QStringLiteral("7-Zip "));

    auto *verLabel = new QLabel(versionStr, this);
    QFont boldFont = verLabel->font();
    boldFont.setBold(true);
    verLabel->setFont(boldFont);
    layout->addWidget(verLabel);

    auto *dateLabel = new QLabel(QStringLiteral(MY_DATE), this);
    layout->addWidget(dateLabel);

    QString copyright = Core::ArchiveService::instance().engineCopyright();
    if (copyright.isEmpty())
        copyright = QStringLiteral(MY_COPYRIGHT_CR);
    auto *copyLabel = new QLabel(copyright, this);
    layout->addWidget(copyLabel);

    auto *infoLabel = new QLabel(
        tr("7-Zip is free software (Qt6 Linux port)."),
        this);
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
    connect(okBtn, &QPushButton::clicked, this, &QDialog::accept);
    btnRow->addWidget(okBtn);

    layout->addLayout(btnRow);
}

} // namespace UI
} // namespace SevenZip
