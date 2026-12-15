#ifndef ZP_WATERMARK_H
#define ZP_WATERMARK_H

#include <QImage>
#include <QSize>
#include <QString>

namespace zp {
namespace watermark {

// 运行期水印上下文（全局，所有播放器实例共享同一份）。
// 内容与开关取自 zclient.ini 的 [watermark]；用户名由登录后设置；IP 取本机网卡。
void    setUsername(const QString &name);

// 纯文本水印（多行以 '\n' 分隔）。水印关闭或内容为空时返回空串。
QString text();

// 供 mpv osd-overlay 使用的单条 ASS Dialogue 事件；关闭/空时返回空串。
QString assDialogue();

// 给定画幅尺寸渲染一张“满屏平铺”的斜放水印图（透明底 ARGB）。
// 屏显层直接贴图；录制烧水印时把这个 PNG 交给 ffmpeg overlay。
// 水印关闭 / 内容为空 / 尺寸非法时返回空图。
QImage overlayImage(const QSize &size);

} // namespace watermark
} // namespace zp

#endif // ZP_WATERMARK_H
