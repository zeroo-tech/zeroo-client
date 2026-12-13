#ifndef ZP_PLAYBACK_TIMELINE_H
#define ZP_PLAYBACK_TIMELINE_H

#include <QWidget>
#include <QList>
#include "platform/platform_api.h"

class QWheelEvent;

namespace zp {

// 录像回放时间轴：绘制录像片段色块、自适应刻度与播放头。
//
// 交互：
//   * 鼠标悬停：显示精确到秒的时间气泡 + 竖向参考线；
//   * 左键点击/拖动：按秒吸附，松开后 seekRequested(绝对 ms)；
//   * 滚轮：以鼠标位置为锚点缩放时间窗；
//   * 右键拖动 / Shift+左键拖动：平移时间窗；
//   * 双击：恢复到录像范围。
//
// 默认视窗贴合"实际录像范围"（而不是整天 24h），录像只覆盖几小时时可获得
// 秒级拖动精度；整天铺满时仍可用滚轮放大。纯绘制，不持有播放状态。
class PlaybackTimeline : public QWidget {
    Q_OBJECT
public:
    explicit PlaybackTimeline(QWidget *parent = nullptr);

    void setDay(qint64 dayStartMs, qint64 dayEndMs);
    void setSegments(const QList<RecordingSegment> &segments);
    void setPosition(qint64 posMs);   // 仅更新播放头，不发信号
    // 当前正在播放的片段（recordId）；-1 或 0 表示无。高亮显示。
    void setActiveSegment(qlonglong recordId);
    // 目标时刻落在哪个片段内；不在任何片段内时返回最近的片段下标。
    int segmentIndexAt(qint64 ms) const;
    QString segmentTip(qint64 ms) const;
    QSize sizeHint() const override { return QSize(400, 56); }
    QSize minimumSizeHint() const override { return QSize(120, 56); }

signals:
    void seekRequested(qint64 absMs);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    QRectF trackRect() const;
    qint64 xToMs(int x) const;      // 用轨道几何换算并吸附到秒
    int msToX(qint64 ms) const;
    const RecordingSegment *segmentAt(qint64 ms) const;

    void setView(qint64 startMs, qint64 endMs);
    void resetViewToData();                    // 贴合录像范围
    void zoomAround(int anchorX, double factor);
    void panByPixels(int dx);
    static QString fmtTime(qint64 ms, bool withSeconds);

    qint64 m_dayStart = 0;   // 日期边界（点击/缩放的上限）
    qint64 m_dayEnd = 0;
    qint64 m_viewStart = 0;  // 当前可见时间窗
    qint64 m_viewEnd = 0;
    qint64 m_pos = 0;
    qint64 m_hoverMs = 0;
    QList<RecordingSegment> m_segs;
    bool m_dragging = false;
    bool m_panning = false;
    bool m_hovering = false;
    bool m_follow = true;    // 缩放/平移前，播放头移出视窗时自动跟随
    int m_panLastX = 0;
    qlonglong m_activeRecordId = 0;
};

} // namespace zp

#endif // ZP_PLAYBACK_TIMELINE_H
