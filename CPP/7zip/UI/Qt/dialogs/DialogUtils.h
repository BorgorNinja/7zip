#pragma once

#include <QFont>
#include <QIcon>
#include <QString>
#include <QStringList>

class QAbstractItemView;
class QComboBox;
class QDialog;
class QTreeWidget;
class QWidget;

namespace SevenZip {
namespace UI {

/// Returns the standard 7-Zip window icon (falls back cleanly if resource not linked).
QIcon sevenZipWindowIcon();

/// Applies the 7-Zip window icon to a dialog.
void applySevenZipIcon(QDialog *dialog);

/// Returns a readable fixed-pitch font for logs and code/hash views.
QFont monospaceFont();

/// Opens a directory chooser starting from currentPath and updates combo/line edit text if accepted.
bool browseExistingDirectory(QWidget *parent,
                             const QString &title,
                             const QString &currentPath,
                             QString &selectedPath);

/// Opens an archive/file save dialog or file picker and returns chosen path.
bool browseExistingFile(QWidget *parent,
                        const QString &title,
                        const QString &currentPath,
                        const QString &filter,
                        QString &selectedPath);

/// Populates an editable QComboBox with history items while preserving the current text.
void populateComboHistory(QComboBox *combo,
                          const QString &currentText,
                          const QStringList &history,
                          int maxItems = 20);

/// Adds a unique string at the front of history (case-sensitive on Linux unless insensitive).
void addUniqueHistoryEntry(QStringList &history, const QString &entry, int maxItems = 20);

/// Copies selected rows (or all rows if fallbackToAll) from a 1- or 2-column QTreeWidget to clipboard.
void copyTreeRowsToClipboard(QTreeWidget *tree, bool fallbackToAll = false);

/// Elides the middle of a long path/filename segment similarly to upstream ReduceString.
QString reduceDisplayString(const QString &text, int maxLen = 72);

/// Formats a byte count like upstream AddSizeValue: "1 234 bytes : 1 KiB" (or just "123 bytes").
QString formatDetailedBytes(quint64 bytes);

/// Formats memory size in MiB/GiB/TiB matching upstream AddMemUsage.
QString formatMemorySize(quint64 bytes);

/// Strips '&' accelerator markers from a label/button string.
QString stripMnemonic(const QString &text);

/// Shows an error message box with title "7-Zip".
void showErrorBox(QWidget *parent, const QString &message, const QString &title = QStringLiteral("7-Zip"));

/// Shows a help topic dialog or opens online 7-Zip documentation.
void showHelpTopic(QWidget *parent, const QString &topicPath, const QString &summaryText = QString());

} // namespace UI
} // namespace SevenZip
