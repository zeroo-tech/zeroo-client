#include "config/watermark.h"
#include "config/app_config.h"

#include <QAbstractSocket>
#include <QFont>
#include <QFontMetrics>
#include <QHostAddress>
#include <QNetworkAddressEntry>
#include <QNetworkInterface>
#include <QPainter>
#include <QStringList>
#include <QtMath>

namespace zp {
namespace watermark {

namespace {
QString g_user;

QString localIpv4()
{
    const auto ifaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface &ni : ifaces) {
        const auto flags = ni.flags();
        if (!(flags & QNetworkInterface::IsUp) || (flags & QNetworkInterface::IsLoopBack)) {
            continue;
        }
        for (const QNetworkAddressEntry &e : ni.addressEntries()) {
            const QHostAddress a = e.ip();
            if (a.protocol() == QAbstractSocket::IPv4Protocol && !a.isLoopback()) {
                return a.toString();
            }
        }
    }
    return QString();
}
} // namespace

void setUsername(const QString &name)
{
    g_user = name;
}

QString text()
{
    AppConfig &cfg = AppConfig::instance();
    if (!cfg.watermarkEnabled()) {
        return QString();
    }
    QStringList lines;
    if (cfg.watermarkShowUser() && !g_user.isEmpty()) {
        lines << g_user;
    }
    if (cfg.watermarkShowIp()) {
        const QString ip = localIpv4();
        if (!ip.isEmpty()) {
            lines << ip;
        }
    }
    return lines.join(QLatin1Char('\n'));
}

QString assDialogue()
{
    const QString t = text();
    if (t.isEmpty()) {
        return QString();
    }
    AppConfig &cfg = AppConfig::instance();

    int an = 3; // bottom-right
    const QString pos = cfg.watermarkPosition();
    if (pos == QLatin1String("top-left")) {
        an = 7;
    } else if (pos == QLatin1String("top-right")) {
        an = 9;
    } else if (pos == QLatin1String("bottom-left")) {
        an = 1;
    }

    // ASS 透明度：00=不透明，FF=全透明；用不透明度反推。
    const int opacity = cfg.watermarkOpacity();
    const int alpha = (100 - opacity) * 255 / 100;
    const QString alphaHex = QString::number(alpha, 16).rightJustified(2, QLatin1Char('0')).toUpper();

    // 逐行加换行转义（ASS 里 \N 表示换行）。
    QString body = t;
    body.replace(QStringLiteral("\n"), QStringLiteral("\\N"));

    // 对齐 + 字号 + 描边 + 白色 + 透明度；层 0、时间 0、空样式名回落到 Default。
    const QString tag = QStringLiteral("{\\an%1\\fs30\\bord2\\shad0\\1c&HFFFFFF&\\1a&H%2&}")
                            .arg(an)
                            .arg(alphaHex);
    return QStringLiteral("Dialogue: 0,0:00:00.00,0:00:00.00,,,0,0,0,,%1%2").arg(tag, body);
}

QImage overlayImage(const QSize &size)
{
    if (size.width() <= 0 || size.height() <= 0) {
        return QImage();
    }
    const QString t = text();
    if (t.isEmpty()) {
        return QImage();
    }
    const int opacity = qBound(0, AppConfig::instance().watermarkOpacity(), 100);
    if (opacity <= 0) {
        return QImage();
    }
    const int alpha = opacity * 255 / 100;

    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    // 字号随画面缩小，保证小窗格上也“里铺满但不糊成一团”。
    QFont f;
    f.setPixelSize(qBound(9, qMin(size.width(), size.height()) / 30, 18));
    f.setBold(true);
    p.setFont(f);

    QFontMetrics fm(f);
    const QStringList lines = t.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    if (lines.isEmpty()) {
        return QImage();
    }
    const int lineH = fm.height();
    const int blockH = lineH * lines.size();
    int blockW = 0;
    for (const QString &line : lines) {
        blockW = qMax(blockW, fm.horizontalAdvance(line));
    }
    // 平铺步长：文字块 + 间隙（横向留白大一点，竖排列紧一点）。
    const int stepX = blockW + qMax(28, blockW / 2);
    const int stepY = blockH + qMax(20, blockH);

    // 斜放 -30° 后要铺满整个画面：在原坐标系里画到对角线半径之外即可。
    const double cx = size.width() / 2.0;
    const double cy = size.height() / 2.0;
    const double radius = qSqrt(double(size.width()) * size.width()
                                + double(size.height()) * size.height()) / 2.0
                          + qMax(stepX, stepY);

    p.translate(cx, cy);
    p.rotate(-30.0);

    int row = 0;
    for (double y = -radius; y <= radius; y += stepY, ++row) {
        // 隔行错开半格，避免文字纵向连成一条线。
        const double offsetX = (row % 2) ? stepX / 2.0 : 0.0;
        for (double x = -radius - offsetX; x <= radius; x += stepX) {
            double ly = y - blockH / 2.0 + fm.ascent();
            for (const QString &line : lines) {
                const int lw = fm.horizontalAdvance(line);
                p.setPen(QColor(0, 0, 0, alpha / 2));   // 阴影，增强可读性
                p.drawText(QRectF(x - lw / 2.0 + 1.0, ly + 1.0, lw, lineH),
                           Qt::AlignHCenter | Qt::AlignTop, line);
                p.setPen(QColor(255, 255, 255, alpha));
                p.drawText(QRectF(x - lw / 2.0, ly, lw, lineH),
                           Qt::AlignHCenter | Qt::AlignTop, line);
                ly += lineH;
            }
        }
    }
    return img;
}

} // namespace watermark
} // namespace zp
