#pragma once

#include <QDialog>
#include <QString>

class QCheckBox;
class QLabel;
class QRadioButton;
class QSpinBox;

namespace SevenZip {
namespace UI {

/// Memory usage request dialog matching upstream CPP/7zip/UI/FileManager/MemDialog.
class MemDialog : public QDialog
{
    Q_OBJECT

public:
    explicit MemDialog(QWidget *parent = nullptr);
    ~MemDialog() override = default;

    void setParameters(quint32 requiredGB,
                       quint32 limitGB,
                       const QString &arcPath = QString(),
                       const QString &filePath = QString(),
                       bool testMode = false,
                       bool showRemember = true);

    bool remember() const;
    bool needSave() const;
    bool skipArchive() const;
    quint32 newLimitGB() const;

private:
    QLabel *m_messageLabel = nullptr;
    QCheckBox *m_saveLimitCheck = nullptr;
    QSpinBox *m_limitSpin = nullptr;
    QLabel *m_ramLabel = nullptr;
    QRadioButton *m_allowRadio = nullptr;
    QRadioButton *m_skipRadio = nullptr;
    QCheckBox *m_rememberCheck = nullptr;
};

} // namespace UI
} // namespace SevenZip
