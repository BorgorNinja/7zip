#include "PasswordDialog.h"
#include "DialogUtils.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QVBoxLayout>

namespace SevenZip {
namespace UI {

PasswordDialog::PasswordDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Enter password"));
    setModal(true);
    setMinimumWidth(360);
    applySevenZipIcon(this);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(10);

    m_promptLabel = new QLabel(tr("&Enter password:"), this);
    m_promptLabel->setWordWrap(true);
    layout->addWidget(m_promptLabel);

    m_passwordEdit = new QLineEdit(this);
    m_passwordEdit->setEchoMode(QLineEdit::Password);
    m_promptLabel->setBuddy(m_passwordEdit);
    layout->addWidget(m_passwordEdit);

    m_showCheck = new QCheckBox(tr("&Show password"), this);
    layout->addWidget(m_showCheck);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(m_showCheck, &QCheckBox::toggled, this, &PasswordDialog::onShowPasswordToggled);
    m_passwordEdit->setFocus();
}

void PasswordDialog::setPassword(const QString &password)
{
    m_passwordEdit->setText(password);
}

QString PasswordDialog::password() const
{
    return m_passwordEdit->text();
}

void PasswordDialog::setShowPassword(bool show)
{
    m_showCheck->setChecked(show);
    onShowPasswordToggled(show);
}

bool PasswordDialog::showPassword() const
{
    return m_showCheck->isChecked();
}

void PasswordDialog::setPromptText(const QString &prompt)
{
    if (prompt.isEmpty())
        m_promptLabel->setText(tr("&Enter password:"));
    else
        m_promptLabel->setText(prompt);
}

void PasswordDialog::onShowPasswordToggled(bool checked)
{
    m_passwordEdit->setEchoMode(checked ? QLineEdit::Normal : QLineEdit::Password);
}

bool PasswordDialog::getPassword(QWidget *parent,
                                 QString &outPassword,
                                 bool *inOutShowPassword,
                                 const QString &prompt)
{
    PasswordDialog dlg(parent);
    if (!prompt.isEmpty())
        dlg.setPromptText(prompt);
    if (!outPassword.isEmpty())
        dlg.setPassword(outPassword);
    if (inOutShowPassword)
        dlg.setShowPassword(*inOutShowPassword);

    if (dlg.exec() != QDialog::Accepted)
        return false;

    outPassword = dlg.password();
    if (inOutShowPassword)
        *inOutShowPassword = dlg.showPassword();
    return true;
}

} // namespace UI
} // namespace SevenZip
