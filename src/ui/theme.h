#ifndef ZP_THEME_H
#define ZP_THEME_H

#include <QString>
#include <QColor>
#include <QObject>

class QApplication;

namespace zp {

// All visual parameters as plain data so they can be swapped at runtime and
// persisted. Two built-in presets: "light" (default, aligned with the web
// platform's blue/white) and "dark".
//
// 分层约定（改颜色前先看这里）：
//   1. 画布/容器明度阶梯 bgRoot < bgPanel < bgElevated，靠明度差分层。
//   2. 边框分三档，语义不同，不要混用：
//        border       —— 控件边界（输入框、按钮、卡片），必须在 bgElevated /
//                        bgPanel 上都看得见（浅色下对 #FFFFFF 至少约 1.4:1）。
//        borderStrong —— 悬停 / 聚焦 / 浮层边界，比 border 更深一档。
//        divider      —— 结构细线（列表行、面板分隔），允许比 border 浅。
//   3. 角色色（slot*/pill*/segmented*/timeline*/tree*）只给自绘控件和
//      特定组件用，不要拿 border 去凑。
//   4. 每个字段都必须显式赋值：ThemeManager 会对未赋值的颜色打警告。
struct ThemeTokens {
    QString name;                 // "light" | "dark"

    QColor bgRoot, bgPanel, bgElevated, bgInput, bgHover;
    QColor border, borderStrong, divider;
    // 无边框窗口的外围描边（比内部分割线更醒目，保证窗口在桌面/白底上边界清晰）。
    QColor frameBorder;
    QColor text, text2, muted;

    QColor accent, accent2, accentSoft, accentSoft2;
    // 品牌红（Zeroo 字标的 "oo" 两字母），取自 docs/Zeroo图标&配色规范.html --red。
    QColor brandRed;
    // 选中态文字/图标色（原型 --primary-text-soft）：用于 accentSoft 底色上的
    // 选中行、激活 Tab 等，深色下用更亮的蓝提升对比度。
    QColor accentText;
    QColor success, successSoft;
    QColor warning, warningSoft;
    QColor danger, dangerSoft;

    QColor videoBg;

    // 视频窗格（空槽 / 选中空槽）与用户胶囊等角色色，见 theme.qss。
    QColor slotBg, slotBorder, slotActiveBg;
    QColor pillBg, pillBorder;
    // 设备树文件夹图标色（原型 --tree-folder）：低饱和灰蓝，不抢焦点。
    QColor treeFolder;
    // 设备树设备图标色（原型 --icon-device）：主品牌蓝。
    QColor treeDevice;
    // 设备树通道（叶子）图标色（原型 --icon-channel）：青绿，与设备蓝区分。
    QColor treeChannel;
    // 设备离线/断流图标色（原型 --status-offline）：中性灰蓝。
    QColor treeOffline;

    // Custom-painted widget colours (segmented control / timeline). Kept in
    // tokens so light mode never falls back to the dark prototype palette.
    QColor segmentedTrack, segmentedThumb, segmentedTextOff;
    QColor timelineBg, timelineTrack, timelineTick;
    QColor timelineClip, timelinePlayhead;

    int radiusPanel = 12;
    int radiusCard = 10;
    int radiusBtn = 9;
    QString fontFamily = QStringLiteral("\"Segoe UI\", \"Microsoft YaHei UI\", \"PingFang SC\", sans-serif");
    QString monoFamily = QStringLiteral("\"Cascadia Mono\", Consolas, monospace");

    static ThemeTokens light();
    static ThemeTokens dark();
    static ThemeTokens preset(const QString &name);
};

class ThemeManager : public QObject {
    Q_OBJECT
public:
    static ThemeManager &instance();

    // Applies Fusion + palette + generated stylesheet. Call once at startup.
    void apply(QApplication &app);

    const ThemeTokens &tokens() const { return m_tokens; }
    QString presetName() const { return m_tokens.name; }

    // Switch to a built-in preset ("light"/"dark") and restyle live.
    void setPreset(const QString &name);

signals:
    void themeChanged();

private:
    ThemeManager() = default;
    void restyle();
    QString buildStyleSheet() const;

    QApplication *m_app = nullptr;
    ThemeTokens m_tokens = ThemeTokens::light();
};

} // namespace zp

#endif // ZP_THEME_H
