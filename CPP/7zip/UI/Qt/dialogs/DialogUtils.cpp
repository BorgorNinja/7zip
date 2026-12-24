#include "DialogUtils.h"

#include "common/FormatHelpers.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QMessageBox>
#include <QTreeWidget>
#include <QUrl>

namespace SevenZip {
namespace UI {

QIcon sevenZipWindowIcon()
{
    QIcon icon;
    const QString paths[] = {
        QStringLiteral(":/icons/7zip_16.png"),
        QStringLiteral(":/icons/7zip_32.png"),
        QStringLiteral(":/icons/7zip_48.png")
    };
    for (const QString &p : paths)
    {
        if (QFileInfo::exists(p))
            icon.addFile(p);
    }
    return icon;
}

void applySevenZipIcon(QDialog *dialog)
{
    if (!dialog)
        return;
    const QIcon icon = sevenZipWindowIcon();
    if (!icon.isNull())
        dialog->setWindowIcon(icon);
}

QFont monospaceFont()
{
    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    if (font.pointSize() <= 0)
        font.setPointSize(9);
    return font;
}

bool browseExistingDirectory(QWidget *parent,
                             const QString &title,
                             const QString &currentPath,
                             QString &selectedPath)
{
    QString startDir = currentPath.trimmed();
    if (!startDir.isEmpty() && !QFileInfo::exists(startDir))
    {
        const QFileInfo fi(startDir);
        startDir = fi.dir().absolutePath();
    }
    if (startDir.isEmpty() || !QFileInfo::exists(startDir))
        startDir = QDir::currentPath();

    const QString chosen = QFileDialog::getExistingDirectory(
        parent,
        title.isEmpty() ? QStringLiteral("Specify a location") : title,
        startDir,
        QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);

    if (chosen.isEmpty())
        return false;
    selectedPath = chosen;
    if (!selectedPath.endsWith(QLatin1Char('/')))
        selectedPath += QLatin1Char('/');
    return true;
}

bool browseExistingFile(QWidget *parent,
                        const QString &title,
                        const QString &currentPath,
                        const QString &filter,
                        QString &selectedPath)
{
    QString startPath = currentPath.trimmed();
    if (startPath.isEmpty())
        startPath = QDir::currentPath();
    const QString chosen = QFileDialog::getOpenFileName(parent, title, startPath, filter);
    if (chosen.isEmpty())
        return false;
    selectedPath = chosen;
    return true;
}

void populateComboHistory(QComboBox *combo,
                          const QString &currentText,
                          const QStringList &history,
                          int maxItems)
{
    if (!combo)
        return;
    combo->blockSignals(true);
    combo->clear();
    int added = 0;
    for (const QString &item : history)
    {
        if (item.isEmpty())
            continue;
        combo->addItem(item);
        if (++added >= maxItems)
            break;
    }
    combo->setCurrentIndex(-1);
    combo->setEditText(currentText);
    combo->blockSignals(false);
}

void addUniqueHistoryEntry(QStringList &history, const QString &entry, int maxItems)
{
    const QString trimmed = entry.trimmed();
    if (trimmed.isEmpty())
        return;
    history.removeAll(trimmed);
    history.prepend(trimmed);
    while (history.size() > maxItems)
        history.removeLast();
}

void copyTreeRowsToClipboard(QTreeWidget *tree, bool fallbackToAll)
{
    if (!tree)
        return;

    QList<QTreeWidgetItem *> items = tree->selectedItems();
    if (items.isEmpty() && fallbackToAll)
    {
        for (int i = 0; i < tree->topLevelItemCount(); ++i)
            items.append(tree->topLevelItem(i));
    }
    if (items.isEmpty())
        return;

    const int cols = tree->columnCount();
    QStringList lines;
    lines.reserve(items.size());
    for (QTreeWidgetItem *item : items)
    {
        if (cols >= 2)
        {
            const QString k = item->text(0);
            const QString v = item->data(1, Qt::UserRole).isValid()
                                  ? item->data(1, Qt::UserRole).toString()
                                  : item->text(1);
            if (k.isEmpty() && v.isEmpty())
                lines.append(QString());
            else if (v.isEmpty())
                lines.append(k);
            else
                lines.append(k + QStringLiteral(": ") + v);
        }
        else if (cols == 1)
        {
            lines.append(item->text(0));
        }
    }

    if (QClipboard *cb = QApplication::clipboard())
        cb->setText(lines.join(QLatin1Char('\n')) + QLatin1Char('\n'));
}

QString reduceDisplayString(const QString &text, int maxLen)
{
    QString s = text;
    if (maxLen > 8 && s.size() > maxLen)
    {
        const int half = maxLen / 2;
        s.replace(half, s.size() - maxLen, QStringLiteral(" ... "));
    }
    if (!s.isEmpty() && s.endsWith(QLatin1Char(' ')))
        s = QLatin1Char('"') + s + QLatin1Char('"');
    return s;
}

QString formatDetailedBytes(quint64 bytes)
{
    QString s = Z7Qt::formatSize(bytes) + QStringLiteral(" bytes");
    if (bytes >= (1ULL << 10))
    {
        quint64 val = bytes;
        QChar unit;
        if (bytes >= (10ULL << 30))
        {
            val >>= 30;
            unit = QLatin1Char('G');
        }
        else if (bytes >= (10ULL << 20))
        {
            val >>= 20;
            unit = QLatin1Char('M');
        }
        else
        {
            val >>= 10;
            unit = QLatin1Char('K');
        }
        s += QStringLiteral(" : %1 %2iB").arg(Z7Qt::formatNumber(val)).arg(unit);
    }
    return s;
}

QString formatMemorySize(quint64 bytes)
{
    if (bytes == static_cast<quint64>(-1))
        return QStringLiteral("?");
    quint64 v = bytes;
    const char *post = "MB";
    if (v <= (16ULL << 30))
    {
        v = (v + (1ULL << 20) - 1) >> 20;
        post = "MB";
    }
    else if (v <= (64ULL << 40))
    {
        v = (v + (1ULL << 30) - 1) >> 30;
        post = "GB";
    }
    else
    {
        v = (v + (1ULL << 40) - 1) >> 40;
        post = "TB";
    }
    return QStringLiteral("%1 %2").arg(Z7Qt::formatNumber(v), QLatin1String(post));
}

QString stripMnemonic(const QString &text)
{
    QString out = text;
    out.remove(QLatin1Char('&'));
    return out;
}

void showErrorBox(QWidget *parent, const QString &message, const QString &title)
{
    QMessageBox::critical(parent, title, message);
}

void showHelpTopic(QWidget *parent, const QString &topicPath, const QString &summaryText)
{
    if (!summaryText.isEmpty())
    {
        QMessageBox msg(parent);
        msg.setWindowTitle(QStringLiteral("7-Zip Help"));
        msg.setIcon(QMessageBox::Information);
        msg.setText(summaryText);
        msg.setInformativeText(QStringLiteral("Online documentation: https://www.7-zip.org/"));
        msg.addButton(QMessageBox::Ok);
        msg.exec();
        return;
    }

    const QUrl url(QStringLiteral("https://www.7-zip.org/") + topicPath);
    if (!QDesktopServices::openUrl(url))
    {
        QMessageBox::information(
            parent,
            QStringLiteral("7-Zip Help"),
            QStringLiteral("Documentation URL:\n%1").arg(url.toString()));
    }
}

} // namespace UI
} // namespace SevenZip
