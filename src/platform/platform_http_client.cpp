#include "platform/platform_http_client.h"
#include "platform/security.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QJsonDocument>
#include <QJsonObject>
#include <QCryptographicHash>

namespace zp {

namespace {
constexpr int kTimeoutMs = 30000;

// 网络层错误转成一眼能懂的提示（"Connection refused" 之类对用户没用）。
QString describeNetworkError(QNetworkReply *reply)
{
    switch (reply->error()) {
    case QNetworkReply::ConnectionRefusedError:
        return QObject::tr("无法连接服务器：连接被拒绝，请检查地址与端口（后端默认 18091）");
    case QNetworkReply::HostNotFoundError:
        return QObject::tr("无法连接服务器：主机地址不存在");
    case QNetworkReply::TimeoutError:
        return QObject::tr("连接服务器超时，请检查网络或地址");
    case QNetworkReply::RemoteHostClosedError:
        return QObject::tr("服务器中断了连接，请稍后重试");
    default:
        return reply->errorString();
    }
}
} // namespace

PlatformHttpClient::PlatformHttpClient(QObject *parent)
    : QObject(parent)
    , m_nam(new QNetworkAccessManager(this))
{
}

PlatformHttpClient::~PlatformHttpClient() = default;

QString PlatformHttpClient::normalizeBaseUrl(const QString &url)
{
    QString u = url.trimmed();
    if (u.isEmpty()) {
        return u;
    }
    if (!u.startsWith(QLatin1String("http://")) && !u.startsWith(QLatin1String("https://"))) {
        u.prepend(QLatin1String("http://"));
    }
    while (u.endsWith(QLatin1Char('/'))) {
        u.chop(1);
    }
    return u;
}

QString PlatformHttpClient::md5Hex(const QString &text)
{
    return QString::fromLatin1(
        QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Md5).toHex());
}

void PlatformHttpClient::setBaseUrl(const QString &baseUrl)
{
    // 强制 HTTPS 开关开启时，http:// 地址自动升级（默认关闭，行为不变）。
    m_baseUrl = normalizeBaseUrl(security::coerceHttps(baseUrl));
}

QNetworkReply *PlatformHttpClient::get(const QString &path, const QUrlQuery &query)
{
    QUrl url(m_baseUrl + path);
    if (!query.isEmpty()) {
        url.setQuery(query);
    }
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    if (!m_token.isEmpty()) {
        req.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    }
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    req.setTransferTimeout(kTimeoutMs);
#endif
    return m_nam->get(req);
}

QNetworkReply *PlatformHttpClient::post(const QString &path, const QUrlQuery &query,
                                        const QJsonObject &body)
{
    QUrl url(m_baseUrl + path);
    if (!query.isEmpty()) {
        url.setQuery(query);
    }
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    if (!m_token.isEmpty()) {
        req.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    }
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    req.setTransferTimeout(kTimeoutMs);
#endif
    const QByteArray payload = QJsonDocument(body).toJson(QJsonDocument::Compact);
    return m_nam->post(req, payload);
}

QNetworkReply *PlatformHttpClient::del(const QString &path, const QUrlQuery &query)
{
    QUrl url(m_baseUrl + path);
    if (!query.isEmpty()) {
        url.setQuery(query);
    }
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    if (!m_token.isEmpty()) {
        req.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    }
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    req.setTransferTimeout(kTimeoutMs);
#endif
    return m_nam->deleteResource(req);
}

void PlatformHttpClient::getJson(const QString &path, const QUrlQuery &query,
                                 const JsonCallback &cb)
{
    if (m_baseUrl.isEmpty()) {
        cb(false, QJsonValue(), tr("未配置服务器地址"), 0);
        return;
    }
    handleReply(get(path, query), cb);
}

void PlatformHttpClient::postJson(const QString &path, const QUrlQuery &query,
                                  const QJsonObject &body, const JsonCallback &cb)
{
    if (m_baseUrl.isEmpty()) {
        cb(false, QJsonValue(), tr("未配置服务器地址"), 0);
        return;
    }
    handleReply(post(path, query, body), cb);
}

void PlatformHttpClient::deleteJson(const QString &path, const QUrlQuery &query,
                                    const JsonCallback &cb)
{
    if (m_baseUrl.isEmpty()) {
        cb(false, QJsonValue(), tr("未配置服务器地址"), 0);
        return;
    }
    handleReply(del(path, query), cb);
}

void PlatformHttpClient::handleReply(QNetworkReply *reply, const JsonCallback &cb)
{
    connect(reply, &QNetworkReply::finished, this, [this, reply, cb]() {
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

        if (status == 401) {
            emit unauthorized();
            if (cb) {
                cb(false, QJsonValue(), tr("登录已过期"), 401);
            }
            return;
        }

        const QByteArray body = reply->readAll();
        if (reply->error() != QNetworkReply::NoError && body.isEmpty()) {
            if (cb) {
                cb(false, QJsonValue(), describeNetworkError(reply), status);
            }
            return;
        }

        QJsonParseError perr;
        const QJsonDocument doc = QJsonDocument::fromJson(body, &perr);
        if (perr.error != QJsonParseError::NoError || !doc.isObject()) {
            if (cb) {
                const QString msg = (status == 404)
                    ? tr("接口不存在（HTTP 404）：请确认服务端已更新到支持客户端 API 的版本")
                    : tr("服务器响应无效");
                cb(false, QJsonValue(), msg, status);
            }
            return;
        }

        const QJsonObject obj = doc.object();
        const int code = obj.value(QStringLiteral("code")).toInt(-1);
        const QString msg = obj.value(QStringLiteral("msg")).toString();
        const QJsonValue data = obj.value(QStringLiteral("data"));

        if (code == 0) {
            if (cb) {
                cb(true, data, msg, status);
            }
        } else {
            if (cb) {
                cb(false, data, msg.isEmpty() ? tr("请求失败(code=%1)").arg(code) : msg, status);
            }
        }
    });
}

} // namespace zp
