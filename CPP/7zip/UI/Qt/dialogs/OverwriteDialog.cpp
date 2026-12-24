#include "OverwriteDialog.h"
#include "DialogUtils.h"

#include "common/FormatHelpers.h"

#include <QFileIconProvider>
#include <QFileInfo>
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
    setMinimumWidth(520);
    applySevenZipIcon(this);

    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setSpacing(10);

    auto *headerLabel = new QLabel(tr("Destination folder already contains processed file."), this);
    mainLayout->addWidget(headerLabel);

    auto *q1Label = new QLabel(tr("Would you like to replace the existing file"), this);
    mainLayout->addWidget(q1Label);

    auto *oldRow = new QHBoxLayout();
    oldRow->setSpacing(12);
    m_oldIconLabel = new QLabel(this);
    m_oldIconLabel->setFixedSize(40, 40);
    m_oldIconLabel->setAlignment(Qt::AlignTop | Qt::AlignHCenter);
    m_oldInfoLabel = new QLabel(this);
    m_oldInfoLabel->setTextFormat(Qt::PlainText);
    m_oldInfoLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_oldInfoLabel->setWordWrap(true);
    oldRow->addWidget(m_oldIconLabel);
    oldRow->addWidget(m_oldInfoLabel, 1);
    mainLayout->addLayout(oldRow);

    auto *q2Label = new QLabel(tr("with this one?"), this);
    mainLayout->addWidget(q2Label);

    auto *newRow = new QHBoxLayout();
    newRow->setSpacing(12);
    m_newIconLabel = new QLabel(this);
    m_newIconLabel->setFixedSize(40, 40);
    m_newIconLabel->setAlignment(Qt::AlignTop | Qt::AlignHCenter);
    m_newInfoLabel = new QLabel(this);
    m_newInfoLabel->setTextFormat(Qt::PlainText);
    m_newInfoLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_newInfoLabel->setWordWrap(true);
    newRow->addWidget(m_newIconLabel);
    newRow->addWidget(m_newInfoLabel, 1);
    mainLayout->addLayout(newRow);

    auto *btnGrid = new QGridLayout();
    btnGrid->setSpacing(8);

    m_yesBtn = new QPushButton(tr("&Yes"), this);
    m_yesAllBtn = new QPushButton(tr("Yes to &All"), this);
    m_autoRenameBtn = new QPushButton(tr("A&uto Rename"), this);
    m_noBtn = new QPushButton(tr("&No"), this);
    m_noAllBtn = new QPushButton(tr("No to A&ll"), this);
    m_cancelBtn = new QPushButton(tr("&Cancel"), this);

    m_yesBtn->setDefault(true);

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
                                   bool isExistingFile,
                                   QLabel *iconLabel,
                                   QLabel *infoLabel)
{
    const int slashPos = path.lastIndexOf(QLatin1Char('/'));
    const QString dirPart = (slashPos >= 0) ? path.left(slashPos + 1) : QString();
    const QString filePart = (slashPos >= 0) ? path.mid(slashPos + 1) : path;

    QStringList lines;
    lines << reduceDisplayString(dirPart);
    lines << reduceDisplayString(filePart);
    lines << (sizeDefined ? formatDetailedBytes(size) : QString());
    if (mtimeDefined && mtime.isValid())
    {
        lines << (tr("Modified: ")
                  + Z7Qt::formatDateTime(mtime, Z7Qt::TimestampPrecision::Seconds));
    }
    infoLabel->setText(lines.join(QLatin1Char('\n')));

    QFileIconProvider iconProvider;
    QIcon icon;
    if (isExistingFile && QFileInfo::exists(path))
        icon = iconProvider.icon(QFileInfo(path));
    else
        icon = iconProvider.icon(isFolder ? QFileIconProvider::Folder : QFileIconProvider::File);
    iconLabel->setPixmap(icon.pixmap(32, 32));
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
