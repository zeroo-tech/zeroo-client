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
#include <QHash>
#include <cstdlib>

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

namespace {

// Path outlines lifted from the Zeroo web player icon font ("ic" face).
// Normalised onto the same 24-unit design grid as the stroked glyph set
// (x * 0.024, 24 - y * 0.024); only absolute M/L/H/V/Q/Z commands.
const char *webGlyphData(Glyph g)
{
    switch (g) {
    case VolumeOff: return "M16.01 12Q16.01 12.84 15.77 13.66L16.56 14.42Q16.99 13.25 16.99 12Q17.02 10.61 16.46 9.32Q15.91 8.04 14.9 7.08Q14.76 6.94 14.56 6.95Q14.35 6.96 14.21 7.1Q14.06 7.25 14.08 7.45Q14.09 7.66 14.23 7.8Q15.1 8.62 15.55 9.72Q16.01 10.82 16.01 12ZM12 17.5 7.46 13.99H4.99V10.01H7.46L7.7 9.82L6.89 9H4.99Q4.58 9 4.3 9.29Q4.01 9.58 4.01 10.01V13.99Q4.01 14.42 4.3 14.71Q4.58 15 4.99 15H7.13L12.19 18.89Q12.36 19.03 12.56 19Q12.77 18.96 12.89 18.82Q13.01 18.67 12.98 18.5H13.01V15.12L12 14.11ZM19.01 12Q19.01 14.06 18 15.86L18.72 16.61Q19.85 14.74 19.98 12.61Q20.11 10.49 19.3 8.51Q18.48 6.53 16.82 5.14Q16.58 4.94 16.32 5.04Q16.06 5.14 16 5.42Q15.94 5.71 16.18 5.88Q17.52 7.03 18.26 8.63Q19.01 10.22 19.01 12ZM12 6.5V9.89L13.01 10.87V5.5H12.98Q13.01 5.33 12.89 5.18Q12.77 5.04 12.56 5Q12.36 4.97 12.19 5.11L9.38 7.27L10.1 7.97ZM16.1 18.82Q16.22 18.96 16.42 18.98Q16.61 19.01 16.78 18.89L16.08 18.22Q15.98 18.34 16 18.5Q16.01 18.67 16.1 18.82ZM14.21 16.92Q14.33 17.04 14.52 17.06Q14.71 17.09 14.86 16.97L14.16 16.3Q14.06 16.44 14.08 16.61Q14.09 16.78 14.21 16.92ZM5.86 5.14Q5.71 4.99 5.51 5Q5.3 5.02 5.16 5.16Q5.02 5.3 5 5.51Q4.99 5.71 5.14 5.86L18.14 18.86Q18.29 19.01 18.49 19Q18.7 18.98 18.84 18.84Q18.98 18.7 19 18.49Q19.01 18.29 18.86 18.14Z";
    case VolumeOn: return "M16.82 5.14Q16.58 4.94 16.32 5.04Q16.06 5.14 16 5.42Q15.94 5.71 16.18 5.88Q17.52 7.03 18.26 8.63Q19.01 10.22 19.01 12Q19.01 13.78 18.26 15.37Q17.52 16.97 16.18 18.12Q15.94 18.29 16 18.58Q16.06 18.86 16.32 18.96Q16.58 19.06 16.82 18.86Q18.34 17.59 19.16 15.79Q19.99 13.99 19.99 12Q19.99 10.01 19.16 8.21Q18.34 6.41 16.82 5.14ZM12.89 5.18Q12.77 5.04 12.56 5Q12.36 4.97 12.19 5.11L7.13 9H4.99Q4.58 9 4.3 9.29Q4.01 9.58 4.01 10.01V13.99Q4.01 14.42 4.3 14.71Q4.58 15 4.99 15H7.13L12.19 18.89Q12.36 19.03 12.56 19Q12.77 18.96 12.89 18.82Q13.01 18.67 12.98 18.5H13.01V5.5H12.98Q13.01 5.33 12.89 5.18ZM12 17.47 7.46 13.99H4.99V10.01H7.46L12 6.5ZM14.9 7.08Q14.76 6.94 14.56 6.95Q14.35 6.96 14.21 7.1Q14.06 7.25 14.08 7.45Q14.09 7.66 14.23 7.8Q15.07 8.64 15.54 9.73Q16.01 10.82 16.01 12.01Q16.01 13.2 15.54 14.29Q15.07 15.38 14.23 16.2Q14.09 16.34 14.08 16.55Q14.06 16.75 14.21 16.91Q14.35 17.06 14.56 17.08Q14.76 17.09 14.9 16.94Q15.91 15.96 16.45 14.68Q16.99 13.39 16.99 12Q16.99 10.61 16.45 9.32Q15.91 8.04 14.9 7.08Z";
    case Magnify: return "M10.51 4.01Q12.26 4.01 13.75 4.88Q15.24 5.76 16.12 7.25Q16.99 8.74 16.99 10.51Q16.99 11.69 16.58 12.78Q16.18 13.87 15.43 14.74L19.51 18.79Q19.66 18.94 19.66 19.14Q19.66 19.34 19.5 19.5Q19.34 19.66 19.14 19.66Q18.94 19.66 18.79 19.51L14.74 15.43Q13.87 16.18 12.78 16.58Q11.69 16.99 10.51 16.99Q8.74 16.99 7.25 16.12Q5.76 15.24 4.88 13.75Q4.01 12.26 4.01 10.5Q4.01 8.74 4.88 7.25Q5.76 5.76 7.25 4.88Q8.74 4.01 10.51 4.01ZM10.51 4.99Q9 4.99 7.74 5.74Q6.48 6.48 5.74 7.74Q4.99 9 4.99 10.5Q4.99 12 5.74 13.26Q6.48 14.52 7.74 15.26Q9 16.01 10.5 16.01Q12 16.01 13.26 15.26Q14.52 14.52 15.26 13.26Q16.01 12 16.01 10.5Q16.01 9 15.26 7.74Q14.52 6.48 13.26 5.74Q12 4.99 10.51 4.99ZM10.51 7.01Q10.7 7.01 10.85 7.15Q10.99 7.3 10.99 7.49V10.01H13.51Q13.7 10.01 13.85 10.15Q13.99 10.3 13.99 10.5Q13.99 10.7 13.85 10.85Q13.7 10.99 13.49 10.99H10.99V13.49Q10.99 13.7 10.85 13.85Q10.7 13.99 10.5 13.99Q10.3 13.99 10.15 13.85Q10.01 13.7 10.01 13.51V10.99H7.51Q7.3 10.99 7.15 10.85Q7.01 10.7 7.01 10.5Q7.01 10.3 7.15 10.15Q7.3 10.01 7.49 10.01H10.01V7.49Q10.01 7.3 10.15 7.15Q10.3 7.01 10.51 7.01Z";
    case Snapshot: return "M12 7.99Q10.92 7.99 10 8.53Q9.07 9.07 8.53 10Q7.99 10.92 7.99 12Q7.99 13.08 8.53 14Q9.07 14.93 10 15.47Q10.92 16.01 12 16.01Q13.08 16.01 14 15.47Q14.93 14.93 15.47 14Q16.01 13.08 16.01 12Q16.01 11.21 15.7 10.48Q15.38 9.74 14.82 9.18Q14.26 8.62 13.52 8.3Q12.79 7.99 12 7.99ZM12 15Q11.18 15 10.5 14.59Q9.82 14.18 9.41 13.5Q9 12.82 9 12Q9 11.18 9.41 10.5Q9.82 9.82 10.5 9.41Q11.18 9 12 9Q12.82 9 13.5 9.41Q14.18 9.82 14.59 10.5Q15 11.18 15 12Q15 12.6 14.77 13.15Q14.54 13.7 14.12 14.12Q13.7 14.54 13.15 14.77Q12.6 15 12 15ZM19.01 7.01H16.7L14.86 5.14Q14.71 4.99 14.5 4.99H9.5Q9.29 4.99 9.14 5.14L7.3 7.01H4.99Q4.58 7.01 4.3 7.3Q4.01 7.58 4.01 7.99V16.99Q4.01 17.42 4.3 17.71Q4.58 18 4.99 18H19.01Q19.42 18 19.7 17.71Q19.99 17.42 19.99 16.99V7.99Q19.99 7.58 19.7 7.3Q19.42 7.01 19.01 7.01ZM19.01 16.99H4.99V7.99H7.51Q7.7 7.99 7.85 7.85L9.7 6H14.3L16.15 7.85Q16.3 7.99 16.51 7.99H19.01ZM12 10.01Q11.16 10.01 10.58 10.58Q10.01 11.16 10.01 12Q10.01 12.22 10.15 12.36Q10.3 12.5 10.5 12.5Q10.7 12.5 10.85 12.36Q10.99 12.22 10.99 12Q10.99 11.59 11.29 11.29Q11.59 10.99 12 10.99Q12.22 10.99 12.36 10.85Q12.5 10.7 12.5 10.5Q12.5 10.3 12.36 10.15Q12.22 10.01 12 10.01Z";
    case Aspect43: return "M19.99 4.99Q20.42 4.99 20.71 5.29Q21 5.59 21 6V19.01Q21 19.42 20.71 19.7Q20.42 19.99 19.99 19.99H4.01Q3.58 19.99 3.29 19.7Q3 19.42 3 19.01V6Q3 5.59 3.29 5.29Q3.58 4.99 4.01 4.99ZM19.99 6H4.01V19.01H19.99ZM7.01 7.99V13.01H9V7.99H10.01V13.01H10.99V13.99H10.01V16.99H9V13.99H6V7.99ZM18 7.99V16.99H13.99V16.01H16.99V13.01H13.99V12H16.99V9H13.99V7.99ZM13.01 15V16.01H12V15ZM13.01 9V10.01H12V9Z";
    case Aspect169: return "M19.99 4.99Q20.42 4.99 20.71 5.29Q21 5.59 21 6V19.01Q21 19.42 20.71 19.7Q20.42 19.99 19.99 19.99H4.01Q3.58 19.99 3.29 19.7Q3 19.42 3 19.01V6Q3 5.59 3.29 5.29Q3.58 4.99 4.01 4.99ZM19.99 6H4.01V19.01H19.99ZM10.99 7.99V9H7.99V12H10.99V16.99H7.01V7.99ZM6 7.99V16.99H4.99V7.99ZM18 7.99V16.99H13.99V16.01H16.99V13.01H13.99V7.99ZM10.01 13.01H7.99V16.01H10.01ZM13.01 15V16.01H12V15ZM16.99 9H15V12H16.99ZM13.01 9V10.01H12V9Z";
    case AspectFit: return "M19.99 4.99Q20.42 4.99 20.71 5.29Q21 5.59 21 6V19.01Q21 19.42 20.71 19.7Q20.42 19.99 19.99 19.99H4.01Q3.58 19.99 3.29 19.7Q3 19.42 3 19.01V6Q3 5.59 3.29 5.29Q3.58 4.99 4.01 4.99ZM19.99 6H4.01V19.01H19.99ZM16.99 7.99Q17.42 7.99 17.71 8.29Q18 8.59 18 9V16.01Q18 16.42 17.71 16.7Q17.42 16.99 16.99 16.99H7.01Q6.58 16.99 6.29 16.7Q6 16.42 6 16.01V9Q6 8.59 6.29 8.29Q6.58 7.99 7.01 7.99ZM16.99 9H7.01V16.01H16.99Z";
    case AspectFill: return "M19.99 4.99Q20.42 4.99 20.71 5.29Q21 5.59 21 6V19.01Q21 19.42 20.71 19.7Q20.42 19.99 19.99 19.99H4.01Q3.58 19.99 3.29 19.7Q3 19.42 3 19.01V6Q3 5.59 3.29 5.29Q3.58 4.99 4.01 4.99ZM19.99 6H4.01V19.01H19.99ZM15 7.99Q15.41 7.99 15.71 8.29Q16.01 8.59 16.01 9V16.01Q16.01 16.42 15.71 16.7Q15.41 16.99 15 16.99H9Q8.59 16.99 8.29 16.7Q7.99 16.42 7.99 16.01V9Q7.99 8.59 8.29 8.29Q8.59 7.99 9 7.99ZM15 9H9V16.01H15ZM19.01 10.01V15L16.51 12.5ZM4.99 10.01 7.51 12.5 4.99 15Z";
    case RecordCam: return "M12.5 4.99Q10.46 4.99 8.71 6.02Q7.01 7.01 6.02 8.71Q4.99 10.46 4.99 12.5Q4.99 14.54 6.02 16.3Q7.01 17.98 8.71 18.98Q10.46 19.99 12.5 19.99Q14.54 19.99 16.3 18.98Q17.98 17.98 18.98 16.3Q19.99 14.54 19.99 12.5Q19.99 10.46 18.98 8.71Q17.98 7.01 16.3 6.02Q14.54 4.99 12.5 4.99ZM12.5 19.01Q10.73 19.01 9.24 18.13Q7.75 17.26 6.88 15.76Q6 14.26 6 12.49Q6 10.73 6.88 9.24Q7.75 7.75 9.24 6.88Q10.73 6 12.49 6Q14.26 6 15.76 6.88Q17.26 7.75 18.13 9.24Q19.01 10.73 19.01 12.49Q19.01 14.26 18.13 15.76Q17.26 17.26 15.76 18.13Q14.26 19.01 12.5 19.01ZM12.5 9Q11.54 9 10.74 9.47Q9.94 9.94 9.47 10.74Q9 11.54 9 12.49Q9 13.44 9.47 14.24Q9.94 15.05 10.74 15.53Q11.54 16.01 12.49 16.01Q13.44 16.01 14.24 15.53Q15.05 15.05 15.53 14.24Q16.01 13.44 16.01 12.49Q16.01 11.54 15.53 10.74Q15.05 9.94 14.24 9.47Q13.44 9 12.5 9Z";
    case Expand: return "M16.39 6.62 15.1 5.35Q15.05 5.28 15.05 5.2Q15.05 5.11 15.11 5.05Q15.17 4.99 15.24 4.99H19.01V8.76Q19.01 8.83 18.95 8.89Q18.89 8.95 18.8 8.95Q18.72 8.95 18.65 8.9L17.23 7.49L14.86 9.86Q14.71 10.01 14.51 10.01Q14.3 10.01 14.16 9.86Q14.02 9.72 14.02 9.5Q14.02 9.29 14.16 9.14L16.39 6.91Q16.44 6.86 16.44 6.78Q16.44 6.7 16.39 6.62ZM7.46 6.77 9.84 9.14Q9.98 9.29 9.98 9.5Q9.98 9.72 9.84 9.86Q9.7 10.01 9.49 10.01Q9.29 10.01 9.14 9.86L6.77 7.49L5.35 8.9Q5.28 8.95 5.2 8.95Q5.11 8.95 5.05 8.89Q4.99 8.83 4.99 8.76V4.99H8.76Q8.83 4.99 8.89 5.05Q8.95 5.11 8.95 5.2Q8.95 5.28 8.9 5.35ZM14.16 14.86Q14.02 14.71 14.02 14.51Q14.02 14.3 14.16 14.15Q14.3 13.99 14.51 13.99Q14.71 13.99 14.86 14.14L17.23 16.51L18.65 15.1Q18.72 15.05 18.8 15.05Q18.89 15.05 18.95 15.11Q19.01 15.17 19.01 15.24V19.01H15.24Q15.17 19.01 15.11 18.95Q15.05 18.89 15.05 18.8Q15.05 18.72 15.1 18.65L16.54 17.23ZM8.76 19.01H4.99V15.24Q4.99 15.17 5.05 15.11Q5.11 15.05 5.2 15.05Q5.28 15.05 5.35 15.1L6.77 16.51L9.14 14.14Q9.29 13.99 9.49 13.99Q9.7 13.99 9.84 14.15Q9.98 14.3 9.98 14.51Q9.98 14.71 9.84 14.86L7.46 17.23L8.9 18.65Q8.95 18.72 8.95 18.8Q8.95 18.89 8.89 18.95Q8.83 19.01 8.76 19.01Z";
    case CloseAlt: return "M17.86 17.14Q18 17.28 18 17.5Q18 17.71 17.86 17.86Q17.71 18 17.5 18Q17.28 18 17.14 17.86L12 12.72L6.86 17.86Q6.72 18 6.5 18Q6.29 18 6.14 17.86Q6 17.71 6 17.5Q6 17.28 6.14 17.14L11.28 12L6.14 6.86Q6 6.72 6 6.5Q6 6.29 6.14 6.14Q6.29 6 6.5 6Q6.72 6 6.86 6.14L12 11.28L17.14 6.14Q17.28 6 17.5 6Q17.71 6 17.86 6.14Q18 6.29 18 6.5Q18 6.72 17.86 6.86L12.72 12Z";
    case Layout1: return "M19.51 4.01Q19.7 4.01 19.85 4.15Q19.99 4.3 19.99 4.49V20.5Q19.99 20.71 19.85 20.86Q19.7 21 19.49 21H19.51H3.5Q3.29 21 3.14 20.86Q3 20.71 3 20.5V4.49Q3 4.3 3.14 4.15Q3.29 4.01 3.5 4.01ZM19.01 4.99H4.01V19.99H19.01ZM17.5 6Q17.71 6 17.86 6.14Q18 6.29 18 6.5V18.5Q18 18.7 17.86 18.85Q17.71 19.01 17.5 19.01H5.5Q5.3 19.01 5.15 18.85Q4.99 18.7 4.99 18.5V6.5Q4.99 6.29 5.15 6.14Q5.3 6 5.5 6ZM16.99 7.01H6V18H16.99Z";
    case Layout2x2: return "M19.51 4.01Q19.7 4.01 19.85 4.15Q19.99 4.3 19.99 4.49V20.5Q19.99 20.71 19.85 20.86Q19.7 21 19.49 21H19.51H3.5Q3.29 21 3.14 20.86Q3 20.71 3 20.5V4.49Q3 4.3 3.14 4.15Q3.29 4.01 3.5 4.01ZM10.99 13.01H4.01V19.99H10.99ZM19.01 13.01H12V19.99H19.01ZM10.99 4.99H4.01V12H10.99ZM19.01 4.99H12V12H19.01Z";
    case Layout3x3: return "M19.51 4.01Q19.7 4.01 19.85 4.15Q19.99 4.3 19.99 4.49V20.5Q19.99 20.71 19.85 20.86Q19.7 21 19.49 21H19.51H3.5Q3.29 21 3.14 20.86Q3 20.71 3 20.5V4.49Q3 4.3 3.14 4.15Q3.29 4.01 3.5 4.01ZM7.99 16.01H4.01V19.99H7.99ZM13.99 16.01H9V19.99H13.99ZM19.01 16.01H15V19.99H19.01ZM7.99 10.01H4.01V15H7.99ZM13.99 10.01H9V15H13.99ZM19.01 10.01H15V15H19.01ZM7.99 4.99H4.01V9H7.99ZM13.99 4.99H9V9H13.99ZM19.01 4.99H15V9H19.01Z";
    case Layout4x4: return "M19.51 4.01Q19.7 4.01 19.85 4.15Q19.99 4.3 19.99 4.49V20.5Q19.99 20.71 19.85 20.86Q19.7 21 19.49 21H19.51H3.5Q3.29 21 3.14 20.86Q3 20.71 3 20.5V4.49Q3 4.3 3.14 4.15Q3.29 4.01 3.5 4.01ZM7.01 16.99H4.01V19.99H7.01ZM10.99 16.99H7.99V19.99H10.99ZM15 16.99H12V19.99H15ZM19.01 16.99H16.01V19.99H19.01ZM7.01 13.01H4.01V16.01H7.01ZM10.99 13.01H7.99V16.01H10.99ZM15 13.01H12V16.01H15ZM19.01 13.01H16.01V16.01H19.01ZM7.01 9H4.01V12H7.01ZM10.99 9H7.99V12H10.99ZM15 9H12V12H15ZM19.01 9H16.01V12H19.01ZM7.01 4.99H4.01V7.99H7.01ZM10.99 4.99H7.99V7.99H10.99ZM15 4.99H12V7.99H15ZM19.01 4.99H16.01V7.99H19.01Z";
    case Layout1p5: return "M19.51 4.01Q19.68 4.01 19.82 4.12Q19.97 4.22 19.99 4.42V4.49V20.5Q19.99 20.69 19.88 20.82Q19.78 20.95 19.58 21H19.51H3.5Q3.31 21 3.18 20.88Q3.05 20.76 3 20.59V20.5V4.49Q3 4.32 3.12 4.18Q3.24 4.03 3.41 4.01H3.5ZM9 16.01H4.01V19.99H9ZM13.99 16.01H10.01V19.99H13.99ZM19.01 16.01H15V19.99H19.01ZM13.99 4.99H4.01V15H13.99ZM19.01 10.99H15V15H19.01ZM19.01 4.99H15V10.01H19.01Z";
    case PtzDirUp: return "M12.73 3.4 20.39 17.95Q20.55 18.26 20.45 18.59Q20.34 18.91 20.04 19.08Q19.83 19.17 19.59 19.16Q19.36 19.15 19.17 19.01L12.05 13.99L4.8 19.05Q4.52 19.24 4.18 19.18Q3.84 19.12 3.66 18.84Q3.52 18.66 3.5 18.42Q3.49 18.19 3.59 17.98L11.27 3.4Q11.41 3.09 11.75 2.99Q12.09 2.88 12.4 3.05Q12.49 3.12 12.59 3.2Q12.68 3.28 12.73 3.4Z";
    case PtzDirDown: return "M12.73 19.59 20.39 5.06Q20.55 4.76 20.45 4.43Q20.34 4.1 20.04 3.94Q19.83 3.82 19.59 3.83Q19.36 3.84 19.17 3.98L12.05 9L4.8 3.96Q4.52 3.75 4.18 3.82Q3.84 3.89 3.66 4.17Q3.52 4.36 3.5 4.59Q3.49 4.83 3.59 5.02L11.27 19.59Q11.41 19.9 11.75 20Q12.09 20.11 12.4 19.95Q12.49 19.9 12.59 19.8Q12.68 19.71 12.73 19.59Z";
    case PtzDirLeft: return "M3.89 12.23 18.45 19.9Q18.75 20.06 19.08 19.96Q19.41 19.85 19.57 19.55Q19.69 19.34 19.66 19.1Q19.64 18.87 19.5 18.68L14.51 11.55L19.55 4.31Q19.73 4.03 19.68 3.69Q19.62 3.35 19.34 3.14Q19.15 3.02 18.91 3Q18.68 2.98 18.47 3.09L3.89 10.76Q3.59 10.92 3.49 11.25Q3.4 11.58 3.56 11.88Q3.61 12 3.7 12.09Q3.8 12.19 3.89 12.23Z";
    case PtzDirRight: return "M21.09 10.76 6.56 3.12Q6.26 2.95 5.93 3.06Q5.6 3.16 5.44 3.47Q5.32 3.66 5.33 3.89Q5.34 4.12 5.48 4.34L10.5 11.46L5.46 18.7Q5.25 18.98 5.32 19.32Q5.39 19.66 5.67 19.85Q5.86 19.99 6.09 20Q6.33 20.02 6.52 19.9L21.09 12.23Q21.4 12.07 21.5 11.74Q21.61 11.41 21.45 11.11Q21.4 10.99 21.3 10.91Q21.21 10.83 21.09 10.76Z";
    case PtzDirUpLeft: return "M9.26 8.72 17.98 11.62Q18.14 11.7 18.21 11.85Q18.28 12 18.23 12.16Q18.21 12.26 18.14 12.32Q18.07 12.38 17.98 12.42L13.97 13.97L12.42 18Q12.35 18.14 12.2 18.21Q12.05 18.28 11.88 18.23Q11.79 18.19 11.73 18.13Q11.67 18.07 11.62 17.98L8.72 9.26Q8.67 9.09 8.75 8.94Q8.84 8.79 9 8.72Q9.05 8.7 9.12 8.7Q9.19 8.7 9.26 8.72Z";
    case PtzDirUpRight: return "M15.28 9.26 12.38 17.98Q12.3 18.14 12.15 18.21Q12 18.28 11.84 18.23Q11.74 18.21 11.68 18.14Q11.62 18.07 11.58 17.98L10.03 13.97L6 12.42Q5.86 12.35 5.79 12.2Q5.72 12.05 5.77 11.88Q5.81 11.79 5.87 11.73Q5.93 11.67 6.02 11.62L14.74 8.72Q14.91 8.67 15.06 8.75Q15.21 8.84 15.28 9Q15.3 9.05 15.3 9.12Q15.3 9.19 15.28 9.26Z";
    case PtzDirDownLeft: return "M8.72 14.74 11.62 6.02Q11.7 5.86 11.85 5.79Q12 5.72 12.16 5.77Q12.26 5.79 12.32 5.86Q12.38 5.93 12.42 6.02L13.97 10.03L18 11.58Q18.14 11.65 18.21 11.8Q18.28 11.95 18.23 12.12Q18.19 12.21 18.13 12.27Q18.07 12.33 17.98 12.38L9.26 15.28Q9.09 15.33 8.94 15.25Q8.79 15.16 8.72 15Q8.7 14.95 8.7 14.88Q8.7 14.81 8.72 14.74Z";
    case PtzDirDownRight: return "M14.74 15.28 6.02 12.38Q5.86 12.3 5.79 12.15Q5.72 12 5.77 11.84Q5.79 11.74 5.86 11.68Q5.93 11.62 6.02 11.58L10.03 10.03L11.58 6Q11.65 5.86 11.8 5.79Q11.95 5.72 12.12 5.77Q12.21 5.81 12.27 5.87Q12.33 5.93 12.38 6.02L15.28 14.74Q15.33 14.91 15.25 15.06Q15.16 15.21 15 15.28Q14.95 15.3 14.88 15.3Q14.81 15.3 14.74 15.28Z";
    case PtzPreset: return "M15.21 8.6Q15.21 8.6 15.45 7.88Q15.68 7.17 15.96 6.3Q16.24 5.44 16.43 4.71Q16.62 4.01 16.5 4.01Q14.93 4.08 13.99 4.59Q13.05 5.11 12 5.39Q11.18 5.77 9.59 5.33Q7.99 4.9 7.99 4.9L10.9 14.6Q10.9 14.6 12.23 14.06Q13.57 13.52 14.7 13.01Q15.82 12.47 15.93 12.01Q16.03 11.55 16.99 11.39Q17.16 11.39 18.06 11.4Q18.96 11.41 19.1 11.51L15.21 8.6ZM5.6 4.9 5.3 4.99Q5.37 5.16 5.3 5.34Q5.23 5.53 4.99 5.6L9.49 19.71Q9.66 19.62 9.84 19.73Q10.03 19.85 10.1 19.99L10.5 19.9Q10.43 19.76 10.5 19.57Q10.57 19.38 10.8 19.29L6.21 5.2Q6.05 5.27 5.86 5.2Q5.67 5.13 5.6 4.9Z";
    case PtzCruise: return "M12.49 16.99Q11.67 16.99 10.92 16.77Q10.17 16.55 9.49 16.1L11.6 13.99H6V19.71L8.11 17.51Q9 18.16 10.11 18.53Q11.23 18.89 12.49 18.89Q13.99 18.89 15.33 18.35Q16.64 17.81 17.64 16.86Q18.63 15.91 19.27 14.65Q19.9 13.36 19.99 11.91H18Q17.88 12.98 17.41 13.92Q16.95 14.86 16.22 15.54Q15.49 16.22 14.53 16.62Q13.59 16.99 12.49 16.99ZM7.01 11.51Q7.01 10.38 7.43 9.38Q7.88 8.37 8.62 7.62Q9.38 6.87 10.38 6.45Q11.37 6 12.49 6Q13.71 6 14.78 6.49Q15.84 6.98 16.59 7.8L14.39 10.01H19.99V4.29L18 6.4Q16.95 5.27 15.55 4.64Q14.16 4.01 12.49 4.01Q10.97 4.01 9.61 4.59Q8.23 5.18 7.21 6.21Q6.19 7.24 5.6 8.6Q4.99 9.96 4.99 11.51Q4.99 11.65 4.99 11.75Q4.99 11.86 4.99 12H7.01Q7.01 11.86 7.01 11.75Q7.01 11.65 7.01 11.51ZM10.99 11.51Q10.99 12.09 11.45 12.55Q11.91 13.01 12.49 13.01Q13.1 13.01 13.55 12.55Q13.99 12.09 13.99 11.51Q13.99 10.9 13.55 10.45Q13.1 10.01 12.49 10.01Q11.91 10.01 11.45 10.45Q10.99 10.9 10.99 11.51Z";
    case PtzTrack: return "M19.99 13.2V6.8L13.71 8.3L16.1 10.2L11.7 14.6L8.6 11.51Q8.37 11.27 8.04 11.27Q7.71 11.27 7.41 11.51L3.21 15.7Q2.98 15.91 2.98 16.24Q2.98 16.57 3.21 16.8Q3.42 17.02 3.76 17.02Q4.1 17.02 4.41 16.8L7.99 13.2L11.11 16.29Q11.25 16.45 11.4 16.48Q11.55 16.5 11.7 16.5Q11.86 16.5 12 16.44Q12.14 16.38 12.3 16.29L17.39 11.2L19.99 13.2Z";
    case PtzRotate: return "M12.07 18Q12.1 18 12.14 18Q13.78 18 15.14 17.2Q16.51 16.39 17.33 15.01Q18.14 13.63 18.14 12Q18.14 10.9 17.64 9.65Q17.16 8.47 16.44 7.66L14.4 9.72Q14.28 9.84 14.09 9.84Q13.9 9.84 13.76 9.71Q13.63 9.58 13.63 9.41V3H20.09Q20.28 3 20.41 3.12Q20.54 3.24 20.54 3.43Q20.54 3.62 20.42 3.77L18.62 5.66Q19.75 6.89 20.42 8.57Q21.14 10.32 21.14 12Q21.14 14.45 19.92 16.54Q18.72 18.58 16.68 19.78Q14.59 21 12.14 21H12Q9.55 21 7.46 19.78Q5.42 18.58 4.22 16.54Q3 14.45 3 12Q3 10.32 3.72 8.57Q4.39 6.89 5.5 5.66L3.72 3.77Q3.58 3.62 3.59 3.43Q3.6 3.24 3.73 3.12Q3.86 3 4.03 3H10.51V9.41Q10.49 9.58 10.37 9.71Q10.25 9.84 10.06 9.84Q9.86 9.84 9.72 9.72L7.7 7.66Q6.98 8.47 6.5 9.65Q6 10.9 6 12Q6 13.63 6.8 15.01Q7.61 16.39 8.99 17.2Q10.37 18 12 18H12.07Z";
    case PtzZoomIn: return "M16.99 6V3H16.01V6H13.01V7.01H16.01V10.01H16.99V7.01H19.99V6ZM14.11 15.89Q15 14.69 15 13.01Q15 11.62 14.34 10.48Q13.68 9.34 12.53 8.66Q11.38 7.99 10 7.99Q8.62 7.99 7.48 8.66Q6.34 9.34 5.66 10.48Q4.99 11.62 4.99 13Q4.99 14.38 5.66 15.53Q6.34 16.68 7.48 17.34Q8.62 18 10.01 18Q11.69 18 12.91 17.09L14.59 18.79Q14.76 18.96 15 18.96Q15.24 18.96 15.41 18.79L15.79 18.41Q15.96 18.24 15.96 18Q15.96 17.76 15.79 17.59ZM10.01 16.99Q8.93 16.99 8 16.45Q7.08 15.91 6.54 15Q6 14.09 6 13.01Q6 11.93 6.54 11Q7.08 10.08 8 9.54Q8.93 9 10.01 9Q11.09 9 12 9.54Q12.91 10.08 13.45 11Q13.99 11.93 13.99 13.01Q13.99 14.09 13.45 15Q12.91 15.91 12 16.45Q11.09 16.99 10.01 16.99Z";
    case PtzZoomOut: return "M14.11 15.89Q15 14.69 15 13.01Q15 11.62 14.34 10.48Q13.68 9.34 12.53 8.66Q11.38 7.99 10 7.99Q8.62 7.99 7.48 8.66Q6.34 9.34 5.66 10.48Q4.99 11.62 4.99 13Q4.99 14.38 5.66 15.53Q6.34 16.68 7.48 17.34Q8.62 18 10.01 18Q11.69 18 12.91 17.09L14.59 18.79Q14.76 18.96 15 18.96Q15.24 18.96 15.41 18.79L15.79 18.41Q15.96 18.24 15.96 18Q15.96 17.76 15.79 17.59ZM10.01 17.09Q8.93 17.09 8 16.56Q7.08 16.03 6.54 15.11Q6 14.18 6 13.1Q6 12.02 6.54 11.1Q7.08 10.18 8 9.64Q8.93 9.1 10.01 9.1Q11.09 9.1 12 9.64Q12.91 10.18 13.45 11.1Q13.99 12.02 13.99 13.1Q13.99 14.18 13.45 15.11Q12.91 16.03 12 16.56Q11.09 17.09 10.01 17.11ZM13.01 6.1V7.1H19.01V6.1Z";
    default: return nullptr;
    }
}

// Parses the subset of SVG path syntax that the font export emits (absolute
// M/L/H/V/Q/C/Z) into a QPainterPath on the 24-unit design grid.
QPainterPath parseWebGlyphPath(const char *d)
{
    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    if (!d) {
        return path;
    }
    const char *s = d;
    QPointF cur(0, 0);
    QPointF start(0, 0);
    auto skipSep = [&s]() {
        while (*s == ' ' || *s == ',' || *s == '\n' || *s == '\r' || *s == '\t') {
            ++s;
        }
    };
    auto number = [&s, &skipSep]() {
        skipSep();
        char *end = nullptr;
        const qreal v = std::strtod(s, &end);
        s = end;
        return v;
    };
    char cmd = 0;
    for (;;) {
        skipSep();
        if (*s == '\0') {
            break;
        }
        if (*s >= 'A' && *s <= 'Z') {
            cmd = *s++;
        }
        switch (cmd) {
        case 'M': {
            const qreal x = number();
            const qreal y = number();
            cur = QPointF(x, y);
            start = cur;
            path.moveTo(cur);
            cmd = 'L';      // implicit repeats after M are lineto pairs
            break;
        }
        case 'L': {
            const qreal x = number();
            const qreal y = number();
            cur = QPointF(x, y);
            path.lineTo(cur);
            break;
        }
        case 'H':
            cur.setX(number());
            path.lineTo(cur);
            break;
        case 'V':
            cur.setY(number());
            path.lineTo(cur);
            break;
        case 'Q': {
            const qreal c1x = number();
            const qreal c1y = number();
            const qreal x = number();
            const qreal y = number();
            cur = QPointF(x, y);
            path.quadTo(QPointF(c1x, c1y), cur);
            break;
        }
        case 'C': {
            const qreal c1x = number();
            const qreal c1y = number();
            const qreal c2x = number();
            const qreal c2y = number();
            const qreal x = number();
            const qreal y = number();
            cur = QPointF(x, y);
            path.cubicTo(QPointF(c1x, c1y), QPointF(c2x, c2y), cur);
            break;
        }
        case 'Z':
            path.closeSubpath();
            cur = start;
            cmd = 0;
            break;
        default:
            return path;    // unsupported syntax: keep whatever parsed so far
        }
    }
    return path;
}

QPainterPath webGlyphPath(Glyph g)
{
    // Parse once per glyph: refreshFooterIcons() rebuilds every bar icon on
    // each theme switch.
    static QHash<int, QPainterPath> cache;
    const auto it = cache.constFind(int(g));
    if (it != cache.constEnd()) {
        return it.value();
    }
    const QPainterPath path = parseWebGlyphPath(webGlyphData(g));
    cache.insert(int(g), path);
    return path;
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
    // Web-player glyphs: filled outlines ported from the web icon font
    // (see webGlyphData); drawn through the same filledPath tail below.
    case VolumeOn: case VolumeOff: case Magnify: case Snapshot:
    case Aspect43: case Aspect169: case AspectFit: case AspectFill:
    case Expand: case RecordCam: case CloseAlt:
    case Layout1: case Layout2x2: case Layout3x3: case Layout4x4: case Layout1p5:
        filledPath = webGlyphPath(g);
        break;
    // PTZ panel glyphs (web PTZ icon font): solid direction triangles,
    // rotate hub, zoom magnifiers and the preset/cruise/pattern tab icons.
    case PtzDirUp: case PtzDirDown: case PtzDirLeft: case PtzDirRight:
    case PtzDirUpLeft: case PtzDirUpRight: case PtzDirDownLeft: case PtzDirDownRight:
    case PtzRotate: case PtzZoomIn: case PtzZoomOut:
    case PtzPreset: case PtzCruise: case PtzTrack:
        filledPath = webGlyphPath(g);
        break;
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
    case AspectTrigger:
        // Four crop-corner brackets: 画面尺寸 / 比例入口。html 的「实心框+两个
        // 小角标」缩到 16px 会糊成一个方框，故用四角裁切框，小尺寸下仍清晰可辨。
        path.moveTo(3.5, 10);  path.lineTo(3.5, 5);  path.lineTo(8.5, 5);
        path.moveTo(20.5, 10); path.lineTo(20.5, 5); path.lineTo(15.5, 5);
        path.moveTo(3.5, 14);  path.lineTo(3.5, 19); path.lineTo(8.5, 19);
        path.moveTo(20.5, 14); path.lineTo(20.5, 19); path.lineTo(15.5, 19);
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
