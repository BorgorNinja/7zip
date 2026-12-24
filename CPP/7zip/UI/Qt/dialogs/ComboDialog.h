#pragma once

#include <QDialog>
#include <QString>
#include <QStringList>

class QComboBox;
class QLabel;

namespace SevenZip {
namespace UI {

/// Editable combo prompt dialog matching upstream CPP/7zip/UI/FileManager/ComboDialog.
class ComboDialog : public QDialog
{
    Q_OBJECT

public:
    explicit ComboDialog(QWidget *parent = nullptr);
    ~ComboDialog() override = default;

    void setTitle(const QString &title);
    void setPrompt(const QString &prompt);
    void setValue(const QString &value);
    QString value() const;

    void setItems(const QStringList &items);
    void setSorted(bool sorted);

    static bool promptText(QWidget *parent,
                           const QString &title,
                           const QString &prompt,
                           QString &inOutValue,
                           const QStringList &items = {});

private:
    QLabel *m_promptLabel = nullptr;
    QComboBox *m_combo = nullptr;
    bool m_sorted = false;
};

} // namespace UI
} // namespace SevenZip
