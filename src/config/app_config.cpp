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
// 就地写一个键（section/name），保留原文件里的注释、空行与顺序：
// QSettings 写回会重排整个 ini 并丢掉注释，所以这里按行改。
void writeVal(const QString &key, const QString &value)
{
    const int slash = key.indexOf(QLatin1Char('/'));
    const QString section = slash < 0 ? QString() : key.left(slash);
    const QString name = slash < 0 ? key : key.mid(slash + 1);

    QFile in(AppConfig::instance().filePath());
    QStringList lines;
    if (in.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream ts(&in);
        ts.setCodec("UTF-8");
        while (!ts.atEnd()) {
            lines << ts.readLine();
        }
        in.close();
    }
    if (!lines.isEmpty() && lines.first().startsWith(QChar(0xFEFF))) {
        lines.first().remove(0, 1);
    }

    bool inSection = false;
    int sectionEnd = -1;   // 当前 section 最后一个有效行
    int found = -1;
    for (int i = 0; i < lines.size(); ++i) {
        const QString t = lines.at(i).trimmed();
        if (t.startsWith(QLatin1Char('[')) && t.endsWith(QLatin1Char(']'))) {
            inSection = t.mid(1, t.size() - 2).trimmed().compare(section, Qt::CaseInsensitive) == 0;
            if (inSection) {
                sectionEnd = i;
            }
            continue;
        }
        if (!inSection) {
            continue;
        }
        if (!t.isEmpty() && !t.startsWith(QLatin1Char(';')) && !t.startsWith(QLatin1Char('#'))) {
            sectionEnd = i;
            const int eq = lines.at(i).indexOf(QLatin1Char('='));
            if (eq > 0 && lines.at(i).left(eq).trimmed().compare(name, Qt::CaseInsensitive) == 0) {
                found = i;
                break;
            }
        }
    }

    const QString newLine = name + QStringLiteral(" = ") + value;
    if (found >= 0) {
        lines[found] = newLine;
    } else if (sectionEnd >= 0) {
        lines.insert(sectionEnd + 1, newLine);
    } else {
        if (!lines.isEmpty() && !lines.last().trimmed().isEmpty()) {
            lines << QString();
        }
        lines << QStringLiteral("[%1]").arg(section) << newLine;
    }

    QFile out(AppConfig::instance().filePath());
    if (!out.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        return;
    }
    QTextStream ts(&out);
    ts.setCodec("UTF-8");
    for (const QString &l : lines) {
        ts << l << '\n';
    }
}

void writeBool(const QString &key, bool v)
{
    writeVal(key, v ? QStringLiteral("true") : QStringLiteral("false"));
}

void writeInt(const QString &key, int v)
{
    writeVal(key, QString::number(v));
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
void AppConfig::setLogEnabled(bool on) { writeBool(QStringLiteral("log/enabled"), on); }
void AppConfig::setLogPath(const QString &path) { writeVal(QStringLiteral("log/path"), path); }

bool AppConfig::forceHttps() const { return readBool(QStringLiteral("security/force_https"), false); }
QString AppConfig::caFile() const { return readRawPath(QStringLiteral("security/ca_file"), QString()); }
void AppConfig::setForceHttps(bool on) { writeBool(QStringLiteral("security/force_https"), on); }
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
void AppConfig::setRtspTransport(const QString &transport)
{
    const QString v = transport.trimmed().toLower();
    writeVal(QStringLiteral("stream/rtsp_transport"),
             v == QLatin1String("tcp") ? QStringLiteral("tcp") : QStringLiteral("udp"));
}

void AppConfig::setWatermarkEnabled(bool on) { writeBool(QStringLiteral("watermark/enabled"), on); }
void AppConfig::setWatermarkShowUser(bool on) { writeBool(QStringLiteral("watermark/show_user"), on); }
void AppConfig::setWatermarkShowIp(bool on) { writeBool(QStringLiteral("watermark/show_ip"), on); }
void AppConfig::setWatermarkOpacity(int opacity) { writeInt(QStringLiteral("watermark/opacity"), qBound(0, opacity, 100)); }
void AppConfig::setWatermarkPosition(const QString &pos)
{
    for (const char *p : kWatermarkPositions) {
        if (pos == QLatin1String(p)) {
            writeVal(QStringLiteral("watermark/position"), pos);
            return;
        }
    }
    writeVal(QStringLiteral("watermark/position"), QStringLiteral("bottom-right"));
}

void AppConfig::setRecordEnabled(bool on) { writeBool(QStringLiteral("record/enabled"), on); }
void AppConfig::setRecordDir(const QString &dir) { writeVal(QStringLiteral("record/dir"), dir); }
void AppConfig::setRecordUseRemux(bool on) { writeBool(QStringLiteral("record/use_remux"), on); }
void AppConfig::setRecordBurnWatermark(bool on) { writeBool(QStringLiteral("record/burn_watermark"), on); }
void AppConfig::setRecordFfmpegPath(const QString &path) { writeVal(QStringLiteral("record/ffmpeg_path"), path); }

VideoSettings AppConfig::videoSettings() const
{
    VideoSettings s;
    const QString hw = readStr(QStringLiteral("video/hwdec"), QStringLiteral("auto")).trimmed().toLower();
    if (hw == QLatin1String("disabled") || hw == QLatin1String("off") || hw == QLatin1String("none")) {
        s.hwdec = HwDecode::Disabled;
    } else if (hw == QLatin1String("d3d11va")) {
        s.hwdec = HwDecode::D3D11VA;
    } else if (hw == QLatin1String("cuda")) {
        s.hwdec = HwDecode::Cuda;
    } else if (hw == QLatin1String("dxva2")) {
        s.hwdec = HwDecode::Dxva2;
    } else if (hw == QLatin1String("videotoolbox")) {
        s.hwdec = HwDecode::VideoToolbox;
    } else if (hw == QLatin1String("vaapi")) {
        s.hwdec = HwDecode::Vaapi;
    } else {
        s.hwdec = HwDecode::Auto;
    }
    s.filters.brightness = qBound(-100, readStr(QStringLiteral("video/brightness"), QStringLiteral("0")).toInt(), 100);
    s.filters.contrast = qBound(-100, readStr(QStringLiteral("video/contrast"), QStringLiteral("0")).toInt(), 100);
    s.filters.saturation = qBound(-100, readStr(QStringLiteral("video/saturation"), QStringLiteral("0")).toInt(), 100);
    s.filters.hue = qBound(-100, readStr(QStringLiteral("video/hue"), QStringLiteral("0")).toInt(), 100);
    s.deinterlace = readBool(QStringLiteral("video/deinterlace"), false);
    return s;
}

void AppConfig::setVideoSettings(const VideoSettings &s)
{
    const char *hw = "auto";
    switch (s.hwdec) {
    case HwDecode::Disabled: hw = "disabled"; break;
    case HwDecode::D3D11VA: hw = "d3d11va"; break;
    case HwDecode::Cuda: hw = "cuda"; break;
    case HwDecode::Dxva2: hw = "dxva2"; break;
    case HwDecode::VideoToolbox: hw = "videotoolbox"; break;
    case HwDecode::Vaapi: hw = "vaapi"; break;
    case HwDecode::Auto:
    default: hw = "auto"; break;
    }
    writeVal(QStringLiteral("video/hwdec"), QString::fromLatin1(hw));
    writeInt(QStringLiteral("video/brightness"), qBound(-100, s.filters.brightness, 100));
    writeInt(QStringLiteral("video/contrast"), qBound(-100, s.filters.contrast, 100));
    writeInt(QStringLiteral("video/saturation"), qBound(-100, s.filters.saturation, 100));
    writeInt(QStringLiteral("video/hue"), qBound(-100, s.filters.hue, 100));
    writeBool(QStringLiteral("video/deinterlace"), s.deinterlace);
}

QString AppConfig::theme() const
{
    const QString v = readStr(QStringLiteral("ui/theme"), QString()).trimmed().toLower();
    return (v == QLatin1String("light") || v == QLatin1String("dark")) ? v : QString();
}

void AppConfig::setTheme(const QString &name)
{
    if (name == QLatin1String("light") || name == QLatin1String("dark")) {
        writeVal(QStringLiteral("ui/theme"), name);
    }
}

} // namespace zp
