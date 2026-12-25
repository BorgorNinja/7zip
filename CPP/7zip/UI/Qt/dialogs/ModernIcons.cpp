// SPDX-License-Identifier: LGPL-2.1-or-later
// Copyright (C) 2026 7-Zip Qt6 Linux Port contributors
// Added 2026-12-24: Pure-Qt6Gui QPainter vector icon rendering.

#include "ModernIcons.h"

#include <QColor>
#include <QFont>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRectF>
#include <QSet>

#include <functional>

namespace SevenZip {
namespace UI {

namespace {

QPixmap renderAtScale(int logicalSize, qreal dpr, const std::function<void(QPainter &, qreal)> &fn)
{
    const int px = qMax(1, qRound(logicalSize * dpr));
    QPixmap pm(px, px);
    pm.fill(Qt::transparent);
    pm.setDevicePixelRatio(dpr);

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    fn(p, static_cast<qreal>(logicalSize));
    p.end();
    return pm;
}

QIcon makeMultiSizeIcon(const QList<int> &sizes, const std::function<void(QPainter &, qreal)> &fn)
{
    QIcon icon;
    for (int sz : sizes)
    {
        icon.addPixmap(renderAtScale(sz, 1.0, fn));
        icon.addPixmap(renderAtScale(sz, 2.0, fn));
    }
    return icon;
}

void drawArchiveBoxBase(QPainter &p, const QColor &boxFill, const QColor &boxStroke, const QColor &bandColor)
{
    // Normalized 24x24 coordinate system
    QPainterPath body;
    body.addRoundedRect(QRectF(2.5, 4.5, 19.0, 16.0), 3.0, 3.0);
    p.setPen(QPen(boxStroke, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(boxFill);
    p.drawPath(body);

    // Lid line
    p.setPen(QPen(boxStroke, 1.35, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(3.2, 9.2), QPointF(20.8, 9.2));

    // Subtle zipper / clasp band in center
    p.setPen(Qt::NoPen);
    p.setBrush(bandColor);
    p.drawRoundedRect(QRectF(10.5, 5.2, 3.0, 7.2), 1.0, 1.0);
}

void drawSymlinkBadge(QPainter &p)
{
    p.save();
    p.setPen(QPen(QColor(QStringLiteral("#FFFFFF")), 1.2));
    p.setBrush(QColor(QStringLiteral("#0EA5E9")));
    p.drawRoundedRect(QRectF(1.0, 14.0, 8.5, 8.5), 2.5, 2.5);

    p.setPen(QPen(QColor(QStringLiteral("#FFFFFF")), 1.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    QPainterPath arrow;
    arrow.moveTo(3.2, 20.0);
    arrow.quadTo(3.4, 16.5, 7.2, 16.5);
    p.drawPath(arrow);
    p.drawLine(QPointF(5.5, 15.0), QPointF(7.4, 16.5));
    p.drawLine(QPointF(5.5, 18.0), QPointF(7.4, 16.5));
    p.restore();
}

void drawLockBadge(QPainter &p)
{
    p.save();
    p.setPen(QPen(QColor(QStringLiteral("#FFFFFF")), 1.1));
    p.setBrush(QColor(QStringLiteral("#F59E0B")));
    p.drawRoundedRect(QRectF(14.0, 13.5, 9.0, 9.5), 2.5, 2.5);

    p.setPen(QPen(QColor(QStringLiteral("#FFFFFF")), 1.3, Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    p.drawArc(QRectF(16.5, 15.0, 4.0, 3.6), 0, 180 * 16);
    p.setBrush(QColor(QStringLiteral("#FFFFFF")));
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(QRectF(15.9, 17.4, 5.2, 3.8), 1.0, 1.0);
    p.restore();
}

bool isArchiveExt(const QString &ext)
{
    static const QSet<QString> kArc = {
        QStringLiteral("7z"), QStringLiteral("zip"), QStringLiteral("rar"),
        QStringLiteral("tar"), QStringLiteral("gz"), QStringLiteral("tgz"),
        QStringLiteral("bz2"), QStringLiteral("tbz2"), QStringLiteral("xz"),
        QStringLiteral("txz"), QStringLiteral("zst"), QStringLiteral("tzst"),
        QStringLiteral("lzma"), QStringLiteral("cab"), QStringLiteral("iso"),
        QStringLiteral("wim"), QStringLiteral("deb"), QStringLiteral("rpm"),
        QStringLiteral("apk"), QStringLiteral("jar"), QStringLiteral("war"),
        QStringLiteral("xpi"), QStringLiteral("arj"), QStringLiteral("lzh"),
        QStringLiteral("cpio"), QStringLiteral("squashfs"), QStringLiteral("img"),
        QStringLiteral("vhd"), QStringLiteral("vmdk"), QStringLiteral("dmg"),
        QStringLiteral("xar"), QStringLiteral("msi"), QStringLiteral("001")
    };
    return kArc.contains(ext);
}

bool isCodeExt(const QString &ext)
{
    static const QSet<QString> kCode = {
        QStringLiteral("c"), QStringLiteral("cc"), QStringLiteral("cpp"),
        QStringLiteral("cxx"), QStringLiteral("h"), QStringLiteral("hpp"),
        QStringLiteral("py"), QStringLiteral("js"), QStringLiteral("ts"),
        QStringLiteral("jsx"), QStringLiteral("tsx"), QStringLiteral("rs"),
        QStringLiteral("go"), QStringLiteral("java"), QStringLiteral("kt"),
        QStringLiteral("sh"), QStringLiteral("bash"), QStringLiteral("zsh"),
        QStringLiteral("css"), QStringLiteral("scss"), QStringLiteral("html"),
        QStringLiteral("htm"), QStringLiteral("pro"), QStringLiteral("pri"),
        QStringLiteral("cmake"), QStringLiteral("qml"), QStringLiteral("sql")
    };
    return kCode.contains(ext);
}

bool isDataOrTextExt(const QString &ext)
{
    static const QSet<QString> kText = {
        QStringLiteral("txt"), QStringLiteral("md"), QStringLiteral("markdown"),
        QStringLiteral("log"), QStringLiteral("json"), QStringLiteral("yaml"),
        QStringLiteral("yml"), QStringLiteral("xml"), QStringLiteral("toml"),
        QStringLiteral("ini"), QStringLiteral("conf"), QStringLiteral("cfg"),
        QStringLiteral("csv"), QStringLiteral("tsv"), QStringLiteral("rst")
    };
    return kText.contains(ext);
}

bool isImageExt(const QString &ext)
{
    static const QSet<QString> kImg = {
        QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"),
        QStringLiteral("gif"), QStringLiteral("webp"), QStringLiteral("svg"),
        QStringLiteral("bmp"), QStringLiteral("ico"), QStringLiteral("tiff")
    };
    return kImg.contains(ext);
}

bool isBinaryExt(const QString &ext)
{
    static const QSet<QString> kBin = {
        QStringLiteral("bin"), QStringLiteral("dat"), QStringLiteral("so"),
        QStringLiteral("dll"), QStringLiteral("exe"), QStringLiteral("a"),
        QStringLiteral("o"), QStringLiteral("appimage"), QStringLiteral("run"),
        QStringLiteral("elf"), QStringLiteral("out")
    };
    return kBin.contains(ext);
}

QColor archiveAccentForExt(const QString &ext)
{
    if (ext == QLatin1String("7z") || ext == QLatin1String("001"))
        return QColor(QStringLiteral("#2563EB"));
    if (ext == QLatin1String("zip") || ext == QLatin1String("jar"))
        return QColor(QStringLiteral("#4F46E5"));
    if (ext == QLatin1String("rar"))
        return QColor(QStringLiteral("#9333EA"));
    if (ext == QLatin1String("tar") || ext == QLatin1String("gz") || ext == QLatin1String("tgz")
        || ext == QLatin1String("xz") || ext == QLatin1String("zst") || ext == QLatin1String("bz2"))
        return QColor(QStringLiteral("#0D9488"));
    if (ext == QLatin1String("deb") || ext == QLatin1String("rpm") || ext == QLatin1String("apk"))
        return QColor(QStringLiteral("#D97706"));
    if (ext == QLatin1String("iso") || ext == QLatin1String("wim") || ext == QLatin1String("dmg"))
        return QColor(QStringLiteral("#7C3AED"));
    return QColor(QStringLiteral("#3B82F6"));
}

} // namespace

QPixmap ModernIcons::sevenZipEmblemPixmap(int logicalSize, bool dark)
{
    return renderAtScale(logicalSize, 2.0, [dark](QPainter &p, qreal sz) {
        p.scale(sz / 32.0, sz / 32.0);

        // Rounded outer tile with cobalt-slate gradient
        QPainterPath tile;
        tile.addRoundedRect(QRectF(1.5, 1.5, 29.0, 29.0), 7.0, 7.0);
        QLinearGradient grad(0.0, 1.5, 32.0, 30.5);
        grad.setColorAt(0.0, QColor(QStringLiteral("#2563EB")));
        grad.setColorAt(0.55, QColor(QStringLiteral("#1E3A8A")));
        grad.setColorAt(1.0, QColor(QStringLiteral("#0F172A")));
        p.setPen(QPen(QColor(dark ? QStringLiteral("#60A5FA") : QStringLiteral("#1D4ED8")), 1.1));
        p.setBrush(grad);
        p.drawPath(tile);

        // Subtle top gloss strip
        QPainterPath gloss;
        gloss.addRoundedRect(QRectF(3.0, 2.6, 26.0, 6.0), 4.0, 4.0);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 28));
        p.drawPath(gloss);

        // Bold geometric "7"
        QPainterPath seven;
        seven.moveTo(6.2, 8.2);
        seven.lineTo(17.8, 8.2);
        seven.lineTo(17.8, 10.6);
        seven.lineTo(11.6, 24.0);
        seven.lineTo(8.1, 24.0);
        seven.lineTo(14.0, 11.1);
        seven.lineTo(6.2, 11.1);
        seven.closeSubpath();
        p.setBrush(QColor(QStringLiteral("#FFFFFF")));
        p.drawPath(seven);

        // Accent pill with crisp "ZIP" / "z"
        QPainterPath zPill;
        zPill.addRoundedRect(QRectF(16.6, 16.0, 11.2, 9.2), 2.8, 2.8);
        p.setBrush(QColor(QStringLiteral("#38BDF8")));
        p.drawPath(zPill);

        QFont f(QStringLiteral("Sans"), 7, QFont::Bold);
        f.setPixelSize(7);
        f.setBold(true);
        p.setFont(f);
        p.setPen(QColor(QStringLiteral("#0F172A")));
        p.drawText(QRectF(16.6, 16.0, 11.2, 9.2), Qt::AlignCenter, QStringLiteral("Z"));
    });
}

QIcon ModernIcons::sevenZipAppIcon(bool dark)
{
    QIcon icon;
    for (int sz : {16, 24, 32, 48, 64})
        icon.addPixmap(sevenZipEmblemPixmap(sz, dark));
    return icon;
}

QIcon ModernIcons::toolbarIcon(ToolbarActionIcon action, bool dark)
{
    return makeMultiSizeIcon({16, 24, 32, 48}, [action, dark](QPainter &p, qreal sz) {
        p.scale(sz / 24.0, sz / 24.0);

        const QColor boxFill = dark ? QColor(QStringLiteral("#263244")) : QColor(QStringLiteral("#EFF4FA"));
        const QColor boxStroke = dark ? QColor(QStringLiteral("#64748B")) : QColor(QStringLiteral("#475569"));
        const QColor bandColor = dark ? QColor(QStringLiteral("#475569")) : QColor(QStringLiteral("#CBD5E1"));

        switch (action)
        {
        case ToolbarActionIcon::Add:
        {
            drawArchiveBoxBase(p, boxFill, boxStroke, bandColor);
            // Emerald '+' badge in bottom-right
            p.setPen(QPen(dark ? QColor(QStringLiteral("#1B212B")) : QColor(QStringLiteral("#FFFFFF")), 1.4));
            p.setBrush(QColor(QStringLiteral("#10B981")));
            p.drawEllipse(QRectF(12.2, 12.2, 10.2, 10.2));
            p.setPen(QPen(QColor(QStringLiteral("#FFFFFF")), 1.85, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(17.3, 14.6), QPointF(17.3, 20.0));
            p.drawLine(QPointF(14.6, 17.3), QPointF(20.0, 17.3));
            break;
        }
        case ToolbarActionIcon::Extract:
        {
            // Open archive box lower half + upward cobalt arrow
            QPainterPath box;
            box.addRoundedRect(QRectF(3.0, 11.0, 18.0, 10.0), 2.8, 2.8);
            p.setPen(QPen(boxStroke, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(boxFill);
            p.drawPath(box);

            // Cobalt circular badge / arrow popping up
            p.setPen(QPen(QColor(QStringLiteral("#2563EB")), 2.1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawLine(QPointF(12.0, 15.8), QPointF(12.0, 3.8));
            p.drawLine(QPointF(7.8, 7.8), QPointF(12.0, 3.5));
            p.drawLine(QPointF(16.2, 7.8), QPointF(12.0, 3.5));
            break;
        }
        case ToolbarActionIcon::Test:
        {
            // Shield / verified archive icon
            QPainterPath shield;
            shield.moveTo(12.0, 2.4);
            shield.lineTo(20.0, 5.4);
            shield.lineTo(20.0, 11.4);
            shield.quadTo(20.0, 17.6, 12.0, 21.4);
            shield.quadTo(4.0, 17.6, 4.0, 11.4);
            shield.lineTo(4.0, 5.4);
            shield.closeSubpath();

            p.setPen(QPen(dark ? QColor(QStringLiteral("#22D3EE")) : QColor(QStringLiteral("#0891B2")), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(dark ? QColor(QStringLiteral("#13313A")) : QColor(QStringLiteral("#ECFEFF")));
            p.drawPath(shield);

            p.setPen(QPen(dark ? QColor(QStringLiteral("#22D3EE")) : QColor(QStringLiteral("#0891B2")), 2.1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawLine(QPointF(8.3, 12.1), QPointF(11.0, 14.8));
            p.drawLine(QPointF(11.0, 14.8), QPointF(16.2, 9.0));
            break;
        }
        case ToolbarActionIcon::Copy:
        {
            const QColor indigo = dark ? QColor(QStringLiteral("#818CF8")) : QColor(QStringLiteral("#4F46E5"));
            const QColor backFill = dark ? QColor(QStringLiteral("#222B3B")) : QColor(QStringLiteral("#EEF2FF"));
            const QColor frontFill = dark ? QColor(QStringLiteral("#2A3548")) : QColor(QStringLiteral("#FFFFFF"));

            p.setPen(QPen(indigo, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(backFill);
            p.drawRoundedRect(QRectF(7.2, 3.0, 13.0, 14.5), 2.5, 2.5);

            p.setBrush(frontFill);
            p.drawRoundedRect(QRectF(3.8, 6.8, 13.0, 14.5), 2.5, 2.5);

            p.setPen(QPen(indigo, 1.35, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(6.8, 11.2), QPointF(13.8, 11.2));
            p.drawLine(QPointF(6.8, 14.4), QPointF(13.8, 14.4));
            p.drawLine(QPointF(6.8, 17.6), QPointF(11.2, 17.6));
            break;
        }
        case ToolbarActionIcon::Move:
        {
            const QColor sky = dark ? QColor(QStringLiteral("#38BDF8")) : QColor(QStringLiteral("#0284C7"));
            // Source subtle sheet on left + bold arrow right
            p.setPen(QPen(boxStroke, 1.45, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(boxFill);
            p.drawRoundedRect(QRectF(2.8, 5.2, 9.2, 13.6), 2.2, 2.2);

            p.setPen(QPen(sky, 2.1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawLine(QPointF(9.5, 12.0), QPointF(20.5, 12.0));
            p.drawLine(QPointF(15.6, 7.2), QPointF(20.8, 12.0));
            p.drawLine(QPointF(15.6, 16.8), QPointF(20.8, 12.0));
            break;
        }
        case ToolbarActionIcon::Delete:
        {
            const QColor red = dark ? QColor(QStringLiteral("#F87171")) : QColor(QStringLiteral("#DC2626"));
            const QColor fill = dark ? QColor(QStringLiteral("#381E24")) : QColor(QStringLiteral("#FEF2F2"));
            p.setPen(QPen(red, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            // Lid
            p.drawLine(QPointF(4.2, 6.6), QPointF(19.8, 6.6));
            p.drawRoundedRect(QRectF(9.2, 3.6, 5.6, 3.0), 1.2, 1.2);
            // Can body
            QPainterPath bin;
            bin.moveTo(6.0, 6.8);
            bin.lineTo(7.1, 19.6);
            bin.quadTo(7.2, 20.8, 8.6, 20.8);
            bin.lineTo(15.4, 20.8);
            bin.quadTo(16.8, 20.8, 16.9, 19.6);
            bin.lineTo(18.0, 6.8);
            bin.closeSubpath();
            p.setBrush(fill);
            p.drawPath(bin);
            // Inner ribs
            p.drawLine(QPointF(10.0, 10.2), QPointF(10.3, 17.4));
            p.drawLine(QPointF(14.0, 10.2), QPointF(13.7, 17.4));
            break;
        }
        case ToolbarActionIcon::Info:
        {
            const QColor accent = dark ? QColor(QStringLiteral("#60A5FA")) : QColor(QStringLiteral("#2563EB"));
            p.setPen(QPen(accent, 1.65));
            p.setBrush(dark ? QColor(QStringLiteral("#1D2E4D")) : QColor(QStringLiteral("#EFF6FF")));
            p.drawEllipse(QRectF(3.0, 3.0, 18.0, 18.0));

            p.setPen(Qt::NoPen);
            p.setBrush(accent);
            p.drawEllipse(QRectF(10.9, 6.6, 2.2, 2.2));
            p.drawRoundedRect(QRectF(10.9, 10.4, 2.2, 7.2), 1.0, 1.0);
            break;
        }
        }
    });
}

QIcon ModernIcons::navIcon(NavActionIcon action, bool dark)
{
    return makeMultiSizeIcon({16, 24, 32}, [action, dark](QPainter &p, qreal sz) {
        p.scale(sz / 24.0, sz / 24.0);
        const QColor fg = dark ? QColor(QStringLiteral("#E2E8F0")) : QColor(QStringLiteral("#334155"));
        const QColor muted = dark ? QColor(QStringLiteral("#94A3B8")) : QColor(QStringLiteral("#64748B"));
        const QColor accent = dark ? QColor(QStringLiteral("#60A5FA")) : QColor(QStringLiteral("#2563EB"));

        switch (action)
        {
        case NavActionIcon::Up:
            p.setPen(QPen(fg, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawLine(QPointF(12.0, 19.0), QPointF(12.0, 5.5));
            p.drawLine(QPointF(6.5, 10.8), QPointF(12.0, 5.2));
            p.drawLine(QPointF(17.5, 10.8), QPointF(12.0, 5.2));
            break;

        case NavActionIcon::Home:
        {
            QPainterPath house;
            house.moveTo(3.5, 11.2);
            house.lineTo(12.0, 4.0);
            house.lineTo(20.5, 11.2);
            house.moveTo(6.0, 9.5);
            house.lineTo(6.0, 19.5);
            house.lineTo(18.0, 19.5);
            house.lineTo(18.0, 9.5);
            p.setPen(QPen(fg, 1.75, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            p.drawPath(house);
            p.drawRect(QRectF(10.0, 13.5, 4.0, 6.0));
            break;
        }
        case NavActionIcon::Computer:
            p.setPen(QPen(accent, 1.65, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(dark ? QColor(QStringLiteral("#1E293B")) : QColor(QStringLiteral("#EFF6FF")));
            p.drawRoundedRect(QRectF(3.0, 4.2, 18.0, 12.2), 2.2, 2.2);
            p.setPen(QPen(fg, 1.7, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(12.0, 16.5), QPointF(12.0, 19.5));
            p.drawLine(QPointF(7.5, 19.8), QPointF(16.5, 19.8));
            break;

        case NavActionIcon::Refresh:
            p.setPen(QPen(fg, 1.85, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            p.drawArc(QRectF(4.5, 4.5, 15.0, 15.0), 35 * 16, 285 * 16);
            p.drawLine(QPointF(16.8, 3.8), QPointF(19.6, 7.6));
            p.drawLine(QPointF(15.2, 8.6), QPointF(19.6, 7.6));
            break;

        case NavActionIcon::Folder:
        {
            QPainterPath f;
            f.moveTo(2.8, 6.2);
            f.quadTo(2.8, 4.8, 4.2, 4.8);
            f.lineTo(9.2, 4.8);
            f.lineTo(11.0, 6.8);
            f.lineTo(19.8, 6.8);
            f.quadTo(21.2, 6.8, 21.2, 8.2);
            f.lineTo(21.2, 17.8);
            f.quadTo(21.2, 19.2, 19.8, 19.2);
            f.lineTo(4.2, 19.2);
            f.quadTo(2.8, 19.2, 2.8, 17.8);
            f.closeSubpath();
            p.setPen(QPen(dark ? QColor(QStringLiteral("#60A5FA")) : QColor(QStringLiteral("#2563EB")), 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(QColor(dark ? QStringLiteral("#2563EB") : QStringLiteral("#60A5FA")));
            p.drawPath(f);
            // Subtle lighter front flap
            QPainterPath flap;
            flap.addRoundedRect(QRectF(3.2, 8.6, 17.6, 10.2), 1.8, 1.8);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(dark ? QStringLiteral("#3B82F6") : QStringLiteral("#93C5FD")));
            p.drawPath(flap);
            break;
        }
        case NavActionIcon::DriveRoot:
        case NavActionIcon::DriveDisk:
        case NavActionIcon::DriveRemovable:
        {
            const QColor stroke = (action == NavActionIcon::DriveRemovable) ? QColor(QStringLiteral("#10B981")) : muted;
            p.setPen(QPen(stroke, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(dark ? QColor(QStringLiteral("#222B38")) : QColor(QStringLiteral("#F1F5F9")));
            p.drawRoundedRect(QRectF(3.2, 6.2, 17.6, 11.6), 2.6, 2.6);
            p.drawLine(QPointF(3.6, 13.4), QPointF(20.4, 13.4));
            p.setBrush(accent);
            p.setPen(Qt::NoPen);
            p.drawEllipse(QRectF(15.8, 14.8, 2.2, 2.2));
            break;
        }
        case NavActionIcon::DualPane:
            p.setPen(QPen(fg, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(QRectF(3.0, 4.5, 18.0, 15.0), 2.2, 2.2);
            p.drawLine(QPointF(12.0, 4.8), QPointF(12.0, 19.2));
            break;

        case NavActionIcon::SinglePane:
            p.setPen(QPen(fg, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(QRectF(3.0, 4.5, 18.0, 15.0), 2.2, 2.2);
            break;

        case NavActionIcon::ThemeLight:
            p.setPen(QPen(QColor(QStringLiteral("#F59E0B")), 1.75, Qt::SolidLine, Qt::RoundCap));
            p.setBrush(QColor(QStringLiteral("#FBBF24")));
            p.drawEllipse(QRectF(8.0, 8.0, 8.0, 8.0));
            for (int a = 0; a < 8; ++a)
            {
                p.save();
                p.translate(12.0, 12.0);
                p.rotate(a * 45.0);
                p.drawLine(QPointF(0.0, -6.5), QPointF(0.0, -8.8));
                p.restore();
            }
            break;

        case NavActionIcon::ThemeDark:
        {
            QPainterPath moon;
            moon.moveTo(15.8, 4.6);
            moon.cubicTo(11.0, 5.2, 7.8, 9.6, 8.8, 14.4);
            moon.cubicTo(9.6, 18.2, 13.4, 20.6, 17.6, 19.6);
            moon.cubicTo(13.8, 19.0, 11.4, 15.6, 12.0, 11.4);
            moon.cubicTo(12.4, 8.4, 14.0, 6.2, 15.8, 4.6);
            p.setPen(QPen(QColor(QStringLiteral("#93C5FD")), 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(QColor(QStringLiteral("#60A5FA")));
            p.drawPath(moon);
            break;
        }
        case NavActionIcon::ThemeAuto:
            p.setPen(QPen(accent, 1.65));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(QRectF(4.0, 4.0, 16.0, 16.0));
            p.setPen(Qt::NoPen);
            p.setBrush(accent);
            p.drawPie(QRectF(4.0, 4.0, 16.0, 16.0), 90 * 16, 180 * 16);
            break;

        case NavActionIcon::Lock:
            p.setPen(QPen(QColor(QStringLiteral("#F59E0B")), 1.75, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            p.drawArc(QRectF(7.5, 3.8, 9.0, 8.0), 0, 180 * 16);
            p.setBrush(dark ? QColor(QStringLiteral("#3B2F18")) : QColor(QStringLiteral("#FEF3C7")));
            p.drawRoundedRect(QRectF(5.2, 10.2, 13.6, 10.4), 2.4, 2.4);
            p.setBrush(QColor(QStringLiteral("#F59E0B")));
            p.setPen(Qt::NoPen);
            p.drawEllipse(QRectF(10.7, 14.0, 2.6, 2.6));
            break;

        case NavActionIcon::Benchmark:
            p.setPen(QPen(accent, 1.75, Qt::SolidLine, Qt::RoundCap));
            p.setBrush(Qt::NoBrush);
            p.drawArc(QRectF(3.5, 4.5, 17.0, 17.0), -25 * 16, 230 * 16);
            p.drawLine(QPointF(12.0, 14.0), QPointF(16.6, 8.8));
            p.setBrush(accent);
            p.setPen(Qt::NoPen);
            p.drawEllipse(QRectF(10.4, 12.4, 3.2, 3.2));
            break;

        case NavActionIcon::Options:
            p.setPen(QPen(fg, 1.7));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(QRectF(8.6, 8.6, 6.8, 6.8));
            p.drawEllipse(QRectF(4.4, 4.4, 15.2, 15.2));
            break;

        case NavActionIcon::Search:
            p.setPen(QPen(muted, 1.8, Qt::SolidLine, Qt::RoundCap));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(QRectF(4.2, 4.2, 11.4, 11.4));
            p.drawLine(QPointF(14.0, 14.0), QPointF(19.6, 19.6));
            break;

        case NavActionIcon::Warning:
            p.setPen(QPen(QColor(QStringLiteral("#F59E0B")), 1.65, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(dark ? QColor(QStringLiteral("#3B2F18")) : QColor(QStringLiteral("#FEF3C7")));
            {
                QPainterPath tri;
                tri.moveTo(12.0, 3.6);
                tri.lineTo(20.6, 19.2);
                tri.lineTo(3.4, 19.2);
                tri.closeSubpath();
                p.drawPath(tri);
            }
            p.setPen(QPen(QColor(QStringLiteral("#D97706")), 1.8, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(12.0, 9.2), QPointF(12.0, 14.2));
            p.drawPoint(QPointF(12.0, 16.8));
            break;

        case NavActionIcon::Check:
            p.setPen(QPen(QColor(QStringLiteral("#10B981")), 2.1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawLine(QPointF(5.5, 12.5), QPointF(10.0, 17.0));
            p.drawLine(QPointF(10.0, 17.0), QPointF(18.8, 7.2));
            break;
        }
    });
}

QIcon ModernIcons::fileTypeIcon(const QString &extension,
                                bool isDir,
                                bool isSymLink,
                                bool isEncrypted,
                                bool dark)
{
    const QString ext = extension.trimmed().toLower();
    return makeMultiSizeIcon({16, 24, 32, 48}, [ext, isDir, isSymLink, isEncrypted, dark](QPainter &p, qreal sz) {
        p.scale(sz / 24.0, sz / 24.0);

        if (isDir)
        {
            QPainterPath f;
            f.moveTo(2.4, 6.2);
            f.quadTo(2.4, 4.6, 4.0, 4.6);
            f.lineTo(9.2, 4.6);
            f.lineTo(11.1, 6.7);
            f.lineTo(20.0, 6.7);
            f.quadTo(21.6, 6.7, 21.6, 8.3);
            f.lineTo(21.6, 18.2);
            f.quadTo(21.6, 19.6, 20.0, 19.6);
            f.lineTo(4.0, 19.6);
            f.quadTo(2.4, 19.6, 2.4, 18.2);
            f.closeSubpath();

            p.setPen(QPen(dark ? QColor(QStringLiteral("#60A5FA")) : QColor(QStringLiteral("#2563EB")), 1.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(QColor(dark ? QStringLiteral("#1D4ED8") : QStringLiteral("#3B82F6")));
            p.drawPath(f);

            QPainterPath flap;
            flap.addRoundedRect(QRectF(2.8, 8.5, 18.4, 10.6), 1.8, 1.8);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(dark ? QStringLiteral("#3B82F6") : QStringLiteral("#93C5FD")));
            p.drawPath(flap);
        }
        else if (isArchiveExt(ext))
        {
            const QColor accent = archiveAccentForExt(ext);
            const QColor fill = dark ? QColor(QStringLiteral("#222B3B")) : QColor(QStringLiteral("#F8FAFC"));

            QPainterPath box;
            box.addRoundedRect(QRectF(3.5, 3.2, 17.0, 17.6), 2.8, 2.8);
            p.setPen(QPen(accent, 1.45, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(fill);
            p.drawPath(box);

            // Zipper vertical dashes down top-center
            p.setPen(Qt::NoPen);
            p.setBrush(accent);
            for (int i = 0; i < 3; ++i)
            {
                const qreal y = 4.6 + i * 2.4;
                p.drawRect(QRectF((i % 2 == 0) ? 10.3 : 12.0, y, 1.7, 1.5));
            }

            // Bottom colored pill badge with extension text
            QPainterPath badge;
            badge.addRoundedRect(QRectF(4.8, 12.6, 14.4, 6.8), 1.8, 1.8);
            p.setBrush(accent);
            p.drawPath(badge);

            QString tag = ext.toUpper();
            if (tag.size() > 4)
                tag = tag.left(3);
            QFont f(QStringLiteral("Sans"));
            f.setPixelSize(tag.size() <= 2 ? 6 : 5);
            f.setBold(true);
            p.setFont(f);
            p.setPen(QColor(QStringLiteral("#FFFFFF")));
            p.drawText(QRectF(4.8, 12.4, 14.4, 7.0), Qt::AlignCenter, tag);
        }
        else
        {
            // Document base with folded top-right corner
            const QColor docFill = dark ? QColor(QStringLiteral("#232B38")) : QColor(QStringLiteral("#FFFFFF"));
            const QColor docStroke = dark ? QColor(QStringLiteral("#64748B")) : QColor(QStringLiteral("#94A3B8"));

            QPainterPath page;
            page.moveTo(4.5, 4.4);
            page.quadTo(4.5, 3.0, 5.9, 3.0);
            page.lineTo(14.5, 3.0);
            page.lineTo(19.5, 8.0);
            page.lineTo(19.5, 19.6);
            page.quadTo(19.5, 21.0, 18.1, 21.0);
            page.lineTo(5.9, 21.0);
            page.quadTo(4.5, 21.0, 4.5, 19.6);
            page.closeSubpath();

            p.setPen(QPen(docStroke, 1.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(docFill);
            p.drawPath(page);

            // Fold corner
            QPainterPath fold;
            fold.moveTo(14.5, 3.0);
            fold.lineTo(14.5, 8.0);
            fold.lineTo(19.5, 8.0);
            fold.closeSubpath();
            p.setBrush(dark ? QColor(QStringLiteral("#334155")) : QColor(QStringLiteral("#E2E8F0")));
            p.drawPath(fold);

            if (isImageExt(ext))
            {
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(QStringLiteral("#10B981")));
                QPainterPath mtn;
                mtn.moveTo(6.8, 17.8);
                mtn.lineTo(10.2, 12.6);
                mtn.lineTo(12.8, 15.6);
                mtn.lineTo(14.8, 13.4);
                mtn.lineTo(17.4, 17.8);
                mtn.closeSubpath();
                p.drawPath(mtn);
                p.setBrush(QColor(QStringLiteral("#F59E0B")));
                p.drawEllipse(QRectF(7.4, 9.2, 2.6, 2.6));
            }
            else if (isCodeExt(ext))
            {
                p.setPen(QPen(dark ? QColor(QStringLiteral("#818CF8")) : QColor(QStringLiteral("#4F46E5")), 1.45, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                p.drawLine(QPointF(9.6, 11.4), QPointF(7.4, 13.8));
                p.drawLine(QPointF(7.4, 13.8), QPointF(9.6, 16.2));
                p.drawLine(QPointF(14.4, 11.4), QPointF(16.6, 13.8));
                p.drawLine(QPointF(16.6, 13.8), QPointF(14.4, 16.2));
                p.drawLine(QPointF(12.8, 10.6), QPointF(11.2, 17.0));
            }
            else if (isBinaryExt(ext))
            {
                p.setPen(Qt::NoPen);
                p.setBrush(dark ? QColor(QStringLiteral("#94A3B8")) : QColor(QStringLiteral("#64748B")));
                p.drawRoundedRect(QRectF(7.4, 10.4, 9.2, 7.2), 1.4, 1.4);
                p.setBrush(docFill);
                p.drawRect(QRectF(9.2, 12.2, 2.0, 3.6));
                p.drawRect(QRectF(12.8, 12.2, 2.0, 3.6));
            }
            else if (isDataOrTextExt(ext) || !ext.isEmpty())
            {
                const QColor lineCol = (ext == QLatin1String("json") || ext == QLatin1String("yaml") || ext == QLatin1String("yml"))
                    ? QColor(QStringLiteral("#F59E0B"))
                    : (dark ? QColor(QStringLiteral("#60A5FA")) : QColor(QStringLiteral("#3B82F6")));
                p.setPen(QPen(lineCol, 1.45, Qt::SolidLine, Qt::RoundCap));
                p.drawLine(QPointF(7.5, 11.0), QPointF(15.6, 11.0));
                p.setPen(QPen(docStroke, 1.35, Qt::SolidLine, Qt::RoundCap));
                p.drawLine(QPointF(7.5, 14.0), QPointF(16.5, 14.0));
                p.drawLine(QPointF(7.5, 17.0), QPointF(13.2, 17.0));
            }
        }

        if (isSymLink)
            drawSymlinkBadge(p);
        if (isEncrypted)
            drawLockBadge(p);
    });
}

} // namespace UI
} // namespace SevenZip
