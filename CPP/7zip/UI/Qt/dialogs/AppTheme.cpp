// SPDX-License-Identifier: LGPL-2.1-or-later
// Copyright (C) 2026 7-Zip Qt6 Linux Port contributors
// Added 2026-12-24: Modern Auto/Light/Dark Fusion palette and QSS theme support.

#include "AppTheme.h"

#include "../core/SettingsService.h"

#include <QAbstractButton>
#include <QApplication>
#include <QColor>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QPalette>
#include <QPen>
#include <QStandardPaths>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleHints>
#include <QWidget>

#include <functional>

namespace SevenZip {
namespace UI {

namespace {

ThemeMode s_mode = ThemeMode::Auto;
bool s_darkActive = false;
bool s_systemPaletteCaptured = false;
QPalette s_systemPalette;

struct ThemeAssets
{
    QString checkWhite;
    QString radioDot;
    QString chevronDown;
    QString chevronUp;
};

ThemeAssets ensureThemeAssets(bool dark)
{
    QString baseDir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
    if (baseDir.isEmpty())
        baseDir = QDir::tempPath();
    const QString dirPath = baseDir + QStringLiteral("/7zip-qt-assets-v1");
    QDir().mkpath(dirPath);

    auto writeIcon = [&](const QString &name, int px, const std::function<void(QPainter &)> &draw) -> QString {
        const QString filePath = dirPath + QLatin1Char('/') + name;
        if (!QFileInfo::exists(filePath))
        {
            QImage img(px, px, QImage::Format_ARGB32_Premultiplied);
            img.fill(Qt::transparent);
            QPainter p(&img);
            p.setRenderHint(QPainter::Antialiasing, true);
            draw(p);
            p.end();
            img.save(filePath, "PNG");
        }
        return QDir::fromNativeSeparators(filePath);
    };

    const QString checkWhite = writeIcon(QStringLiteral("check_white.png"), 24, [](QPainter &p) {
        p.setPen(QPen(QColor(QStringLiteral("#FFFFFF")), 2.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawLine(QPointF(5.5, 12.5), QPointF(10.0, 17.0));
        p.drawLine(QPointF(10.0, 17.0), QPointF(18.5, 7.2));
    });

    const QString radioDot = writeIcon(QStringLiteral("radio_dot.png"), 24, [](QPainter &p) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(QStringLiteral("#FFFFFF")));
        p.drawEllipse(QRectF(7.5, 7.5, 9.0, 9.0));
    });

    const QColor chevColor = dark ? QColor(QStringLiteral("#9CA3AF")) : QColor(QStringLiteral("#475569"));
    const QString suffix = dark ? QStringLiteral("_dark.png") : QStringLiteral("_light.png");

    const QString chevronDown = writeIcon(QStringLiteral("chevron_down") + suffix, 24, [chevColor](QPainter &p) {
        p.setPen(QPen(chevColor, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawLine(QPointF(6.5, 9.2), QPointF(12.0, 14.8));
        p.drawLine(QPointF(12.0, 14.8), QPointF(17.5, 9.2));
    });

    const QString chevronUp = writeIcon(QStringLiteral("chevron_up") + suffix, 24, [chevColor](QPainter &p) {
        p.setPen(QPen(chevColor, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawLine(QPointF(6.5, 14.8), QPointF(12.0, 9.2));
        p.drawLine(QPointF(12.0, 9.2), QPointF(17.5, 14.8));
    });

    return {checkWhite, radioDot, chevronDown, chevronUp};
}

void ensureSystemPaletteCaptured(const QApplication &app)
{
    if (!s_systemPaletteCaptured)
    {
        s_systemPalette = app.palette();
        s_systemPaletteCaptured = true;
    }
}

} // namespace

ThemeMode AppTheme::modeFromInt(int value)
{
    switch (value)
    {
    case 1:
        return ThemeMode::Light;
    case 2:
        return ThemeMode::Dark;
    case 0:
    default:
        return ThemeMode::Auto;
    }
}

int AppTheme::intFromMode(ThemeMode mode)
{
    return static_cast<int>(mode);
}

ThemeMode AppTheme::currentMode()
{
    return s_mode;
}

bool AppTheme::isDarkActive()
{
    return s_darkActive;
}

bool AppTheme::detectSystemDark(const QPalette &palette)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    if (const auto *hints = QGuiApplication::styleHints())
    {
        const Qt::ColorScheme scheme = hints->colorScheme();
        if (scheme == Qt::ColorScheme::Dark)
            return true;
        if (scheme == Qt::ColorScheme::Light)
            return false;
    }
#endif
    const QColor winBg = palette.color(QPalette::Window);
    const QColor baseBg = palette.color(QPalette::Base);
    return (winBg.lightness() < 128) || (baseBg.lightness() < 128);
}

QPalette AppTheme::buildPalette(bool dark)
{
    QPalette pal;
    if (dark)
    {
        const QColor window(QStringLiteral("#181B20"));
        const QColor surface(QStringLiteral("#20242B"));
        const QColor inputBg(QStringLiteral("#15181D"));
        const QColor altBase(QStringLiteral("#242932"));
        const QColor buttonBg(QStringLiteral("#2B313C"));
        const QColor text(QStringLiteral("#E5E9F0"));
        const QColor muted(QStringLiteral("#9CA3AF"));
        const QColor disabled(QStringLiteral("#64748B"));
        const QColor accent(QStringLiteral("#3B82F6"));
        const QColor link(QStringLiteral("#60A5FA"));

        pal.setColor(QPalette::Window, window);
        pal.setColor(QPalette::WindowText, text);
        pal.setColor(QPalette::Base, surface);
        pal.setColor(QPalette::AlternateBase, altBase);
        pal.setColor(QPalette::ToolTipBase, QColor(QStringLiteral("#111318")));
        pal.setColor(QPalette::ToolTipText, text);
        pal.setColor(QPalette::Text, text);
        pal.setColor(QPalette::PlaceholderText, muted);
        pal.setColor(QPalette::Button, buttonBg);
        pal.setColor(QPalette::ButtonText, text);
        pal.setColor(QPalette::BrightText, QColor(QStringLiteral("#FFFFFF")));
        pal.setColor(QPalette::Highlight, accent);
        pal.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#FFFFFF")));
        pal.setColor(QPalette::Link, link);
        pal.setColor(QPalette::LinkVisited, QColor(QStringLiteral("#93C5FD")));
        pal.setColor(QPalette::Light, QColor(QStringLiteral("#363D4A")));
        pal.setColor(QPalette::Midlight, QColor(QStringLiteral("#2D333E")));
        pal.setColor(QPalette::Mid, QColor(QStringLiteral("#242932")));
        pal.setColor(QPalette::Dark, QColor(QStringLiteral("#12151A")));
        pal.setColor(QPalette::Shadow, QColor(QStringLiteral("#0B0D10")));

        pal.setColor(QPalette::Disabled, QPalette::WindowText, disabled);
        pal.setColor(QPalette::Disabled, QPalette::Text, disabled);
        pal.setColor(QPalette::Disabled, QPalette::ButtonText, disabled);
        pal.setColor(QPalette::Disabled, QPalette::Base, inputBg);
        pal.setColor(QPalette::Disabled, QPalette::Button, QColor(QStringLiteral("#1F242B")));
    }
    else
    {
        const QColor window(QStringLiteral("#F4F6F9"));
        const QColor surface(QStringLiteral("#FFFFFF"));
        const QColor altBase(QStringLiteral("#F8FAFC"));
        const QColor buttonBg(QStringLiteral("#FFFFFF"));
        const QColor text(QStringLiteral("#0F172A"));
        const QColor muted(QStringLiteral("#64748B"));
        const QColor disabled(QStringLiteral("#94A3B8"));
        const QColor accent(QStringLiteral("#2563EB"));
        const QColor link(QStringLiteral("#2563EB"));

        pal.setColor(QPalette::Window, window);
        pal.setColor(QPalette::WindowText, text);
        pal.setColor(QPalette::Base, surface);
        pal.setColor(QPalette::AlternateBase, altBase);
        pal.setColor(QPalette::ToolTipBase, QColor(QStringLiteral("#0F172A")));
        pal.setColor(QPalette::ToolTipText, QColor(QStringLiteral("#F8FAFC")));
        pal.setColor(QPalette::Text, text);
        pal.setColor(QPalette::PlaceholderText, muted);
        pal.setColor(QPalette::Button, buttonBg);
        pal.setColor(QPalette::ButtonText, text);
        pal.setColor(QPalette::BrightText, QColor(QStringLiteral("#FFFFFF")));
        pal.setColor(QPalette::Highlight, accent);
        pal.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#FFFFFF")));
        pal.setColor(QPalette::Link, link);
        pal.setColor(QPalette::LinkVisited, QColor(QStringLiteral("#1D4ED8")));
        pal.setColor(QPalette::Light, QColor(QStringLiteral("#FFFFFF")));
        pal.setColor(QPalette::Midlight, QColor(QStringLiteral("#F1F5F9")));
        pal.setColor(QPalette::Mid, QColor(QStringLiteral("#CBD5E1")));
        pal.setColor(QPalette::Dark, QColor(QStringLiteral("#94A3B8")));
        pal.setColor(QPalette::Shadow, QColor(QStringLiteral("#64748B")));

        pal.setColor(QPalette::Disabled, QPalette::WindowText, disabled);
        pal.setColor(QPalette::Disabled, QPalette::Text, disabled);
        pal.setColor(QPalette::Disabled, QPalette::ButtonText, disabled);
        pal.setColor(QPalette::Disabled, QPalette::Base, QColor(QStringLiteral("#F1F5F9")));
        pal.setColor(QPalette::Disabled, QPalette::Button, QColor(QStringLiteral("#F8FAFC")));
    }
    return pal;
}

QString AppTheme::buildStyleSheet(bool dark)
{
    const QString winBg = dark ? QStringLiteral("#181B20") : QStringLiteral("#F4F6F9");
    const QString cardBg = dark ? QStringLiteral("#20242B") : QStringLiteral("#FFFFFF");
    const QString cardAlt = dark ? QStringLiteral("#252A33") : QStringLiteral("#F8FAFC");
    const QString inputBg = dark ? QStringLiteral("#15181D") : QStringLiteral("#FFFFFF");
    const QString hoverBg = dark ? QStringLiteral("#2D333E") : QStringLiteral("#F1F5F9");
    const QString pressedBg = dark ? QStringLiteral("#363D4A") : QStringLiteral("#E2E8F0");
    const QString border = dark ? QStringLiteral("#323946") : QStringLiteral("#E2E8F0");
    const QString inputBorder = dark ? QStringLiteral("#3B4352") : QStringLiteral("#CBD5E1");
    const QString subtleGrid = dark ? QStringLiteral("#2A303B") : QStringLiteral("#F1F5F9");
    const QString text = dark ? QStringLiteral("#E5E9F0") : QStringLiteral("#0F172A");
    const QString textMuted = dark ? QStringLiteral("#9CA3AF") : QStringLiteral("#475569");
    const QString textDisabled = dark ? QStringLiteral("#64748B") : QStringLiteral("#94A3B8");

    const QString accent = dark ? QStringLiteral("#3B82F6") : QStringLiteral("#2563EB");
    const QString accentHover = dark ? QStringLiteral("#2563EB") : QStringLiteral("#1D4ED8");
    const QString accentPressed = dark ? QStringLiteral("#1D4ED8") : QStringLiteral("#1E40AF");
    const QString accentSoft = dark ? QStringLiteral("#1E293B") : QStringLiteral("#EFF6FF");
    const QString accentRowActive = dark ? QStringLiteral("#243B61") : QStringLiteral("#DBEAFE");
    const QString rowInactive = dark ? QStringLiteral("#2D333E") : QStringLiteral("#E2E8F0");
    const QString rowAlt = dark ? QStringLiteral("#232831") : QStringLiteral("#F8FAFC");

    const QString danger = dark ? QStringLiteral("#EF4444") : QStringLiteral("#DC2626");
    const QString dangerHover = dark ? QStringLiteral("#DC2626") : QStringLiteral("#B91C1C");

    const QString badgeArchiveBg = dark ? QStringLiteral("#1E3A8A") : QStringLiteral("#DBEAFE");
    const QString badgeArchiveFg = dark ? QStringLiteral("#93C5FD") : QStringLiteral("#1D4ED8");
    const QString badgeFsBg = dark ? QStringLiteral("#27303F") : QStringLiteral("#F1F5F9");
    const QString badgeFsFg = dark ? QStringLiteral("#CBD5E1") : QStringLiteral("#475569");

    const QString scrollHandle = dark ? QStringLiteral("#475569") : QStringLiteral("#CBD5E1");
    const QString scrollHover = dark ? QStringLiteral("#64748B") : QStringLiteral("#94A3B8");

    QString qss = QStringLiteral(R"QSS(
* {
    outline: none;
}

QMainWindow, QDialog {
    background-color: %1;
    color: %2;
}

QDialogButtonBox {
    dialogbuttonbox-buttons-have-icons: 0;
}

QLabel {
    color: %2;
    background-color: transparent;
}

QLabel[muted="true"] {
    color: %3;
}

QLabel[mono="true"] {
    font-family: "JetBrains Mono", "DejaVu Sans Mono", "Liberation Mono", monospace;
}

QFrame#sectionDivider {
    background-color: %4;
    max-height: 1px;
    min-height: 1px;
    border: none;
}

QFrame#dialogHeroCard,
QFrame#statsCard,
QFrame#compareCard {
    background-color: %5;
    border: 1px solid %4;
    border-radius: 10px;
}

QFrame#compareCard[winner="true"] {
    border: 1px solid %6;
    background-color: %7;
}

QGroupBox {
    background-color: %5;
    border: 1px solid %4;
    border-radius: 8px;
    margin-top: 22px;
    padding: 12px 10px 10px 10px;
    font-weight: 600;
    color: %2;
}

QGroupBox::title {
    subcontrol-origin: margin;
    subcontrol-position: top left;
    left: 6px;
    top: 2px;
    padding: 0 4px;
    color: %3;
    background-color: transparent;
}

QPushButton {
    background-color: %5;
    color: %2;
    border: 1px solid %8;
    border-radius: 6px;
    padding: 4px 12px;
    min-height: 22px;
    font-weight: 500;
}

QPushButton:hover {
    background-color: %9;
    border-color: %6;
}

QPushButton:pressed {
    background-color: %10;
}

QPushButton:disabled {
    background-color: %11;
    color: %12;
    border-color: %4;
}

QPushButton[primary="true"] {
    background-color: %6;
    color: #FFFFFF;
    border: 1px solid %6;
    font-weight: 600;
}

QPushButton[primary="true"]:hover {
    background-color: %13;
    border-color: %13;
}

QPushButton[primary="true"]:pressed {
    background-color: %14;
    border-color: %14;
}

QPushButton[primary="true"]:disabled {
    background-color: %8;
    border-color: %8;
    color: %12;
}

QPushButton[danger="true"] {
    background-color: %15;
    color: #FFFFFF;
    border: 1px solid %15;
    font-weight: 600;
}

QPushButton[danger="true"]:hover {
    background-color: %16;
    border-color: %16;
}

QPushButton[miniNav="true"],
QToolButton[miniNav="true"] {
    background-color: transparent;
    border: 1px solid transparent;
    border-radius: 6px;
    padding: 3px 6px;
    min-height: 20px;
    color: %2;
}

QPushButton[miniNav="true"]:hover,
QToolButton[miniNav="true"]:hover {
    background-color: %9;
    border-color: %4;
}

QPushButton[miniNav="true"]:pressed,
QToolButton[miniNav="true"]:pressed {
    background-color: %10;
}

QToolButton[miniNav="true"]:checked {
    background-color: %7;
    border-color: %6;
    color: %6;
}

QLineEdit,
QSpinBox,
QDoubleSpinBox,
QComboBox {
    background-color: %17;
    color: %2;
    border: 1px solid %8;
    border-radius: 6px;
    padding: 3px 8px;
    min-height: 22px;
    selection-background-color: %6;
    selection-color: #FFFFFF;
}

QLineEdit:hover,
QSpinBox:hover,
QDoubleSpinBox:hover,
QComboBox:hover {
    border-color: %3;
}

QLineEdit:focus,
QSpinBox:focus,
QDoubleSpinBox:focus,
QComboBox:focus {
    border: 1px solid %6;
}

QLineEdit:read-only {
    background-color: %11;
    color: %3;
}

QComboBox::drop-down {
    subcontrol-origin: padding;
    subcontrol-position: top right;
    width: 22px;
    border: none;
    background-color: transparent;
}

QSpinBox::up-button,
QDoubleSpinBox::up-button,
QSpinBox::down-button,
QDoubleSpinBox::down-button {
    background-color: transparent;
    border: none;
    width: 18px;
}

QSpinBox::up-button:hover,
QDoubleSpinBox::up-button:hover,
QSpinBox::down-button:hover,
QDoubleSpinBox::down-button:hover {
    background-color: %9;
}

QComboBox QAbstractItemView {
    background-color: %5;
    color: %2;
    border: 1px solid %8;
    selection-background-color: %18;
    selection-color: %2;
    padding: 2px;
}

QPlainTextEdit,
QTextEdit {
    background-color: %17;
    color: %2;
    border: 1px solid %8;
    border-radius: 6px;
    padding: 6px;
    selection-background-color: %6;
    selection-color: #FFFFFF;
}

QPlainTextEdit:focus,
QTextEdit:focus {
    border: 1px solid %6;
}

QTabWidget::pane {
    background-color: %5;
    border: 1px solid %4;
    border-radius: 8px;
    top: -1px;
    padding: 6px;
}

QTabBar::tab {
    background-color: %11;
    color: %3;
    border: 1px solid %4;
    border-bottom: none;
    border-top-left-radius: 6px;
    border-top-right-radius: 6px;
    padding: 6px 13px;
    margin-right: 3px;
    font-weight: 500;
}

QTabBar::tab:hover {
    background-color: %9;
    color: %2;
}

QTabBar::tab:selected {
    background-color: %5;
    color: %6;
    border-color: %4;
    border-top: 2px solid %6;
    font-weight: 600;
}

QProgressBar {
    background-color: %11;
    color: %2;
    border: 1px solid %4;
    border-radius: 8px;
    min-height: 18px;
    text-align: center;
    font-weight: 600;
}

QProgressBar::chunk {
    background-color: %6;
    border-radius: 7px;
}

QMenuBar {
    background-color: %5;
    color: %2;
    border-bottom: 1px solid %4;
    padding: 2px 6px;
    spacing: 2px;
}

QMenuBar::item {
    background-color: transparent;
    padding: 5px 10px;
    border-radius: 5px;
}

QMenuBar::item:selected {
    background-color: %9;
}

QMenuBar::item:pressed {
    background-color: %10;
}

QMenu {
    background-color: %5;
    color: %2;
    border: 1px solid %8;
    border-radius: 8px;
    padding: 4px;
}

QMenu::item {
    padding: 5px 24px 5px 12px;
    border-radius: 5px;
}

QMenu::item:selected {
    background-color: %18;
    color: %2;
}

QMenu::item:disabled {
    color: %12;
}

QMenu::separator {
    height: 1px;
    background-color: %4;
    margin: 4px 8px;
}

QToolBar {
    background-color: %5;
    border: none;
    border-bottom: 1px solid %4;
    spacing: 4px;
    padding: 4px 8px;
}

QToolBar QToolButton {
    background-color: transparent;
    color: %2;
    border: 1px solid transparent;
    border-radius: 6px;
    padding: 4px 8px;
    font-weight: 500;
}

QToolBar QToolButton:hover {
    background-color: %9;
    border-color: %4;
}

QToolBar QToolButton:pressed {
    background-color: %10;
}

QToolBar QToolButton:disabled {
    color: %12;
}

QFrame#panelCard {
    background-color: %5;
    border: 1px solid %4;
    border-radius: 8px;
}

QFrame#panelCard[activePanel="true"] {
    border: 1px solid %6;
}

QWidget#panelHeaderBar {
    background-color: %11;
    border-bottom: 1px solid %4;
    border-top-left-radius: 7px;
    border-top-right-radius: 7px;
}

QWidget#panelHeaderBar[activePanel="true"] {
    background-color: %7;
    border-bottom: 1px solid %6;
}

QLabel#panelModeBadge {
    background-color: %19;
    color: %20;
    border-radius: 9px;
    padding: 2px 8px;
    font-size: 11px;
    font-weight: 600;
}

QLabel#panelModeBadge[modeType="archive"] {
    background-color: %21;
    color: %22;
}

QWidget#panelFooterBar {
    background-color: %11;
    border-top: 1px solid %4;
    border-bottom-left-radius: 7px;
    border-bottom-right-radius: 7px;
}

QLabel#panelFooterSeg {
    color: %3;
    font-size: 11px;
    padding: 1px 4px;
}

QFrame#panelFooterSep {
    background-color: %4;
    max-width: 1px;
    min-width: 1px;
    border: none;
}

QTreeView,
QListView,
QTableView {
    background-color: %5;
    alternate-background-color: %23;
    color: %2;
    border: 1px solid %4;
    border-radius: 6px;
    selection-background-color: %18;
    selection-color: %2;
    show-decoration-selected: 1;
}

QTreeView#panelTree,
QListView#panelList {
    border: none;
    border-radius: 0px;
}

QTreeView::item,
QListView::item {
    padding: 3px 6px;
    border: none;
}

QTreeView#panelTree[showGrid="true"]::item {
    border-right: 1px solid %24;
    border-bottom: 1px solid %24;
}

QTreeView::item:hover,
QListView::item:hover {
    background-color: %9;
}

QTreeView::item:selected,
QListView::item:selected {
    background-color: %18;
    color: %2;
}

QTreeView::item:selected:!active,
QListView::item:selected:!active {
    background-color: %25;
    color: %2;
}

QHeaderView {
    background-color: %11;
    border: none;
}

QHeaderView::section {
    background-color: %11;
    color: %3;
    border: none;
    border-right: 1px solid %4;
    border-bottom: 1px solid %4;
    padding: 5px 8px;
    font-weight: 600;
}

QHeaderView::section:hover {
    background-color: %9;
    color: %2;
}

QScrollBar:vertical {
    background-color: transparent;
    width: 10px;
    margin: 2px;
}

QScrollBar::handle:vertical {
    background-color: %26;
    border-radius: 4px;
    min-height: 24px;
}

QScrollBar::handle:vertical:hover {
    background-color: %27;
}

QScrollBar::add-line:vertical,
QScrollBar::sub-line:vertical,
QScrollBar::add-page:vertical,
QScrollBar::sub-page:vertical {
    background: none;
    height: 0px;
}

QScrollBar:horizontal {
    background-color: transparent;
    height: 10px;
    margin: 2px;
}

QScrollBar::handle:horizontal {
    background-color: %26;
    border-radius: 4px;
    min-width: 24px;
}

QScrollBar::handle:horizontal:hover {
    background-color: %27;
}

QScrollBar::add-line:horizontal,
QScrollBar::sub-line:horizontal,
QScrollBar::add-page:horizontal,
QScrollBar::sub-page:horizontal {
    background: none;
    width: 0px;
}

QSplitter {
    background-color: transparent;
}

QSplitter::handle,
QSplitter::handle:horizontal,
QSplitter::handle:vertical {
    background-color: transparent;
    border: none;
}

QSplitter::handle:hover {
    background-color: %4;
    border-radius: 2px;
}

QToolTip {
    background-color: %5;
    color: %2;
    border: 1px solid %8;
    border-radius: 6px;
    padding: 4px 8px;
}
)QSS")
        .arg(winBg,           // %1
             text,            // %2
             textMuted,       // %3
             border,          // %4
             cardBg,          // %5
             accent,          // %6
             accentSoft,      // %7
             inputBorder,     // %8
             hoverBg,         // %9
             pressedBg,       // %10
             cardAlt,         // %11
             textDisabled,    // %12
             accentHover,     // %13
             accentPressed,   // %14
             danger,          // %15
             dangerHover,     // %16
             inputBg,         // %17
             accentRowActive, // %18
             badgeFsBg,       // %19
             badgeFsFg,       // %20
             badgeArchiveBg,  // %21
             badgeArchiveFg,  // %22
             rowAlt,          // %23
             subtleGrid,      // %24
             rowInactive,     // %25
             scrollHandle,    // %26
             scrollHover);    // %27

    const ThemeAssets assets = ensureThemeAssets(dark);
    const QString controlsQss = QStringLiteral(R"QSS(
QCheckBox,
QRadioButton {
    color: %1;
    spacing: 7px;
    background-color: transparent;
    min-height: 20px;
}

QCheckBox:disabled,
QRadioButton:disabled {
    color: %2;
}

QCheckBox::indicator {
    width: 15px;
    height: 15px;
    border-radius: 4px;
    border: 1.5px solid %3;
    background-color: %4;
}

QCheckBox::indicator:hover {
    border-color: %5;
}

QCheckBox::indicator:checked {
    background-color: %5;
    border-color: %5;
    image: url("%6");
}

QCheckBox::indicator:checked:hover {
    background-color: %7;
    border-color: %7;
}

QCheckBox::indicator:disabled {
    background-color: %8;
    border-color: %9;
}

QRadioButton::indicator {
    width: 15px;
    height: 15px;
    border-radius: 8px;
    border: 1.5px solid %3;
    background-color: %4;
}

QRadioButton::indicator:hover {
    border-color: %5;
}

QRadioButton::indicator:checked {
    background-color: %5;
    border-color: %5;
    image: url("%10");
}

QRadioButton::indicator:disabled {
    background-color: %8;
    border-color: %9;
}

QComboBox::down-arrow {
    image: url("%11");
    width: 12px;
    height: 12px;
    margin-right: 5px;
}

QSpinBox::up-arrow,
QDoubleSpinBox::up-arrow {
    image: url("%12");
    width: 10px;
    height: 10px;
}

QSpinBox::down-arrow,
QDoubleSpinBox::down-arrow {
    image: url("%11");
    width: 10px;
    height: 10px;
}
)QSS")
        .arg(text,               // %1
             textDisabled,       // %2
             inputBorder,        // %3
             inputBg,            // %4
             accent,             // %5
             assets.checkWhite,  // %6
             accentHover,        // %7
             cardAlt,            // %8
             border,             // %9
             assets.radioDot,    // %10
             assets.chevronDown, // %11
             assets.chevronUp);  // %12

    qss += controlsQss;
    return qss;
}

void AppTheme::applyTheme(QApplication &app, ThemeMode mode)
{
    ensureSystemPaletteCaptured(app);

    if (QStyle *fusion = QStyleFactory::create(QStringLiteral("Fusion")))
        app.setStyle(fusion);

    s_mode = mode;
    switch (mode)
    {
    case ThemeMode::Light:
        s_darkActive = false;
        break;
    case ThemeMode::Dark:
        s_darkActive = true;
        break;
    case ThemeMode::Auto:
    default:
        s_darkActive = detectSystemDark(s_systemPalette);
        break;
    }

    app.setPalette(buildPalette(s_darkActive));
    app.setStyleSheet(buildStyleSheet(s_darkActive));

    const auto widgets = app.topLevelWidgets();
    for (QWidget *w : widgets)
    {
        if (w)
            repolishTree(w);
    }
}

void AppTheme::applySavedTheme(QApplication &app)
{
    const Core::FmViewSettings viewSettings = Core::SettingsService::instance().fmSettings();
    applyTheme(app, modeFromInt(viewSettings.uiTheme));
}

void AppTheme::markPrimaryButton(QAbstractButton *button)
{
    if (!button)
        return;
    button->setProperty("primary", true);
    repolish(button);
}

void AppTheme::markDangerButton(QAbstractButton *button)
{
    if (!button)
        return;
    button->setProperty("danger", true);
    repolish(button);
}

void AppTheme::markMiniNavButton(QAbstractButton *button)
{
    if (!button)
        return;
    button->setProperty("miniNav", true);
    repolish(button);
}

void AppTheme::repolish(QWidget *widget)
{
    if (!widget || !widget->style())
        return;
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->update();
}

void AppTheme::repolishTree(QWidget *root)
{
    if (!root)
        return;
    repolish(root);
    const auto children = root->findChildren<QWidget *>();
    for (QWidget *child : children)
    {
        repolish(child);
    }
}

} // namespace UI
} // namespace SevenZip
