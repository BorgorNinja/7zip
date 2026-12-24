#pragma once

#include "core/CoreTypes.h"

#include <QDialog>
#include <QString>

class QCheckBox;
class QComboBox;
class QLineEdit;

namespace SevenZip {
namespace UI {

/// Extract dialog matching upstream CPP/7zip/UI/GUI/ExtractDialog.
class ExtractDialog : public QDialog
{
    Q_OBJECT

public:
    explicit ExtractDialog(QWidget *parent = nullptr);
    ~ExtractDialog() override = default;

    void setArchivePath(const QString &archivePath);
    void setOptions(const Core::ExtractOptions &options);
    Core::ExtractOptions options() const { return m_options; }

    void setForcePathMode(bool force) { m_pathModeForce = force; }
    void setForceOverwriteMode(bool force) { m_overwriteModeForce = force; }

private slots:
    void onBrowsePath();
    void onSplitDestToggled(bool checked);
    void onShowPasswordToggled(bool checked);
    void onHelp();
    void onAccepted();

private:
    void loadFromSettings();
    void saveToSettings(const QString &finalPath);
    void splitPathToParts(const QString &dirPath, QString &outPrefix, QString &outName) const;

    Core::ExtractOptions m_options;
    QString m_archivePath;
    bool m_pathModeForce = false;
    bool m_overwriteModeForce = false;

    QComboBox *m_pathCombo = nullptr;
    QCheckBox *m_splitDestCheck = nullptr;
    QLineEdit *m_subDirEdit = nullptr;
    QComboBox *m_pathModeCombo = nullptr;
    QCheckBox *m_elimDupCheck = nullptr;
    QComboBox *m_overwriteModeCombo = nullptr;
    QLineEdit *m_passwordEdit = nullptr;
    QCheckBox *m_showPasswordCheck = nullptr;
    QCheckBox *m_ntSecurityCheck = nullptr;
};

} // namespace UI
} // namespace SevenZip
