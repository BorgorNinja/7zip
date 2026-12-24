#pragma once

#include <QDialog>
#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

class QDialogButtonBox;
class QTreeWidget;
class QTreeWidgetItem;

namespace SevenZip {
namespace UI {

/// 1- or 2-column list dialog matching upstream CPP/7zip/UI/FileManager/ListViewDialog.
class ListViewDialog : public QDialog
{
    Q_OBJECT

public:
    explicit ListViewDialog(QWidget *parent = nullptr);
    ~ListViewDialog() override = default;

    void setTitle(const QString &title);
    void setNumColumns(int numColumns);
    void setHeaders(const QStringList &headers);

    void setStrings(const QStringList &strings);
    void setValues(const QStringList &values);
    void setPairs(const QList<QPair<QString, QString>> &pairs);
    void clearItems();

    QStringList strings() const { return m_strings; }
    QStringList values() const { return m_values; }

    void setDeleteAllowed(bool allowed) { m_deleteAllowed = allowed; }
    void setSelectFirst(bool selectFirst);
    void setCloseOnly(bool closeOnly);

    bool stringsWereChanged() const { return m_stringsWereChanged; }
    int focusedItemIndex() const { return m_focusedItemIndex; }

protected:
    void keyPressEvent(QKeyEvent *event) override;

private slots:
    void onItemActivated(QTreeWidgetItem *item, int column);
    void onAccepted();

private:
    void rebuildItems();
    void showSelectedItemDetails();
    void deleteSelectedItems();

    QTreeWidget *m_tree = nullptr;
    QDialogButtonBox *m_buttons = nullptr;

    QStringList m_strings;
    QStringList m_values;
    QStringList m_headers;
    int m_numColumns = 1;
    bool m_deleteAllowed = false;
    bool m_selectFirst = false;
    bool m_stringsWereChanged = false;
    int m_focusedItemIndex = -1;
};

} // namespace UI
} // namespace SevenZip
