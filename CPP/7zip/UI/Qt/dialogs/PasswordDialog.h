#pragma once

#include <QDialog>
#include <QString>

class QCheckBox;
class QLabel;
class QLineEdit;

namespace SevenZip {
namespace UI {

/// Password prompt dialog matching upstream CPP/7zip/UI/FileManager/PasswordDialog.
class PasswordDialog : public QDialog
{
    Q_OBJECT

public:
    explicit PasswordDialog(QWidget *parent = nullptr);
    ~PasswordDialog() override = default;

    void setPassword(const QString &password);
    QString password() const;

    void setShowPassword(bool show);
    bool showPassword() const;

    void setPromptText(const QString &prompt);

    /// Convenience modal helper returning true if accepted.
    static bool getPassword(QWidget *parent,
                            QString &outPassword,
                            bool *inOutShowPassword = nullptr,
                            const QString &prompt = QString());

private slots:
    void onShowPasswordToggled(bool checked);

private:
    QLabel *m_promptLabel = nullptr;
    QLineEdit *m_passwordEdit = nullptr;
    QCheckBox *m_showCheck = nullptr;
};

} // namespace UI
} // namespace SevenZip
