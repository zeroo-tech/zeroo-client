#ifndef ZP_ICONS_H
#define ZP_ICONS_H

#include <QIcon>
#include <QPixmap>
#include <QColor>

namespace zp {
namespace icons {

// Painted, theme-colored vector icons (no image assets required).
// 目录树图标（20×20 设计网格，参考 zeroo 设备/通道图标规范）：

// 文件夹：低饱和灰蓝，淡填充 + 描边；`empty` 为空心描边。
QIcon folder(bool online = true, bool empty = false);
// 设备：按 device_type 分形态（枪机/球机/机架 NVR），右下角在线状态点；
// 离线/空目录降对比并带斜杠。device_type 取值见平台字典（bullet/dome/ptz/
// remote_*/nvr/dvr/...），未知类型按枪机机身兜底。
QIcon device(const QString &deviceType, bool online = true, bool empty = false);
// 通道（叶子）：画面帧 + 播放三角（青绿），离线降对比。
QIcon channel(bool online = true);

// 低层位图绘制（供自绘控件/预览使用）。
QPixmap folderGlyph(bool online, bool empty, int size = 20);
QPixmap deviceGlyph(const QString &deviceType, bool online, bool empty, int size = 20);
QPixmap channelGlyph(bool online, int size = 20);

// 旧的单色位图接口（空窗格相机等场景仍在使用）。
QPixmap folderPixmap(const QColor &color, int size, bool empty = false);
QPixmap devicePixmap(const QColor &color, int size, bool empty = false);
QPixmap cameraPixmap(const QColor &color, int size);

// Filled play triangle / pause bars for the transport control.
QPixmap playPause(bool playing, const QColor &color, int size = 16);

// Product logo mark: blue rounded tile + white ring + terminal prompt glyph
// (Zeroo Client, 32-unit brand grid).
QPixmap appLogo(int size);

// Line / filled icons (24x24 grid), theme-colored. The filled variants are
// ported from the Zeroo web player icon font (icons.cpp: webGlyphData).
enum Glyph {
    User, Lock, Eye, Gear, Search, Grid1, Grid4, Grid9,
    Close, Expand, Refresh, ChevronDown, ArrowRight, Sun, Moon,
    WinMin, WinMax, WinRestore,
    // AI control-bar icon set (16 px line icons, theme-coloured).
    AiScan,      // corner brackets + centre dot: AI 检查
    FastSkip,    // double chevron: 无人快进
    Ocr,         // text lines + scan corners: OCR 识别
    Roi,         // frame with corner handles: ROI 圈选
    Magnify,     // magnifier with plus: 电子放大
    Sparkle,     // four-point star: 画质锐化
    Wave,        // waveform with slash: 语音降噪
    SearchClock, // magnifier with clock: 智能检索
    Export,      // arrow into tray: 导出证据
    Snapshot,    // camera: 抓图（网页端同款）
    VolumeOn,    // speaker with sound arcs: 有声
    VolumeOff,   // crossed-out speaker: 静音
    SampleFrame, // sample box + centre crosshair: 采集样本
    AspectFit,   // boxed original-ratio mark: 原始比例
    AspectFill,  // boxed auto-fit mark: 自适应
    Aspect169,   // boxed "16:9": 16:9
    Aspect43,    // boxed "4:3": 4:3
    AspectTrigger, // frame + corner ticks: 画面尺寸（工具栏入口）
    Person,      // head + shoulders: 检查目标·人
    Car,         // car silhouette: 检查目标·车
    Dog,         // dog head with floppy ears: 检查目标·狗
    // Split-layout pictograms for the layout bar.
    Layout1,     // single pane
    Layout2x2,   // 2x2 grid
    Layout3x3,   // 3x3 grid
    Layout4x4,   // 4x4 grid
    Layout1p5,   // one big pane + five small panes
    // Product UI glyphs (nav / actions).
    Queue,       // stacked rows: 待标注
    Annotate,    // pen: 标注
    CheckBadge,  // circled check: 质检
    Bolt,        // lightning: 训练
    Chart,       // bars: 评估
    Upload,      // arrow up into tray: 发布
    ArrowLeft,   // back
    Copy,        // overlapping sheets: 复制
    Layers,      // stacked layers: 样本
    AiTrain,     // framed eye + sparkle: AI 图像识别训练
    Tune,        // three sliders: 设置（非齿轮）
    Brain,       // brain + magnifier: AI 标注与训练（细线）
    Clock,       // circle + hands: 录像回放
    VideoCam,    // video camera: 实时预览
    RecordCam,   // circle + record dot: 单路录制
    RecordStop,  // filled stop square: 录制中/停止
    GlobalRecord, // stacked cameras: 全局多路录制
    CloseAlt,    // filled ×: 关闭（网页控制条样式）
    // Web PTZ panel glyphs (from the web PTZ icon font): solid direction
    // triangles, rotate hub, zoom magnifiers, and the tab icons.
    PtzDirUp, PtzDirDown, PtzDirLeft, PtzDirRight,
    PtzDirUpLeft, PtzDirUpRight, PtzDirDownLeft, PtzDirDownRight,
    PtzRotate, PtzZoomIn, PtzZoomOut,
    PtzPreset, PtzCruise, PtzTrack
};
QPixmap glyph(Glyph g, const QColor &color, int size = 18);

// PTZ directional arrows: filled rounded triangles pointing in 8 directions
// (0 = up, clockwise). Not font glyphs, so they stay crisp and even-weight.
QPixmap ptzArrow(int direction /*0..7, 0=up clockwise*/, const QColor &color, int size = 20);
// PTZ stop: a rounded square.
QPixmap ptzStop(const QColor &color, int size = 20);
// PTZ zoom: a "+" / "−" centered inside a soft rounded disc.
QPixmap ptzZoom(bool zoomIn, const QColor &color, int size = 20);
// A single rounded chevron (right = ">", left = "<"), used by collapse handles.
QPixmap chevron(bool right, const QColor &color, int size = 16);

// The large hexagon hero logo for the login brand panel.
QPixmap brandHero(int size);

// Colorful top-bar action icons (fixed brand palette, not theme-tinted).
// Drawn from a 24-unit grid so they stay crisp at 18-24 px.
QPixmap aiTrainIcon(int size = 20);   // brain + magnifier + check: AI 训练
QPixmap settingsIcon(int size = 20);  // gear + wrench: 设置
QPixmap sunIcon(int size = 20);       // 白天
QPixmap moonIcon(int size = 20);      // 夜晚

// A small filled status dot (e.g. green "online" dot in the user pill).
QPixmap dot(const QColor &color, int size = 8);

} // namespace icons
} // namespace zp

#endif // ZP_ICONS_H
