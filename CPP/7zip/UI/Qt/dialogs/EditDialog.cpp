#include "EditDialog.h"
#include "DialogUtils.h"

#include <QDialogButtonBox>
#include <QPlainTextEdit>
#include <QVBoxLayout>

namespace SevenZip {
namespace UI {

EditDialog::EditDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Edit"));
    setModal(true);
    resize(560, 400);
    applySevenZipIcon(this);

    auto *layout = new QVBoxLayout(this);
    m_edit = new QPlainTextEdit(this);
    m_edit->setReadOnly(true);
    m_edit->setFont(monospaceFont());
    layout->addWidget(m_edit);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::accept);
    layout->addWidget(buttons);
}

void EditDialog::setTitle(const QString &title)
{
    setWindowTitle(title);
}

void EditDialog::setText(const QString &text)
{
    m_edit->setPlainText(text);
}

QString EditDialog::text() const
{
    return m_edit->toPlainText();
}

void EditDialog::setReadOnly(bool readOnly)
{
    m_edit->setReadOnly(readOnly);
}

bool EditDialog::isReadOnly() const
{
    return m_edit->isReadOnly();
}

} // namespace UI
} // namespace SevenZip
