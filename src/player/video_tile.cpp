#include "player/video_tile.h"
#include "player/media_factory.h"
#include "ui/icons.h"
#include "ui/theme.h"
#include "ui/timeline_slider.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QOpenGLWidget>
#include <QImage>
#include <QPixmap>
#include <QFrame>
#include <QMenu>
#include <QAction>
#include <QActionGroup>
#include <QButtonGroup>
#include <QAbstractButton>
#include <QPushButton>
#include <QSlider>
#include <QStackedLayout>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidgetAction>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPolygon>
#include <QPaintEvent>
#include <QScreen>
#include <QGuiApplication>
#include <QStyle>
#include <QFontMetrics>
#include <QStandardPaths>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QDebug>
#include <QSignalBlocker>
#include <QTimer>
#include <QMessageBox>
#include <QCoreApplication>

#include "config/app_config.h"
#include "config/watermark.h"
#include <QPainter>
#include <QVariantAnimation>
#include <QSettings>
#include <QEvent>
#include <QRegExp>

namespace zp {

namespace {
// 底部固定条图标：随主题取色（浅色主题深图标、深色主题浅图标），
// 选中/激活态用品牌色，关闭等危险动作用 danger。
QIcon themedBarGlyph(icons::Glyph g, bool danger = false, int size = 18)
{
    const ThemeTokens &t = ThemeManager::instance().tokens();
    const QColor rest = t.text2;
    const QColor active = danger ? t.danger : t.accent;
    QIcon ic;
    ic.addPixmap(icons::glyph(g, rest, size), QIcon::Normal, QIcon::Off);
    ic.addPixmap(icons::glyph(g, active, size), QIcon::Normal, QIcon::On);
    ic.addPixmap(icons::glyph(g, active, size), QIcon::Active, QIcon::Off);
    return ic;
}

// 录制按钮图标：常态摄像机（灰），悬停品牌色，录制中为红色停止方块。
QIcon recordBarIcon()
{
    const ThemeTokens &t = ThemeManager::instance().tokens();
    QIcon ic;
    ic.addPixmap(icons::glyph(icons::RecordCam, t.text2, 16), QIcon::Normal, QIcon::Off);
    ic.addPixmap(icons::glyph(icons::RecordCam, t.accent, 16), QIcon::Active, QIcon::Off);
    ic.addPixmap(icons::glyph(icons::RecordStop, t.danger, 16), QIcon::Normal, QIcon::On);
    ic.addPixmap(icons::glyph(icons::RecordStop, t.danger, 16), QIcon::Active, QIcon::On);
    return ic;
}

// 画面尺寸弹出项的图标：常态灰、悬停品牌色、选中（checked）转强调红，呼应顶部红底高亮。
QIcon aspectPopupIcon(icons::Glyph g)
{
    const ThemeTokens &t = ThemeManager::instance().tokens();
    QIcon ic;
    ic.addPixmap(icons::glyph(g, t.text2, 18), QIcon::Normal, QIcon::Off);
    ic.addPixmap(icons::glyph(g, t.accent, 18), QIcon::Active, QIcon::Off);
    ic.addPixmap(icons::glyph(g, t.danger, 18), QIcon::Normal, QIcon::On);
    ic.addPixmap(icons::glyph(g, t.danger, 18), QIcon::Active, QIcon::On);
    return ic;
}

// 画面尺寸弹出面板：圆角浮层 + 底部指向触发按钮的小箭头。
// 用 Qt::Popup 让点击面板外部时自动收起。
class RatioPopup : public QFrame {
public:
    explicit RatioPopup(QWidget *parent = nullptr) : QFrame(parent)
    {
        setObjectName(QStringLiteral("RatioPopup"));
        setWindowFlags(Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
        setAttribute(Qt::WA_TranslucentBackground, true);
        setFocusPolicy(Qt::NoFocus);
    }
    void setCaretX(int x) { m_caretX = x; update(); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        const ThemeTokens &t = ThemeManager::instance().tokens();
        const qreal caretH = 9.0;
        const QRectF body(0.5, 0.5, width() - 1.0, height() - 1.0 - caretH);
        QPainterPath path;
        path.addRoundedRect(body, 8, 8);
        if (m_caretX >= 0) {
            QPolygonF tri;
            tri << QPointF(m_caretX - 7, body.bottom())
                << QPointF(m_caretX + 7, body.bottom())
                << QPointF(m_caretX, height() - 1.0);
            QPainterPath cp;
            cp.addPolygon(tri);
            cp.closeSubpath();
            path = path.united(cp);   // 合并，让描边绕箭头一圈
        }
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(t.border, 1));
        p.setBrush(t.bgElevated);
        p.drawPath(path);
    }

private:
    int m_caretX = -1;
};
} // namespace

namespace {
// 起播/缓冲加载层：暗色轻柔遮罩 + 旋转圆环 + 文案，盖在视频画面上。
// 首帧真正上屏后淡出（见 VideoTile 连接 firstFrameShown / started 兜底）。
class TileSpinner : public QWidget {
public:
    explicit TileSpinner(QWidget *parent) : QWidget(parent)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        m_timer.setInterval(40);
        connect(&m_timer, &QTimer::timeout, this, [this]() {
            m_angle = (m_angle + 16) % 360;
            update();
        });
        m_fade.setDuration(220);
        connect(&m_fade, &QVariantAnimation::valueChanged, this,
                [this](const QVariant &v) { m_opacity = v.toReal(); update(); });
        connect(&m_fade, &QVariantAnimation::finished, this, [this]() { hide(); });
        hide();
    }
    void showSpinning(const QString &label)
    {
        m_label = label;
        m_fade.stop();
        m_opacity = 1.0;
        show();
        raise();
        if (!m_timer.isActive()) {
            m_timer.start();
        }
        update();
    }
    void fadeOut()
    {
        if (!isVisible() || m_opacity <= 0.01) {
            hide();
            m_timer.stop();
            return;
        }
        m_timer.stop();
        m_fade.stop();
        m_fade.setStartValue(m_opacity);
        m_fade.setEndValue(0.0);
        m_fade.start();
    }
    void hideNow()
    {
        m_fade.stop();
        m_timer.stop();
        m_opacity = 0.0;
        hide();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        if (m_opacity <= 0.01) {
            return;
        }
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const qreal op = m_opacity;

        // 用主题背景色铺满：画面尚未上屏时不再露出 GL 面的黑底。
        // 浅色主题浅底深字、深色主题深底浅字，跟随整体色调。
        const ThemeTokens &t = ThemeManager::instance().tokens();
        QColor bg = t.videoBg;
        bg.setAlphaF(0.97 * op);
        p.fillRect(rect(), bg);

        const int sz = 40;
        const QPointF c(width() / 2.0, height() / 2.0 - 6);
        const QRectF arc(c.x() - sz / 2.0, c.y() - sz / 2.0, sz, sz);
        QColor trackCol = t.muted;
        trackCol.setAlphaF(0.30 * op);
        QPen track(trackCol, 4);
        track.setCapStyle(Qt::RoundCap);
        p.setPen(track);
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(arc);
        QColor ringCol = t.accent;
        ringCol.setAlphaF(1.0 * op);
        QPen ring(ringCol, 4);
        ring.setCapStyle(Qt::RoundCap);
        p.setPen(ring);
        p.drawArc(arc, int(m_angle * 16), int(120 * 16));

        QColor textCol = t.text2;
        textCol.setAlphaF(0.92 * op);
        p.setPen(textCol);
        QFont f = p.font();
        f.setPixelSize(qBound(11, width() / 24, 14));
        p.setFont(f);
        p.drawText(QRect(0, int(c.y() + sz / 2.0 + 12), width(), 22),
                   Qt::AlignHCenter | Qt::AlignTop, m_label);
    }

private:
    QTimer m_timer;
    QVariantAnimation m_fade;
    int m_angle = 0;
    qreal m_opacity = 1.0;
    QString m_label;
};

// 屏显水印：盖在画面之上、斜放并平铺满屏的半透明文字（用户名 / 本机 IP）。
// 用 Qt 直接绘制，绕开 mpv 的 ass/osd 渲染（精简版 mpv 未带 libass，
// ass-events 会退化成把 "Dialogue:..." 当纯文本显示）。
// 图样由 zp::watermark::overlayImage() 统一生成，录制烧水印复用同一张图。
class WatermarkOverlay : public QWidget {
public:
    explicit WatermarkOverlay(QWidget *parent) : QWidget(parent) {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setAttribute(Qt::WA_TranslucentBackground, true);
    }

protected:
    void paintEvent(QPaintEvent *) override {
        if (m_cache.isNull() || m_cacheSize != size()) {
            m_cache = zp::watermark::overlayImage(size());
            m_cacheSize = size();
        }
        if (m_cache.isNull()) {
            return;
        }
        QPainter p(this);
        p.drawImage(0, 0, m_cache);
    }

private:
    QImage m_cache;
    QSize m_cacheSize;
};
} // namespace

VideoTile::VideoTile(const ChannelRef &ch, const QString &name, bool ptzCapable,
                     QWidget *parent)
    : QWidget(parent)
    , m_channel(ch)
    , m_name(name)
    , m_ptzCapable(ptzCapable)
{
    setObjectName(QStringLiteral("VideoTile"));
    setProperty("selected", false);
    setMinimumSize(120, 76);

    // 窗格头部title / 关闭按钮已移到底部悬浮条（设计稿：不遮挡画面 OSD）。
    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("TileStatus"));
    m_status->hide();

    // --- Stage: video page + overlay page ---
    m_player = media::createPlayer(MediaBackend::Auto, m_channel.key());
    m_player->setParent(this);
    m_video = m_player->renderer()->widget();
    if (m_video) {
        m_video->setObjectName(QStringLiteral("TileVideo"));
        m_video->setMinimumSize(80, 45);
    }

    m_overlay = new QWidget(this);
    m_overlay->setObjectName(QStringLiteral("TileOverlay"));
    auto *ov = new QVBoxLayout(m_overlay);
    ov->setContentsMargins(12, 12, 12, 12);
    ov->addStretch(1);
    m_overlayText = new QLabel(tr("未连接"), m_overlay);
    m_overlayText->setObjectName(QStringLiteral("OverlayText"));
    m_overlayText->setAlignment(Qt::AlignCenter);
    m_overlayText->setWordWrap(true);
    ov->addWidget(m_overlayText);
    m_retryBtn = new QPushButton(tr("重试"), m_overlay);
    m_retryBtn->setObjectName(QStringLiteral("OverlayRetry"));
    m_retryBtn->setCursor(Qt::PointingHandCursor);
    m_retryBtn->hide();
    connect(m_retryBtn, &QPushButton::clicked, this, [this]() {
        if (m_state == Failed) {
            // 用户手动重试：清空自愈计数，重新给满额度的自动重连机会
            m_reconnectAttempts = 0;
            emit retryRequested(m_channel);
        }
    });
    auto *btnRow = new QHBoxLayout();
    btnRow->addStretch(1);
    btnRow->addWidget(m_retryBtn);
    btnRow->addStretch(1);
    ov->addLayout(btnRow);
    ov->addStretch(1);

    auto *stageWidget = new QWidget(this);
    m_stage = new QStackedLayout(stageWidget);
    m_stage->setContentsMargins(0, 0, 0, 0);
    if (m_video) {
        m_stage->addWidget(m_video);
    }
    m_stage->addWidget(m_overlay);

    // Accent ring that marks the active tile. It is a transparent overlay on
    // top of the picture (and the floating bars) instead of a stylesheet border
    // on this widget: a border would inset the video by its width and make the
    // picture jump whenever the selection moved.
    m_selRing = new QFrame(this);
    m_selRing->setObjectName(QStringLiteral("TileSelectionRing"));
    m_selRing->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    m_selRing->hide();

    if (m_video) {
        m_video->installEventFilter(this);

        // 屏显水印层（斜放半透明，盖在画面上，不拦截鼠标）。
        auto *wm = new WatermarkOverlay(m_video);
        wm->setGeometry(m_video->rect());
        m_watermark = wm;
        wm->raise();

        // 起播/缓冲加载层：盖在画面之上，首帧上屏后淡出。
        auto *spinner = new TileSpinner(m_video);
        spinner->setGeometry(m_video->rect());
        m_loadingOverlay = spinner;
    }

    // --- Floating glass control bar over the video ---
    buildControlBar();

    // 主题切换时，底部固定条里用代码绘制的图标（pixmap）不会自动跟随 QSS，
    // 这里手动重绘一次，保证浅色主题深图标 / 深色主题浅图标。
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged,
            this, &VideoTile::refreshFooterIcons);
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged,
            this, &VideoTile::applyStatusColor);

    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(0);
    vl->addWidget(stageWidget, 1);
    // 底部固定条：回放进度条（VOD 时显示）在操作条之上，均为画面下方的独立行。
    if (m_transportBar) {
        vl->addWidget(m_transportBar);
    }
    if (m_footer) {
        vl->addWidget(m_footer);
    }

    // 直播自愈定时器：首帧看门狗 + 重连退避。仅直播生效。
    m_firstFrameTimer = new QTimer(this);
    m_firstFrameTimer->setSingleShot(true);
    connect(m_firstFrameTimer, &QTimer::timeout, this, [this]() {
        if (m_state == Connecting) {
            scheduleReconnect(QStringLiteral("first-frame-timeout"));
        }
    });
    m_reconnectTimer = new QTimer(this);
    m_reconnectTimer->setSingleShot(true);
    connect(m_reconnectTimer, &QTimer::timeout, this, &VideoTile::doAutoReconnect);

    // 播放中看门狗：
    //  a) 卡死：直播状态仍是 Playing、但 time-pos 超过 15s 不前进（真正冻帧，
    //     而非静止画面——静止场景 time-pos 仍会走）→ 自动重连；
    //  b) 无新帧：音频在跑（G.711 正常解码）时 time-pos 一直在涨，a) 永远发现
    //     不了"音频活着、视频全挂"（HEVC 参考帧缺失时解码器零输出，画面只剩
    //     背景色）。所以再看渲染器有没有在出新帧，超过 5s 没有就重连。
    m_stallTimer = new QTimer(this);
    m_stallTimer->setInterval(4000);
    connect(m_stallTimer, &QTimer::timeout, this, [this]() {
        if (m_state != Playing || !m_liveReconnect || m_intentionalStop || m_isVod) {
            return;
        }
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (m_lastPosAdvanceMs > 0 && now - m_lastPosAdvanceMs > 15000) {
            scheduleReconnect(QStringLiteral("stall"));
            return;
        }
        if (!m_video || !m_video->isVisible() || !m_player) {
            return;   // 画面被遮住/窗口不可见，出不出帧不代表流有问题
        }
        const qint64 lastFrame = m_player->lastVideoFrameMs();
        const qint64 baseline = qMax(lastFrame, m_playingSinceMs);
        if (baseline > 0 && now - baseline > 5000) {
            scheduleReconnect(QStringLiteral("no-video-frame"));
        }
    });
    connect(m_player, &IMediaPlayer::positionChanged, this, [this](double pos) {
        if (pos != m_lastPos) {
            m_lastPos = pos;
            m_lastPosAdvanceMs = QDateTime::currentMSecsSinceEpoch();
        }
    });

    // 首帧真正上屏 → 撤掉加载层（mpv 会发；其他后端不发则靠 started 兜底）。
    connect(m_player, &IMediaPlayer::firstFrameShown, this, [this]() {
        if (auto *sp = static_cast<TileSpinner *>(m_loadingOverlay)) {
            sp->fadeOut();
        }
    });

    connect(m_player, &IMediaPlayer::started, this, [this]() {
        // 出画即成功：清掉看门狗、复位重连计数，避免健康流被误重连
        disarmFirstFrameWatchdog();
        m_reconnectAttempts = 0;
        m_lastPos = -1.0;
        m_lastPosAdvanceMs = QDateTime::currentMSecsSinceEpoch();
        m_playingSinceMs = m_lastPosAdvanceMs;   // 无新帧看门狗的起始基准
        m_hasPlayed = true;
        setState(Playing, tr("播放中"));
        m_stage->setCurrentWidget(m_video ? m_video : m_overlay);
        // 新流已加载：稍等首帧上屏再撤掉过渡冻结帧，避免撤早了露出黑帧。
        if (m_freeze && m_freeze->isVisible()) {
            QTimer::singleShot(250, this, [this]() { clearFreeze(); });
        }
        // 兜底：若后端不发 firstFrameShown，started 后 1.2s 收起加载层。
        QTimer::singleShot(1200, this, [this]() {
            if (auto *sp = static_cast<TileSpinner *>(m_loadingOverlay)) {
                if (sp->isVisible()) {
                    sp->fadeOut();
                }
            }
        });
    });
    connect(m_player, &IMediaPlayer::stopped, this, [this]() {
        // 记录停止前是否真的在播：只有"正在播→流结束"才是意外断流需要重连；
        // 连接期/切换文件时 mpv 也会发 stopped，那种不算断流（否则会误重连打架）。
        const bool wasPlaying = (m_state == Playing);
        if (m_state != Failed) {
            setState(Idle, tr("已停止"));
        }
        // 直播流意外结束（设备断流/ZLM 关流）→ 自动重连；用户主动停止或点播正常结束不重连。
        if (wasPlaying && !m_intentionalStop && m_liveReconnect) {
            scheduleReconnect(QStringLiteral("stream-ended"));
        }
    });
    connect(m_player, &IMediaPlayer::failed, this, [this](const QString &msg) {
        setState(Failed, tr("播放失败"));
        clearFreeze();
        m_overlayText->setToolTip(msg);
        if (!m_intentionalStop && m_liveReconnect) {
            scheduleReconnect(QStringLiteral("player-failed"));
        }
    });

    connect(m_player, &IMediaPlayer::stateChanged, this, [this](MediaState s) {
        updateTransportUi();
        emit playbackStateChanged(m_channel, s == MediaState::Playing);
        if (s == MediaState::Paused && m_video) {
            // Paused keeps the current frame on screen (mpv does not clear it).
            m_stage->setCurrentWidget(m_video);
        }
    });

    setState(Idle, tr("未连接"));
    refreshSelectionStyle();
}

VideoTile::~VideoTile()
{
    // 析构期间的 stop 不应再触发自愈（对象即将销毁）
    m_intentionalStop = true;
    if (m_firstFrameTimer) {
        m_firstFrameTimer->stop();
    }
    if (m_reconnectTimer) {
        m_reconnectTimer->stop();
    }
    if (m_stallTimer) {
        m_stallTimer->stop();
    }
    if (m_player) {
        m_player->stop();
    }
}

void VideoTile::play(const QUrl &url)
{
    if (!url.isValid()) {
        setState(Failed, tr("地址无效"));
        return;
    }
    // Local files are on-demand; platform streams are live previews and get
    // no transport controls.
    m_isVod = url.isLocalFile();
    // 直播允许自动重连（手动的每次起播都视为用户发起，需允许自愈）。重连计数由
    // started/失败路径维护：成功清零、失败累加，所以此处不清零，避免死流无限重试。
    m_liveReconnect = m_livePreview && !url.isLocalFile();
    m_intentionalStop = false;
    // 这是用户/系统发起的一次起播：取消任何排队的重连，避免与本次起播打架
    if (m_reconnectTimer) {
        m_reconnectTimer->stop();
    }
    setState(Connecting, tr("连接中…"));
    positionControlBar();
    m_player->open(url);
    m_player->play();
    m_player->setMuted(m_muted);   // keep the saved audio choice per stream
    armFirstFrameWatchdog();
    if (m_stallTimer) {
        m_stallTimer->start();
    }
}

void VideoTile::stop()
{
    // 主动停止：关闭自愈，避免停看后又被看门狗/断流事件自动拉起
    m_intentionalStop = true;
    disarmFirstFrameWatchdog();
    if (m_reconnectTimer) {
        m_reconnectTimer->stop();
    }
    if (m_stallTimer) {
        m_stallTimer->stop();
    }
    if (m_player) {
        if (m_player->isRecording()) {
            m_player->stopRecording();
        }
        m_player->stop();
    }
    if (m_recBtn) {
        m_recBtn->setChecked(false);
        m_recBtn->setToolTip(tr("开始 / 停止录制"));
    }
    m_recordPath.clear();
}

void VideoTile::freezeFrame()
{
    if (!m_video) {
        return;
    }
    // Grab the currently shown frame from the GL renderer so the segment
    // switch keeps displaying it instead of the black gap while the next URL
    // is being opened/decoded.
    auto *gl = qobject_cast<QOpenGLWidget *>(m_video);
    if (!gl) {
        return;
    }
    const QImage img = gl->grabFramebuffer();
    if (img.isNull()) {
        return;
    }
    if (!m_freeze) {
        m_freeze = new QLabel(m_video);
        m_freeze->setObjectName(QStringLiteral("TileFreeze"));
        m_freeze->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        m_freeze->setScaledContents(true);
    }
    m_freeze->setPixmap(QPixmap::fromImage(img));
    m_freeze->setGeometry(m_video->rect());
    m_freeze->raise();
    m_freeze->show();
}

void VideoTile::clearFreeze()
{
    if (m_freeze) {
        m_freeze->hide();
    }
}

void VideoTile::armFirstFrameWatchdog()
{
    disarmFirstFrameWatchdog();
    if (!m_liveReconnect || m_intentionalStop) {
        return;
    }
    // 直播起播后 8s 仍未出画 → 判定这次拉流没成功（GB 起流慢/首发连接失败），自动重连。
    m_firstFrameTimer->start(8000);
}

void VideoTile::disarmFirstFrameWatchdog()
{
    if (m_firstFrameTimer) {
        m_firstFrameTimer->stop();
    }
}

void VideoTile::scheduleReconnect(const QString &reason)
{
    if (!m_liveReconnect || m_intentionalStop || m_isVod) {
        return;
    }
    if (m_reconnectTimer && m_reconnectTimer->isActive()) {
        return;   // 已有一次重连在排队，别叠加
    }
    constexpr int kMaxReconnect = 6;
    if (m_reconnectAttempts >= kMaxReconnect) {
        // 连续失败达上限：停在 Failed，露出「重试」按钮交给用户
        setState(Failed, tr("播放失败，请点击重试"));
        return;
    }
    ++m_reconnectAttempts;
    // 前几次快速重连吸收起流瞬态，之后再退避，避免狂拉设备
    const int delayMs = m_reconnectAttempts <= 3 ? 400 : 1500;
    qInfo().noquote() << "[live-reconnect]" << m_channel.channelId << reason
                      << "attempt" << m_reconnectAttempts << "delay" << delayMs << "ms";
    setState(Connecting, tr("连接中断，正在重连(%1)…").arg(m_reconnectAttempts));
    m_reconnectTimer->start(delayMs);
}

void VideoTile::doAutoReconnect()
{
    if (m_intentionalStop || !m_liveReconnect || m_isVod) {
        return;
    }
    // 重新向平台取流（URL 可能已变/需重新拉起推流），经 PlayerWindow→startPlay→openStream
    // 回到本窗格的 play()，再次起播并重新武装首帧看门狗。
    emit retryRequested(m_channel);
}

void VideoTile::applyVideoSettings(const VideoSettings &settings)
{
    if (m_player) {
        m_player->setVideoSettings(settings);
    }
}

void VideoTile::takeSnapshot()
{
    if (!m_player || m_state != Playing) {
        qWarning() << "[snap] abort: state=" << int(m_state) << "player=" << (void *)m_player;
        emit snapshotTaken(m_channel, QString(), false);
        return;
    }
    QString dir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (dir.isEmpty()) {
        dir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    }
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"));
    QString safe = m_name.isEmpty() ? m_channel.channelId : m_name;
    safe.replace(QRegExp(QStringLiteral("[\\\\/:*?\"<>|\\s]+")), QStringLiteral("_"));
    const QString path = QDir(dir).filePath(
        QStringLiteral("%1_%2.png").arg(safe, stamp));
    // libmpv 渲染 API(vo=libmpv) 下 screenshot-to-file 不可用（mpv 返回 command 错误），
    // 直接从 GL 画面截帧、用 Qt 的 PNG 编码保存（与 freezeFrame 同一路径）。
    bool ok = false;
    if (auto *gl = qobject_cast<QOpenGLWidget *>(m_video)) {
        const QImage img = gl->grabFramebuffer();
        if (!img.isNull()) {
            ok = img.save(path, "PNG");
        }
    }
    if (!ok) {
        ok = m_player->grabSnapshot(path);   // 兜底（非 GL 后端）
    }
    qWarning() << "[snap] path=" << path << "ok=" << ok;
    emit snapshotTaken(m_channel, path, ok);
}

void VideoTile::requestSnapshot()
{
    takeSnapshot();
}

void VideoTile::toggleRecording()
{
    if (isRecording()) {
        stopRecording();
    } else {
        startRecording();
    }
}

bool VideoTile::isRecording() const
{
    return m_player && m_player->isRecording();
}

bool VideoTile::startRecording()
{
    qWarning() << "[rec] toggle: state=" << int(m_state)
               << "player=" << (void *)m_player;
    if (!m_player) {
        return false;
    }
    if (m_player->isRecording()) {
        return true;
    }

    // 未在播放（连接中/失败/停止）不允许开录
    if (m_state != Playing) {
        if (m_recBtn) {
            m_recBtn->setChecked(false);
        }
        emit statusMessage(m_channel, tr("当前画面未在播放，无法录制"));
        return false;
    }

    auto &cfg = zp::AppConfig::instance();
    qWarning() << "[rec] start: state=" << int(m_state)
               << "enabled=" << cfg.recordEnabled() << "dir=" << cfg.recordDir();
    if (!cfg.recordEnabled()) {
        if (m_recBtn) {
            m_recBtn->setChecked(false);
        }
        emit statusMessage(m_channel, tr("录制功能已在 zclient.ini [record] 中关闭"));
        return false;
    }

    QString dir = cfg.recordDir();
    if (dir.isEmpty()) {
        dir = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("records"));
    }
    QDir().mkpath(dir);
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"));
    QString safe = m_name.isEmpty() ? m_channel.channelId : m_name;
    safe.replace(QRegExp(QStringLiteral("[\\\\/:*?\"<>|\\s]+")), QStringLiteral("_"));
    // 容器按流编码自动选择：H264/H265+AAC→mp4；G.711 音频等→ts（MP4 不支持 G.711）。
    const QString ext = m_player->recordFileExtension();
    const QString path = QDir(dir).filePath(QStringLiteral("%1_%2%3").arg(safe, stamp, ext));
    qWarning() << "[rec] container" << ext << "(video/audio codec-driven)";

    if (!m_player->startRecording(path)) {
        if (m_recBtn) {
            m_recBtn->setChecked(false);
        }
        emit statusMessage(m_channel, tr("录制启动失败"));
        return false;
    }

    m_recordPath = path;
    if (m_recBtn) {
        m_recBtn->setChecked(true);
        m_recBtn->setToolTip(tr("停止录制"));
    }
    emit statusMessage(m_channel, tr("开始录制：%1").arg(path));
    return true;
}

void VideoTile::stopRecording()
{
    if (m_player && m_player->isRecording()) {
        m_player->stopRecording();
        emit statusMessage(m_channel, tr("录制已停止：%1").arg(m_recordPath));
    }
    if (m_recBtn) {
        m_recBtn->setChecked(false);
        m_recBtn->setToolTip(tr("开始 / 停止录制"));
    }
    m_recordPath.clear();
}

void VideoTile::showConnecting(const QString &text)
{
    // 直播取流占位：进入取流即视为一次直播连接尝试，允许后续 HTTP/建流失败自动重连。
    // 回放网格不会走到这里；这里以 m_livePreview 为准，避免误把回放标成直播。
    m_liveReconnect = m_livePreview;
    m_intentionalStop = false;
    setState(Connecting, text.isEmpty() ? tr("连接中…") : text);
}

void VideoTile::showFailed(const QString &text)
{
    setState(Failed, text.isEmpty() ? tr("播放失败") : text);
    // 取流在 HTTP 层就失败（如 GB 起流超时/设备未响应）：直播自动重连，点播不重连。
    if (!m_intentionalStop && m_liveReconnect && !m_isVod) {
        scheduleReconnect(QStringLiteral("stream-failed"));
    }
}

void VideoTile::applyStatusColor()
{
    const ThemeTokens &t = ThemeManager::instance().tokens();
    QColor color = t.muted;
    switch (m_state) {
    case Connecting: color = t.warning; break;
    case Playing:    color = t.success; break;
    case Failed:     color = t.danger; break;
    case Idle:
    default:         color = t.muted; break;
    }
    m_status->setStyleSheet(QStringLiteral("color:%1;").arg(color.name()));
}

void VideoTile::setState(State state, const QString &text)
{
    if (m_state != state) {
        static const char *names[] = {"idle", "connecting", "playing", "failed"};
        qInfo().noquote() << "[tile]" << m_channel.key() << m_name
                          << names[int(m_state)] << "->" << names[int(state)]
                          << (text.isEmpty() ? QString() : QStringLiteral("(%1)").arg(text));
    }
    m_state = state;
    m_status->setText(QString::fromUtf8("● %1").arg(text));
    applyStatusColor();

    m_overlayText->setText(text);
    m_retryBtn->setVisible(state == Failed);
    // Keep the video widget visible while connecting/playing so the engine's
    // OpenGL context is created early (libmpv needs its render context ready
    // before the first frame can be decoded). Once a stream has played, Idle
    // keeps the last frame on screen (mpv keep-open) so the control bar stays
    // usable instead of being replaced by the status panel.
    const bool hasPicture = m_hasPlayed && m_video;
    if (state == Playing || state == Connecting || (state == Idle && hasPicture)) {
        m_stage->setCurrentWidget(m_video ? m_video : m_overlay);
    } else {
        m_stage->setCurrentWidget(m_overlay);
    }
    // 加载层：起播/缓冲时盖住黑板；切片段已有上一帧冻结时不盖暗罩。
    if (auto *sp = static_cast<TileSpinner *>(m_loadingOverlay)) {
        if (state == Connecting) {
            const bool coveredByFreeze = m_hasPlayed && m_freeze && m_freeze->isVisible();
            if (coveredByFreeze) {
                sp->hideNow();
            } else {
                if (!m_hasPlayed) {
                    clearFreeze();   // 初次起播抓到的黑帧没用，撤掉
                }
                sp->showSpinning(text);
            }
        } else if (state != Playing) {
            // Playing 时等首帧真正上屏再淡出（见 firstFrameShown），此处不动。
            sp->hideNow();
        }
    }
    updateTransportUi();
}

void VideoTile::setSelected(bool selected)
{
    if (m_selected == selected) {
        return;
    }
    m_selected = selected;
    refreshSelectionStyle();
}

void VideoTile::refreshSelectionStyle()
{
    setProperty("selected", m_selected);
    style()->unpolish(this);
    style()->polish(this);
    updateSelectionRing();
    update();
}

void VideoTile::updateSelectionRing()
{
    if (!m_selRing) {
        return;
    }
    m_selRing->setGeometry(rect());
    if (m_selected) {
        m_selRing->show();
        m_selRing->raise();
    } else {
        m_selRing->hide();
    }
}

void VideoTile::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    updateSelectionRing();
}

void VideoTile::mousePressEvent(QMouseEvent *e)
{
    emit clickedTile(m_channel);
    QWidget::mousePressEvent(e);
}

void VideoTile::mouseDoubleClickEvent(QMouseEvent *e)
{
    emit maximizeRequested(m_channel);
    QWidget::mouseDoubleClickEvent(e);
}

// ---------------------------------------------------------------------------
// Transport bar
// ---------------------------------------------------------------------------
QString VideoTile::formatTime(double seconds)
{
    if (seconds < 0) {
        return QStringLiteral("--:--");
    }
    const int t = int(seconds + 0.5);
    const int h = t / 3600;
    const int m = (t / 60) % 60;
    const int s = t % 60;
    if (h > 0) {
        return QStringLiteral("%1:%2:%3").arg(h).arg(m, 2, 10, QLatin1Char('0'))
            .arg(s, 2, 10, QLatin1Char('0'));
    }
    return QStringLiteral("%1:%2").arg(m).arg(s, 2, 10, QLatin1Char('0'));
}

// ---------------------------------------------------------------------------
// Floating glass control bar
//
// The bar floats over the bottom of the video (like modern VMS clients /
// streaming players) instead of occupying a strip under the picture, and is
// grouped left→right: transport · picture · snapshot · view · close.
// ---------------------------------------------------------------------------
void VideoTile::buildControlBar()
{
    if (!m_video) {
        return;
    }
    // 底部：播放器操作条（名称 / 放大 / 抓图 / 画面比例 / 单画面 / 关闭）
    // 父控件是瓦片本身（不是视频面）：它作为布局里的独立底行，位于画面下方，
    // 画面高度只到它的上边缘，不会盖住画面内容。
    m_footer = new QWidget(this);
    m_footer->setObjectName(QStringLiteral("TileBar"));
    m_footer->setAttribute(Qt::WA_StyledBackground, true);
    m_footer->installEventFilter(this);
    auto *row = new QHBoxLayout(m_footer);
    row->setContentsMargins(10, 5, 10, 5);
    row->setSpacing(4);

    auto makeBtn = [this](const QString &text) {
        auto *b = new QToolButton(m_footer);
        b->setObjectName(QStringLiteral("BarBtn"));
        b->setText(text);
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::NoFocus);
        b->setToolButtonStyle(Qt::ToolButtonIconOnly);
        return b;
    };
    // 底部固定条按钮：记下 glyph + danger，统一 26x26、图标 16，图标随主题重绘。
    auto dressFooter = [](QToolButton *b, icons::Glyph g, bool danger = false) {
        b->setProperty("zGlyph", int(g));
        b->setProperty("zDanger", danger);
        b->setIcon(themedBarGlyph(g, danger, 16));
        b->setIconSize(QSize(16, 16));
        b->setFixedSize(26, 26);
    };
    auto addSep = [this, row]() {
        // 组间仅一条细竖线，左右各留约 6px（间距 4 + 额外 2×2）。
        row->addSpacing(2);
        auto *line = new QFrame(m_footer);
        line->setObjectName(QStringLiteral("BarSep"));
        line->setFrameShape(QFrame::VLine);
        line->setFixedHeight(16);
        row->addWidget(line);
        row->addSpacing(2);
    };

    // ---- audio: per-stream mute (the choice is remembered for new tiles) ----
    // Camera streams often carry a noisy microphone; one click silences this
    // tile only, and the state is persisted so re-opening a channel stays quiet.
    m_muted = QSettings().value(QStringLiteral("player/muted"), false).toBool();
    m_muteBtn = makeBtn(tr("声音"));
    m_muteBtn->setCheckable(true);
    m_muteBtn->setChecked(m_muted);
    connect(m_muteBtn, &QToolButton::toggled, this, [this](bool on) {
        m_muted = on;
        if (m_player) {
            m_player->setMuted(on);
        }
        QSettings().setValue(QStringLiteral("player/muted"), on);
        updateMuteUi();
        emit statusMessage(m_channel, on ? tr("已静音") : tr("取消静音"));
    });
    updateMuteUi();

    m_hasTransport = m_player && m_player->supportsPlaybackControl();

    // ---- transport row (own row, above the action bar, VOD only) ----
    m_transportBar = new QWidget(this);
    m_transportBar->setObjectName(QStringLiteral("TileBar"));
    m_transportBar->setAttribute(Qt::WA_StyledBackground, true);
    auto *trow = new QHBoxLayout(m_transportBar);
    trow->setContentsMargins(10, 4, 10, 4);
    trow->setSpacing(6);

    if (m_hasTransport) {
        m_playBtn = new QToolButton(m_transportBar);
        m_playBtn->setObjectName(QStringLiteral("BarPlay"));
        m_playBtn->setCursor(Qt::PointingHandCursor);
        m_playBtn->setFocusPolicy(Qt::NoFocus);
        m_playBtn->setIcon(QIcon(icons::playPause(
            false, ThemeManager::instance().tokens().text2, 15)));
        m_playBtn->setIconSize(QSize(15, 15));
        m_playBtn->setToolTip(tr("播放 / 暂停"));
        connect(m_playBtn, &QToolButton::clicked, this, [this]() {
            if (!m_player) {
                return;
            }
            if (m_player->state() == MediaState::Playing) {
                m_player->pause();
            } else {
                m_player->play();
            }
        });

        m_timeLabel = new QLabel(QStringLiteral("0:00 / 0:00"), m_transportBar);
        m_timeLabel->setObjectName(QStringLiteral("BarTime"));

        m_posSlider = new TimelineSlider(Qt::Horizontal, m_transportBar);
        m_posSlider->setObjectName(QStringLiteral("BarSeek"));
        m_posSlider->setRange(0, 0);
        m_posSlider->setMinimumWidth(90);
        m_posSlider->setCursor(Qt::PointingHandCursor);
        m_posSlider->setToolTip(tr("拖动定位"));
        connect(m_posSlider, &QSlider::sliderPressed, this, [this]() { m_scrubbing = true; });
        connect(m_posSlider, &QSlider::sliderReleased, this, [this]() {
            m_scrubbing = false;
            if (m_player && m_duration > 0) {
                // Release-to-seek-and-play: scrub to a new spot and playback
                // resumes there immediately (mainstream player behaviour),
                // even if it was paused beforehand.
                m_player->seek(m_posSlider->value() / 1000.0);
                if (m_player->state() != MediaState::Playing) {
                    m_player->play();
                }
            }
        });
        connect(m_posSlider, &QSlider::valueChanged, this, [this](int v) {
            if (m_scrubbing && m_timeLabel) {
                m_timeLabel->setText(formatTime(v / 1000.0)
                                     + QStringLiteral(" / ") + formatTime(m_duration));
            }
        });

        // Speed: dropdown with the standard ladder.
        m_speedBtn = new QToolButton(m_transportBar);
        m_speedBtn->setObjectName(QStringLiteral("BarBtn"));
        m_speedBtn->setText(QStringLiteral("1.0x"));
        m_speedBtn->setCursor(Qt::PointingHandCursor);
        m_speedBtn->setFocusPolicy(Qt::NoFocus);
        m_speedBtn->setToolTip(tr("播放速度"));
        m_speedMenu = new QMenu(m_speedBtn);
        for (double s : {1.0, 2.0, 4.0, 8.0, 16.0}) {
            QAction *a = m_speedMenu->addAction(QStringLiteral("%1x").arg(s, 0, 'g', 2));
            a->setCheckable(true);
            a->setChecked(qFuzzyCompare(s, 1.0));
            connect(a, &QAction::triggered, this, [this, s]() { setSpeed(s); });
        }
        m_speedBtn->setMenu(m_speedMenu);
        m_speedBtn->setPopupMode(QToolButton::InstantPopup);

        trow->addWidget(m_playBtn);
        trow->addWidget(m_timeLabel);
        trow->addWidget(m_posSlider, 1);
        trow->addWidget(m_speedBtn);
    }

    // ---- picture ----
    m_zoomBtn = makeBtn(tr("放大"));
    dressFooter(m_zoomBtn, icons::Magnify);
    m_zoomBtn->setToolTip(tr("电子放大"));
    m_zoomBtn->setEnabled(m_player && m_player->supportsVideoCrop());
    connect(m_zoomBtn, &QToolButton::clicked, this, [this]() {
        setZoomLevel((m_zoomLevel + 1) % 3);
    });

    m_snapBtn = makeBtn(tr("抓图"));
    dressFooter(m_snapBtn, icons::Snapshot);
    m_snapBtn->setToolTip(tr("抓图"));
    connect(m_snapBtn, &QToolButton::clicked, this, &VideoTile::takeSnapshot);

    // ---- 录制：点一下开始录这一路、再点停止（libmpv stream-record 无损 remux → mp4）----
    // 图标态：常态摄像机 → 录制中红色停止块（靠 QIcon::On + QSS 浅红底表达）。
    m_recBtn = makeBtn(tr("录制"));
    m_recBtn->setCheckable(true);
    m_recBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_recBtn->setFixedSize(26, 26);
    m_recBtn->setIconSize(QSize(16, 16));
    m_recBtn->setProperty("role", QStringLiteral("record"));
    m_recBtn->setIcon(recordBarIcon());
    m_recBtn->setToolTip(tr("开始 / 停止录制"));
    connect(m_recBtn, &QToolButton::clicked, this, &VideoTile::toggleRecording);

    // ---- 画面尺寸：单按钮显示当前模式图标，点击弹出图标面板 ----
    // 四档：4:3 / 16:9 / 原始比例(保持原始宽高比) / 自适应(拉伸铺满)。
    struct RatioItem { const char *label; AspectMode mode; icons::Glyph glyph; };
    const RatioItem ratioItems[] = {
        {"4:3",      AspectMode::Ratio43,  icons::Aspect43},
        {"16:9",     AspectMode::Ratio169, icons::Aspect169},
        {"原始比例", AspectMode::Fit,      icons::AspectFit},
        {"自适应",   AspectMode::Stretch,  icons::AspectFill},
    };
    // 触发按钮：图标随当前模式变化，悬停提示「画面尺寸」。
    m_ratioBtn = makeBtn(tr("画面尺寸"));
    m_ratioBtn->setToolTip(tr("画面尺寸"));
    m_ratioBtn->setFixedSize(26, 26);
    m_ratioBtn->setIconSize(QSize(16, 16));
    connect(m_ratioBtn, &QToolButton::clicked, this, [this]() {
        if (m_ratioPopup && m_ratioPopup->isVisible()) {
            m_ratioPopup->hide();
        } else {
            showRatioPopup();
        }
    });

    // 弹出面板：一排互斥图标按钮（顶层 Qt::Popup，点击外部自动收起）。
    m_ratioPopup = new RatioPopup(this);
    auto *popupRow = new QHBoxLayout(m_ratioPopup);
    popupRow->setContentsMargins(8, 8, 8, 8 + 9);   // 底部留出指向箭头的高度
    popupRow->setSpacing(4);
    m_ratioGroup = new QButtonGroup(m_ratioPopup);
    m_ratioGroup->setExclusive(true);
    for (const RatioItem &item : ratioItems) {
        auto *b = new QToolButton(m_ratioPopup);
        b->setObjectName(QStringLiteral("BarBtn"));
        b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::NoFocus);
        b->setToolButtonStyle(Qt::ToolButtonIconOnly);
        b->setToolTip(QString::fromUtf8(item.label));
        b->setProperty("zGlyph", int(item.glyph));
        b->setProperty("zAspect", true);
        b->setIcon(aspectPopupIcon(item.glyph));
        b->setIconSize(QSize(18, 18));
        b->setFixedSize(30, 30);
        m_ratioGroup->addButton(b, int(item.mode));
        popupRow->addWidget(b);
        connect(b, &QToolButton::clicked, this, [this, item]() {
            setAspectMode(item.mode);
            if (m_ratioPopup) {
                m_ratioPopup->hide();
            }
            emit statusMessage(m_channel, tr("画面尺寸：%1")
                                            .arg(QString::fromUtf8(item.label)));
        });
    }
    m_aspectMode = AspectMode(qBound(0,
        QSettings().value(QStringLiteral("player/aspectMode"),
                          int(AspectMode::Ratio43)).toInt(), 3));
    setAspectMode(m_aspectMode);   // apply to the engine + sync popup checks + trigger icon

    // ---- 单屏 / 关闭 按钮 ----
    auto *maxBtn = new QToolButton(m_footer);
    maxBtn->setObjectName(QStringLiteral("BarBtn"));
    dressFooter(maxBtn, icons::Expand);
    maxBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);
    maxBtn->setToolTip(tr("单画面 / 恢复分屏"));
    maxBtn->setCursor(Qt::PointingHandCursor);
    connect(maxBtn, &QToolButton::clicked, this, [this]() {
        emit maximizeRequested(m_channel);
    });

    auto *closeBtn = new QToolButton(m_footer);
    closeBtn->setObjectName(QStringLiteral("BarBtn"));
    closeBtn->setProperty("role", QStringLiteral("close"));
    dressFooter(closeBtn, icons::CloseAlt, true);
    closeBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);
    closeBtn->setToolTip(tr("关闭通道"));
    closeBtn->setCursor(Qt::PointingHandCursor);
    connect(closeBtn, &QToolButton::clicked, this, [this]() {
        emit closeRequested(m_channel);
    });

    // ---- 按使用频率分组装配（组间仅一条细竖线） ----
    auto *nameLbl = new QLabel(m_name, m_footer);
    nameLbl->setObjectName(QStringLiteral("BarName"));
    nameLbl->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    row->addWidget(nameLbl, 1);
    auto *dot = new QFrame(m_footer);
    dot->setObjectName(QStringLiteral("BarDot"));
    dot->setFixedSize(6, 6);
    row->insertWidget(0, dot);

    // 组1（高频）：音频 → 电子放大
    row->addWidget(m_muteBtn);
    row->addWidget(m_zoomBtn);
    addSep();
    // 组2（显示）：画面尺寸
    row->addWidget(m_ratioBtn);
    addSep();
    // 组3（单次动作 / 视图）：抓图 → 录制 → 单屏
    row->addWidget(m_snapBtn);
    row->addWidget(m_recBtn);
    row->addWidget(maxBtn);
    // 组4（终止）：右侧留白 + 分隔线，降低误触
    addSep();
    row->addSpacing(4);
    row->addWidget(closeBtn);

    if (m_hasTransport) {
        connect(m_player, &IMediaPlayer::positionChanged, this, [this](double pos) {
            if (!m_scrubbing && m_duration > 0) {
                if (m_posSlider) {
                    m_posSlider->setValue(int(pos * 1000.0));
                }
                if (m_timeLabel) {
                    m_timeLabel->setText(formatTime(pos) + QStringLiteral(" / ")
                                         + formatTime(m_duration));
                }
            }
        });
        connect(m_player, &IMediaPlayer::durationChanged, this, [this](double d) {
            m_duration = d;
            if (m_posSlider) {
                m_posSlider->setRange(0, d > 0 ? int(d * 1000.0) : 0);
                m_posSlider->setMediaDuration(d);
            }
            if (m_timeLabel) {
                m_timeLabel->setText(formatTime(m_player ? m_player->position() : 0)
                                     + QStringLiteral(" / ") + formatTime(m_duration));
            }
        });
        connect(m_player, &IMediaPlayer::speedChanged, this, [this](double s) {
            if (m_speedBtn) {
                m_speedBtn->setText(QStringLiteral("%1x").arg(s, 0, 'g', 2));
            }
            if (m_speedMenu) {
                for (QAction *a : m_speedMenu->actions()) {
                    a->setChecked(false);
                }
            }
        });
    }

    positionControlBar();
}

void VideoTile::positionControlBar()
{
    if (!m_video) {
        return;
    }
    const QRect r = m_video->rect();
    // 底部操作条/回放进度条已是画面下方的独立布局行，不再覆盖画面，这里只负责：
    //   小窗格里把回放进度条收进 hover（避免 16 宫格太挤）。
    const bool tinyTile = r.width() < 380 || r.height() < 150;

    // 回放进度条只在点播播放时出现；直播没有可拖拽时间轴。
    const bool showTransport = m_transportBar && m_hasTransport && m_isVod
                               && (!tinyTile || m_hovered);
    if (m_transportBar) {
        m_transportBar->setVisible(showTransport);
    }

    // The bars above were just raised; keep the selection ring on top of them.
    if (m_selRing && m_selected) {
        m_selRing->raise();
    }
}

void VideoTile::updateMuteUi()
{
    if (!m_muteBtn) {
        return;
    }
    // Rest = speaker with waves, active/checked = crossed-out speaker, both in
    // the same two-tone scheme as the other bottom-bar actions (theme-aware).
    const ThemeTokens &t = ThemeManager::instance().tokens();
    const QColor rest = t.text2;
    const QColor active = t.accent;
    QIcon ic;
    ic.addPixmap(icons::glyph(icons::VolumeOn, rest, 16), QIcon::Normal, QIcon::Off);
    ic.addPixmap(icons::glyph(icons::VolumeOff, active, 16), QIcon::Normal, QIcon::On);
    ic.addPixmap(icons::glyph(icons::VolumeOff, active, 16), QIcon::Active, QIcon::On);
    m_muteBtn->setIcon(ic);
    m_muteBtn->setIconSize(QSize(16, 16));
    m_muteBtn->setFixedSize(26, 26);
    m_muteBtn->setToolTip(m_muted ? tr("开启声音") : tr("静音"));
}

void VideoTile::refreshFooterIcons()
{
    // Re-render every bottom-bar glyph with the current theme palette.
    // Buttons remember their glyph in the "zGlyph" property when dressed.
    if (m_footer) {
        const QList<QToolButton *> btns = m_footer->findChildren<QToolButton *>();
        for (QToolButton *b : btns) {
            const QVariant g = b->property("zGlyph");
            if (g.isValid()) {
                b->setIcon(themedBarGlyph(icons::Glyph(g.toInt()),
                                          b->property("zDanger").toBool(),
                                          b->iconSize().width()));
            }
        }
    }
    if (m_recBtn) {
        m_recBtn->setIcon(recordBarIcon());
    }
    updateMuteUi();
    updateTransportUi();
}

void VideoTile::setSpeed(double speed)
{
    if (!m_player) {
        return;
    }
    m_player->setSpeed(speed);
}

void VideoTile::setAspectMode(zp::AspectMode mode)
{
    m_aspectMode = mode;
    if (m_player) {
        m_player->setAspectMode(mode);
    }
    QSettings().setValue(QStringLiteral("player/aspectMode"), int(mode));
    if (m_ratioGroup) {
        if (QAbstractButton *b = m_ratioGroup->button(int(mode))) {
            b->setChecked(true);
        }
    }
    updateRatioTrigger();   // 触发按钮图标跟随当前模式
}

// 触发按钮：与网页端一致，直接显示当前画面尺寸的图标（4:3 / 16:9 / 原始比例 /
// 自适应），点击弹出四档面板。
void VideoTile::updateRatioTrigger()
{
    if (!m_ratioBtn) {
        return;
    }
    icons::Glyph g = icons::Aspect43;
    switch (m_aspectMode) {
    case AspectMode::Fit:      g = icons::AspectFit;  break;
    case AspectMode::Stretch:  g = icons::AspectFill; break;
    case AspectMode::Ratio169: g = icons::Aspect169;  break;
    case AspectMode::Ratio43:  g = icons::Aspect43;   break;
    }
    m_ratioBtn->setProperty("zGlyph", int(g));
    m_ratioBtn->setIcon(themedBarGlyph(g, false, 16));
    m_ratioBtn->setToolTip(tr("画面尺寸"));
}

// 弹出图标面板：定位到触发按钮正上方，箭头指向按钮中心。
void VideoTile::showRatioPopup()
{
    if (!m_ratioPopup || !m_ratioBtn) {
        return;
    }
    if (m_ratioGroup) {
        if (QAbstractButton *b = m_ratioGroup->button(int(m_aspectMode))) {
            b->setChecked(true);
        }
    }
    m_ratioPopup->adjustSize();
    positionRatioPopup();
    m_ratioPopup->show();
    m_ratioPopup->raise();
}

void VideoTile::positionRatioPopup()
{
    if (!m_ratioPopup || !m_ratioBtn) {
        return;
    }
    const QPoint btnTopLeft = m_ratioBtn->mapToGlobal(QPoint(0, 0));
    const int btnCx = btnTopLeft.x() + m_ratioBtn->width() / 2;
    const QSize ps = m_ratioPopup->size();
    int x = btnCx - ps.width() / 2;
    int y = btnTopLeft.y() + 2 - ps.height();   // 面板底边(箭头尖)贴住按钮顶部

    // 贴边时水平收进屏幕内，并让箭头保持在面板内。
    QRect scr;
    if (QScreen *s = QGuiApplication::screenAt(QPoint(btnCx, btnTopLeft.y()))) {
        scr = s->availableGeometry();
    } else if (QScreen *s2 = QGuiApplication::primaryScreen()) {
        scr = s2->availableGeometry();
    }
    if (scr.isValid()) {
        x = qBound(scr.left() + 2, x, scr.right() - ps.width() - 2);
    }
    int caretX = btnCx - x;
    caretX = qBound(12, caretX, ps.width() - 12);
    static_cast<RatioPopup *>(m_ratioPopup)->setCaretX(caretX);
    m_ratioPopup->move(x, y);
}

// ---------------------------------------------------------------------------
// Electronic zoom (1x / 2x / 4x, wheel to change, drag to pan)
// ---------------------------------------------------------------------------
QRectF VideoTile::zoomCropRect() const
{
    const QRectF base(0.0, 0.0, 1.0, 1.0);
    const double scale = 1.0 / double(1 << m_zoomLevel);   // level 1 -> 1/2, 2 -> 1/4
    const double w = base.width() * scale;
    const double h = base.height() * scale;
    QPointF c(m_zoomCenter);
    if (w < base.width()) {
        c.setX(qBound(base.left() + w / 2.0, c.x(), base.right() - w / 2.0));
    }
    if (h < base.height()) {
        c.setY(qBound(base.top() + h / 2.0, c.y(), base.bottom() - h / 2.0));
    }
    return QRectF(c.x() - w / 2.0, c.y() - h / 2.0, w, h);
}

void VideoTile::applyZoom()
{
    if (!m_player) {
        return;
    }
    if (m_zoomLevel <= 0) {
        m_player->setVideoCrop(QRectF());
        if (m_video) {
            m_video->unsetCursor();
        }
        return;
    }
    m_player->setVideoCrop(zoomCropRect());
    if (m_video) {
        m_video->setCursor(Qt::OpenHandCursor);
    }
}

void VideoTile::setZoomLevel(int level)
{
    m_zoomLevel = qBound(0, level, 2);
    if (m_zoomLevel > 0) {
        m_zoomCenter = QPointF(0.5, 0.5);
    }
    if (m_zoomBtn) {
        m_zoomBtn->setText(m_zoomLevel > 0
                               ? tr("电子放大 %1x").arg(1 << m_zoomLevel)
                               : tr("电子放大"));
    }
    applyZoom();
    emit statusMessage(m_channel,
                       m_zoomLevel > 0
                           ? tr("电子放大：%1x（滚轮调整，拖动平移）").arg(1 << m_zoomLevel)
                           : tr("电子放大：关"));
}

void VideoTile::updateTransportUi()
{
    if (m_playBtn) {
        // The engine is the source of truth: after pausing it reports Paused,
        // which is what flips the icon (the tile's own state only tracks the
        // higher-level display states).
        const bool playing = m_player && m_player->state() == MediaState::Playing;
        const ThemeTokens &t = ThemeManager::instance().tokens();
        m_playBtn->setIcon(QIcon(icons::playPause(
            playing, playing ? t.accent : t.text2, 15)));
        m_playBtn->setToolTip(playing ? tr("暂停") : tr("播放"));
    }
}

void VideoTile::setZoomEnabled(bool on)
{
    setZoomLevel(on ? 1 : 0);
}

bool VideoTile::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_video && event->type() == QEvent::Resize && m_video) {
        if (m_watermark) {
            m_watermark->setGeometry(m_video->rect());
            m_watermark->raise();
        }
        if (auto *sp = static_cast<TileSpinner *>(m_loadingOverlay)) {
            sp->setGeometry(m_video->rect());
            if (sp->isVisible()) {
                sp->raise();
            }
        }
        positionControlBar();
    }

    // 窗格任意子控件（底部条 / 进度条）的进入离开都视为窗格悬停，确保
    // 小窗格从任一悬浮条移入时不会闪烁隐藏。
    if (event->type() == QEvent::Enter || event->type() == QEvent::Leave) {
        if (watched == m_footer || watched == m_transportBar) {
            m_hovered = (event->type() == QEvent::Enter);
            positionControlBar();
        }
    }

    // ---- hover reveal for small tiles ----
    if (watched == m_video && m_video && event->type() == QEvent::Enter) {
        m_hovered = true;
        positionControlBar();
    } else if (watched == m_video && m_video && event->type() == QEvent::Leave) {
        // Moving onto the bar itself (a child) must not hide it mid-click.
        if (!m_footer || !m_footer->underMouse()) {
            m_hovered = false;
            positionControlBar();
        }
    }

    // ---- wheel zoom + drag pan while the electronic zoom is active ----
    if (watched == m_video && m_video && m_zoomLevel > 0) {
        if (event->type() == QEvent::Wheel) {
            auto *we = static_cast<QWheelEvent *>(event);
            const int dy = we->angleDelta().y();
            if (dy != 0) {
                setZoomLevel(dy > 0 ? qMin(2, m_zoomLevel + 1)
                                    : qMax(0, m_zoomLevel - 1));
                return true;
            }
        } else if (event->type() == QEvent::MouseButtonPress) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (me->button() == Qt::LeftButton) {
                m_panning = true;
                m_panLast = me->pos();
                m_video->setCursor(Qt::ClosedHandCursor);
                return true;
            }
        } else if (event->type() == QEvent::MouseMove && m_panning) {
            auto *me = static_cast<QMouseEvent *>(event);
            const QSizeF size = m_video->size();
            if (size.width() > 0 && size.height() > 0) {
                // Move the crop opposite to the drag so the picture follows the
                // cursor, scaled by how much of the frame the crop covers.
                const QRectF crop = zoomCropRect();
                const double dx = -(me->pos().x() - m_panLast.x()) / size.width()
                                  * crop.width();
                const double dy = -(me->pos().y() - m_panLast.y()) / size.height()
                                  * crop.height();
                m_zoomCenter += QPointF(dx, dy);
                m_panLast = me->pos();
                applyZoom();
            }
            return true;
        } else if (event->type() == QEvent::MouseButtonRelease && m_panning) {
            m_panning = false;
            m_video->setCursor(Qt::OpenHandCursor);
            return true;
        }
    }

    return QWidget::eventFilter(watched, event);
}

} // namespace zp
