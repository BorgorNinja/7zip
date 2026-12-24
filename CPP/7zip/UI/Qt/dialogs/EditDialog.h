#pragma once

#include <QDialog>
#include <QString>

class QPlainTextEdit;

namespace SevenZip {
namespace UI {

/// Multiline text viewer/editor dialog matching upstream CPP/7zip/UI/FileManager/EditDialog.
class EditDialog : public QDialog
{
    Q_OBJECT

public:
    explicit EditDialog(QWidget *parent = nullptr);
    ~EditDialog() override = default;

    void setTitle(const QString &title);
    void setText(const QString &text);
    QString text() const;

    void setReadOnly(bool readOnly);
    bool isReadOnly() const;

private:
    QPlainTextEdit *m_edit = nullptr;
};

} // namespace UI
} // namespace SevenZip
