#ifndef ZP_SECURITY_H
#define ZP_SECURITY_H

#include <QString>

namespace zp {
namespace security {

// 传输安全开关（默认关闭，内网部署无感知）。
//
// 两个独立开关，均可用 QSettings 持久化，也支持环境变量覆盖（便于免交互联调）：
//   - 强制 HTTPS：force_https   / 环境变量 ZP_FORCE_HTTPS=1
//   - 私有 CA 文件：ca_file      / 环境变量 ZP_CA_FILE=<pem 路径>
//
// 关闭时行为与旧版一致（允许 http，用系统根证书）；开启后：
//   - 登录/接口地址自动升级为 https://；
//   - 启动时把 ca_file 指向的证书加入 Qt 默认信任链（自签/内网 CA 必需）。

bool forceHttps();
QString caFile();
void setForceHttps(bool on);
void setCaFile(const QString &path);

// 当前 Qt 构建是否具备 TLS 能力（QT_CONFIG(ssl)）。
// 无 SSL 的 Qt 构建（如 QT_NO_SSL）下，强制 HTTPS 会在请求时报“TLS 不可用”。
bool tlsAvailable();

// 按开关把 http:// 地址升级为 https://；未强制或已是 https 时原样返回。
QString coerceHttps(const QString &url);

// 若配置了 ca_file，将其 PEM 证书加入 QSslConfiguration 默认配置。
// 成功或未配置返回 true；读取/解析失败返回 false 并写入 err。
bool installConfiguredCa(QString *err);

} // namespace security
} // namespace zp

#endif // ZP_SECURITY_H
