#include "MessagesDialog.h"
#include "DialogUtils.h"

#include <QDialogButtonBox>
#include <QHeaderView>
#include <QKeySequence>
#include <QShortcut>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace SevenZip {
namespace UI {

MessagesDialog::MessagesDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("7-Zip: Diagnostic messages"));
    setModal(true);
    resize(660, 300);
    setMinimumSize(560, 260);
    applySevenZipIcon(this);

    auto *layout = new QVBoxLayout(this);

    m_tree = new QTreeWidget(this);
    m_tree->setColumnCount(2);
    m_tree->setHeaderLabels({QString(), tr("Message")});
    m_tree->setRootIsDecorated(false);
    m_tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_tree->setAllColumnsShowFocus(true);
    m_tree->header()->setStretchLastSection(true);
    m_tree->header()->resizeSection(0, 48);
    layout->addWidget(m_tree, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::accept);
    layout->addWidget(buttons);

    auto *copyShortcut = new QShortcut(QKeySequence::Copy, m_tree);
    connect(copyShortcut, &QShortcut::activated, this, [this]() {
        copyTreeRowsToClipboard(m_tree, true);
    });
    auto *selectAllShortcut = new QShortcut(QKeySequence::SelectAll, m_tree);
    connect(selectAllShortcut, &QShortcut::activated, this, [this]() {
        m_tree->selectAll();
    });
}

MessagesDialog::MessagesDialog(const QStringList &messages, QWidget *parent)
    : MessagesDialog(parent)
{
    setMessages(messages);
}

void MessagesDialog::setMessages(const QStringList &messages)
{
    clear();
    for (const QString &msg : messages)
        addMessage(msg);
}

void MessagesDialog::addMessage(const QString &message)
{
    const QStringList lines = message.split(QLatin1Char('\n'));
    bool first = true;
    for (const QString &line : lines)
    {
        auto *item = new QTreeWidgetItem(m_tree);
        item->setText(0, first ? QString::number(m_messageCount) : QString());
        item->setText(1, line);
        first = false;
    }
    ++m_messageCount;
    m_tree->resizeColumnToContents(0);
}

void MessagesDialog::clear()
{
    m_tree->clear();
    m_messageCount = 0;
}

} // namespace UI
} // namespace SevenZip
