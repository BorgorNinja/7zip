#pragma once

#include <QString>

class QAbstractButton;
class QApplication;
class QPalette;
class QWidget;

namespace SevenZip {
namespace UI {

enum class ThemeMode
{
    Auto = 0,
    Light = 1,
    Dark = 2
};

class AppTheme
{
public:
    static ThemeMode modeFromInt(int value);
    static int intFromMode(ThemeMode mode);

    static ThemeMode currentMode();
    static bool isDarkActive();
    static bool detectSystemDark(const QPalette &palette);

    static void applyTheme(QApplication &app, ThemeMode mode);
    static void applySavedTheme(QApplication &app);

    static void markPrimaryButton(QAbstractButton *button);
    static void markDangerButton(QAbstractButton *button);
    static void markMiniNavButton(QAbstractButton *button);
    static void repolish(QWidget *widget);
    static void repolishTree(QWidget *root);

    static QPalette buildPalette(bool dark);
    static QString buildStyleSheet(bool dark);
};

} // namespace UI
} // namespace SevenZip
