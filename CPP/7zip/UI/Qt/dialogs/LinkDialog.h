#pragma once

#include <QDialog>
#include <QString>

class QComboBox;
class QLabel;
class QPushButton;
class QRadioButton;

namespace SevenZip {
namespace UI {

/// Hard/Symbolic Link dialog matching upstream CPP/7zip/UI/FileManager/LinkDialog.
class LinkDialog : public QDialog
{
    Q_OBJECT

public:
    explicit LinkDialog(QWidget *parent = nullptr);
    ~LinkDialog() override = default;

    void setPaths(const QString &curDirPrefix,
                  const QString &filePath,
                  const QString &anotherPanelPath = QString());

    QString linkFrom() const;
    QString linkTo() const;
    bool isSymbolicLink() const;

private slots:
    void onBrowseFrom();
    void onBrowseTo();
    void onLinkClicked();

private:
    void inspectFilePath();

    QString m_curDirPrefix;
    QString m_filePath;
    QString m_anotherPath;

    QComboBox *m_fromCombo = nullptr;
    QComboBox *m_toCombo = nullptr;
    QLabel *m_currentTargetLabel = nullptr;

    QRadioButton *m_hardRadio = nullptr;
    QRadioButton *m_symFileRadio = nullptr;
    QRadioButton *m_symDirRadio = nullptr;
    QRadioButton *m_junctionRadio = nullptr;
    QRadioButton *m_wslRadio = nullptr;
};

} // namespace UI
} // namespace SevenZip
