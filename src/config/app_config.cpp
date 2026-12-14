#include "config/app_config.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTextStream>

namespace zp {

namespace {
const char *kWatermarkPositions[] = {"top-left", "top-right", "bottom-left", "bottom-right"};
} // namespace

AppConfig &AppConfig::instance()
{
    static AppConfig s;
    return s;
}

AppConfig::AppConfig()
{
    // 配置文件 conf/zclient.ini 在构建时由 build.bat 拷贝到 exe 同目录；
    // 缺失或某键不存在时，各 getter 使用默认值。此构造无需再做生成/升级。
}

QString AppConfig::filePath() const
{
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("zclient.ini"));
}

void AppConfig::reload() {} // value 每次现读，无需缓存；保留接口。

namespace {
QString readStr(const QString &key, const QString &def)
{
    QSettings s(AppConfig::instance().filePath(), QSettings::IniFormat);
    s.setIniCodec("UTF-8");
    return s.value(key, def).toString();
}
bool readBool(const QString &key, bool def)
{
    QSettings s(AppConfig::instance().filePath(), QSettings::IniFormat);
    return s.value(key, def).toBool();
}
void writeVal(const QString &key, const QVariant &v)
{
    QSettings s(AppConfig::instance().filePath(), QSettings::IniFormat);
    s.setValue(key, v);
}
} // namespace

bool AppConfig::logEnabled() const { return readBool(QStringLiteral("log/enabled"), false); }
QString AppConfig::logPath() const { return readStr(QStringLiteral("log/path"), QString()); }

bool AppConfig::forceHttps() const { return readBool(QStringLiteral("security/force_https"), false); }
QString AppConfig::caFile() const { return readStr(QStringLiteral("security/ca_file"), QString()); }
void AppConfig::setForceHttps(bool on) { writeVal(QStringLiteral("security/force_https"), on); }
void AppConfig::setCaFile(const QString &path) { writeVal(QStringLiteral("security/ca_file"), path); }

bool AppConfig::watermarkEnabled() const { return readBool(QStringLiteral("watermark/enabled"), false); }
bool AppConfig::watermarkShowUser() const { return readBool(QStringLiteral("watermark/show_user"), true); }
bool AppConfig::watermarkShowIp() const { return readBool(QStringLiteral("watermark/show_ip"), true); }
int AppConfig::watermarkOpacity() const
{
    int v = readStr(QStringLiteral("watermark/opacity"), QStringLiteral("60")).toInt();
    return qBound(0, v, 100);
}
QString AppConfig::watermarkPosition() const
{
    const QString v = readStr(QStringLiteral("watermark/position"), QStringLiteral("bottom-right"));
    for (const char *p : kWatermarkPositions) {
        if (v == QLatin1String(p)) {
            return v;
        }
    }
    return QStringLiteral("bottom-right");
}

bool AppConfig::recordEnabled() const { return readBool(QStringLiteral("record/enabled"), false); }
QString AppConfig::recordDir() const { return readStr(QStringLiteral("record/dir"), QString()); }
bool AppConfig::recordUseRemux() const { return readBool(QStringLiteral("record/use_remux"), true); }

} // namespace zp
