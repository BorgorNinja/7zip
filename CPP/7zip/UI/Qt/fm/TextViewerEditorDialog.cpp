// SPDX-License-Identifier: LGPL-2.1-or-later
// Copyright (C) 1999-2026 Igor Pavlov and Qt6 Linux Port contributors
// Modified 2026-12-24 / 2026-12-25: Qt6 GUI modernization, theming, and UI fixes.

#include "TextViewerEditorDialog.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTextDocument>
#include <QVBoxLayout>

namespace SevenZip {
namespace FM {

namespace {

QString formatHexDump(const QByteArray &data)
{
    static constexpr qsizetype kMaxHexBytes = 512 * 1024;
    const qsizetype limit = qMin(data.size(), kMaxHexBytes);
    QString out;
    out.reserve(static_cast<int>(limit * 4));
    for (qsizetype off = 0; off < limit; off += 16)
    {
        out += QStringLiteral("%1  ").arg(static_cast<quint64>(off), 8, 16, QLatin1Char('0')).toUpper();
        QString ascii;
        for (int i = 0; i < 16; ++i)
        {
            if (off + i < limit)
            {
                const unsigned char b = static_cast<unsigned char>(data.at(off + i));
                out += QStringLiteral("%1 ").arg(b, 2, 16, QLatin1Char('0')).toUpper();
                ascii += (b >= 32 && b < 127) ? QChar(b) : QLatin1Char('.');
            }
            else
            {
                out += QStringLiteral("   ");
                ascii += QLatin1Char(' ');
            }
            if (i == 7)
                out += QLatin1Char(' ');
        }
        out += QStringLiteral(" |%1|\n").arg(ascii);
    }
    if (data.size() > limit)
        out += QStringLiteral("\n... truncated (%1 bytes total) ...\n").arg(data.size());
    return out;
}

bool looksBinary(const QByteArray &data)
{
    const qsizetype checkLen = qMin(data.size(), qsizetype(8192));
    for (qsizetype i = 0; i < checkLen; ++i)
    {
        const unsigned char c = static_cast<unsigned char>(data.at(i));
        if (c == 0)
            return true;
    }
    return false;
}

} // namespace

TextViewerEditorDialog::TextViewerEditorDialog(const QString &filePath,
                                               bool editable,
                                               QWidget *parent)
    : QDialog(parent)
    , m_filePath(filePath)
    , m_editable(editable)
{
    const QFileInfo fi(filePath);
    setWindowTitle(QStringLiteral("%1 - %2")
                       .arg(m_editable ? QStringLiteral("Edit") : QStringLiteral("View"),
                            fi.fileName()));
    resize(780, 560);

    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(12, 12, 12, 12);
    mainLayout->setSpacing(10);

    auto *topCard = new QFrame(this);
    topCard->setObjectName(QStringLiteral("statsCard"));
    auto *topBar = new QHBoxLayout(topCard);
    topBar->setContentsMargins(10, 8, 10, 8);
    topBar->setSpacing(8);

    m_findEdit = new QLineEdit(topCard);
    m_findEdit->setPlaceholderText(QStringLiteral("Find text..."));
    auto *findBtn = new QPushButton(QStringLiteral("Find Next"), topCard);
    m_wrapCheck = new QCheckBox(QStringLiteral("Word wrap"), topCard);
    m_wrapCheck->setChecked(true);
    m_hexCheck = new QCheckBox(QStringLiteral("Hex"), topCard);

    topBar->addWidget(m_findEdit, 1);
    topBar->addWidget(findBtn);
    topBar->addWidget(m_wrapCheck);
    topBar->addWidget(m_hexCheck);
    mainLayout->addWidget(topCard);

    m_edit = new QPlainTextEdit(this);
    m_edit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_edit->setReadOnly(!m_editable);
    mainLayout->addWidget(m_edit, 1);

    auto *bottomBar = new QHBoxLayout();
    m_statusLabel = new QLabel(this);
    m_statusLabel->setProperty("muted", true);
    bottomBar->addWidget(m_statusLabel, 1);

    if (m_editable)
    {
        m_saveBtn = new QPushButton(QStringLiteral("Save"), this);
        m_saveBtn->setShortcut(QKeySequence::Save);
        m_saveBtn->setProperty("primary", true);
        bottomBar->addWidget(m_saveBtn);
        connect(m_saveBtn, &QPushButton::clicked, this, &TextViewerEditorDialog::onSave);
    }

    auto *closeBtn = new QPushButton(QStringLiteral("Close"), this);
    if (!m_editable)
        closeBtn->setProperty("primary", true);
    bottomBar->addWidget(closeBtn);
    mainLayout->addLayout(bottomBar);

    connect(findBtn, &QPushButton::clicked, this, &TextViewerEditorDialog::onFindNext);
    connect(m_findEdit, &QLineEdit::returnPressed, this, &TextViewerEditorDialog::onFindNext);
    connect(m_wrapCheck, &QCheckBox::toggled, this, &TextViewerEditorDialog::onToggleWrap);
    connect(m_hexCheck, &QCheckBox::toggled, this, &TextViewerEditorDialog::onToggleHex);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::close);

    loadFile(false);
}

bool TextViewerEditorDialog::loadFile(bool forceHex)
{
    QFile f(m_filePath);
    if (!f.open(QIODevice::ReadOnly))
    {
        QMessageBox::warning(this, QStringLiteral("7-Zip"),
                             QStringLiteral("Cannot open file:\n%1\n%2").arg(m_filePath, f.errorString()));
        return false;
    }

    static constexpr qint64 kMaxLoadBytes = 16LL * 1024 * 1024;
    m_rawBytes = f.read(kMaxLoadBytes);
    m_isBinary = looksBinary(m_rawBytes);

    const bool showHex = forceHex || m_isBinary;
    m_hexCheck->blockSignals(true);
    m_hexCheck->setChecked(showHex);
    m_hexCheck->blockSignals(false);

    if (showHex)
    {
        m_edit->setReadOnly(true);
        m_edit->setPlainText(formatHexDump(m_rawBytes));
        if (m_saveBtn)
            m_saveBtn->setEnabled(false);
    }
    else
    {
        m_edit->setReadOnly(!m_editable);
        m_edit->setPlainText(QString::fromUtf8(m_rawBytes));
        if (m_saveBtn)
            m_saveBtn->setEnabled(true);
    }
    m_edit->document()->setModified(false);

    QString status = QStringLiteral("%1 (%2 bytes)").arg(m_filePath).arg(f.size());
    if (f.size() > kMaxLoadBytes)
        status += QStringLiteral(" [preview truncated]");
    m_statusLabel->setText(status);
    return true;
}

bool TextViewerEditorDialog::saveFile()
{
    if (!m_editable || m_hexCheck->isChecked())
        return false;
    QFile f(m_filePath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        QMessageBox::critical(this, QStringLiteral("7-Zip"),
                              QStringLiteral("Cannot save file:\n%1\n%2").arg(m_filePath, f.errorString()));
        return false;
    }
    const QByteArray utf8 = m_edit->toPlainText().toUtf8();
    if (f.write(utf8) != utf8.size())
    {
        QMessageBox::critical(this, QStringLiteral("7-Zip"),
                              QStringLiteral("Failed writing file:\n%1").arg(m_filePath));
        return false;
    }
    f.close();
    m_rawBytes = utf8;
    m_edit->document()->setModified(false);
    m_wasSaved = true;
    return true;
}

void TextViewerEditorDialog::onSave()
{
    saveFile();
}

void TextViewerEditorDialog::onFindNext()
{
    const QString needle = m_findEdit->text();
    if (needle.isEmpty())
        return;
    if (!m_edit->find(needle))
    {
        QTextCursor cur = m_edit->textCursor();
        cur.movePosition(QTextCursor::Start);
        m_edit->setTextCursor(cur);
        m_edit->find(needle);
    }
}

void TextViewerEditorDialog::onToggleHex(bool checked)
{
    if (m_editable && m_edit->document()->isModified())
    {
        const auto res = QMessageBox::question(
            this, QStringLiteral("7-Zip"),
            QStringLiteral("Discard unsaved text edits and switch view mode?"),
            QMessageBox::Yes | QMessageBox::No);
        if (res != QMessageBox::Yes)
        {
            m_hexCheck->blockSignals(true);
            m_hexCheck->setChecked(!checked);
            m_hexCheck->blockSignals(false);
            return;
        }
    }

    if (checked)
    {
        m_edit->setReadOnly(true);
        m_edit->setPlainText(formatHexDump(m_rawBytes));
        if (m_saveBtn)
            m_saveBtn->setEnabled(false);
    }
    else
    {
        m_edit->setReadOnly(!m_editable);
        m_edit->setPlainText(QString::fromUtf8(m_rawBytes));
        if (m_saveBtn)
            m_saveBtn->setEnabled(true);
    }
    m_edit->document()->setModified(false);
}

void TextViewerEditorDialog::onToggleWrap(bool checked)
{
    m_edit->setLineWrapMode(checked ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
}

void TextViewerEditorDialog::closeEvent(QCloseEvent *event)
{
    if (m_editable && !m_hexCheck->isChecked() && m_edit->document()->isModified())
    {
        const auto res = QMessageBox::question(
            this, QStringLiteral("7-Zip"),
            QStringLiteral("File has unsaved changes. Save before closing?"),
            QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel);
        if (res == QMessageBox::Cancel)
        {
            event->ignore();
            return;
        }
        if (res == QMessageBox::Yes && !saveFile())
        {
            event->ignore();
            return;
        }
    }
    QDialog::closeEvent(event);
}

} // namespace FM
} // namespace SevenZip
