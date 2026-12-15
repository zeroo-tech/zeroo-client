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

// 路径类配置（目录 / 证书）用原始行读取，绕开 QSettings 的 INI 解析：
// INI 会把反斜杠当转义符，手写的 Windows 路径（E:\14_zeroo\...）会被吃掉。
// 这里按行取 "=" 右侧原文，仅把可能的双反斜杠折叠成单个（两者在 Windows 等价）。
QString readRawPath(const QString &key, const QString &def)
{
    const int slash = key.indexOf(QLatin1Char('/'));
    const QString section = slash < 0 ? QString() : key.left(slash);
    const QString name = slash < 0 ? key : key.mid(slash + 1);

    QFile f(AppConfig::instance().filePath());
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return def;
    }
    QTextStream ts(&f);
    ts.setCodec("UTF-8");

    QString curSection;
    QString result = def;
    bool found = false;
    while (!ts.atEnd()) {
        QString line = ts.readLine();
        if (!line.isEmpty() && line.at(0) == QChar(0xFEFF)) {
            line.remove(0, 1);   // UTF-8 BOM
        }
        const QString t = line.trimmed();
        if (t.isEmpty() || t.startsWith(QLatin1Char(';')) || t.startsWith(QLatin1Char('#'))) {
            continue;
        }
        if (t.startsWith(QLatin1Char('[')) && t.endsWith(QLatin1Char(']'))) {
            curSection = t.mid(1, t.size() - 2).trimmed();
            continue;
        }
        if (curSection.compare(section, Qt::CaseInsensitive) != 0) {
            continue;
        }
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq < 0 || line.left(eq).trimmed().compare(name, Qt::CaseInsensitive) != 0) {
            continue;
        }
        QString val = line.mid(eq + 1).trimmed();
        if (val.size() >= 2 && val.startsWith(QLatin1Char('"')) && val.endsWith(QLatin1Char('"'))) {
            val = val.mid(1, val.size() - 2);
        }
        result = val;
        found = true;
        break;
    }
    if (!found) {
        return def;
    }
    result.replace(QStringLiteral("\\\\"), QStringLiteral("\\"));
    return result;
}
} // namespace

bool AppConfig::logEnabled() const { return readBool(QStringLiteral("log/enabled"), false); }
QString AppConfig::logPath() const { return readRawPath(QStringLiteral("log/path"), QString()); }

bool AppConfig::forceHttps() const { return readBool(QStringLiteral("security/force_https"), false); }
QString AppConfig::caFile() const { return readRawPath(QStringLiteral("security/ca_file"), QString()); }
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
QString AppConfig::recordDir() const { return readRawPath(QStringLiteral("record/dir"), QString()); }
bool AppConfig::recordUseRemux() const { return readBool(QStringLiteral("record/use_remux"), true); }
bool AppConfig::recordBurnWatermark() const { return readBool(QStringLiteral("record/burn_watermark"), false); }
QString AppConfig::recordFfmpegPath() const { return readRawPath(QStringLiteral("record/ffmpeg_path"), QString()); }

QString AppConfig::rtspTransport() const
{
    const QString v = readStr(QStringLiteral("stream/rtsp_transport"),
                              QStringLiteral("udp")).trimmed().toLower();
    if (v == QLatin1String("tcp") || v == QLatin1String("udp")) {
        return v;
    }
    return QStringLiteral("udp");
}

} // namespace zp
