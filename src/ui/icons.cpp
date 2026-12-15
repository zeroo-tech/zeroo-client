#include "ui/icons.h"
#include "ui/theme.h"

#include <QPainter>
#include <QPainterPath>
#include <QGuiApplication>
#include <QScreen>
#include <QCoreApplication>
#include <QVector>
#include <QPolygonF>
#include <QLinearGradient>
#include <QRadialGradient>
#include <QtMath>

namespace zp {
namespace icons {

namespace {
ThemeTokens tokens() { return ThemeManager::instance().tokens(); }
} // namespace

QPixmap folderPixmap(const QColor &color, int size, bool empty)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal s = size;
    QPainterPath path;
    path.moveTo(s * 0.10, s * 0.26);
    path.lineTo(s * 0.40, s * 0.26);
    path.lineTo(s * 0.48, s * 0.36);
    path.lineTo(s * 0.90, s * 0.36);
    path.lineTo(s * 0.90, s * 0.80);
    path.lineTo(s * 0.10, s * 0.80);
    path.closeSubpath();

    if (empty) {
        // Hollow outline: an "empty" folder should not read as a filled one.
        QColor line = color;
        line.setAlpha(200);
        QPen pen(line, qMax(1.2, s * 0.08), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    } else {
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawPath(path);
    }
    return pm;
}

// Device: the "监控设备" glyph. This is a vector fallback used only when the
// Qt build cannot render the resource SVG (this project's custom Qt ships no
// SVG icon engine). Shapes mirror src/resources/device_ipc.svg 1:1 — brand-blue
// body with a lens cut-out, white status dot, blue lens barrel with a white
// inner ring and white centre — so the fallback is pixel-identical in design.
// `empty` (or offline) fades the whole glyph to read as empty / inactive.
QPixmap devicePixmap(const QColor &color, int size, bool empty)
{
    Q_UNUSED(color);
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    if (empty) {
        p.setOpacity(0.4);
    }

    const qreal s = size;
    const qreal k = s / 24.0;              // SVG design grid is 24x24
    const QColor blue = tokens().accent;   // 主品牌蓝（随主题切换）
    const QColor white(0xFF, 0xFF, 0xFF);
    auto P = [k](qreal x, qreal y) { return QPointF(x * k, y * k); };

    // Camera body (with a concave cut-out on the left for the lens).
    QPainterPath body;
    body.moveTo(P(12.5, 5));
    body.lineTo(P(16.7, 5));
    body.lineTo(P(17.8, 6.8));
    body.lineTo(P(20.0, 6.8));
    body.cubicTo(P(21.1, 6.8), P(22.0, 7.7), P(22.0, 8.8));
    body.lineTo(P(22.0, 17.2));
    body.cubicTo(P(22.0, 18.3), P(21.1, 19.2), P(20.0, 19.2));
    body.lineTo(P(12.5, 19.2));
    body.cubicTo(P(14.0, 17.8), P(15.0, 15.8), P(15.0, 13.5));
    body.cubicTo(P(15.0, 10.9), P(13.8, 8.6), P(11.9, 7.2));
    body.lineTo(P(12.5, 5));
    body.closeSubpath();
    p.setPen(Qt::NoPen);
    p.setBrush(blue);
    p.drawPath(body);

    // Status / shutter dot (top-right).
    p.setBrush(white);
    p.drawEllipse(P(19.2, 9.5), 1.0 * k, 1.0 * k);

    // Lens barrel protruding on the left.
    p.setBrush(blue);
    p.drawEllipse(P(8.5, 13.5), 6.2 * k, 6.2 * k);

    // White inner ring.
    p.setPen(QPen(white, 1.5 * k, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(P(8.5, 13.5), 4.1 * k, 4.1 * k);

    // White centre lens.
    p.setPen(Qt::NoPen);
    p.setBrush(white);
    p.drawEllipse(P(8.5, 13.5), 1.8 * k, 1.8 * k);

    return pm;
}

QPixmap cameraPixmap(const QColor &color, int size)
{
    // 线性相机图标（24 网格、1.8 描边），与全站 glyph 同一套语言：
    // 圆角机身 + 顶部取景凸起 + 圆形镜头。空窗格 / 无信号占位统一用它，
    // 不再用旧的实心块面画法（实心大图标在浅色空槽里显得又重又跳）。
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal k = size / 24.0;
    p.scale(k, k);

    QPen pen(color, 1.8);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    // 机身
    p.drawRoundedRect(QRectF(2.6, 7.2, 18.8, 12.4), 3.0, 3.0);
    // 顶部取景凸起
    QPainterPath hump;
    hump.moveTo(8.6, 7.2);
    hump.lineTo(9.8, 4.4);
    hump.lineTo(14.2, 4.4);
    hump.lineTo(15.4, 7.2);
    p.drawPath(hump);
    // 镜头
    p.drawEllipse(QPointF(12.0, 13.4), 3.4, 3.4);

    return pm;
}

// ---------------------------------------------------------------------------
// 目录树图标（20×20 设计网格，参考 zeroo 设备/通道图标规范）
// 统一“描边 + 低透明度淡填充”的线面结合风格；设备按形态分三类，
// 通道用青绿色区分于设备蓝；离线整体降对比 + 斜杠。
// ---------------------------------------------------------------------------

namespace {

// 把 20×20 设计坐标映射到目标像素尺寸。
struct Grid20 {
    qreal k;
    explicit Grid20(int size) : k(size / 20.0) {}
    QRectF r(qreal x, qreal y, qreal w, qreal h) const
    {
        return QRectF(x * k, y * k, w * k, h * k);
    }
    QPointF pt(qreal x, qreal y) const { return QPointF(x * k, y * k); }
    qreal len(qreal v) const { return v * k; }
};

QPen strokePen(const QColor &c, qreal width, const Grid20 &g)
{
    QPen pen(c, qMax(1.0, g.len(width)));
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    return pen;
}

QColor fillTint(const QColor &c, int alpha)
{
    QColor f = c;
    f.setAlpha(alpha);
    return f;
}

// 右下角在线/离线状态点（带底衬，避免与机身线条糊在一起）。
void drawStatusDot(QPainter &p, const Grid20 &g, const QColor &bg, bool online,
                   bool withBacking)
{
    const QPointF c = g.pt(16.6, 16.4);
    const qreal r = g.len(2.0);
    if (withBacking) {
        p.setPen(Qt::NoPen);
        p.setBrush(bg);
        p.drawEllipse(c, r * 1.7, r * 1.7);
    }
    p.setPen(Qt::NoPen);
    p.setBrush(online ? tokens().success : tokens().treeOffline);
    p.drawEllipse(c, r, r);
}

void drawOfflineSlash(QPainter &p, const Grid20 &g)
{
    p.setPen(strokePen(tokens().danger, 1.6, g));
    p.drawLine(g.pt(3.2, 16.4), g.pt(16.8, 3.6));
}

} // namespace

QPixmap folderGlyph(bool online, bool empty, int size)
{
    Q_UNUSED(online);
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    const Grid20 g(size);
    const QColor base = tokens().treeFolder;

    QPainterPath path;
    path.moveTo(g.pt(2.5, 5.8));
    path.lineTo(g.pt(7.6, 5.8));
    path.lineTo(g.pt(9.1, 7.7));
    path.lineTo(g.pt(17.0, 7.7));
    path.lineTo(g.pt(17.0, 14.6));
    path.lineTo(g.pt(2.5, 14.6));
    path.closeSubpath();
    // 圆角修正：用圆角矩形拼出文件夹轮廓，避免尖角。
    QPainterPath rounded;
    rounded.addRoundedRect(g.r(2.5, 5.2, 15.0, 9.8), g.len(1.6), g.len(1.6));
    QPainterPath tab;
    tab.addRoundedRect(g.r(2.5, 4.0, 6.6, 3.2), g.len(1.2), g.len(1.2));
    rounded = rounded.united(tab);

    p.setPen(strokePen(empty ? fillTint(base, 190) : base, 1.5, g));
    p.setBrush(empty ? QBrush(Qt::NoBrush) : QBrush(fillTint(base, 36)));
    p.drawPath(rounded);
    return pm;
}

QPixmap deviceGlyph(const QString &deviceType, bool online, bool empty, int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    const Grid20 g(size);

    const bool faded = empty || !online;

    // 形态映射（与平台 device_type 字典约定）：
    //   枪机      bullet / remote_ptz
    //   球机      dome / ptz / remote_dome / multi_panorama / multi_split（半球、多目同球机）
    //   NVR       nvr
    //   其它      other 及未识别类型 → 目录文件夹图标
    const QString t = deviceType.trimmed().toLower();
    enum Kind { Bullet, Ptz, Nvr, Folder } kind = Folder;
    if (t == QLatin1String("bullet") || t == QLatin1String("remote_ptz")) {
        kind = Bullet;
    } else if (t == QLatin1String("dome") || t == QLatin1String("ptz")
               || t == QLatin1String("remote_dome")
               || t == QLatin1String("multi_panorama") || t == QLatin1String("multi_split")) {
        kind = Ptz;
    } else if (t == QLatin1String("nvr")) {
        kind = Nvr;
    }

    if (kind == Folder) {
        // “其它”设备：沿用目录文件夹图标；离线时降对比 + 斜杠，右下标状态点。
        p.setOpacity(faded ? 0.5 : 1.0);
        p.drawPixmap(0, 0, folderGlyph(true, false, size));
        p.setOpacity(1.0);
        if (!online) {
            drawOfflineSlash(p, g);
        }
        drawStatusDot(p, g, tokens().bgPanel, online, true);
        return pm;
    }

    const QColor base = faded ? tokens().treeOffline : tokens().treeDevice;
    p.setOpacity(faded ? 0.55 : 1.0);

    const QBrush tint(fillTint(base, 34));
    switch (kind) {
    case Nvr: {
        const QPen pen = strokePen(base, 1.4, g);
        for (int i = 0; i < 2; ++i) {
            const qreal y = 3.6 + i * 6.6;
            p.setPen(pen);
            p.setBrush(tint);
            p.drawRoundedRect(g.r(2.6, y, 14.8, 5.0), g.len(1.2), g.len(1.2));
            p.setPen(Qt::NoPen);
            p.setBrush(base);
            p.drawEllipse(g.pt(5.3, y + 2.5), g.len(0.9), g.len(0.9));
            p.setPen(strokePen(base, 1.3, g));
            p.drawLine(g.pt(11.4, y + 2.5), g.pt(14.8, y + 2.5));
        }
        break;
    }
    case Ptz: {
        // 吸顶球机：顶盖横线 + 半球轮廓 + 中心镜头点。
        p.setPen(strokePen(base, 1.6, g));
        p.setBrush(Qt::NoBrush);
        p.drawLine(g.pt(3.0, 7.4), g.pt(17.0, 7.4));
        QPainterPath dome;
        dome.moveTo(g.pt(4.3, 7.4));
        dome.cubicTo(g.pt(4.3, 11.4), g.pt(6.9, 14.6), g.pt(10.0, 14.6));
        dome.cubicTo(g.pt(13.1, 14.6), g.pt(15.7, 11.4), g.pt(15.7, 7.4));
        p.setBrush(tint);
        p.drawPath(dome);
        p.setPen(Qt::NoPen);
        p.setBrush(base);
        p.drawEllipse(g.pt(10.0, 10.9), g.len(1.5), g.len(1.5));
        break;
    }
    case Bullet:
    default: {
        // 枪机：横置机身 + 右侧镜头锥 + 底部支架。
        p.setPen(strokePen(base, 1.5, g));
        p.setBrush(tint);
        p.drawRoundedRect(g.r(2.6, 5.4, 11.2, 6.6), g.len(1.5), g.len(1.5));
        QPainterPath hood;
        hood.moveTo(g.pt(13.8, 7.1));
        hood.lineTo(g.pt(17.4, 5.6));
        hood.lineTo(g.pt(17.4, 11.8));
        hood.lineTo(g.pt(13.8, 10.3));
        hood.closeSubpath();
        p.setBrush(tint);
        p.drawPath(hood);
        p.setBrush(Qt::NoBrush);
        p.setPen(strokePen(base, 1.5, g));
        p.drawPath(QPainterPath([&]() {
            QPainterPath q;
            q.moveTo(g.pt(6.4, 12.0));
            q.lineTo(g.pt(6.4, 15.4));
            q.lineTo(g.pt(10.0, 15.4));
            return q;
        }()));
        break;
    }
    }

    // 状态点：所有设备形态统一在右下角标在线/离线；红色斜杠仅用于「离线」，空目录不加。
    p.setOpacity(faded ? 0.55 : 1.0);
    drawStatusDot(p, g, tokens().bgPanel, online, true);
    if (!online) {
        p.setOpacity(1.0);
        drawOfflineSlash(p, g);
    }
    return pm;
}

QPixmap channelGlyph(bool online, int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    const Grid20 g(size);

    const QColor base = online ? tokens().treeChannel : tokens().treeOffline;
    p.setOpacity(online ? 1.0 : 0.55);

    p.setPen(strokePen(base, 1.5, g));
    p.setBrush(fillTint(base, 30));
    p.drawRoundedRect(g.r(2.8, 4.2, 14.4, 11.6), g.len(2.3), g.len(2.3));

    QPainterPath tri;
    tri.moveTo(g.pt(8.6, 7.7));
    tri.lineTo(g.pt(12.8, 10.0));
    tri.lineTo(g.pt(8.6, 12.3));
    tri.closeSubpath();
    p.setPen(Qt::NoPen);
    p.setBrush(base);
    p.drawPath(tri);

    if (!online) {
        p.setOpacity(1.0);
        drawOfflineSlash(p, g);
    }
    return pm;
}


QPixmap playPause(bool playing, const QColor &color, int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    const qreal s = size;
    if (playing) {
        p.drawRoundedRect(QRectF(s * 0.30, s * 0.22, s * 0.14, s * 0.56), 1.5, 1.5);
        p.drawRoundedRect(QRectF(s * 0.56, s * 0.22, s * 0.14, s * 0.56), 1.5, 1.5);
    } else {
        QPainterPath tri;
        tri.moveTo(s * 0.32, s * 0.20);
        tri.lineTo(s * 0.82, s * 0.50);
        tri.lineTo(s * 0.32, s * 0.80);
        tri.closeSubpath();
        p.drawPath(tri);
    }
    return pm;
}

QPixmap dot(const QColor &color, int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawEllipse(QRectF(0, 0, size, size));
    return pm;
}

QIcon folder(bool online, bool empty)
{
    Q_UNUSED(online);
    QIcon icon;
    icon.addPixmap(folderGlyph(true, empty, 16), QIcon::Normal);
    icon.addPixmap(folderGlyph(true, empty, 20), QIcon::Normal);
    return icon;
}

QIcon device(const QString &deviceType, bool online, bool empty)
{
    QIcon icon;
    for (int sz : {16, 18, 20}) {
        icon.addPixmap(deviceGlyph(deviceType, online, empty, sz), QIcon::Normal);
    }
    return icon;
}

QIcon channel(bool online)
{
    QIcon icon;
    icon.addPixmap(channelGlyph(online, 16), QIcon::Normal);
    icon.addPixmap(channelGlyph(online, 20), QIcon::Normal);
    return icon;
}

QIcon camera(bool online)
{
    const ThemeTokens t = tokens();
    const QColor col = online ? t.success : t.muted;
    QIcon icon;
    icon.addPixmap(cameraPixmap(col, 16), QIcon::Normal);
    icon.addPixmap(cameraPixmap(col, 20), QIcon::Normal);
    return icon;
}

// Zeroo Client mark: Google-blue rounded tile, a white ring and a
// terminal-style prompt (chevron ">" + cursor underline) per the Zeroo icon
// spec. Drawn from the 32-unit brand grid so every size stays crisp.
// (Replaces the old play-triangle mark now that the product is named
// Zeroo Client rather than Zeroo Player.)
QPixmap appLogo(int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(size / 32.0, size / 32.0);

    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x1A, 0x73, 0xE8));
    p.drawRoundedRect(QRectF(0, 0, 32, 32), 8, 8);

    // 外环
    QPen ring(Qt::white, 2.6);
    p.setPen(ring);
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(QPointF(16, 16), 9.5, 9.5);

    // 终端提示符「>」+ 光标下划线
    QPen ink(Qt::white, 2.2);
    ink.setCapStyle(Qt::RoundCap);
    ink.setJoinStyle(Qt::RoundJoin);
    p.setPen(ink);
    QPainterPath chevron;
    chevron.moveTo(12.5, 13.2);
    chevron.lineTo(15.8, 16.0);
    chevron.lineTo(12.5, 18.8);
    p.setBrush(Qt::NoBrush);
    p.drawPath(chevron);
    p.drawLine(QPointF(17.2, 18.8), QPointF(20.5, 18.8));

    return pm;
}

namespace {

void strokePath(QPainter &p, const QPainterPath &path, const QColor &col, qreal w)
{
    QPen pen(col, w);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
}

} // namespace

QPixmap glyph(Glyph g, const QColor &color, int size)
{
    // Render into real device pixels: at 125%/150% Windows scaling a plain
    // `size x size` pixmap gets upscaled by Qt and every stroke turns to mush.
    qreal dpr = 1.0;
    if (QGuiApplication *app = qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        Q_UNUSED(app)
        if (QScreen *screen = QGuiApplication::primaryScreen())
            dpr = qMax<qreal>(1.0, screen->devicePixelRatio());
    }
    QPixmap pm(qRound(size * dpr), qRound(size * dpr));
    pm.fill(Qt::transparent);
    pm.setDevicePixelRatio(dpr);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal s = size * dpr;
    const qreal k = s / 24.0;      // scale from a 24x24 design grid
    // Stroke width lives in the 24-unit design grid; the painter scale below
    // turns it into device pixels. Folding `k` in here as well double-scaled
    // the pen: icons thinned out at 16-18 px and smeared together past 32 px.
    qreal w = 1.8;
    p.scale(k, k);

    QPainterPath path;
    // Glyphs drawn as a solid silhouette (filled with the theme colour) rather
    // than a stroked outline.
    QPainterPath filledPath;
    // Extra ink a single stroked path cannot express: dashed selection corners
    // (region select) and filled noise dots (denoise).
    QPainterPath dashedPath;
    QVector<QPointF> dots;
    switch (g) {
    case User:
        path.addEllipse(QPointF(12, 8), 4, 4);
        path.moveTo(4, 20);
        path.cubicTo(4, 15.5, 8, 14, 12, 14);
        path.cubicTo(16, 14, 20, 15.5, 20, 20);
        break;
    case Lock:
        path.addRoundedRect(QRectF(5, 10, 14, 10), 2, 2);
        path.moveTo(8, 10);
        path.lineTo(8, 7);
        path.cubicTo(8, 4.2, 16, 4.2, 16, 7);
        path.lineTo(16, 10);
        break;
    case Eye:
        path.moveTo(2, 12);
        path.cubicTo(5.5, 5.5, 18.5, 5.5, 22, 12);
        path.cubicTo(18.5, 18.5, 5.5, 18.5, 2, 12);
        path.closeSubpath();
        path.addEllipse(QPointF(12, 12), 3, 3);
        break;
    case Gear: {
        // Six-tooth cog outline: equal teeth, flat tips and round valleys.
        // A stroked outline (not a solid silhouette) keeps the teeth readable
        // at 16-18 px, where a filled cog collapses into a blob, and matches
        // the line weight of the window controls next to it.
        const QPointF c(12, 12);
        const qreal tipR = 9.35;     // tooth tip radius
        const qreal rootR = 6.5;     // valley radius
        const qreal tipHalf = 8.0;   // half angular width of a tooth tip
        const qreal baseHalf = 11.0; // half angular width at the tooth root
        const int teeth = 6;
        const qreal step = 360.0 / teeth;
        auto pt = [&](qreal rad, qreal deg) {
            const qreal a = qDegreesToRadians(deg);
            return QPointF(c.x() + std::cos(a) * rad, c.y() + std::sin(a) * rad);
        };
        auto arc = [&](qreal rad, qreal from, qreal to) {
            const int steps = 8;
            for (int s = 1; s <= steps; ++s)
                path.lineTo(pt(rad, from + (to - from) * s / steps));
        };
        path.moveTo(pt(rootR, -90.0 - baseHalf));
        for (int i = 0; i < teeth; ++i) {
            const qreal a = -90.0 + step * i;
            path.lineTo(pt(tipR, a - tipHalf));
            arc(tipR, a - tipHalf, a + tipHalf);
            path.lineTo(pt(rootR, a + baseHalf));
            arc(rootR, a + baseHalf, a + step - baseHalf);
        }
        path.closeSubpath();
        w *= 1.4;    // cog teeth vanish below ~2.4 px on screen
        break;
    }
    case Search:
        path.addEllipse(QPointF(11, 11), 7, 7);
        path.moveTo(16, 16);
        path.lineTo(21, 21);
        break;
    case Grid1:
        path.addRoundedRect(QRectF(4, 4, 16, 16), 2, 2);
        break;
    case Grid4:
        path.addRoundedRect(QRectF(4, 4, 7, 7), 1, 1);
        path.addRoundedRect(QRectF(13, 4, 7, 7), 1, 1);
        path.addRoundedRect(QRectF(4, 13, 7, 7), 1, 1);
        path.addRoundedRect(QRectF(13, 13, 7, 7), 1, 1);
        break;
    case Grid9:
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c)
                path.addRect(QRectF(4 + c * 6, 4 + r * 6, 4, 4));
        break;
    case Close:
        path.moveTo(6, 6); path.lineTo(18, 18);
        path.moveTo(18, 6); path.lineTo(6, 18);
        break;
    case Expand:
        path.moveTo(4, 9); path.lineTo(4, 4); path.lineTo(9, 4);
        path.moveTo(20, 9); path.lineTo(20, 4); path.lineTo(15, 4);
        path.moveTo(4, 15); path.lineTo(4, 20); path.lineTo(9, 20);
        path.moveTo(20, 15); path.lineTo(20, 20); path.lineTo(15, 20);
        break;
    case Refresh:
        path.arcMoveTo(QRectF(3, 3, 18, 18), 60);
        path.arcTo(QRectF(3, 3, 18, 18), 60, 300);
        path.moveTo(18.5, 3);
        path.lineTo(19, 7.5);
        path.lineTo(14.5, 7);
        break;
    case ChevronDown:
        path.moveTo(6, 9); path.lineTo(12, 15); path.lineTo(18, 9);
        break;
    case ArrowRight:
        path.moveTo(5, 12); path.lineTo(19, 12);
        path.moveTo(13, 6); path.lineTo(19, 12); path.lineTo(13, 18);
        break;
    case Sun: {
        // Day mode: a full ring with eight evenly spaced rays. The ring is
        // deliberately generous so the sun does not read as an asterisk.
        path.addEllipse(QPointF(12, 12), 4.0, 4.0);
        for (int i = 0; i < 8; ++i) {
            const qreal a = -M_PI / 2 + i * M_PI / 4.0;
            path.moveTo(12 + std::cos(a) * 7.6, 12 + std::sin(a) * 7.6);
            path.lineTo(12 + std::cos(a) * 9.8, 12 + std::sin(a) * 9.8);
        }
        w *= 1.35;
        break;
    }
    case Moon: {
        // Night mode: a solid crescent cut from two discs. Solid beats an
        // outlined crescent at toolbar size, where the outline's two strokes
        // leave no room for the moon's body.
        QPainterPath disc;
        disc.addEllipse(QPointF(11.9, 12.0), 8.9, 8.9);
        QPainterPath cut;
        cut.addEllipse(QPointF(15.5, 8.1), 7.9, 7.9);
        filledPath = disc.subtracted(cut);
        break;
    }
    case WinMin:
        path.moveTo(7, 12);
        path.lineTo(17, 12);
        break;
    case WinMax:
        path.addRoundedRect(QRectF(7, 7, 10, 10), 1.5, 1.5);
        break;
    case WinRestore: {
        // Back window (partial outline) + front window.
        path.moveTo(9, 7);
        path.lineTo(17, 7);
        path.lineTo(17, 15);
        path.addRoundedRect(QRectF(7, 9, 8, 8), 1.5, 1.5);
        break;
    }
    case AiScan: {
        // Shield + check: AI screening / inspection.
        path.moveTo(12, 3);
        path.lineTo(19, 6);
        path.lineTo(19, 12);
        path.cubicTo(19, 16.5, 16, 19.5, 12, 21);
        path.cubicTo(8, 19.5, 5, 16.5, 5, 12);
        path.lineTo(5, 6);
        path.closeSubpath();
        path.moveTo(9, 12);   path.lineTo(11, 14); path.lineTo(15, 10);
        break;
    }
    case FastSkip:
        path.moveTo(5, 7);  path.lineTo(11, 12); path.lineTo(5, 17);
        path.moveTo(12, 7); path.lineTo(18, 12); path.lineTo(12, 17);
        break;
    case Ocr:
        // OCR frame (four corners) + text lines.
        path.moveTo(4, 8);   path.lineTo(4, 5);
        path.cubicTo(4, 4.45, 4.45, 4, 5, 4);     path.lineTo(8, 4);
        path.moveTo(16, 4);  path.lineTo(19, 4);
        path.cubicTo(19.55, 4, 20, 4.45, 20, 5);  path.lineTo(20, 8);
        path.moveTo(20, 16); path.lineTo(20, 19);
        path.cubicTo(20, 19.55, 19.55, 20, 19, 20); path.lineTo(16, 20);
        path.moveTo(8, 20);  path.lineTo(5, 20);
        path.cubicTo(4.45, 20, 4, 19.55, 4, 19);  path.lineTo(4, 16);
        path.moveTo(8, 9);   path.lineTo(16, 9);
        path.moveTo(8, 13);  path.lineTo(14, 13);
        path.moveTo(8, 17);  path.lineTo(12, 17);
        break;
    case Roi:
        // Dashed selection corners + pointer: draw a region by hand.
        dashedPath.moveTo(4, 8);   dashedPath.lineTo(4, 5);   dashedPath.lineTo(7, 5);
        dashedPath.moveTo(17, 5);  dashedPath.lineTo(20, 5);  dashedPath.lineTo(20, 8);
        dashedPath.moveTo(20, 16); dashedPath.lineTo(20, 19); dashedPath.lineTo(17, 19);
        dashedPath.moveTo(7, 19);  dashedPath.lineTo(4, 19);  dashedPath.lineTo(4, 16);
        path.moveTo(11, 11);  path.lineTo(18, 13.5); path.lineTo(15, 15);
        path.lineTo(13.5, 18); path.closeSubpath();
        break;
    case Magnify:
        path.addEllipse(QPointF(10.5, 10.5), 6, 6);
        path.moveTo(15, 15);  path.lineTo(20.5, 20.5);
        path.moveTo(10.5, 7.8); path.lineTo(10.5, 13.2);
        path.moveTo(7.8, 10.5); path.lineTo(13.2, 10.5);
        break;
    case Sparkle:
        // Picture frame with a detail curve + sparkle: image enhancement.
        path.addRoundedRect(QRectF(3, 5, 14, 14), 2, 2);
        path.moveTo(7, 15);   path.lineTo(10, 12); path.lineTo(12, 14);
        path.lineTo(14.5, 11.5);
        path.moveTo(19.5, 4.5);  path.lineTo(20.2, 6.3);  path.lineTo(22, 7);
        path.lineTo(20.2, 7.7);  path.lineTo(19.5, 9.5);
        path.lineTo(18.8, 7.7);  path.lineTo(17, 7);
        path.lineTo(18.8, 6.3);  path.closeSubpath();
        break;
    case Wave:
        // Scattered noise dots + smoothed signal: denoise.
        dots << QPointF(6.5, 7.5) << QPointF(11, 6) << QPointF(16.5, 8)
             << QPointF(5.5, 13.5) << QPointF(18.5, 14);
        path.moveTo(4, 18.5);
        path.cubicTo(7, 17, 9, 20, 12, 18.5);
        path.cubicTo(15, 17, 17, 20, 20, 18.5);
        path.moveTo(15, 11);  path.lineTo(20, 16);
        break;
    case SearchClock:
        // Magnifier + plus: smart search.
        path.addEllipse(QPointF(11, 11), 6.5, 6.5);
        path.moveTo(16, 16);  path.lineTo(20.5, 20.5);
        path.moveTo(11, 8.5); path.lineTo(11, 13.5);
        path.moveTo(8.5, 11); path.lineTo(13.5, 11);
        break;
    case Export:
        // Down arrow into a tray: export evidence.
        path.moveTo(12, 4);  path.lineTo(12, 15);
        path.moveTo(8, 11);  path.lineTo(12, 15); path.lineTo(16, 11);
        path.moveTo(4, 16);  path.lineTo(4, 18);
        path.cubicTo(4, 19.1, 4.9, 20, 6, 20);
        path.lineTo(18, 20);
        path.cubicTo(19.1, 20, 20, 19.1, 20, 18);
        path.lineTo(20, 16);
        break;
    case Snapshot:
        // Line camera body + lens + top viewfinder bump, matched to the rest
        // of the 16 px bar icon set.
        path.addRoundedRect(QRectF(3, 7, 18, 12.5), 2, 2);
        path.moveTo(8.5, 7);  path.lineTo(9.5, 4.5);
        path.lineTo(14.5, 4.5); path.lineTo(15.5, 7);
        path.addEllipse(QPointF(12, 13), 3.2, 3.2);
        break;
    case AspectFit:
        // Outer frame (dashed, the pane) with an inner filled rect (the
        // picture fitted inside it): 画面比例 / 自适应.
        path.moveTo(4, 3); path.lineTo(20, 3); path.moveTo(4, 21); path.lineTo(20, 21);
        path.moveTo(3, 4); path.lineTo(3, 20); path.moveTo(21, 4); path.lineTo(21, 20);
        path.addRoundedRect(QRectF(6, 8, 12, 8), 1.5, 1.5);
        break;
    case AspectFill:
        // A frame with arrows pushing out to the edges: 铺满窗口 (stretch).
        path.addRoundedRect(QRectF(3, 5, 18, 14), 1.5, 1.5);
        path.moveTo(12, 12); path.lineTo(6.5, 12);
        path.moveTo(8.5, 10); path.lineTo(6.5, 12); path.lineTo(8.5, 14);
        path.moveTo(12, 12); path.lineTo(17.5, 12);
        path.moveTo(15.5, 10); path.lineTo(17.5, 12); path.lineTo(15.5, 14);
        break;
    case Aspect169:
        // A wide 16:9 rectangle (18 x ~10): force 16:9.
        path.addRoundedRect(QRectF(3, 7, 18, 10), 1.5, 1.5);
        break;
    case Aspect43:
        // A squarer 4:3 rectangle (16 x 12): force 4:3.
        path.addRoundedRect(QRectF(4, 6, 16, 12), 1.5, 1.5);
        break;
    case AspectTrigger:
        // Four crop-corner brackets: 画面尺寸 / 比例入口。html 的「实心框+两个
        // 小角标」缩到 16px 会糊成一个方框，故用四角裁切框，小尺寸下仍清晰可辨。
        path.moveTo(3.5, 10);  path.lineTo(3.5, 5);  path.lineTo(8.5, 5);
        path.moveTo(20.5, 10); path.lineTo(20.5, 5); path.lineTo(15.5, 5);
        path.moveTo(3.5, 14);  path.lineTo(3.5, 19); path.lineTo(8.5, 19);
        path.moveTo(20.5, 14); path.lineTo(20.5, 19); path.lineTo(15.5, 19);
        break;
    case VolumeOn:
        // Speaker cone + two sound arcs.
        path.moveTo(3.5, 9.5);  path.lineTo(7.0, 9.5);
        path.lineTo(11.5, 5.5); path.lineTo(11.5, 18.5);
        path.lineTo(7.0, 14.5); path.lineTo(3.5, 14.5);
        path.closeSubpath();
        path.moveTo(14.8, 9.2);  path.quadTo(17.4, 12.0, 14.8, 14.8);
        path.moveTo(17.8, 6.4);  path.quadTo(21.6, 12.0, 17.8, 17.6);
        break;
    case VolumeOff:
        // Same cone, muted with a cross instead of the sound arcs.
        path.moveTo(3.5, 9.5);  path.lineTo(7.0, 9.5);
        path.lineTo(11.5, 5.5); path.lineTo(11.5, 18.5);
        path.lineTo(7.0, 14.5); path.lineTo(3.5, 14.5);
        path.closeSubpath();
        path.moveTo(15.2, 9.6);  path.lineTo(20.2, 14.6);
        path.moveTo(20.2, 9.6);  path.lineTo(15.2, 14.6);
        break;
    case SampleFrame:
        // Sample box + centre crosshair: take a training sample.
        path.addRoundedRect(QRectF(4, 4, 16, 16), 2.5, 2.5);
        path.addEllipse(QPointF(12, 12), 2.5, 2.5);
        path.moveTo(12, 7);  path.lineTo(12, 9);
        path.moveTo(12, 15); path.lineTo(12, 17);
        path.moveTo(7, 12);  path.lineTo(9, 12);
        path.moveTo(15, 12); path.lineTo(17, 12);
        break;
    case Person:
        // Head + shoulders: the "人" check target.
        path.addEllipse(QPointF(12, 7.5), 3.6, 3.6);
        path.moveTo(5.5, 20.5);
        path.cubicTo(5.5, 14.8, 18.5, 14.8, 18.5, 20.5);
        break;
    case Car:
        // Sedan silhouette with two wheels: the "车" check target.
        path.moveTo(4.2, 17.0);
        path.cubicTo(4.2, 14.0, 4.4, 12.4, 5.0, 11.2);
        path.lineTo(6.6, 8.2);
        path.cubicTo(7.0, 7.6, 7.5, 7.3, 8.2, 7.3);
        path.lineTo(15.8, 7.3);
        path.cubicTo(16.5, 7.3, 17.0, 7.6, 17.4, 8.2);
        path.lineTo(19.0, 11.2);
        path.cubicTo(19.6, 12.4, 19.8, 14.0, 19.8, 17.0);
        path.lineTo(4.2, 17.0);
        path.moveTo(5.6, 13.2);  path.lineTo(18.4, 13.2);
        dots << QPointF(7.6, 17.9) << QPointF(16.4, 17.9);
        break;
    case Dog:
        // Dog head with two pointed ears, eyes as dots: the "狗" check target.
        path.moveTo(8.6, 10.4);
        path.lineTo(6.2, 4.6);
        path.lineTo(11.0, 8.0);
        path.moveTo(15.4, 10.4);
        path.lineTo(17.8, 4.6);
        path.lineTo(13.0, 8.0);
        path.addEllipse(QPointF(12, 13.8), 5.6, 5.8);
        dots << QPointF(9.9, 12.6) << QPointF(14.1, 12.6) << QPointF(12, 17.0);
        break;
    case Layout1:
        path.addRoundedRect(QRectF(3, 3, 18, 18), 2.5, 2.5);
        break;
    case Layout2x2:
        path.addRoundedRect(QRectF(3, 3, 18, 18), 2, 2);
        path.moveTo(12, 3);  path.lineTo(12, 21);
        path.moveTo(3, 12);  path.lineTo(21, 12);
        break;
    case Layout3x3:
        path.addRoundedRect(QRectF(3, 3, 18, 18), 2, 2);
        path.moveTo(9, 3);   path.lineTo(9, 21);
        path.moveTo(15, 3);  path.lineTo(15, 21);
        path.moveTo(3, 9);   path.lineTo(21, 9);
        path.moveTo(3, 15);  path.lineTo(21, 15);
        break;
    case Layout4x4:
        path.addRoundedRect(QRectF(3, 3, 18, 18), 2, 2);
        for (int i = 1; i < 4; ++i) {
            const qreal d = 3.0 + 18.0 * i / 4.0;
            path.moveTo(d, 3);  path.lineTo(d, 21);
            path.moveTo(3, d);  path.lineTo(21, d);
        }
        break;
    case Layout1p5:
        // Big pane = top-left 2x2 of a 3x3; two small panes down the right
        // column; three small panes across the bottom row.
        path.addRoundedRect(QRectF(3, 3, 18, 18), 2, 2);
        path.moveTo(15, 3);  path.lineTo(15, 21);   // big | right column
        path.moveTo(3, 15);  path.lineTo(21, 15);   // big/right | bottom row
        path.moveTo(9, 15);  path.lineTo(9, 21);    // bottom row column split
        path.moveTo(15, 9);  path.lineTo(21, 9);    // right column split
        break;
    case Queue:
        // Repository/rows: stacked horizontal rows with end caps.
        path.addRoundedRect(QRectF(3, 4, 18, 16), 2, 2);
        path.moveTo(3, 9.3);  path.lineTo(21, 9.3);
        path.moveTo(3, 14.6); path.lineTo(21, 14.6);
        break;
    case Annotate:
        // Pen.
        path.moveTo(15.2, 5.2);
        path.lineTo(18.8, 8.8);
        path.moveTo(4.5, 19.5);
        path.lineTo(5.2, 15.4);
        path.lineTo(15.2, 5.4);
        path.lineTo(18.6, 8.8);
        path.lineTo(8.6, 18.8);
        path.closeSubpath();
        break;
    case CheckBadge:
        path.addEllipse(QPointF(12, 12), 8.5, 8.5);
        path.moveTo(8, 12);  path.lineTo(11, 15); path.lineTo(16.5, 9);
        break;
    case Bolt:
        path.moveTo(13, 3);
        path.lineTo(6, 13.5);
        path.lineTo(11, 13.5);
        path.lineTo(10.5, 21);
        path.lineTo(18, 10.5);
        path.lineTo(13, 10.5);
        path.closeSubpath();
        break;
    case Chart:
        path.moveTo(4, 20);  path.lineTo(20, 20);
        path.moveTo(6.5, 20);  path.lineTo(6.5, 12);
        path.moveTo(12, 20);   path.lineTo(12, 7);
        path.moveTo(17.5, 20); path.lineTo(17.5, 10);
        break;
    case Upload:
        path.moveTo(12, 20);   path.lineTo(12, 9);
        path.moveTo(8, 13);    path.lineTo(12, 9); path.lineTo(16, 13);
        path.moveTo(4.5, 8);   path.lineTo(4.5, 4.5);
        path.lineTo(19.5, 4.5); path.lineTo(19.5, 8);
        break;
    case ArrowLeft:
        path.moveTo(19, 12);   path.lineTo(5, 12);
        path.moveTo(11, 6);    path.lineTo(5, 12); path.lineTo(11, 18);
        break;
    case Copy:
        path.addRoundedRect(QRectF(8, 8, 12, 12), 2, 2);
        path.moveTo(16, 8);    path.lineTo(16, 5.5);
        path.cubicTo(16, 4.7, 15.3, 4, 14.5, 4);
        path.lineTo(5.5, 4);   path.cubicTo(4.7, 4, 4, 4.7, 4, 5.5);
        path.lineTo(4, 14.5);  path.cubicTo(4, 15.3, 4.7, 16, 5.5, 16);
        path.lineTo(8, 16);
        break;
    case Layers:
        path.moveTo(12, 3);    path.lineTo(21, 8);  path.lineTo(12, 13);
        path.lineTo(3, 8);     path.closeSubpath();
        path.moveTo(3, 12);    path.lineTo(12, 17); path.lineTo(21, 12);
        path.moveTo(3, 16);    path.lineTo(12, 21); path.lineTo(21, 16);
        break;
    case AiTrain:
        // Photo frame + an eye (image recognition) + a sparkle (AI): the
        // "AI 标注与训练" entry, distinct from the shield-shaped AiScan check.
        path.addRoundedRect(QRectF(3, 5, 18, 14), 2, 2);
        // Eye: upper/lower arcs meeting at the left/right of the frame.
        path.moveTo(7, 12);
        path.cubicTo(8.6, 9.4, 15.4, 9.4, 17, 12);
        path.cubicTo(15.4, 14.6, 8.6, 14.6, 7, 12);
        path.closeSubpath();
        path.addEllipse(QPointF(12, 12), 1.5, 1.5);
        // Sparkle just above the top-right corner (AI accent).
        path.moveTo(19.5, 2.2);  path.lineTo(20.2, 3.9);  path.lineTo(21.9, 4.6);
        path.lineTo(20.2, 5.3);  path.lineTo(19.5, 7.0);
        path.lineTo(18.8, 5.3);  path.lineTo(17.1, 4.6);
        path.lineTo(18.8, 3.9);  path.closeSubpath();
        break;
    case Tune:
        // Three sliders with offset knobs: a settings glyph that is not a gear.
        path.moveTo(4, 6);   path.lineTo(20, 6);
        path.moveTo(4, 12);  path.lineTo(20, 12);
        path.moveTo(4, 18);  path.lineTo(20, 18);
        path.addEllipse(QPointF(15, 6), 2, 2);
        path.addEllipse(QPointF(9, 12), 2, 2);
        path.addEllipse(QPointF(13, 18), 2, 2);
        break;
    case Brain:
        // Two hemisphere lobes + centre split + a magnifier at lower-right.
        path.moveTo(12, 3.6);
        path.cubicTo(8.6, 3.6, 6.7, 6.0, 7.1, 9.0);
        path.cubicTo(4.7, 9.5, 3.6, 11.9, 4.6, 13.9);
        path.cubicTo(5.3, 15.4, 6.6, 16.0, 8.0, 15.9);
        path.cubicTo(8.2, 17.9, 10.0, 18.9, 12, 18.3);
        path.cubicTo(14.0, 18.9, 15.8, 17.9, 16.0, 15.9);
        path.cubicTo(17.4, 16.0, 18.7, 15.4, 19.4, 13.9);
        path.cubicTo(20.4, 11.9, 19.3, 9.5, 16.9, 9.0);
        path.cubicTo(17.3, 6.0, 15.4, 3.6, 12, 3.6);
        path.closeSubpath();
        path.moveTo(12, 3.8);  path.lineTo(12, 18.1);
        path.addEllipse(QPointF(15.3, 14.0), 2.8, 2.8);
        path.moveTo(17.4, 16.1);  path.lineTo(19.6, 18.3);
        break;
    case Clock:
        path.addEllipse(QPointF(12, 12), 7.6, 7.6);
        path.moveTo(12, 7.4);  path.lineTo(12, 12);  path.lineTo(15.6, 14.1);
        break;
    case VideoCam:
        path.addRoundedRect(QRectF(3, 7, 11.5, 10), 2, 2);
        path.moveTo(14.5, 10.8);
        path.lineTo(20.5, 7.6);
        path.lineTo(20.5, 16.4);
        path.lineTo(14.5, 13.2);
        path.closeSubpath();
        break;
    case RecordCam:
        // Camcorder body + lens triangle, with a filled record dot inside:
        // the standard "record this stream" pictogram.
        path.addRoundedRect(QRectF(3, 7, 11.5, 10), 2, 2);
        path.moveTo(14.5, 10.8);
        path.lineTo(20.5, 7.6);
        path.lineTo(20.5, 16.4);
        path.lineTo(14.5, 13.2);
        path.closeSubpath();
        dots << QPointF(8.75, 12);
        break;
    case RecordStop:
        // Filled rounded square: the universal "stop / recording" mark.
        filledPath.addRoundedRect(QRectF(7, 7, 10, 10), 2.2, 2.2);
        break;
    case GlobalRecord:
        // A second pane offset behind the camera: multi-channel recording.
        path.addRoundedRect(QRectF(9.5, 3, 11, 8), 1.5, 1.5);
        path.addRoundedRect(QRectF(3, 8.5, 11.5, 10), 2, 2);
        path.moveTo(14.5, 12.3);
        path.lineTo(20.5, 9.1);
        path.lineTo(20.5, 18.9);
        path.lineTo(14.5, 15.7);
        path.closeSubpath();
        break;
    }
    if (!filledPath.isEmpty()) {
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        p.drawPath(filledPath);
        return pm;
    }
    strokePath(p, path, color, w);
    if (!dashedPath.isEmpty()) {
        QPen dash(color, w);
        dash.setCapStyle(Qt::RoundCap);
        dash.setDashPattern({1.1, 1.1});   // in pen-width units
        dash.setDashOffset(0);
        p.setPen(dash);
        p.setBrush(Qt::NoBrush);
        p.drawPath(dashedPath);
    }
    if (!dots.isEmpty()) {
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        for (const QPointF &c : dots) {
            p.drawEllipse(c, 1.15, 1.15);
        }
    }
    return pm;
}

namespace {
// Point on a circle of radius r at angle a (radians), around centre c.
QPointF polarPt(qreal r, qreal a, const QPointF &c)
{
    return QPointF(c.x() + std::cos(a) * r, c.y() + std::sin(a) * r);
}
} // namespace

// Colourful top-bar action icons. Fixed brand palette (independent of theme),
// drawn from a 24-unit grid so they stay crisp across sizes.
QPixmap aiTrainIcon(int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(size / 24.0, size / 24.0);
    p.setPen(Qt::NoPen);

    // ---- Brain: a cloud of overlapping lobes, pink gradient ----
    auto lobe = [](qreal cx, qreal cy, qreal rx, qreal ry) {
        QPainterPath e; e.addEllipse(QPointF(cx, cy), rx, ry); return e;
    };
    QPainterPath brain = lobe(8.6, 12.6, 5.5, 5.8);
    brain = brain.united(lobe(6.0, 8.7, 3.0, 2.9));
    brain = brain.united(lobe(10.3, 7.9, 3.1, 3.0));
    brain = brain.united(lobe(5.5, 12.7, 2.6, 3.3));
    brain = brain.united(lobe(7.0, 16.3, 3.0, 2.6));
    QLinearGradient bg(QPointF(3, 5), QPointF(13, 19));
    bg.setColorAt(0, QColor(0xFBD0DF));
    bg.setColorAt(1, QColor(0xF3A6C2));
    p.setBrush(bg);
    p.drawPath(brain);

    // Sulci (fold lines).
    QPen line(QColor(0xDD5F8E), 1.05);
    line.setCapStyle(Qt::RoundCap);
    p.setPen(line);
    p.setBrush(Qt::NoBrush);
    p.drawLine(QPointF(6.3, 10.6), QPointF(9.7, 11.2));
    p.drawLine(QPointF(6.1, 14.1), QPointF(9.3, 13.4));
    p.drawLine(QPointF(8.1, 8.5), QPointF(8.5, 10.9));

    // ---- Magnifier: blue ring + handle, over lower-right ----
    const QPointF lens(15.0, 14.5);
    const qreal lr = 4.1;
    QPen ring(QColor(0x2F6FE0), 2.0);
    ring.setCapStyle(Qt::RoundCap);
    p.setPen(ring);
    p.setBrush(QColor(255, 255, 255, 70));
    p.drawEllipse(lens, lr, lr);
    QPen handle(QColor(0x2F6FE0), 2.4);
    handle.setCapStyle(Qt::RoundCap);
    p.setPen(handle);
    p.drawLine(QPointF(lens.x() + lr * 0.70, lens.y() + lr * 0.70),
               QPointF(21.0, 20.4));

    // ---- Check inside the lens ----
    QPen check(QColor(0x2F6FE0), 1.6);
    check.setCapStyle(Qt::RoundCap);
    check.setJoinStyle(Qt::RoundJoin);
    p.setPen(check);
    p.setBrush(Qt::NoBrush);
    p.drawLine(QPointF(13.5, 14.5), QPointF(14.8, 15.9));
    p.drawLine(QPointF(14.8, 15.9), QPointF(16.9, 12.5));
    return pm;
}

QPixmap settingsIcon(int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(size / 24.0, size / 24.0);

    const QPointF c(10.6, 12.8);
    QLinearGradient g(QPointF(4, 4), QPointF(18, 20));
    g.setColorAt(0, QColor(0xB4BDCB));
    g.setColorAt(1, QColor(0x8590A5));

    // Gear teeth + body.
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    for (int i = 0; i < 8; ++i) {
        p.save();
        p.translate(c);
        p.rotate(i * 45.0);
        p.drawRoundedRect(QRectF(-1.55, -9.5, 3.1, 4.4), 1.0, 1.0);
        p.restore();
    }
    p.drawEllipse(c, 6.4, 6.4);
    // Punch the centre hole through to transparency.
    p.setCompositionMode(QPainter::CompositionMode_DestinationOut);
    p.setBrush(QColor(0, 0, 0, 255));
    p.drawEllipse(c, 2.6, 2.6);
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);

    // Wrench: diagonal shaft + open-end head.
    QPen wp(QColor(0x5E6C86), 2.3);
    wp.setCapStyle(Qt::RoundCap);
    wp.setJoinStyle(Qt::RoundJoin);
    p.setPen(wp);
    p.setBrush(Qt::NoBrush);
    p.drawLine(QPointF(13.6, 9.8), QPointF(20.6, 20.2));
    const QPointF hc(12.1, 7.8);
    const qreal hr = 2.5;
    p.drawArc(QRectF(hc.x() - hr, hc.y() - hr, 2 * hr, 2 * hr), 20 * 16, 320 * 16);
    return pm;
}

QPixmap sunIcon(int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(size / 24.0, size / 24.0);
    const QPointF c(12, 12);

    // Triangular rays.
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0xF6A21C));
    for (int i = 0; i < 8; ++i) {
        const qreal a = i * M_PI / 4.0;
        const qreal base = 6.4, tip = 10.8, aw = 0.17;
        QPolygonF tri;
        tri << polarPt(base, a - aw, c) << polarPt(base, a + aw, c)
            << polarPt(tip, a, c);
        p.drawPolygon(tri);
    }
    // Glowing core.
    QRadialGradient core(QPointF(c.x() - 1.4, c.y() - 1.7), 6.4);
    core.setColorAt(0, QColor(0xFFD24A));
    core.setColorAt(1, QColor(0xF59A16));
    p.setBrush(core);
    p.drawEllipse(c, 5.3, 5.3);
    return pm;
}

QPixmap moonIcon(int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.scale(size / 24.0, size / 24.0);
    p.setPen(Qt::NoPen);

    QPainterPath disc;
    disc.addEllipse(QPointF(11.5, 12.6), 8.3, 8.3);
    QPainterPath cut;
    cut.addEllipse(QPointF(16.7, 9.1), 7.9, 7.9);
    QPainterPath crescent = disc.subtracted(cut);
    QLinearGradient lg(QPointF(4, 4), QPointF(18, 20));
    lg.setColorAt(0, QColor(0x9CC0FF));
    lg.setColorAt(1, QColor(0x4C6FE6));
    p.setBrush(lg);
    p.drawPath(crescent);

    // Four-point sparkles.
    p.setBrush(QColor(0xAECFFF));
    auto star = [&](qreal cx, qreal cy, qreal r) {
        QPainterPath sp;
        sp.moveTo(cx, cy - r);
        sp.lineTo(cx + r * 0.3, cy - r * 0.3);
        sp.lineTo(cx + r, cy);
        sp.lineTo(cx + r * 0.3, cy + r * 0.3);
        sp.lineTo(cx, cy + r);
        sp.lineTo(cx - r * 0.3, cy + r * 0.3);
        sp.lineTo(cx - r, cy);
        sp.lineTo(cx - r * 0.3, cy - r * 0.3);
        sp.closeSubpath();
        p.drawPath(sp);
    };
    star(18.6, 6.2, 2.1);
    star(20.4, 11.2, 1.3);
    star(17.4, 10.6, 0.85);
    return pm;
}

QPixmap ptzArrow(int direction, const QColor &color, int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);

    const qreal s = size;
    // Rounded chevron pointing up in a 24-unit design space, rotated to the
    // requested direction (0 = up, clockwise). Chevrons read uniformly and stay
    // soft/rounded for all 8 directions, unlike solid triangles.
    p.translate(s * 0.5, s * 0.5);
    p.rotate(direction * 45.0);
    const qreal k = s / 24.0;
    p.scale(k, k);

    QPainterPath chevron;
    chevron.moveTo(-5.0, 1.6);
    chevron.lineTo(0.0, -3.6);
    chevron.lineTo(5.0, 1.6);

    QPen pen(color, 2.6);
    pen.setJoinStyle(Qt::RoundJoin);
    pen.setCapStyle(Qt::RoundCap);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    p.drawPath(chevron);
    return pm;
}

QPixmap ptzStop(const QColor &color, int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    const qreal s = size;
    QRectF r(s * 0.30, s * 0.30, s * 0.40, s * 0.40);
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawRoundedRect(r, s * 0.08, s * 0.08);
    return pm;
}

QPixmap ptzZoom(bool zoomIn, const QColor &color, int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    const qreal s = size;

    // Soft disc background.
    p.setPen(Qt::NoPen);
    QColor disc = color;
    disc.setAlpha(28);
    p.setBrush(disc);
    p.drawEllipse(QRectF(0, 0, s, s));

    // Plus / minus strokes, centered.
    QPen pen(color, s * 0.11);
    pen.setCapStyle(Qt::RoundCap);
    p.setPen(pen);
    const qreal cx = s * 0.5, cy = s * 0.5, arm = s * 0.20;
    p.drawLine(QPointF(cx - arm, cy), QPointF(cx + arm, cy));
    if (zoomIn) {
        p.drawLine(QPointF(cx, cy - arm), QPointF(cx, cy + arm));
    }
    return pm;
}

QPixmap chevron(bool right, const QColor &color, int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);
    const qreal s = size;
    p.translate(s * 0.5, s * 0.5);
    if (!right) {
        p.rotate(180.0);
    }
    p.scale(s / 24.0, s / 24.0);

    QPainterPath path;
    path.moveTo(-3.5, -6.5);
    path.lineTo(3.5, 0.0);
    path.lineTo(-3.5, 6.5);

    QPen pen(color, 2.6);
    pen.setJoinStyle(Qt::RoundJoin);
    pen.setCapStyle(Qt::RoundCap);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
    return pm;
}

QPixmap brandHero(int size)
{
    // The login brand panel reuses the app mark for one consistent identity.
    return appLogo(size);
}

} // namespace icons
} // namespace zp
