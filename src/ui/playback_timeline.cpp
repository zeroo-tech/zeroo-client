#include "ui/playback_timeline.h"

#include <QDateTime>
#include <QFontMetrics>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>
#include <QtGlobal>
#include <limits>

#include "ui/theme.h"

namespace zp {

namespace {
constexpr int kPadX = 8;        // 轨道左右留白（像素）
constexpr int kTrackTop = 20;   // 轨道顶部（上方留给悬停时间气泡）
constexpr int kTrackHeight = 16;
constexpr qint64 kMinViewMs = 10LL * 1000;   // 最小可见窗口 10 秒
} // namespace

PlaybackTimeline::PlaybackTimeline(QWidget *parent)
    : QWidget(parent)
{
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setFixedHeight(56);

    // Custom-painted: the global stylesheet cannot restyle this widget, so
    // repaint explicitly when the theme preset changes.
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged,
            this, static_cast<void (QWidget::*)()>(&QWidget::update));
}

void PlaybackTimeline::setDay(qint64 dayStartMs, qint64 dayEndMs)
{
    m_dayStart = dayStartMs;
    m_dayEnd = dayEndMs > dayStartMs ? dayEndMs : dayStartMs + 1;
    if (m_pos < m_dayStart || m_pos > m_dayEnd) {
        m_pos = m_dayStart;
    }
    resetViewToData();
}

void PlaybackTimeline::setSegments(const QList<RecordingSegment> &segments)
{
    m_segs = segments;
    resetViewToData();
}

void PlaybackTimeline::setPosition(qint64 posMs)
{
    m_pos = posMs;
    // 放大后播放头走出视窗时自动跟随；用户手动缩放/平移后不再打扰。
    const qint64 span = m_viewEnd - m_viewStart;
    const qint64 daySpan = qMax<qint64>(1, m_dayEnd - m_dayStart);
    if (m_follow && !m_dragging && !m_panning && span > 0 && span < daySpan) {
        if (posMs > m_viewEnd) {
            setView(posMs - qint64(span * 0.85), posMs + qint64(span * 0.15));
        } else if (posMs < m_viewStart) {
            setView(posMs - qint64(span * 0.15), posMs + qint64(span * 0.85));
        }
    }
    update();
}

void PlaybackTimeline::setActiveSegment(qlonglong recordId)
{
    if (m_activeRecordId == recordId) {
        return;
    }
    m_activeRecordId = recordId;
    update();
}

const RecordingSegment *PlaybackTimeline::segmentAt(qint64 ms) const
{
    for (const RecordingSegment &s : m_segs) {
        if (ms >= s.startMs && ms < s.endMs) {
            return &s;
        }
    }
    return nullptr;
}

int PlaybackTimeline::segmentIndexAt(qint64 ms) const
{
    for (int i = 0; i < m_segs.size(); ++i) {
        const RecordingSegment &s = m_segs.at(i);
        if (ms >= s.startMs && ms < s.endMs) {
            return i;
        }
    }
    // 落在空隙：取最近的片段（之前优先于之后），让"拖哪里播哪里"总有着落。
    int best = -1;
    qint64 bestGap = std::numeric_limits<qint64>::max();
    for (int i = 0; i < m_segs.size(); ++i) {
        const RecordingSegment &s = m_segs.at(i);
        const qint64 gap = ms < s.startMs ? s.startMs - ms : ms - s.endMs;
        if (gap < bestGap) {
            bestGap = gap;
            best = i;
        }
    }
    return best;
}

QString PlaybackTimeline::segmentTip(qint64 ms) const
{
    const int idx = segmentIndexAt(ms);
    if (idx < 0) {
        return QDateTime::fromMSecsSinceEpoch(ms).toString(QStringLiteral("HH:mm:ss"));
    }
    const RecordingSegment &s = m_segs.at(idx);
    const QString when = QDateTime::fromMSecsSinceEpoch(ms)
                             .toString(QStringLiteral("HH:mm:ss"));
    const QString range = QStringLiteral("%1 - %2")
        .arg(QDateTime::fromMSecsSinceEpoch(s.startMs).toString(QStringLiteral("HH:mm:ss")),
             QDateTime::fromMSecsSinceEpoch(s.endMs).toString(QStringLiteral("HH:mm:ss")));
    if (ms >= s.startMs && ms < s.endMs) {
        return QStringLiteral("%1 · 片段 %2").arg(when, range);
    }
    return QStringLiteral("%1 · 最近片段 %2").arg(when, range);
}

QRectF PlaybackTimeline::trackRect() const
{
    return QRectF(kPadX, kTrackTop, qMax(1, width() - 2 * kPadX), kTrackHeight);
}

qint64 PlaybackTimeline::xToMs(int x) const
{
    const QRectF t = trackRect();
    const qint64 span = qMax<qint64>(1, m_viewEnd - m_viewStart);
    double ratio = t.width() > 0 ? (double(x) - t.left()) / t.width() : 0.0;
    ratio = qBound(0.0, ratio, 1.0);
    qint64 ms = m_viewStart + qint64(ratio * double(span));
    // 吸附到整秒：悬停提示与点击定位都以秒为单位。
    ms = ((ms + 500) / 1000) * 1000;
    return qBound(m_viewStart, ms, qMax(m_viewStart, m_viewEnd - 1));
}

int PlaybackTimeline::msToX(qint64 ms) const
{
    const QRectF t = trackRect();
    const qint64 span = qMax<qint64>(1, m_viewEnd - m_viewStart);
    double ratio = double(ms - m_viewStart) / double(span);
    ratio = qBound(0.0, ratio, 1.0);
    return int(t.left() + ratio * t.width());
}

void PlaybackTimeline::setView(qint64 startMs, qint64 endMs)
{
    const qint64 daySpan = qMax<qint64>(1000, m_dayEnd - m_dayStart);
    const qint64 minSpan = qMin<qint64>(kMinViewMs, daySpan);
    qint64 span = endMs - startMs;
    span = qBound(minSpan, span, daySpan);
    if (startMs < m_dayStart) {
        startMs = m_dayStart;
    }
    if (startMs + span > m_dayEnd) {
        startMs = m_dayEnd - span;
    }
    if (startMs < m_dayStart) {
        startMs = m_dayStart;
    }
    m_viewStart = startMs;
    m_viewEnd = startMs + span;
    update();
}

void PlaybackTimeline::resetViewToData()
{
    if (m_segs.isEmpty()) {
        setView(m_dayStart, m_dayEnd);
        m_follow = true;
        return;
    }
    qint64 a = std::numeric_limits<qint64>::max();
    qint64 b = std::numeric_limits<qint64>::min();
    for (const RecordingSegment &s : m_segs) {
        a = qMin(a, qMax(s.startMs, m_dayStart));
        b = qMax(b, qMin(s.endMs, m_dayEnd));
    }
    if (b <= a) {
        setView(m_dayStart, m_dayEnd);
    } else {
        const qint64 span = b - a;
        const qint64 pad = qMax<qint64>(60000, span / 40);   // 至少留 1 分钟
        setView(a - pad, b + pad);
    }
    m_follow = true;
}

void PlaybackTimeline::zoomAround(int anchorX, double factor)
{
    const QRectF t = trackRect();
    const qint64 span = qMax<qint64>(1, m_viewEnd - m_viewStart);
    double ratio = t.width() > 0 ? (double(anchorX) - t.left()) / t.width() : 0.5;
    ratio = qBound(0.0, ratio, 1.0);
    const qint64 daySpan = qMax<qint64>(1000, m_dayEnd - m_dayStart);
    const qint64 minSpan = qMin<qint64>(kMinViewMs, daySpan);
    qint64 newSpan = qint64(double(span) * factor);
    newSpan = qBound(minSpan, newSpan, daySpan);
    const qint64 anchorMs = m_viewStart + qint64(ratio * double(span));
    const qint64 newStart = anchorMs - qint64(ratio * double(newSpan));
    setView(newStart, newStart + newSpan);
    m_follow = false;
}

void PlaybackTimeline::panByPixels(int dx)
{
    const QRectF t = trackRect();
    if (t.width() <= 0 || dx == 0) {
        return;
    }
    const qint64 span = qMax<qint64>(1, m_viewEnd - m_viewStart);
    const qint64 delta = qint64(double(dx) / t.width() * double(span));
    setView(m_viewStart - delta, m_viewEnd - delta);
    m_follow = false;
}

QString PlaybackTimeline::fmtTime(qint64 ms, bool withSeconds)
{
    return QDateTime::fromMSecsSinceEpoch(ms).toString(
        withSeconds ? QStringLiteral("HH:mm:ss") : QStringLiteral("HH:mm"));
}

void PlaybackTimeline::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const int W = width();
    const ThemeTokens &tk = ThemeManager::instance().tokens();
    const QRectF track = trackRect();
    const qint64 span = qMax<qint64>(1, m_viewEnd - m_viewStart);
    const qreal radius = 7;

    // 背景：与面板同色，轨道是一条独立的圆角胶囊。
    p.fillRect(rect(), tk.timelineBg);

    auto msToXp = [&](qint64 ms) {
        double r = double(ms - m_viewStart) / double(span);
        r = qBound(0.0, r, 1.0);
        return int(track.left() + r * track.width());
    };

    p.setPen(Qt::NoPen);
    p.setBrush(tk.timelineTrack);
    p.drawRoundedRect(track, radius, radius);

    // 录像片段：统一蓝色（不再区分常规/告警）；当前播放段加深以示高亮。
    p.save();
    QPainterPath clip;
    clip.addRoundedRect(track, radius, radius);
    p.setClipPath(clip);
    for (const RecordingSegment &s : m_segs) {
        const qint64 a = qMax(s.startMs, m_viewStart);
        const qint64 b = qMin(s.endMs, m_viewEnd);
        if (b <= a) continue;
        const int x1 = msToXp(a);
        int x2 = msToXp(b);
        if (x2 <= x1) x2 = x1 + 1;
        const bool active = s.recordId != 0 && s.recordId == m_activeRecordId;
        QColor c = active ? tk.accent : tk.timelineClip;
        c.setAlpha(active ? 235 : 150);
        p.setBrush(c);
        p.drawRect(QRectF(x1, track.top(), x2 - x1, track.height()));
    }
    p.restore();

    // ---- 自适应刻度：放大到分钟/秒级时显示分钟/秒刻度 ----
    qint64 major = 3600000;
    qint64 minor = 600000;
    bool withSeconds = false;
    if (span <= 20LL * 1000) {
        major = 5000;
        minor = 1000;
        withSeconds = true;
    } else if (span <= 2LL * 60000) {
        major = 30000;
        minor = 5000;
        withSeconds = true;
    } else if (span <= 15LL * 60000) {
        major = 60000;
        minor = 10000;
        withSeconds = true;
    } else if (span <= 2LL * 3600000) {
        major = 600000;
        minor = 60000;
    } else if (span <= 12LL * 3600000) {
        major = 3600000;
        minor = 600000;
    }

    QFont f = p.font();
    f.setPixelSize(10);
    p.setFont(f);
    const QFontMetrics fm(f);

    // 次刻度（只画短线，不出字）。
    QColor minorColor = tk.timelineTick;
    minorColor.setAlpha(90);
    p.setPen(QPen(minorColor, 1));
    if (minor > 0) {
        for (qint64 t = (m_viewStart / minor) * minor; t <= m_viewEnd; t += minor) {
            if (t < m_viewStart) continue;
            const int x = msToXp(t);
            p.drawLine(x, int(track.bottom()) - 3, x, int(track.bottom()));
        }
    }

    // 主刻度 + 标签。
    p.setPen(tk.timelineTick);
    if (major > 0) {
        for (qint64 t = (m_viewStart / major) * major; t <= m_viewEnd; t += major) {
            if (t < m_viewStart) continue;
            const int x = msToXp(t);
            p.drawLine(x, int(track.bottom()) - 6, x, int(track.bottom()));
            QString label;
            if (withSeconds) {
                label = fmtTime(t, true);
            } else if (span > 12LL * 3600000) {
                label = QDateTime::fromMSecsSinceEpoch(t).toString(QStringLiteral("HH:00"));
            } else {
                label = fmtTime(t, false);
            }
            const int lw = fm.horizontalAdvance(label) + 2;
            const int lx = qBound(2, x + 2, qMax(2, W - lw - 2));
            p.drawText(QRect(lx, int(track.bottom()) + 2, lw, 13),
                       Qt::AlignLeft | Qt::AlignVCenter, label);
        }
    }

    // 悬停：竖向参考线 + 秒级时间气泡。
    if (m_hovering) {
        const int hx = msToXp(m_hoverMs);
        QColor hc = tk.accent;
        hc.setAlpha(170);
        p.setPen(QPen(hc, 1));
        p.drawLine(hx, int(track.top()) - 2, hx, int(track.bottom()) + 2);

        const QString label = QDateTime::fromMSecsSinceEpoch(m_hoverMs)
                                  .toString(QStringLiteral("HH:mm:ss"));
        QFont cf = font();
        cf.setPixelSize(11);
        p.setFont(cf);
        const QFontMetrics cfm(cf);
        const int cw = cfm.horizontalAdvance(label) + 12;
        int cx = hx - cw / 2;
        cx = qBound(2, cx, qMax(2, W - cw - 2));
        const QRectF chip(cx, 1, cw, 16);
        p.setPen(QPen(tk.border, 1));
        p.setBrush(tk.bgElevated);
        p.drawRoundedRect(chip, 4, 4);
        p.setPen(tk.text);
        p.drawText(chip, Qt::AlignCenter, label);
    }

    // 播放头：红色竖线 + 顶部圆点（HTML 风格）。
    const int px = msToXp(m_pos);
    p.setPen(QPen(tk.timelinePlayhead, 2));
    p.drawLine(px, int(track.top()), px, int(track.bottom()));
    p.setBrush(tk.timelinePlayhead);
    p.setPen(Qt::NoPen);
    p.drawEllipse(QPointF(px, track.top() + 5), 3.5, 3.5);
}

void PlaybackTimeline::mousePressEvent(QMouseEvent *event)
{
    const int x = int(event->localPos().x());
    const bool wantPan = event->button() == Qt::RightButton
        || (event->button() == Qt::LeftButton
            && (event->modifiers() & Qt::ShiftModifier));
    if (wantPan) {
        m_panning = true;
        m_panLastX = x;
        m_follow = false;
        setCursor(Qt::ClosedHandCursor);
        return;
    }
    if (event->button() != Qt::LeftButton) {
        return;
    }
    m_dragging = true;
    m_hovering = true;
    m_hoverMs = xToMs(x);
    m_pos = m_hoverMs;
    update();
}

void PlaybackTimeline::mouseMoveEvent(QMouseEvent *event)
{
    const int x = int(event->localPos().x());
    if (m_panning) {
        panByPixels(x - m_panLastX);
        m_panLastX = x;
        return;
    }
    // 悬停显示精确时间；拖动中只更新预览，真正起播在 release。
    m_hovering = true;
    m_hoverMs = xToMs(x);
    if (m_dragging) {
        m_pos = m_hoverMs;
    }
    update();
}

void PlaybackTimeline::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_panning
        && (event->button() == Qt::RightButton || event->button() == Qt::LeftButton)) {
        m_panning = false;
        setCursor(Qt::PointingHandCursor);
        update();
        return;
    }
    if (event->button() != Qt::LeftButton || !m_dragging) {
        return;
    }
    m_dragging = false;
    m_pos = xToMs(int(event->localPos().x()));
    m_hoverMs = m_pos;
    update();
    emit seekRequested(m_pos);
}

void PlaybackTimeline::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragging = false;
        resetViewToData();   // 恢复到录像范围
        update();
    }
}

void PlaybackTimeline::wheelEvent(QWheelEvent *event)
{
    const int x = int(event->position().x());
    const double factor = event->angleDelta().y() > 0 ? 0.5 : 2.0;
    zoomAround(x, factor);
    m_hoverMs = xToMs(x);   // 缩放后光标下的时间变了，气泡同步刷新
    update();
    event->accept();
}

void PlaybackTimeline::leaveEvent(QEvent *)
{
    m_hovering = false;
    update();
}

} // namespace zp
