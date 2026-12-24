#include "ComboDialog.h"
#include "DialogUtils.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QVBoxLayout>

namespace SevenZip {
namespace UI {

ComboDialog::ComboDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Combo"));
    setModal(true);
    setMinimumWidth(420);
    applySevenZipIcon(this);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(8);

    m_promptLabel = new QLabel(this);
    m_promptLabel->setWordWrap(true);
    layout->addWidget(m_promptLabel);

    m_combo = new QComboBox(this);
    m_combo->setEditable(true);
    m_combo->setInsertPolicy(QComboBox::NoInsert);
    m_promptLabel->setBuddy(m_combo);
    layout->addWidget(m_combo);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

void ComboDialog::setTitle(const QString &title)
{
    setWindowTitle(title);
}

void ComboDialog::setPrompt(const QString &prompt)
{
    m_promptLabel->setText(prompt);
}

void ComboDialog::setValue(const QString &value)
{
    m_combo->setEditText(value);
    if (QLineEdit *edit = m_combo->lineEdit())
        edit->selectAll();
}

QString ComboDialog::value() const
{
    return m_combo->currentText();
}

void ComboDialog::setItems(const QStringList &items)
{
    const QString current = m_combo->currentText();
    QStringList list = items;
    if (m_sorted)
        list.sort(Qt::CaseInsensitive);
    populateComboHistory(m_combo, current, list, list.size() + 1);
}

void ComboDialog::setSorted(bool sorted)
{
    m_sorted = sorted;
}

bool ComboDialog::promptText(QWidget *parent,
                             const QString &title,
                             const QString &prompt,
                             QString &inOutValue,
                             const QStringList &items)
{
    ComboDialog dlg(parent);
    dlg.setTitle(title);
    dlg.setPrompt(prompt);
    dlg.setItems(items);
    dlg.setValue(inOutValue);
    if (dlg.exec() != QDialog::Accepted)
        return false;
    inOutValue = dlg.value();
    return true;
}

} // namespace UI
} // namespace SevenZip
