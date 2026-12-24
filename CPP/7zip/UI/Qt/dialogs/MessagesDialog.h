#pragma once

#include <QDialog>
#include <QString>
#include <QStringList>

class QTreeWidget;

namespace SevenZip {
namespace UI {

/// Diagnostic messages dialog matching upstream CPP/7zip/UI/FileManager/MessagesDialog.
class MessagesDialog : public QDialog
{
    Q_OBJECT

public:
    explicit MessagesDialog(QWidget *parent = nullptr);
    explicit MessagesDialog(const QStringList &messages, QWidget *parent = nullptr);
    ~MessagesDialog() override = default;

    void setMessages(const QStringList &messages);
    void addMessage(const QString &message);
    void clear();

private:
    QTreeWidget *m_tree = nullptr;
    int m_messageCount = 0;
};

} // namespace UI
} // namespace SevenZip
