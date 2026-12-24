#ifndef Z7FM_TEXT_VIEWER_EDITOR_DIALOG_H
#define Z7FM_TEXT_VIEWER_EDITOR_DIALOG_H

#include <QDialog>
#include <QString>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;

namespace SevenZip {
namespace FM {

/// Built-in viewer/editor fallback when no external Viewer/Editor is configured in Options -> Editor.
/// Supports View (read-only) and Edit (writable) modes, word wrap, find text, and hex preview for binary files.
class TextViewerEditorDialog : public QDialog
{
    Q_OBJECT

public:
    explicit TextViewerEditorDialog(const QString &filePath,
                                    bool editable,
                                    QWidget *parent = nullptr);

    bool wasSaved() const { return m_wasSaved; }

protected:
    void closeEvent(QCloseEvent *event) override;

private slots:
    void onSave();
    void onFindNext();
    void onToggleHex(bool checked);
    void onToggleWrap(bool checked);

private:
    bool loadFile(bool forceHex);
    bool saveFile();

    QString m_filePath;
    bool m_editable = false;
    bool m_wasSaved = false;
    bool m_isBinary = false;
    QByteArray m_rawBytes;

    QPlainTextEdit *m_edit = nullptr;
    QLineEdit *m_findEdit = nullptr;
    QCheckBox *m_wrapCheck = nullptr;
    QCheckBox *m_hexCheck = nullptr;
    QPushButton *m_saveBtn = nullptr;
    QLabel *m_statusLabel = nullptr;
};

} // namespace FM
} // namespace SevenZip

#endif // Z7FM_TEXT_VIEWER_EDITOR_DIALOG_H
