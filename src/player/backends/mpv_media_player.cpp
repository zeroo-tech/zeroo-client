#include "player/backends/mpv_media_player.h"
#include "player/backends/mpv/qthelper.hpp"
#include "ui/theme.h"
#include "config/watermark.h"
#include "config/app_config.h"

#include <mpv/client.h>
#include <mpv/render_gl.h>

#include <QOpenGLWidget>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <QOpenGLFunctions>
#include <QMetaObject>
#include <QByteArray>
#include <QDebug>
#include <QImage>
#include <QProcess>
#include <QTimer>
#include <QDateTime>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>

#include <cstring>

// Desktop-GL / GLES3 framebuffer targets used by glBindFramebuffer when
// presenting the frame texture. Defined locally where the platform headers
// are the ES2 subset.
#ifndef GL_READ_FRAMEBUFFER
#define GL_READ_FRAMEBUFFER 0x8CA8
#endif
#ifndef GL_DRAW_FRAMEBUFFER
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#endif

namespace zp {

// mpv colour value "r/g/b" (0..1 floats) for the video-pane background, taken
// from the active theme so letterbox / pillarbox bars blend into the UI.
static QByteArray mpvBackgroundColorValue()
{
    const QColor bgc = ThemeManager::instance().tokens().videoBg;
    return QStringLiteral("%1/%2/%3")
        .arg(bgc.redF(), 0, 'f', 4)
        .arg(bgc.greenF(), 0, 'f', 4)
        .arg(bgc.blueF(), 0, 'f', 4)
        .toLatin1();
}

// ---------------------------------------------------------------------------
// The QOpenGLWidget that hosts the mpv render context.
//
// mpv renders into a framebuffer object that WE own, whose color attachment is
// a texture we keep a handle to. That is what makes the frame tap possible (and
// later, zero-copy GPU interop): the texture id is ours, not QOpenGLWidget's
// private one. After mpv renders, the texture is blitted to the widget's
// default FBO for display.
// ---------------------------------------------------------------------------
class MpvMediaPlayer::Renderer : public QOpenGLWidget, public IMediaRenderer {
public:
    explicit Renderer(MpvMediaPlayer *owner, QWidget *parent = nullptr)
        : QOpenGLWidget(parent), m_owner(owner)
    {
        setObjectName(QStringLiteral("TileVideo"));
        setMinimumSize(80, 45);
    }

    QWidget *widget() override { return this; }

    void initializeGL() override
    {
        mpv_opengl_init_params gl_init_params[1] = { &Renderer::getProcAddress, nullptr };
        mpv_render_param params[]{
            {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_OPENGL)},
            {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &gl_init_params},
            {MPV_RENDER_PARAM_INVALID, nullptr}
        };
        if (mpv_render_context_create(&m_gl, static_cast<mpv_handle *>(m_owner->mpvHandle()),
                                      params) < 0) {
            return;
        }
        mpv_render_context_set_update_callback(
            m_gl, &Renderer::onMpvRenderUpdate, reinterpret_cast<void *>(this));
        m_owner->onRenderReady();
    }

    void paintGL() override
    {
        if (!m_gl) {
            return;
        }
        const int w = static_cast<int>(width() * devicePixelRatioF());
        const int h = static_cast<int>(height() * devicePixelRatioF());
        if (w <= 0 || h <= 0) {
            return;
        }
        ensureRenderTarget(w, h);

        QOpenGLFunctions *f = QOpenGLContext::currentContext()->functions();
        f->glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);

        mpv_opengl_fbo mpfbo{static_cast<int>(m_fbo), w, h, 0};
        int flip_y{1};
        mpv_render_param params[] = {
            {MPV_RENDER_PARAM_OPENGL_FBO, &mpfbo},
            {MPV_RENDER_PARAM_FLIP_Y, &flip_y},
            {MPV_RENDER_PARAM_INVALID, nullptr}
        };
        mpv_render_context_render(m_gl, params);

        // mpv may leave another framebuffer bound after rendering; make sure
        // the frame FBO is the one both drawn into and read from below.
        f->glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
        f->glViewport(0, 0, w, h);

        m_owner->noteRenderSize(w, h);

        // ---- Frame tap: the frame is complete and still in our texture. ----
        if (IVideoFrameSink *sink = m_owner->frameSink()) {
            VideoFrame frame;
            frame.textureId = m_tex;
            frame.width = w;
            frame.height = h;
            frame.pts = m_owner->currentTimePos();
            frame.serial = ++m_frameSerial;
            frame.playerId = m_owner->playerId();
            frame.videoRect = m_owner->videoRectNormalized(w, h);
            sink->onVideoFrame(frame);
        }

        // ---- Present: blit our texture onto the widget's default FBO. ----
        f->glBindFramebuffer(GL_READ_FRAMEBUFFER, m_fbo);
        f->glBindFramebuffer(GL_DRAW_FRAMEBUFFER, defaultFramebufferObject());
        QOpenGLContext::currentContext()->extraFunctions()->glBlitFramebuffer(
            0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        f->glBindFramebuffer(GL_FRAMEBUFFER, defaultFramebufferObject());
    }

    void maybeUpdate()
    {
        if (window() && window()->isMinimized()) {
            makeCurrent();
            paintGL();
            context()->swapBuffers(context()->surface());
            doneCurrent();
        } else {
            update();
        }
    }

    void releaseGl()
    {
        if (m_gl) {
            makeCurrent();
            QOpenGLFunctions *f = context()->functions();
            if (m_fbo) {
                f->glDeleteFramebuffers(1, &m_fbo);
                m_fbo = 0;
            }
            if (m_tex) {
                f->glDeleteTextures(1, &m_tex);
                m_tex = 0;
            }
            mpv_render_context_free(m_gl);
            m_gl = nullptr;
            doneCurrent();
        }
    }

    ~Renderer() override { releaseGl(); }

    // GL texture that holds the most recent frame (0 before the first paint).
    unsigned int frameTexture() const { return m_tex; }

    // New source loaded: wait for its first frame again.
    void resetFirstFrame() { m_firstFrameEmitted = false; m_lastFrameUpdateMs = 0; }

    // Epoch ms of the last MPV_RENDER_UPDATE_FRAME callback (a new picture is
    // ready to draw). 0 = no frame since the last reset. Feeds the tile's
    // "playing but no picture" watchdog.
    qint64 lastFrameUpdateMs() const { return m_lastFrameUpdateMs; }

private:
    // (Re)allocate the FBO + texture when the widget size changes.
    void ensureRenderTarget(int w, int h)
    {
        if (m_fbo && m_tex && m_texW == w && m_texH == h) {
            return;
        }
        QOpenGLFunctions *f = context()->functions();
        if (!m_fbo) {
            f->glGenFramebuffers(1, &m_fbo);
        }
        if (!m_tex) {
            f->glGenTextures(1, &m_tex);
        }
        f->glBindTexture(GL_TEXTURE_2D, m_tex);
        f->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA,
                        GL_UNSIGNED_BYTE, nullptr);
        f->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        f->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        f->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        f->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        f->glBindTexture(GL_TEXTURE_2D, 0);

        f->glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
        f->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                                  m_tex, 0);
        f->glViewport(0, 0, w, h);
        f->glClearColor(0.f, 0.f, 0.f, 1.f);
        f->glClear(GL_COLOR_BUFFER_BIT);
        f->glBindFramebuffer(GL_FRAMEBUFFER, defaultFramebufferObject());

        m_texW = w;
        m_texH = h;
    }

    static void *getProcAddress(void *, const char *name)
    {
        QOpenGLContext *ctx = QOpenGLContext::currentContext();
        if (!ctx) {
            return nullptr;
        }
        return reinterpret_cast<void *>(ctx->getProcAddress(QByteArray(name)));
    }

    static void onMpvRenderUpdate(void *ctx)
    {
        Renderer *self = static_cast<Renderer *>(ctx);
        QMetaObject::invokeMethod(self, [self]() {
            // mpv calls this when it wants a repaint; UPDATE_FRAME means an
            // actual new video frame is ready. The first one is our "picture is
            // on screen" moment, which we forward so a loading overlay can hide.
            if (self->m_gl) {
                const uint64_t flags = mpv_render_context_update(self->m_gl);
                if (flags & MPV_RENDER_UPDATE_FRAME) {
                    self->m_lastFrameUpdateMs = QDateTime::currentMSecsSinceEpoch();
                    if (!self->m_firstFrameEmitted) {
                        self->m_firstFrameEmitted = true;
                        if (self->m_owner) {
                            self->m_owner->onFirstFrameShown();
                        }
                    }
                }
            }
            self->maybeUpdate();
        }, Qt::QueuedConnection);
    }

    MpvMediaPlayer *m_owner = nullptr;
    mpv_render_context *m_gl = nullptr;
    unsigned int m_fbo = 0;       // our render target
    unsigned int m_tex = 0;       // its color attachment (frame texture)
    int m_texW = 0;
    int m_texH = 0;
    quint64 m_frameSerial = 0;
    bool m_firstFrameEmitted = false;
    qint64 m_lastFrameUpdateMs = 0;   // epoch ms of last new-frame callback
};

// ---------------------------------------------------------------------------
// Holds the mpv_handle (hidden from the public header).
// ---------------------------------------------------------------------------
struct MpvMediaPlayer::MpvHolder {
    mpv_handle *h = nullptr;
};

// mpv needs a C callback; forward to the owning object.
namespace {
void mpvWakeup(void *ctx)
{
    QMetaObject::invokeMethod(static_cast<MpvMediaPlayer *>(ctx), "onMpvEvents",
                              Qt::QueuedConnection);
}
} // namespace

void *MpvMediaPlayer::mpvHandle() const
{
    return m_holder ? m_holder->h : nullptr;
}

MpvMediaPlayer::MpvMediaPlayer(const QString &logTag, QObject *parent)
    : IMediaPlayer(parent)
{
    m_holder = new MpvHolder();
    m_holder->h = mpv_create();
    if (m_holder->h) {
        mpv_set_option_string(m_holder->h, "vo", "libmpv");
        mpv_set_option_string(m_holder->h, "terminal", "no");
        mpv_set_option_string(m_holder->h, "keep-open", "yes");
        mpv_set_option_string(m_holder->h, "hwdec", "auto-safe");
        // RTSP 传输方式（zclient.ini [stream] rtsp_transport，默认 udp）。
        // 默认坚持 UDP 是为了让丢包/乱序导致的解码问题继续暴露出来。
        const QByteArray rtspTransport =
            AppConfig::instance().rtspTransport().toLatin1();
        mpv_set_option_string(m_holder->h, "rtsp-transport", rtspTransport.constData());
        // Picture placement comes from applyAspectMode() below. The default is
        // Fit (contain): the picture is scaled to fit entirely inside the pane
        // with black bars, so in-picture OSD (timestamps, channel ids) is never
        // cropped away. Users can switch to stretch / 16:9 / 4:3 per tile.

        // --- Live latency budget ---
        // mpv's stock defaults (demuxer-readahead-secs=1 + cache-secs=auto)
        // add roughly a second on top of the server's own end-to-end delay,
        // which is most of the gap between ZMS (WebRTC ~0.06s / FLV ~0.45s)
        // and what the desktop client shows. 0.5s readahead keeps enough
        // margin to absorb jitter on a LAN/wired link while cutting the
        // steady-state delay roughly in half. Applies to playback too: the
        // recordings come off the same media server, so the same budget is a
        // reasonable compromise rather than a separate profile.
        // Bound the memory rather than the time so a high-bitrate stream
        // cannot balloon the cache while the readahead window is small.
        mpv_set_option_string(m_holder->h, "cache", "yes");
        mpv_set_option_string(m_holder->h, "demuxer-readahead-secs", "0.5");
        mpv_set_option_string(m_holder->h, "demuxer-max-bytes", "16MiB");
        mpv_set_option_string(m_holder->h, "demuxer-max-back-bytes", "8MiB");
        // Resume as soon as the readahead window is filled instead of waiting
        // for the (now tiny) cache to reach an internal target.
        mpv_set_option_string(m_holder->h, "cache-pause-initial", "no");
        // RTP reorder / jitter tolerance: hand explicit AVOptions to ffmpeg's
        // RTSP/RTP demuxer. Over UDP, reorder_queue_size reorders out-of-order
        // RTP packets by sequence number; max_delay (microseconds) bounds how
        // long it will wait for a late packet, absorbing arrival jitter.
        // For non-RTP sources (local mp4, flv) these keys are unknown and are
        // ignored with a warning, so they are harmless everywhere else.
        // Tune: lower max_delay for less latency, raise it for a jitterier link.
        mpv_set_option_string(m_holder->h, "demuxer-lavf-o",
                              "reorder_queue_size=1000,max_delay=500000");
        // Diagnostic profile (ZP_LOW_LATENCY=1): mirror what the web player
        // does with its 200ms jessibuca buffer so the two pipelines can be
        // compared on the same desktop machine.
        if (qEnvironmentVariableIsSet("ZP_LOW_LATENCY")) {
            mpv_set_option_string(m_holder->h, "rtsp-transport", "tcp");
            mpv_set_option_string(m_holder->h, "demuxer-readahead-secs", "0.1");
            mpv_set_option_string(m_holder->h, "cache-secs", "0.3");
            mpv_set_option_string(m_holder->h, "audio-buffer", "0.1");
        }
        // Diagnostic: the web player never decodes audio (hasAudio:false), so
        // this reproduces that for a like-for-like comparison.
        if (qEnvironmentVariableIsSet("ZP_NO_AUDIO")) {
            mpv_set_option_string(m_holder->h, "audio", "no");
        }

        // Letterbox / pillarbox fill. A 16:9 (or 4:3) picture inside a wider
        // pane leaves bars on the sides; mpv paints them pure black by default,
        // which reads as harsh slabs inside a light UI. Match the theme's
        // video-pane background instead so the bars blend into the canvas and
        // the picture floats, the way a dark Hikvision-style client blends its
        // dark bars into its dark chrome.
        mpv_set_option_string(m_holder->h, "background-color",
                              mpvBackgroundColorValue().constData());

        // 诊断标识：用于在 zclient.log 里区分是哪个通道的 mpv 消息。
        m_logTag = logTag;
        for (QChar &c : m_logTag) {
            if (!c.isLetterOrNumber() && c != QLatin1Char('_') && c != QLatin1Char('-')
                && c != QLatin1Char('.')) {
                c = QLatin1Char('_');
            }
        }
        if (m_logTag.isEmpty()) {
            m_logTag = QStringLiteral("p%1").arg(playerId());
        }

        // 注意：不要用 mpv 的 log-file 选项。这个 libmpv 构建（-Dcplayer=false）里
        // `msg-level` 选项不存在（MPV_ERROR_OPTION_NOT_FOUND），日志文件永远全量
        // 输出；而且 mpv 打开日志会截断文件，多实例共用 mpv.log 会互相覆盖，
        // 旧句柄在高位偏移写入还会把整份日志写成几十 MB 的 NUL 空洞。
        // 改为走 libmpv 的 client 日志事件（mpv_request_log_messages：warn 起），
        // 由 handleEvent() 带通道标识转写进 zclient.log，并对刷屏消息做压缩。
        mpv_initialize(m_holder->h);
        mpv_request_log_messages(m_holder->h, "warn");
        mpv_observe_property(m_holder->h, 0, "time-pos", MPV_FORMAT_DOUBLE);
        mpv_observe_property(m_holder->h, 0, "duration", MPV_FORMAT_DOUBLE);
        mpv_observe_property(m_holder->h, 0, "speed", MPV_FORMAT_DOUBLE);
        // With keep-open=yes the file pauses at the end instead of ending, so
        // watch eof-reached to report the real (paused) state to the UI.
        mpv_observe_property(m_holder->h, 0, "eof-reached", MPV_FORMAT_FLAG);
        // Picture placement inside the render target (letterbox bars).
        mpv_observe_property(m_holder->h, 0, "video-params/aspect", MPV_FORMAT_DOUBLE);
        mpv_observe_property(m_holder->h, 0, "osd-dimensions", MPV_FORMAT_NODE);
        mpv_set_wakeup_callback(m_holder->h, mpvWakeup, this);
        // Keep the letterbox fill in step with live theme switches.
        connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this]() {
            if (m_holder && m_holder->h) {
                mpv_set_property_string(m_holder->h, "background-color",
                                        mpvBackgroundColorValue().constData());
            }
        });
        // Dev diagnostics: forward mpv's own log when tracing is on, so audio
        // filter / shader problems are visible in the ZP_LOG file.
        if (qEnvironmentVariableIsSet("ZP_AI_TRACE")) {
            mpv_request_log_messages(m_holder->h, "info");
        }
        // Latency diagnostics (ZP_LATENCY_TRACE=1): once a second print how
        // much the client itself is buffering. The difference to the browser
        // player shows up here as demuxer cache depth / audio buffer.
        if (qEnvironmentVariableIsSet("ZP_LATENCY_TRACE")) {
            m_latencyTimer = new QTimer(this);
            m_latencyTimer->setInterval(1000);
            connect(m_latencyTimer, &QTimer::timeout, this, [this]() {
                if (!m_holder || !m_holder->h) {
                    return;
                }
                double cacheSecs = 0.0, audioDelay = 0.0;
                int64_t buffering = 0, dropped = 0, mistimed = 0, voDelayed = 0;
                double pos = -1.0;
                mpv_get_property(m_holder->h, "time-pos", MPV_FORMAT_DOUBLE, &pos);
                mpv_get_property(m_holder->h, "demuxer-cache-duration",
                                 MPV_FORMAT_DOUBLE, &cacheSecs);
                mpv_get_property(m_holder->h, "cache-buffering-state",
                                 MPV_FORMAT_INT64, &buffering);
                mpv_get_property(m_holder->h, "audio-delay", MPV_FORMAT_DOUBLE, &audioDelay);
                mpv_get_property(m_holder->h, "decoder-frame-drop-count",
                                 MPV_FORMAT_INT64, &dropped);
                mpv_get_property(m_holder->h, "mistimed-frame-count",
                                 MPV_FORMAT_INT64, &mistimed);
                mpv_get_property(m_holder->h, "vo-delayed-frame-count",
                                 MPV_FORMAT_INT64, &voDelayed);
                qInfo("[latency] ts=%lld cache=%.2fs buffering=%d%% audio-delay=%.3fs "
                      "drops=%d mistimed=%d vo-delayed=%d pos=%.3f",
                      static_cast<long long>(QDateTime::currentMSecsSinceEpoch()),
                      cacheSecs, int(buffering), audioDelay,
                      int(dropped), int(mistimed), int(voDelayed), pos);
                // ZP_LAT_SNAP=<dir>: dump the frame mpv is showing right now.
                // Together with a burned-in timecode this gives an exact
                // end-to-end latency without screen-capture or z-order
                // problems.
                if (!qEnvironmentVariableIsEmpty("ZP_LAT_SNAP") && pos >= 0.0) {
                    const QString dir = qEnvironmentVariable("ZP_LAT_SNAP");
                    const QString file = QStringLiteral("%1/snap_%2.png")
                        .arg(dir)
                        .arg(QDateTime::currentMSecsSinceEpoch());
                    const QByteArray path = QFile::encodeName(file);
                    const char *cmd[] = {"screenshot-to-file", path.constData(),
                                         "video", nullptr};
                    mpv_command(m_holder->h, cmd);
                }
            });
            m_latencyTimer->start();
        }
        applyVideoSettings();  // push defaults before the first loadfile
        applyAspectMode();     // picture placement (Fit default) before the first loadfile
    }

    m_renderer = new Renderer(this);
    // The renderer is a widget; it is reparented into the tile at attach time,
    // so the tile's widget tree may destroy it before the player does. Track
    // that via destroyed() to avoid a dangling pointer.
    connect(m_renderer, &QObject::destroyed, this, [this]() { m_renderer = nullptr; });
    m_renderer->hide();
}

MpvMediaPlayer::~MpvMediaPlayer()
{
    // 录制中的 ffmpeg 子进程要先收尾（写完 mp4 索引），再拆 mpv。
    if (m_ffmpeg) {
        stopFfmpegRecording();
    }
    // Order matters: mpv_render_context_free() talks to the mpv core, so the
    // render context has to go before the handle is terminated. The widget
    // owns that context, hence the renderer is destroyed first. (Freeing the
    // context after mpv_terminate_destroy() corrupts the heap and the process
    // dies with a fast-fail, which is exactly what happened when a tile was
    // replaced while playing.)
    delete m_renderer;
    m_renderer = nullptr;
    if (m_holder) {
        if (m_holder->h) {
            mpv_set_wakeup_callback(m_holder->h, nullptr, nullptr);
            mpv_terminate_destroy(m_holder->h);
        }
        delete m_holder;
    }
}

IMediaRenderer *MpvMediaPlayer::renderer()
{
    return m_renderer;
}

void MpvMediaPlayer::open(const QUrl &url)
{
    if (!m_holder || !m_holder->h) {
        setState(MediaState::Failed);
        emit failed(tr("mpv 未初始化"));
        return;
    }
    if (!url.isValid()) {
        setState(MediaState::Failed);
        emit failed(tr("地址无效"));
        return;
    }
    setState(MediaState::Opening);
    m_pendingUrl = url.toString();
    m_currentUrl = m_pendingUrl;    // 录制（ffmpeg 子进程）需要重新拉同一路流
    if (m_renderer) {
        m_renderer->resetFirstFrame();   // new source: expect a fresh first frame
    }
    if (m_renderReady) {
        loadPending();
    }
    // Otherwise the Renderer's initializeGL will call onRenderReady() ->
    // loadPending() once the mpv render context exists.
}

void MpvMediaPlayer::onRenderReady()
{
    m_renderReady = true;
    if (!m_pendingUrl.isEmpty()) {
        loadPending();
    }
}

void MpvMediaPlayer::onFirstFrameShown()
{
    emit firstFrameShown();
}

qint64 MpvMediaPlayer::lastVideoFrameMs() const
{
    return m_renderer ? m_renderer->lastFrameUpdateMs() : 0;
}

// 用 mpv osd-overlay 叠加屏显水印（用户名/本机 IP，取自 zclient.ini）。
// 用 ass-events 方式，设置成持久叠加；关闭水印时用 "none" 清除。
void MpvMediaPlayer::updateWatermark()
{
    if (!m_holder || !m_holder->h) {
        return;
    }
    const QString ass = watermark::assDialogue();
    if (ass.isEmpty()) {
        const char *cmd[] = {"osd-overlay", "1", "none", "", nullptr};
        mpv_command(m_holder->h, cmd);
        return;
    }
    const QByteArray data = ass.toUtf8();
    const char *cmd[] = {"osd-overlay", "1", "ass-events", data.constData(), nullptr};
    mpv_command(m_holder->h, cmd);
}

QString MpvMediaPlayer::recordFileExtension() const
{
    const AppConfig &cfg = AppConfig::instance();
    // ffmpeg 重编码/烧水印统一输出 H264+AAC 的 mp4。
    if (cfg.recordBurnWatermark() || !cfg.recordUseRemux()) {
        return QStringLiteral(".mp4");
    }
    // 按当前流的实际编码选容器：
    //  - MP4 能装：视频 h264/hevc + 音频 aac 或 无音频
    //  - 其它（如 G.711A/U 的 pcm_alaw/pcm_mulaw，MP4 装不下）→ MPEG-TS
    auto prop = [this](const char *name) -> QString {
        if (!m_holder || !m_holder->h) {
            return QString();
        }
        char *c = mpv_get_property_string(m_holder->h, name);
        if (!c) {
            return QString();
        }
        const QString s = QString::fromUtf8(c).toLower();
        mpv_free(c);
        return s;
    };
    const QString v = prop("video-codec-name");
    const QString a = prop("audio-codec-name");
    const bool g711 = a.startsWith(QLatin1String("pcm_"))
            && (a.contains(QLatin1String("alaw")) || a.contains(QLatin1String("mulaw")));
    const bool mp4Video = v.isEmpty() || v == QLatin1String("h264")
            || v == QLatin1String("hevc") || v == QLatin1String("h265");
    const bool mp4Audio = a.isEmpty() || a == QLatin1String("aac");
    if (!g711 && mp4Video && mp4Audio) {
        return QStringLiteral(".mp4");
    }
    return QStringLiteral(".ts");
}

bool MpvMediaPlayer::startRecording(const QString &filePath)
{
    if (!m_holder || !m_holder->h || filePath.isEmpty()) {
        return false;
    }
    if (m_recording) {
        return true;
    }
    // 录制模式：
    //  - 默认（use_remux=true, 不烧水印）：走 mpv stream-record 无损 remux，
    //    几乎零 CPU，视频音频原样落盘；
    //  - 烧水印（burn_watermark=true）或重编码（use_remux=false）：交给独立
    //    ffmpeg 子进程拉同一路流、叠水印、编码，这样显示链路完全不受影响。
    const AppConfig &cfg = AppConfig::instance();
    if (cfg.recordBurnWatermark() || !cfg.recordUseRemux()) {
        return startFfmpegRecording(filePath, cfg.recordBurnWatermark());
    }
    // stream-record 是 mpv 的运行时选项：设为路径即开始“重封装”录制 mp4，
    // 设为空串即停止。容器由扩展名决定（.mp4 → mp4 muxer）。
    const QByteArray path = filePath.toUtf8();
    const int rc = mpv_set_property_string(m_holder->h, "stream-record", path.constData());
    if (rc < 0) {
        qWarning() << "[rec] set stream-record failed rc=" << rc << mpv_error_string(rc);
        return false;
    }
    qWarning() << "[rec] stream-record started ->" << filePath;
    m_recording = true;
    m_recordPath = filePath;
    return true;
}

bool MpvMediaPlayer::startFfmpegRecording(const QString &filePath, bool burnWatermark)
{
    const QString url = m_currentUrl;
    if (url.isEmpty()) {
        qWarning().noquote() << "[rec]" << m_logTag << "ffmpeg: no current url";
        return false;
    }
    QString ffmpeg = AppConfig::instance().recordFfmpegPath();
    if (ffmpeg.isEmpty()) {
        const QString local = QDir(QCoreApplication::applicationDirPath())
                                  .filePath(QStringLiteral("ffmpeg.exe"));
        ffmpeg = QFileInfo::exists(local) ? local : QStringLiteral("ffmpeg");
    }

    QStringList args;
    args << QStringLiteral("-hide_banner") << QStringLiteral("-loglevel") << QStringLiteral("warning");
    if (url.startsWith(QLatin1String("rtsp"), Qt::CaseInsensitive)) {
        args << QStringLiteral("-rtsp_transport") << AppConfig::instance().rtspTransport();
    }
    args << QStringLiteral("-i") << url;

    if (burnWatermark) {
        // 水印图按流的实际分辨率生成，和屏显水印共用同一份绘制逻辑。
        int64_t w = 0, h = 0;
        mpv_get_property(m_holder->h, "width", MPV_FORMAT_INT64, &w);
        mpv_get_property(m_holder->h, "height", MPV_FORMAT_INT64, &h);
        const QImage wm = watermark::overlayImage(QSize(int(w), int(h)));
        if (!wm.isNull()) {
            m_wmPngPath = QDir(QDir::tempPath())
                              .filePath(QStringLiteral("zclient_wm_%1.png").arg(m_logTag));
            if (!wm.save(m_wmPngPath, "PNG")) {
                m_wmPngPath.clear();
            }
        }
        if (m_wmPngPath.isEmpty()) {
            qWarning().noquote() << "[rec]" << m_logTag
                                 << "watermark image unavailable, recording without watermark";
        } else {
            args << QStringLiteral("-i") << m_wmPngPath;
            args << QStringLiteral("-filter_complex")
                 << QStringLiteral("[1:v]format=rgba[wm];[0:v][wm]overlay=0:0,format=yuv420p[v]");
            args << QStringLiteral("-map") << QStringLiteral("[v]")
                 << QStringLiteral("-map") << QStringLiteral("0:a?");
        }
    }

    args << QStringLiteral("-c:v") << QStringLiteral("libx264")
         << QStringLiteral("-preset") << QStringLiteral("veryfast")
         << QStringLiteral("-crf") << QStringLiteral("23")
         << QStringLiteral("-c:a") << QStringLiteral("aac")
         << QStringLiteral("-b:a") << QStringLiteral("64k")
         << QStringLiteral("-movflags") << QStringLiteral("+faststart")
         << QStringLiteral("-y") << filePath;

    auto *proc = new QProcess(this);
    proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(proc, &QProcess::readyReadStandardOutput, this, [this, proc]() {
        const QString text = QString::fromLocal8Bit(proc->readAllStandardOutput());
        const QStringList lines = text.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        for (const QString &line : lines) {
            qInfo().noquote() << "[rec:ffmpeg]" << m_logTag << line.trimmed();
        }
    });
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, proc](int code, QProcess::ExitStatus status) {
                qInfo().noquote() << "[rec:ffmpeg]" << m_logTag << "exited, code" << code
                                  << "status" << int(status);
                if (m_ffmpeg == proc) {
                    m_ffmpeg = nullptr;
                    m_recording = false;
                    proc->deleteLater();
                }
            });
    proc->start(ffmpeg, args);
    if (!proc->waitForStarted(5000)) {
        qWarning().noquote() << "[rec]" << m_logTag << "ffmpeg could not start:" << ffmpeg;
        delete proc;
        if (!m_wmPngPath.isEmpty()) {
            QFile::remove(m_wmPngPath);
            m_wmPngPath.clear();
        }
        return false;
    }
    m_ffmpeg = proc;
    m_recording = true;
    m_recordPath = filePath;
    qInfo().noquote() << "[rec]" << m_logTag << "ffmpeg recording ->" << filePath
                      << "watermark=" << burnWatermark;
    return true;
}

void MpvMediaPlayer::stopFfmpegRecording()
{
    if (!m_ffmpeg) {
        return;
    }
    QProcess *proc = m_ffmpeg;
    m_ffmpeg = nullptr;    // finished 回调据此判断是否还需要清理
    m_recording = false;
    // ffmpeg 在 stdin 读到 'q' 时优雅退出，mp4 的索引（moov）才会写完；
    // 直接 kill 会留下无法播放的残缺文件。
    proc->write("q\n");
    proc->closeWriteChannel();
    if (!proc->waitForFinished(8000)) {
        qWarning().noquote() << "[rec]" << m_logTag << "ffmpeg did not exit, killing";
        proc->kill();
        proc->waitForFinished(2000);
    }
    qWarning().noquote() << "[rec]" << m_logTag << "ffmpeg stopped. size="
                         << (m_recordPath.isEmpty() ? qint64(-1) : QFileInfo(m_recordPath).size())
                         << "path=" << m_recordPath;
    proc->deleteLater();
    if (!m_wmPngPath.isEmpty()) {
        QFile::remove(m_wmPngPath);
        m_wmPngPath.clear();
    }
}

void MpvMediaPlayer::stopRecording()
{
    if (m_ffmpeg) {
        stopFfmpegRecording();
        return;
    }
    if (m_holder && m_holder->h) {
        mpv_set_property_string(m_holder->h, "stream-record", "");
    }
    qWarning() << "[rec] stopped. size="
               << (m_recordPath.isEmpty() ? qint64(-1) : QFileInfo(m_recordPath).size())
               << "path=" << m_recordPath;
    m_recording = false;
}

void MpvMediaPlayer::loadPending()
{
    if (!m_holder || !m_holder->h || m_pendingUrl.isEmpty()) {
        return;
    }
    const QString s = m_pendingUrl;
    m_pendingUrl.clear();
    QByteArray path = s.toUtf8();
    const char *cmd[] = {"loadfile", path.constData(), nullptr};
    mpv_command(m_holder->h, cmd);
}

void MpvMediaPlayer::play()
{
    if (!m_holder || !m_holder->h) {
        return;
    }
    const char *cmd[] = {"set", "pause", "no", nullptr};
    if (mpv_command(m_holder->h, cmd) >= 0 && m_state == MediaState::Paused) {
        // Resuming is the common case here (a fresh file goes through
        // file-loaded -> PLAYBACK_RESTART instead). Report the transition so
        // the UI flips the play/pause icon immediately.
        setState(MediaState::Playing);
    }
}

void MpvMediaPlayer::pause()
{
    if (!m_holder || !m_holder->h) {
        return;
    }
    const char *cmd[] = {"set", "pause", "yes", nullptr};
    if (mpv_command(m_holder->h, cmd) >= 0 && m_state == MediaState::Playing) {
        // Without this the engine keeps reporting "playing" and the tile's
        // play/pause button can never switch back (it would call pause again).
        setState(MediaState::Paused);
        emit paused();
    }
}

void MpvMediaPlayer::stop()
{
    if (!m_holder || !m_holder->h) {
        return;
    }
    const char *cmd[] = {"stop", nullptr};
    mpv_command(m_holder->h, cmd);
}

void MpvMediaPlayer::setMuted(bool muted)
{
    qInfo().noquote() << "[audio] mute" << (muted ? "on" : "off");
    if (m_holder && m_holder->h) {
        mpv_set_property_string(m_holder->h, "mute", muted ? "yes" : "no");
    }
}

bool MpvMediaPlayer::muted() const
{
    if (!m_holder || !m_holder->h) {
        return false;
    }
    int flag = 0;
    if (mpv_get_property(m_holder->h, "mute", MPV_FORMAT_FLAG, &flag) < 0) {
        return false;
    }
    return flag != 0;
}

void MpvMediaPlayer::setVolume(int volume)
{
    if (m_holder && m_holder->h) {
        double v = qBound(0, volume, 100);
        mpv_set_property(m_holder->h, "volume", MPV_FORMAT_DOUBLE, &v);
    }
}

// Native snapshot: let mpv write the current decoded frame ("video" = no OSD
// or subtitles). Asynchronous — the file appears shortly after this returns.
bool MpvMediaPlayer::grabSnapshot(const QString &filePath){
    if (!m_holder || !m_holder->h || filePath.isEmpty()) {
        qWarning() << "[snap] skip: no handle/empty path";
        return false;
    }
    QString local = filePath;
    local.replace(QLatin1Char('\\'), QLatin1Char('/'));
    QByteArray path = local.toUtf8();
    const char *cmd[] = {"screenshot-to-file", path.constData(), "video", nullptr};
    const int rc = mpv_command(m_holder->h, cmd);
    qWarning() << "[snap] screenshot-to-file rc=" << rc
               << (rc < 0 ? mpv_error_string(rc) : "ok") << "path=" << local;
    return rc >= 0;
}

double MpvMediaPlayer::currentTimePos() const
{
    if (!m_holder || !m_holder->h) {
        return -1.0;
    }
    double pos = -1.0;
    if (mpv_get_property(m_holder->h, "time-pos", MPV_FORMAT_DOUBLE, &pos) < 0) {
        return -1.0;
    }
    return pos;
}

// ---------------------------------------------------------------------------
// Picture placement (letterbox detection)
// ---------------------------------------------------------------------------
QRectF MpvMediaPlayer::videoRectNormalized(int fboW, int fboH) const
{
    const QRectF full(0.0, 0.0, 1.0, 1.0);
    if (fboW <= 0 || fboH <= 0) {
        return full;
    }

    // Preferred: mpv's own idea of the OSD/video area in render-target pixels.
    // Guard against stale values from a previous size: anything larger than the
    // target means the rect predates the current FBO.
    if (!m_videoRectPx.isEmpty()) {
        const QRectF r(m_videoRectPx.x() / fboW, m_videoRectPx.y() / fboH,
                       m_videoRectPx.width() / fboW, m_videoRectPx.height() / fboH);
        if (r.right() <= 1.02 && r.bottom() <= 1.02 && r.width() > 0.02
            && r.height() > 0.02) {
            return r.intersected(full);
        }
    }

    // Fallback: letterbox from the display aspect ratio (panscan is off, so the
    // picture is centered and fully visible).
    if (m_aspect > 0.0) {
        const double boxAspect = double(fboW) / fboH;
        if (m_aspect >= boxAspect) {
            const double h = boxAspect / m_aspect;   // bars top/bottom
            return QRectF(0.0, (1.0 - h) * 0.5, 1.0, h);
        }
        const double w = m_aspect / boxAspect;       // bars left/right
        return QRectF((1.0 - w) * 0.5, 0.0, w, 1.0);
    }

    return full;
}

void MpvMediaPlayer::noteRenderSize(int fboW, int fboH)
{
    m_fboW = fboW;
    m_fboH = fboH;
    // A crop requested before the first frame could not be mapped to video
    // pixels yet; retry on every paint until it lands (cheap, and it stops
    // once applied).
    if (!m_crop.isEmpty() && !m_cropApplied) {
        applyCrop();
    }
}

// ---------------------------------------------------------------------------
// Zoom to ROI + GPU shaders
// ---------------------------------------------------------------------------
bool MpvMediaPlayer::setVideoCrop(const QRectF &rect)
{
    if (!m_holder || !m_holder->h) {
        return false;
    }
    m_crop = rect.normalized();
    m_cropApplied = false;
    if (m_crop.isEmpty()) {
        mpv_set_property_string(m_holder->h, "video-crop", "");
        return true;
    }
    return applyCrop();
}

// Maps the tile-normalized crop rect into video pixels and pushes it to mpv.
// Safe to call repeatedly; returns true once the property was set.
bool MpvMediaPlayer::applyCrop()
{
    if (!m_holder || !m_holder->h || m_crop.isEmpty()) {
        return false;
    }
    if (m_fboW <= 0 || m_fboH <= 0) {
        return false;   // no frame seen yet; noteRenderSize() retries
    }

    // Without any video parameters the placement is still unknown (the full
    // rect is only the placeholder), and cropping against it would pick the
    // wrong region. Wait for video-params; noteRenderSize() retries.
    if (m_videoRectPx.isEmpty() && m_aspect <= 0.0) {
        return false;
    }

    // Placement must be computed WITHOUT the crop applied: once cropping is
    // live, osd-dimensions describes the cropped picture, so re-deriving the
    // rect from it would feed the mapping its own output. The aspect ratio is
    // crop-independent, so the uncropped letterbox rect comes from aspect
    // alone; osd-dimensions is only a fallback for exotic cases (rotation).
    QRectF vr;
    if (m_aspect > 0.0) {
        const double boxAspect = double(m_fboW) / m_fboH;
        if (m_aspect >= boxAspect) {
            const double h = boxAspect / m_aspect;
            vr = QRectF(0.0, (1.0 - h) * 0.5, 1.0, h);
        } else {
            const double w = m_aspect / boxAspect;
            vr = QRectF((1.0 - w) * 0.5, 0.0, w, 1.0);
        }
    } else {
        vr = videoRectNormalized(m_fboW, m_fboH);
    }
    if (vr.width() <= 0.0 || vr.height() <= 0.0) {
        return false;
    }

    // The crop property is in source-video pixels, independent of window size.
    int64_t vw = 0, vh = 0;
    if (mpv_get_property(m_holder->h, "width", MPV_FORMAT_INT64, &vw) < 0
        || mpv_get_property(m_holder->h, "height", MPV_FORMAT_INT64, &vh) < 0
        || vw <= 0 || vh <= 0) {
        return false;
    }

    QRectF rel((m_crop.x() - vr.x()) / vr.width(),
               (m_crop.y() - vr.y()) / vr.height(),
               m_crop.width() / vr.width(),
               m_crop.height() / vr.height());
    rel = rel.intersected(QRectF(0.0, 0.0, 1.0, 1.0));
    if (rel.width() <= 0.01 || rel.height() <= 0.01) {
        return false;
    }
    const int x = qBound(0, int(rel.x() * vw), int(vw) - 16);
    const int y = qBound(0, int(rel.y() * vh), int(vh) - 16);
    const int w = qBound(16, int(rel.width() * vw), int(vw) - x);
    const int h = qBound(16, int(rel.height() * vh), int(vh) - y);
    const QByteArray spec = QStringLiteral("%1x%2+%3+%4").arg(w).arg(h).arg(x).arg(y)
                                .toUtf8();
    if (qEnvironmentVariableIsSet("ZP_AI_TRACE")) {
        qInfo().noquote() << "[crop] roi=" << m_crop << "videoRect=" << vr
                          << "video=" << vw << "x" << vh << "spec=" << spec;
    }
    if (mpv_set_property_string(m_holder->h, "video-crop", spec.constData()) < 0) {
        return false;
    }
    m_cropApplied = true;
    return true;
}

void MpvMediaPlayer::setShader(const QString &filePath)
{
    if (!m_holder || !m_holder->h) {
        return;
    }
    mpv_set_property_string(m_holder->h, "glsl-shaders", filePath.toUtf8().constData());
}

// ---------------------------------------------------------------------------
// Playback control (seek / speed / timeline)
// ---------------------------------------------------------------------------
bool MpvMediaPlayer::seek(double seconds)
{
    if (!m_holder || !m_holder->h || seconds < 0.0) {
        return false;
    }
    mpv_handle *h = m_holder->h;
    // With keep-open the file pauses at EOF. Dragging the playhead (typically
    // back to the start) should resume playback rather than leave it parked.
    int eof = 0;
    const bool wasAtEof =
        mpv_get_property(h, "eof-reached", MPV_FORMAT_FLAG, &eof) >= 0 && eof != 0;

    // Writing time-pos performs an exact (keyframe-accurate) seek, which is
    // what evidence / fast-forward needs (relative seeks would drift).
    double pos = seconds;
    const bool ok = mpv_set_property(h, "time-pos", MPV_FORMAT_DOUBLE, &pos) >= 0;
    if (ok && wasAtEof) {
        const char *cmd[] = {"set", "pause", "no", nullptr};
        mpv_command(h, cmd);
        setState(MediaState::Playing);
    }
    return ok;
}

void MpvMediaPlayer::setSpeed(double speed)
{
    if (!m_holder || !m_holder->h) {
        return;
    }
    double v = qBound(0.01, speed, 100.0);
    mpv_set_property(m_holder->h, "speed", MPV_FORMAT_DOUBLE, &v);
}

double MpvMediaPlayer::speed() const
{
    if (!m_holder || !m_holder->h) {
        return 1.0;
    }
    double v = 1.0;
    if (mpv_get_property(m_holder->h, "speed", MPV_FORMAT_DOUBLE, &v) < 0) {
        return 1.0;
    }
    return v;
}

double MpvMediaPlayer::position() const
{
    return currentTimePos();
}

double MpvMediaPlayer::duration() const
{
    if (!m_holder || !m_holder->h) {
        return -1.0;
    }
    double d = -1.0;
    if (mpv_get_property(m_holder->h, "duration", MPV_FORMAT_DOUBLE, &d) < 0) {
        return -1.0;
    }
    return d;
}

// Map the engine-neutral picture placement mode onto mpv properties. All three
// are live properties, so the change takes effect on the current stream right
// away and persists into the next loadfile(). Setting them before
// mpv_initialize() (see the constructor) works as option defaults.
void MpvMediaPlayer::applyAspectMode()
{
    if (!m_holder || !m_holder->h) {
        return;
    }
    mpv_handle *h = m_holder->h;
    // Fit: keep aspect, letterbox (panscan 0). Stretch: ignore the aspect and
    // distort the picture to cover the whole pane. Ratio169/43: keep aspect but
    // override the source's display aspect before letterboxing.
    const char *keepaspect = "yes";
    const char *override_ = "no";
    switch (m_aspectMode) {
    case AspectMode::Stretch:   keepaspect = "no"; break;
    case AspectMode::Ratio169:  override_ = "16/9"; break;
    case AspectMode::Ratio43:   override_ = "4/3"; break;
    case AspectMode::Fit:
    default: break;
    }
    mpv_set_property_string(h, "panscan", "0.0");
    mpv_set_property_string(h, "keepaspect", keepaspect);
    mpv_set_property_string(h, "video-aspect-override", override_);
    // Placement changed, so any cached letterbox rect is stale; mpv pushes a
    // fresh osd-dimensions event on its own.
    m_videoRectPx = QRectF();
}

// Map the engine-neutral settings onto libmpv properties. Most of these are
// live properties, so they take effect on the current stream immediately and
// persist into the next loadfile().
void MpvMediaPlayer::applyVideoSettings()
{
    if (!m_holder || !m_holder->h) {
        return;
    }
    mpv_handle *h = m_holder->h;

    // --- Hardware decoding ---
    const char *hw = "auto-safe";
    switch (m_settings.hwdec) {
    case HwDecode::Disabled:      hw = "no"; break;
    case HwDecode::D3D11VA:       hw = "d3d11va"; break;
    case HwDecode::Cuda:          hw = "cuda"; break;
    case HwDecode::Dxva2:         hw = "dxva2"; break;
    case HwDecode::VideoToolbox:  hw = "videotoolbox"; break;
    case HwDecode::Vaapi:         hw = "vaapi"; break;
    case HwDecode::Auto:
    default:                      hw = "auto-safe"; break;
    }
    mpv_set_property_string(h, "hwdec", hw);

    // --- Picture adjustments (mpv equalizer properties, -100..100) ---
    const FilterSettings &f = m_settings.filters;
    double b = qBound(-100, f.brightness, 100);
    double c = qBound(-100, f.contrast, 100);
    double s = qBound(-100, f.saturation, 100);
    double hu = qBound(-100, f.hue, 100);
    mpv_set_property(h, "brightness", MPV_FORMAT_DOUBLE, &b);
    mpv_set_property(h, "contrast", MPV_FORMAT_DOUBLE, &c);
    mpv_set_property(h, "saturation", MPV_FORMAT_DOUBLE, &s);
    mpv_set_property(h, "hue", MPV_FORMAT_DOUBLE, &hu);

    // --- Raw filter chain ("" clears it) ---
    mpv_set_property_string(h, "vf", f.rawChain.join(QLatin1Char(',')).toUtf8().constData());

    // --- Deinterlace ---
    mpv_set_property_string(h, "deinterlace", m_settings.deinterlace ? "yes" : "no");

    // --- Subtitles ---
    const SubtitleSettings &sub = m_settings.subtitle;
    mpv_set_property_string(h, "sub-visibility", sub.enabled ? "yes" : "no");
    mpv_set_property_string(h, "sub-auto",
                            sub.autoLoadInFolder ? "fuzzy" : "no");
    if (!sub.fontFamily.isEmpty()) {
        mpv_set_property_string(h, "sub-font", sub.fontFamily.toUtf8().constData());
    }
    // Track selection: -1 = auto, otherwise a specific sid.
    if (!sub.enabled) {
        mpv_set_property_string(h, "sid", "no");
    } else if (sub.track >= 0) {
        int64_t sid = sub.track;
        mpv_set_property(h, "sid", MPV_FORMAT_INT64, &sid);
    } else {
        mpv_set_property_string(h, "sid", "auto");
    }

    // External subtitle file: added once the file is loaded (tracked there too).
    applyExternalSubtitle();
}

void MpvMediaPlayer::applyExternalSubtitle()
{
    if (!m_holder || !m_holder->h) {
        return;
    }
    const QString file = m_settings.subtitle.externalFile;
    if (file.isEmpty() || m_state == MediaState::Idle || m_state == MediaState::Stopped) {
        return;
    }
    const char *cmd[] = {"sub-add", file.toUtf8().constData(), "select", nullptr};
    mpv_command(m_holder->h, cmd);
}

void MpvMediaPlayer::onMpvEvents()
{
    if (!m_holder || !m_holder->h) {
        return;
    }
    while (true) {
        mpv_event *event = mpv_wait_event(m_holder->h, 0);
        if (!event || event->event_id == MPV_EVENT_NONE) {
            break;
        }
        handleEvent(event);
    }
}

void MpvMediaPlayer::handleEvent(void *ev)
{
    mpv_event *event = static_cast<mpv_event *>(ev);
    switch (event->event_id) {
    case MPV_EVENT_START_FILE:
        setState(MediaState::Opening);
        // Properties from the previous file are stale; they will be observed
        // again once the new video parameters are known.
        m_videoRectPx = QRectF();
        m_aspect = 0.0;
        break;
    case MPV_EVENT_FILE_LOADED:
        setState(MediaState::Playing);
        // A freshly loaded file needs the settings re-applied: hwdec/vf are
        // read at load time, and an external subtitle must be re-added.
        applyVideoSettings();
        emit started();
        emit durationChanged(duration());
        emit speedChanged(speed());
        // Video size and placement are new; re-derive the crop against them.
        if (!m_crop.isEmpty()) {
            m_cropApplied = false;
            applyCrop();
        }
        break;
    case MPV_EVENT_PROPERTY_CHANGE: {
        auto *pc = static_cast<mpv_event_property *>(event->data);
        if (!pc || !pc->name || !pc->data) {
            break;
        }
        const QByteArray name(pc->name);
        if (pc->format == MPV_FORMAT_DOUBLE) {
            const double value = *static_cast<double *>(pc->data);
            if (name == QByteArrayLiteral("time-pos")) {
                emit positionChanged(value);
            } else if (name == QByteArrayLiteral("duration")) {
                emit durationChanged(value);
            } else if (name == QByteArrayLiteral("speed")) {
                emit speedChanged(value);
            } else if (name == QByteArrayLiteral("video-params/aspect")) {
                m_aspect = value;
            }
        } else if (pc->format == MPV_FORMAT_FLAG
                   && name == QByteArrayLiteral("eof-reached")) {
            // keep-open pauses at the end; reflect that so the play/pause icon
            // flips to "play" and the user can restart by seeking back.
            if (*static_cast<int *>(pc->data) != 0 && m_state == MediaState::Playing) {
                setState(MediaState::Paused);
                emit paused();
            }
        } else if (pc->format == MPV_FORMAT_NODE
                   && name == QByteArrayLiteral("osd-dimensions")) {
            // Map of x0/y0/x1/y1 in render-target pixels: the picture area,
            // i.e. what is left after letterbox/pillarbox bars.
            const mpv_node *node = static_cast<const mpv_node *>(pc->data);
            if (!node || node->format != MPV_FORMAT_NODE_MAP) {
                break;
            }
            double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
            bool hasX1 = false, hasY1 = false;
            for (int i = 0; i < node->u.list->num; ++i) {
                const char *key = node->u.list->keys[i];
                const mpv_node &val = node->u.list->values[i];
                if (!key || val.format != MPV_FORMAT_INT64) {
                    continue;
                }
                const QByteArray k(key);
                const double v = double(val.u.int64);
                if (k == QByteArrayLiteral("x0")) { x0 = v; }
                else if (k == QByteArrayLiteral("y0")) { y0 = v; }
                else if (k == QByteArrayLiteral("x1")) { x1 = v; hasX1 = true; }
                else if (k == QByteArrayLiteral("y1")) { y1 = v; hasY1 = true; }
            }
            if (hasX1 && hasY1 && x1 > x0 && y1 > y0) {
                m_videoRectPx = QRectF(x0, y0, x1 - x0, y1 - y0);
            }
        }
        break;
    }
    case MPV_EVENT_PLAYBACK_RESTART:
        if (m_state == MediaState::Opening) {
            setState(MediaState::Playing);
            emit started();
        }
        break;
    case MPV_EVENT_LOG_MESSAGE: {
        auto *lm = static_cast<mpv_event_log_message *>(event->data);
        if (lm && lm->text) {
            const QString level = QString::fromLatin1(lm->level ? lm->level : "");
            const QString prefix = QString::fromUtf8(lm->prefix ? lm->prefix : "");
            const QString text = QString::fromUtf8(lm->text).trimmed();
            const QString key = level + QLatin1Char('|') + prefix + QLatin1Char('|') + text;
            const qint64 now = QDateTime::currentMSecsSinceEpoch();
            if (key == m_lastMpvLogKey) {
                ++m_lastMpvLogRepeats;
                if (now - m_lastMpvLogEmitMs < 60000) {
                    // 解码器会按帧刷同一条错误（15 条/秒）；同一条每分钟只落一行。
                    break;
                }
            } else {
                m_lastMpvLogKey = key;
                m_lastMpvLogRepeats = 0;
            }
            const QString tag = QStringLiteral("[mpv:%1]").arg(m_logTag);
            if (m_lastMpvLogRepeats > 0) {
                qWarning().noquote() << tag << level << prefix << text
                                     << QStringLiteral("(repeated %1x)").arg(m_lastMpvLogRepeats);
            } else {
                qWarning().noquote() << tag << level << prefix << text;
            }
            m_lastMpvLogRepeats = 0;
            m_lastMpvLogEmitMs = now;
        }
        break;
    }
    case MPV_EVENT_END_FILE: {
        auto *ef = static_cast<mpv_event_end_file *>(event->data);
        if (ef && ef->reason == MPV_END_FILE_REASON_ERROR) {
            setState(MediaState::Failed);
            emit failed(QString::fromLatin1(mpv_error_string(ef->error)));
        } else {
            setState(MediaState::Stopped);
            emit stopped();
        }
        break;
    }
    default:
        break;
    }
}

void MpvMediaPlayer::setState(MediaState s)
{
    if (m_state == s) {
        return;
    }
    m_state = s;
    emit stateChanged(s);
}

} // namespace zp
