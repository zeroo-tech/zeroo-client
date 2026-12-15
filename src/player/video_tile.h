#ifndef ZP_VIDEO_TILE_H
#define ZP_VIDEO_TILE_H

#include <QWidget>
#include <QUrl>
#include <QStringList>
#include "platform/platform_api.h"
#include "player/media_player.h"

QT_BEGIN_NAMESPACE
class QLabel;
class QToolButton;
class QStackedLayout;
class QPushButton;
class QSlider;
class QMenu;
class QAction;
class QActionGroup;
class QButtonGroup;
class QFrame;
class QResizeEvent;
class QHBoxLayout;
class QTimer;
QT_END_NAMESPACE

namespace zp {

class TimelineSlider;

// One stream cell: a media engine renderer behind a status overlay, with a
// floating header (title, state, close/maximize). Depends only on IMediaPlayer,
// so the concrete engine (libmpv / ...) can be swapped freely.
class VideoTile : public QWidget {
    Q_OBJECT
public:
    enum State { Idle, Connecting, Playing, Failed };

    VideoTile(const ChannelRef &ch, const QString &name, bool ptzCapable,
              QWidget *parent = nullptr);
    ~VideoTile() override;

    ChannelRef channel() const { return m_channel; }
    QString name() const { return m_name; }
    bool ptzCapable() const { return m_ptzCapable; }
    State state() const { return m_state; }

    // The engine instance behind this tile.
    IMediaPlayer *player() const { return m_player; }

    // Recording（供窗格按钮与全局录制共用）：成功返回 true 并同步按钮状态。
    bool startRecording();
    void stopRecording();
    bool isRecording() const;

    void play(const QUrl &url);
    void stop();
    // Freeze the last painted frame on top of the video (used during a
    // playback segment switch so the brief black gap is hidden). Auto-clears
    // once the next stream starts producing frames.
    void freezeFrame();
    void clearFreeze();
    void setSelected(bool selected);

    // ---- Picture fit / aspect ----
    // Placement of the picture inside the pane (自适应 / 铺满 / 16:9 / 4:3).
    // The chosen mode is persisted as the default for new tiles.
    void setAspectMode(zp::AspectMode mode);
    zp::AspectMode aspectMode() const { return m_aspectMode; }

    // Apply engine-neutral video settings (hwdec / subtitles / filters) to this
    // tile's engine. Safe before or during playback.
    void applyVideoSettings(const VideoSettings &settings);

    // Drive the overlay state without starting playback (used by the grid for
    // "connecting" placeholders and error marking before/after playStarted).
    void showConnecting(const QString &text = QString());
    void showFailed(const QString &text);

    // ---- Dev/test hooks ----
    void setZoomEnabled(bool on);           // same as clicking 放大

    // Trigger a screenshot of the current frame (same as the footer snapshot
    // button). Result arrives via snapshotTaken().
    void requestSnapshot();

    // Live preview (platform stream) vs on-demand file. The PTZ panel only
    // makes sense for live streams; transport controls only for files.
    bool isVod() const { return m_isVod; }
    bool isPlaying() const { return m_state == Playing; }
    // Mark whether the next opened stream is a live preview (auto-reconnect on
    // drop) or a fixed-length recording (no reconnect). Recording playback uses
    // non-local HTTP URLs, so isLocalFile() alone can't tell them apart.
    void setLivePreview(bool on) { m_livePreview = on; }

signals:
    void clickedTile(const zp::ChannelRef &ch);
    void closeRequested(const zp::ChannelRef &ch);
    void retryRequested(const zp::ChannelRef &ch);
    void maximizeRequested(const zp::ChannelRef &ch);
    // Emitted after the footer's snapshot action. path is where it was saved.
    void snapshotTaken(const zp::ChannelRef &ch, const QString &path, bool ok);
    // Transient status text for the window-level toast.
    void statusMessage(const zp::ChannelRef &ch, const QString &text);
    // Playing state changed (used to gate the PTZ panel). `playing` is true for
    // MediaState::Playing only.
    void playbackStateChanged(const zp::ChannelRef &ch, bool playing);

protected:
    void mousePressEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void setState(State state, const QString &text);
    // 状态文字颜色取自主题 token（状态变化 / 切换主题时都要重刷）。
    void applyStatusColor();
    void refreshSelectionStyle();
    void updateSelectionRing();
    void updateMuteUi();
    // Re-render bottom-bar pixmap icons with the current theme palette.
    void refreshFooterIcons();
    void takeSnapshot();
    void toggleRecording();

    // 直播自愈（对齐网页端）：GB 等推流起流慢/断流时，自动重连而不是等用户点「重试」。
    // 仅对直播（非本地点播）生效；用户主动 stop/关闭 时经 m_intentionalStop 关闭自愈。
    void armFirstFrameWatchdog();
    void disarmFirstFrameWatchdog();
    void scheduleReconnect(const QString &reason);
    void doAutoReconnect();

    // Transport bar (only built when the engine supports playback control).
    void updateTransportUi();
    void setSpeed(double speed);
    static QString formatTime(double seconds);

    // Floating glass control bar over the video.
    void buildControlBar();
    void positionControlBar();
    // 画面尺寸：弹出/收起图标面板、定位箭头、刷新触发按钮图标。
    void showRatioPopup();
    void positionRatioPopup();
    void updateRatioTrigger();

    ChannelRef m_channel;
    QString m_name;
    bool m_ptzCapable = false;
    bool m_selected = false;
    State m_state = Idle;

    IMediaPlayer *m_player = nullptr;   // engine, owns its renderer
    QWidget *m_video = nullptr;         // renderer surface inserted in the stage
    QStackedLayout *m_stage = nullptr;
    QWidget *m_overlay = nullptr;
    QLabel *m_overlayText = nullptr;
    QPushButton *m_retryBtn = nullptr;
    QLabel *m_status = nullptr;
    QFrame *m_selRing = nullptr;        // accent ring marking the active tile
    QToolButton *m_muteBtn = nullptr;    // audio on/off for this stream
    bool m_muted = false;
    QToolButton *m_ratioBtn = nullptr;    // 画面尺寸：触发按钮（图标=当前模式）
    QFrame *m_ratioPopup = nullptr;       // 点击弹出的图标面板（带指向箭头）
    QButtonGroup *m_ratioGroup = nullptr; // 面板内互斥选中，id=AspectMode
    AspectMode m_aspectMode = AspectMode::Ratio43;
    QWidget *m_footer = nullptr;        // bottom player action bar

    // Transport (own row above the action bar; visible for VOD only).
    QWidget *m_transportBar = nullptr;
    bool m_hasTransport = false;
    bool m_isVod = false;
    QToolButton *m_playBtn = nullptr;
    TimelineSlider *m_posSlider = nullptr;
    QLabel *m_timeLabel = nullptr;
    QToolButton *m_speedBtn = nullptr;
    QMenu *m_speedMenu = nullptr;
    QToolButton *m_snapBtn = nullptr;
    QToolButton *m_recBtn = nullptr;
    QString m_recordPath;
    QWidget *m_watermark = nullptr;
    QToolButton *m_zoomBtn = nullptr;
    double m_duration = -1.0;
    bool m_scrubbing = false;
    bool m_hasPlayed = false;   // a stream has been shown (keep last frame)
    bool m_intentionalStop = false;   // user/grid stop → suppress auto reconnect
    bool m_liveReconnect = false;     // current stream is a live preview (auto-heal on)
    bool m_livePreview = true;        // this openStream() is a live preview (default)
    int m_reconnectAttempts = 0;      // consecutive failed reconnect attempts
    QTimer *m_firstFrameTimer = nullptr;   // live: no picture within N s → reconnect
    QTimer *m_reconnectTimer = nullptr;    // live: backoff before the next retry
    QTimer *m_stallTimer = nullptr;        // live: playing but PTS not advancing → reconnect
    qint64 m_lastPosAdvanceMs = 0;         // last time time-pos moved
    qint64 m_playingSinceMs = 0;           // last time playback (re)started
    double m_lastPos = -1.0;               // last time-pos seen
    bool m_hovered = false;     // pointer over the video (small-tile bar)
    QLabel *m_freeze = nullptr; // 过渡冻结帧遮罩（切片段时盖住黑帧）
    QWidget *m_loadingOverlay = nullptr; // 起播/缓冲加载层（旋转 + 文案）

    // Electronic zoom: 0 = off (1x), 1 = 2x, 2 = 4x. The view crops a
    // centered window inside the full picture and can be panned.
    int m_zoomLevel = 0;
    QPointF m_zoomCenter = QPointF(0.5, 0.5);   // tile-normalized
    bool m_panning = false;
    QPointF m_panLast;
    void applyZoom();
    QRectF zoomCropRect() const;
    void setZoomLevel(int level);
};

} // namespace zp

#endif // ZP_VIDEO_TILE_H
