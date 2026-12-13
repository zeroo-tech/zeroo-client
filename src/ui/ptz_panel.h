#ifndef ZP_PTZ_PANEL_H
#define ZP_PTZ_PANEL_H

#include <QWidget>
#include <QList>

#include "platform/platform_api.h"

QT_BEGIN_NAMESPACE
class QSlider;
class QLabel;
class QToolButton;
class QListWidget;
class QStackedWidget;
class QPixmap;
QT_END_NAMESPACE

namespace zp {

class PtzJoystick;

// Right panel: directional pad + zoom + speed, with preset/cruise/guard tabs.
// Commands go through the platform (pass-through). Presets are backed by the
// platform API; cruise/guard are placeholders until the platform exposes them.
class PtzPanel : public QWidget {
    Q_OBJECT
public:
    explicit PtzPanel(QWidget *parent = nullptr);

    void setTarget(const ChannelRef &ch, const QString &name, bool ptzCapable);
    void setPresets(const QList<PresetInfo> &presets);

    // 约定：云台/预置位只在用户显式打开面板时按需拉取。
    // 双击/选择通道起播不触发任何 PTZ/预置位接口（部分设备不支持、部分用户不用，
    // 一进就调接口超时/报错体验差）。由外层在“展开云台面板”或“面板已展开时切换
    // 通道”时调用；同一通道只拉一次，失败后也视为已拉取，避免反复打扰。
    void requestPresetsIfNeeded();

signals:
    void commandIssued(const zp::ChannelRef &ch, const zp::PtzCommand &cmd);
    void presetQuery(const zp::ChannelRef &ch);
    void presetCall(const zp::ChannelRef &ch, int presetId);
    void presetAdd(const zp::ChannelRef &ch, int presetId);
    void presetDelete(const zp::ChannelRef &ch, int presetId);

private:
    QToolButton *makeDirButton(QWidget *parent, const QPixmap &icon,
                               PtzCommand::Type type, const QString &tip);
    void updateEnabled();
    void refreshPresets();
    void emitDir(PtzCommand::Type type);
    int nextPresetId() const;

    ChannelRef m_channel;
    QString m_name;
    bool m_ptzEnabled = false;
    int m_baseSpeed = 5;
    QList<PresetInfo> m_presets;
    // 当前目标通道 key / 最近一次预置位拉取对应的通道 key（按需加载去重）。
    QString m_presetKey;
    QString m_presetLoadedFor;

    QLabel *m_target = nullptr;
    QLabel *m_notice = nullptr;   // inline capability note (no toast needed)
    QSlider *m_speedSlider = nullptr;
    QLabel *m_speedValue = nullptr;
    QStackedWidget *m_tabs = nullptr;
    QListWidget *m_presetList = nullptr;
    PtzJoystick *m_joystick = nullptr;
    QWidget *m_zoomHost = nullptr;
    QWidget *m_speedHost = nullptr;
};

} // namespace zp

#endif // ZP_PTZ_PANEL_H
