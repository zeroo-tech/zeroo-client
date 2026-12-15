#ifndef ZP_APP_CONFIG_H
#define ZP_APP_CONFIG_H

#include <QString>

#include "player/media_player.h"

namespace zp {

// 用户配置文件 zclient.ini（放在 exe 同目录；不存在时用默认值并生成模板）。
//
// 目的：让普通用户通过“改配置文件”就能设置日志/水印/录制/安全，而不是像
// 以前那样必须配 ZP_* 环境变量（那是给资深开发者的）。环境变量仍可覆盖，便于调试。
class AppConfig {
public:
    static AppConfig &instance();

    // 首次运行若不存在，写一份带注释的模板；返回最终使用的路径。
    QString filePath() const;
    void reload();

    // [log]
    bool    logEnabled() const;      // 是否写日志文件
    QString logPath() const;         // 空=exe 目录下 zclient.log
    void    setLogEnabled(bool on);
    void    setLogPath(const QString &path);

    // [security]  强制 HTTPS + 私有 CA（供 security.cpp 使用）
    bool    forceHttps() const;
    QString caFile() const;
    void    setForceHttps(bool on);
    void    setCaFile(const QString &path);

    // [watermark]  屏显/烧录水印
    bool    watermarkEnabled() const;
    bool    watermarkShowUser() const;
    bool    watermarkShowIp() const;
    int     watermarkOpacity() const;     // 0..100
    QString watermarkPosition() const;    // top-left / top-right / bottom-left / bottom-right
    void    setWatermarkEnabled(bool on);
    void    setWatermarkShowUser(bool on);
    void    setWatermarkShowIp(bool on);
    void    setWatermarkOpacity(int opacity);
    void    setWatermarkPosition(const QString &pos);

    // [stream]  RTSP 传输方式
    // udp（默认）/ tcp。默认坚持 UDP，是为了让丢包类问题继续暴露出来；
    // 个别网络环境实在不可用时再改成 tcp。
    QString rtspTransport() const;
    void    setRtspTransport(const QString &transport);   // udp / tcp

    // [record]  MP4 录制
    bool    recordEnabled() const;
    QString recordDir() const;            // 空=exe 目录下 records
    bool    recordUseRemux() const;       // true=无损 remux（快、无水印）；false=重编码（烧水印）
    // 录制烧水印：true 时录制交给 ffmpeg 重编码并在画面叠水印（use_remux 被忽略）。
    bool    recordBurnWatermark() const;
    // ffmpeg 可执行文件路径；空=exe 目录下 ffmpeg.exe，再退回系统 PATH。
    QString recordFfmpegPath() const;
    void    setRecordEnabled(bool on);
    void    setRecordDir(const QString &dir);
    void    setRecordUseRemux(bool on);
    void    setRecordBurnWatermark(bool on);
    void    setRecordFfmpegPath(const QString &path);

    // [video]  解码与画面调节（与设置页“视频”同步）
    VideoSettings videoSettings() const;
    void    setVideoSettings(const VideoSettings &s);

    // [ui]  外观。未在 ini 中配置时返回空串，由调用方决定默认主题。
    QString theme() const;
    void    setTheme(const QString &name);

private:
    AppConfig();
};

} // namespace zp

#endif // ZP_APP_CONFIG_H
