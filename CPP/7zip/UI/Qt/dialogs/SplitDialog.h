#pragma once

#include "core/CoreTypes.h"

#include <QDialog>
#include <QList>
#include <QString>
#include <QStringList>

class QComboBox;

namespace SevenZip {
namespace UI {

/// Split File dialog matching upstream CPP/7zip/UI/FileManager/SplitDialog.
class SplitDialog : public QDialog
{
    Q_OBJECT

public:
    explicit SplitDialog(QWidget *parent = nullptr);
    ~SplitDialog() override = default;

    void setFilePath(const QString &filePath);
    void setOutputDir(const QString &outputDir);
    void setPathHistory(const QStringList &history);

    QString outputDir() const;
    QList<quint64> volumeSizes() const { return m_volumeSizes; }
    Core::SplitOptions splitOptions() const;

private slots:
    void onBrowseDir();
    void onAccepted();

private:
    QString m_filePath;
    QComboBox *m_pathCombo = nullptr;
    QComboBox *m_volumeCombo = nullptr;
    QList<quint64> m_volumeSizes;
};

} // namespace UI
} // namespace SevenZip
