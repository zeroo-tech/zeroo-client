#include "config/watermark.h"
#include "config/app_config.h"

#include <QAbstractSocket>
#include <QHostAddress>
#include <QNetworkAddressEntry>
#include <QNetworkInterface>
#include <QStringList>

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

} // namespace watermark
} // namespace zp
