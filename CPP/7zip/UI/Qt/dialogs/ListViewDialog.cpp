#include "ListViewDialog.h"
#include "DialogUtils.h"
#include "EditDialog.h"

#include <QDialogButtonBox>
#include <QHeaderView>
#include <QKeyEvent>
#include <QShortcut>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace SevenZip {
namespace UI {

ListViewDialog::ListViewDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("ListView"));
    setModal(true);
    resize(680, 440);
    setMinimumSize(560, 360);
    applySevenZipIcon(this);

    auto *layout = new QVBoxLayout(this);

    m_tree = new QTreeWidget(this);
    m_tree->setColumnCount(1);
    m_tree->setHeaderHidden(true);
    m_tree->setRootIsDecorated(false);
    m_tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_tree->setAllColumnsShowFocus(true);
    m_tree->setAlternatingRowColors(true);
    m_tree->header()->setStretchLastSection(true);
    layout->addWidget(m_tree, 1);

    m_buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(m_buttons, &QDialogButtonBox::accepted, this, &ListViewDialog::onAccepted);
    connect(m_buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(m_buttons);

    connect(m_tree, &QTreeWidget::itemActivated, this, &ListViewDialog::onItemActivated);

    auto *copyShortcut = new QShortcut(QKeySequence::Copy, m_tree);
    connect(copyShortcut, &QShortcut::activated, this, [this]() {
        copyTreeRowsToClipboard(m_tree, false);
    });
    auto *insShortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_Insert), m_tree);
    connect(insShortcut, &QShortcut::activated, this, [this]() {
        copyTreeRowsToClipboard(m_tree, false);
    });
    auto *selectAllShortcut = new QShortcut(QKeySequence::SelectAll, m_tree);
    connect(selectAllShortcut, &QShortcut::activated, this, [this]() {
        m_tree->selectAll();
    });
}

void ListViewDialog::setTitle(const QString &title)
{
    setWindowTitle(title);
}

void ListViewDialog::setNumColumns(int numColumns)
{
    m_numColumns = (numColumns >= 2) ? 2 : 1;
    m_tree->setColumnCount(m_numColumns);
    m_tree->setHeaderHidden(m_numColumns == 1 && m_headers.isEmpty());
    if (m_numColumns >= 2 && m_headers.isEmpty())
        m_tree->setHeaderLabels({tr("Property"), tr("Value")});
    else if (!m_headers.isEmpty())
        m_tree->setHeaderLabels(m_headers);
    rebuildItems();
}

void ListViewDialog::setHeaders(const QStringList &headers)
{
    m_headers = headers;
    if (!m_headers.isEmpty())
    {
        m_tree->setHeaderLabels(m_headers);
        m_tree->setHeaderHidden(false);
    }
}

void ListViewDialog::setStrings(const QStringList &strings)
{
    m_strings = strings;
    m_stringsWereChanged = false;
    rebuildItems();
}

void ListViewDialog::setValues(const QStringList &values)
{
    m_values = values;
    rebuildItems();
}

void ListViewDialog::setPairs(const QList<QPair<QString, QString>> &pairs)
{
    m_strings.clear();
    m_values.clear();
    m_strings.reserve(pairs.size());
    m_values.reserve(pairs.size());
    for (const auto &p : pairs)
    {
        m_strings.append(p.first);
        m_values.append(p.second);
    }
    m_stringsWereChanged = false;
    if (m_numColumns < 2)
        setNumColumns(2);
    else
        rebuildItems();
}

void ListViewDialog::clearItems()
{
    m_strings.clear();
    m_values.clear();
    m_tree->clear();
}

void ListViewDialog::setSelectFirst(bool selectFirst)
{
    m_selectFirst = selectFirst;
    if (m_selectFirst && m_tree->topLevelItemCount() > 0)
    {
        QTreeWidgetItem *first = m_tree->topLevelItem(0);
        m_tree->setCurrentItem(first);
        first->setSelected(true);
    }
}

void ListViewDialog::setCloseOnly(bool closeOnly)
{
    if (closeOnly)
        m_buttons->setStandardButtons(QDialogButtonBox::Close);
    else
        m_buttons->setStandardButtons(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
}

void ListViewDialog::rebuildItems()
{
    m_tree->clear();
    const int kMaxDisplayLen = 1024;
    for (int i = 0; i < m_strings.size(); ++i)
    {
        auto *item = new QTreeWidgetItem(m_tree);
        item->setText(0, m_strings.at(i));
        if (m_numColumns >= 2 && i < m_values.size())
        {
            const QString raw = m_values.at(i);
            QString display = raw;
            if (display.size() > kMaxDisplayLen)
                display = display.left(kMaxDisplayLen) + QStringLiteral(" ...");
            display.replace(QStringLiteral("\r\n"), QStringLiteral(" "));
            display.replace(QLatin1Char('\n'), QLatin1Char(' '));
            item->setText(1, display);
            item->setData(1, Qt::UserRole, raw);
        }
    }
    m_tree->resizeColumnToContents(0);
    if (m_numColumns >= 2)
    {
        if (m_tree->columnWidth(0) < 150)
            m_tree->setColumnWidth(0, 150);
    }
    if (m_selectFirst && m_tree->topLevelItemCount() > 0)
    {
        QTreeWidgetItem *first = m_tree->topLevelItem(0);
        m_tree->setCurrentItem(first);
        first->setSelected(true);
    }
}

void ListViewDialog::showSelectedItemDetails()
{
    const QList<QTreeWidgetItem *> sel = m_tree->selectedItems();
    if (sel.size() != 1)
        return;
    const int row = m_tree->indexOfTopLevelItem(sel.first());
    if (row < 0 || row >= m_strings.size())
        return;

    EditDialog dlg(this);
    if (m_numColumns == 1)
    {
        dlg.setText(m_strings.at(row));
    }
    else
    {
        dlg.setTitle(m_strings.at(row));
        if (row < m_values.size())
            dlg.setText(m_values.at(row));
    }
    dlg.exec();
}

void ListViewDialog::deleteSelectedItems()
{
    if (!m_deleteAllowed)
        return;
    const QList<QTreeWidgetItem *> sel = m_tree->selectedItems();
    if (sel.isEmpty())
        return;

    QList<int> rows;
    rows.reserve(sel.size());
    for (QTreeWidgetItem *item : sel)
    {
        const int idx = m_tree->indexOfTopLevelItem(item);
        if (idx >= 0)
            rows.append(idx);
    }
    std::sort(rows.begin(), rows.end(), std::greater<int>());
    for (int row : rows)
    {
        m_stringsWereChanged = true;
        delete m_tree->takeTopLevelItem(row);
        if (row < m_strings.size())
            m_strings.removeAt(row);
        if (row < m_values.size())
            m_values.removeAt(row);
    }
    m_tree->resizeColumnToContents(0);
}

void ListViewDialog::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Delete && m_deleteAllowed && m_tree->hasFocus())
    {
        deleteSelectedItems();
        return;
    }
    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
        && (event->modifiers() & Qt::AltModifier))
    {
        showSelectedItemDetails();
        return;
    }
    QDialog::keyPressEvent(event);
}

void ListViewDialog::onItemActivated(QTreeWidgetItem * /*item*/, int /*column*/)
{
    if (m_numColumns > 1)
        showSelectedItemDetails();
    else
        onAccepted();
}

void ListViewDialog::onAccepted()
{
    if (QTreeWidgetItem *cur = m_tree->currentItem())
        m_focusedItemIndex = m_tree->indexOfTopLevelItem(cur);
    else
        m_focusedItemIndex = -1;
    accept();
}

} // namespace UI
} // namespace SevenZip
