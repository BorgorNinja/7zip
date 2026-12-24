#pragma once

#include "core/CoreTypes.h"

#include <QDialog>

class QLabel;
class QPushButton;

namespace SevenZip {
namespace UI {

/// Confirm File Replace dialog matching upstream CPP/7zip/UI/FileManager/OverwriteDialog.
class OverwriteDialog : public QDialog
{
    Q_OBJECT

public:
    explicit OverwriteDialog(QWidget *parent = nullptr);
    explicit OverwriteDialog(const Core::OverwriteRequest &request, QWidget *parent = nullptr);
    ~OverwriteDialog() override = default;

    void setRequest(const Core::OverwriteRequest &request);
    void setShowExtraButtons(bool show);
    void setDefaultButtonIsNo(bool defaultNo);

    Core::OverwriteDecision decision() const { return m_decision; }

    static Core::OverwriteDecision ask(QWidget *parent,
                                       const Core::OverwriteRequest &request,
                                       bool showExtraButtons = true,
                                       bool defaultButtonIsNo = false);

private:
    void populateInfo(const QString &path,
                      quint64 size,
                      bool sizeDefined,
                      const QDateTime &mtime,
                      bool mtimeDefined,
                      bool isFolder,
                      bool isExistingFile,
                      QLabel *iconLabel,
                      QLabel *infoLabel);
    void finishWithDecision(Core::OverwriteDecision decision);

    Core::OverwriteDecision m_decision = Core::OverwriteDecision::Cancel;
    QLabel *m_oldIconLabel = nullptr;
    QLabel *m_oldInfoLabel = nullptr;
    QLabel *m_newIconLabel = nullptr;
    QLabel *m_newInfoLabel = nullptr;

    QPushButton *m_yesBtn = nullptr;
    QPushButton *m_yesAllBtn = nullptr;
    QPushButton *m_autoRenameBtn = nullptr;
    QPushButton *m_noBtn = nullptr;
    QPushButton *m_noAllBtn = nullptr;
    QPushButton *m_cancelBtn = nullptr;
};

} // namespace UI
} // namespace SevenZip
