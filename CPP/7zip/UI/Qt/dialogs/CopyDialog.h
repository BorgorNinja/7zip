#pragma once

#include <QDialog>
#include <QString>
#include <QStringList>

class QComboBox;
class QLabel;

namespace SevenZip {
namespace UI {

/// Copy / Move / Combine destination dialog matching upstream CPP/7zip/UI/FileManager/CopyDialog.
class CopyDialog : public QDialog
{
    Q_OBJECT

public:
    explicit CopyDialog(QWidget *parent = nullptr);
    ~CopyDialog() override = default;

    void setTitle(const QString &title);
    void setPrompt(const QString &prompt);
    void setValue(const QString &value);
    QString value() const;

    void setHistory(const QStringList &history);
    void setInfoText(const QString &info);

private slots:
    void onBrowse();

private:
    QLabel *m_promptLabel = nullptr;
    QComboBox *m_pathCombo = nullptr;
    QLabel *m_infoLabel = nullptr;
};

} // namespace UI
} // namespace SevenZip
