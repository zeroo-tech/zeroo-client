#include "platform/security.h"
#include "config/app_config.h"

#include <QFile>
#include <QSslCertificate>

#ifndef QT_NO_SSL
#include <QSslConfiguration>
#endif

namespace zp {
namespace security {

bool tlsAvailable()
{
#ifndef QT_NO_SSL
    return true;
#else
    return false;
#endif
}

bool forceHttps()
{
    // 环境变量优先（开发调试），否则读 zclient.ini 的 [security]。
    if (qEnvironmentVariableIsSet("ZP_FORCE_HTTPS")) {
        const QByteArray v = qgetenv("ZP_FORCE_HTTPS").trimmed().toLower();
        return v == "1" || v == "true" || v == "on" || v == "yes";
    }
    return AppConfig::instance().forceHttps();
}

QString caFile()
{
    if (qEnvironmentVariableIsSet("ZP_CA_FILE")) {
        return QString::fromLocal8Bit(qgetenv("ZP_CA_FILE")).trimmed();
    }
    return AppConfig::instance().caFile();
}

void setForceHttps(bool on)
{
    AppConfig::instance().setForceHttps(on);
}

void setCaFile(const QString &path)
{
    AppConfig::instance().setCaFile(path);
}

QString coerceHttps(const QString &url)
{
    if (!forceHttps() || url.isEmpty()) {
        return url;
    }
    if (url.startsWith(QLatin1String("http://"), Qt::CaseInsensitive)) {
        QString out = url;
        out.replace(0, 7, QStringLiteral("https://"));
        return out;
    }
    return url;
}

bool installConfiguredCa(QString *err)
{
    const QString path = caFile();
    if (path.isEmpty()) {
        return true; // 未配置：用系统根证书。
    }
#ifndef QT_NO_SSL
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (err) {
            *err = QStringLiteral("无法打开 CA 证书文件：%1").arg(path);
        }
        return false;
    }
    const QList<QSslCertificate> certs =
        QSslCertificate::fromData(f.readAll(), QSsl::Pem);
    if (certs.isEmpty()) {
        if (err) {
            *err = QStringLiteral("CA 证书文件未解析到有效证书（需 PEM）：%1").arg(path);
        }
        return false;
    }
    QSslConfiguration cfg = QSslConfiguration::defaultConfiguration();
    QList<QSslCertificate> cas = cfg.caCertificates();
    cas += certs;
    cfg.setCaCertificates(cas);
    QSslConfiguration::setDefaultConfiguration(cfg);
    return true;
#else
    // 当前 Qt 构建无 SSL：无法安装 CA / 走 HTTPS。
    if (err) {
        *err = QStringLiteral("当前 Qt 构建不支持 TLS（QT_NO_SSL），私有 CA 无法加载；"
                              "如需 HTTPS 请使用带 OpenSSL 的 Qt 构建。");
    }
    return false;
#endif
}

} // namespace security
} // namespace zp
