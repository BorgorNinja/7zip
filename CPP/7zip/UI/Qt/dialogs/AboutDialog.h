#pragma once

#include <QDialog>

namespace SevenZip {
namespace UI {

/// About 7-Zip dialog matching upstream CPP/7zip/UI/FileManager/AboutDialog.
class AboutDialog : public QDialog
{
    Q_OBJECT

public:
    explicit AboutDialog(QWidget *parent = nullptr);
    ~AboutDialog() override = default;
};

} // namespace UI
} // namespace SevenZip
