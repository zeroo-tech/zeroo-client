#include "platform/web_platform_api.h"
#include "platform/platform_http_client.h"
#include "platform/api/zws_endpoints.h"
#include "platform/api/zws_models.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QTimer>
#include <QVariant>
#include <QUrl>
#include <QUrlQuery>

namespace zp {

namespace {

// 统一目录树 id 的父子解析："r:3" / "g:5" / "d:7" / "c:9"。
bool splitNodeId(const QString &id, QString *parentType, QString *parentId)
{
    const int sep = id.indexOf(QLatin1Char(':'));
    if (sep <= 0) {
        return false;
    }
    const QString prefix = id.left(sep);
    const QString num = id.mid(sep + 1);
    if (num.isEmpty()) {
        return false;
    }
    if (prefix == QLatin1String("r")) {
        *parentType = QStringLiteral("region");
    } else if (prefix == QLatin1String("g")) {
        *parentType = QStringLiteral("group");
    } else if (prefix == QLatin1String("d")) {
        *parentType = QStringLiteral("device");
    } else {
        return false;
    }
    *parentId = num;
    return true;
}

} // namespace

WebPlatformApi::WebPlatformApi(QObject *parent)
    : IPlatformApi(parent)
    , m_http(new PlatformHttpClient(this))
{
    m_heartTimer = new QTimer(this);
    m_heartTimer->setInterval(20000);
    connect(m_heartTimer, &QTimer::timeout, this, &WebPlatformApi::heartbeatTick);

    // A 401 from any call means the token expired -> tell the app to re-login.
    connect(m_http, &PlatformHttpClient::unauthorized,
            this, &IPlatformApi::sessionExpired);
}

QString WebPlatformApi::token() const
{
    return m_http->token();
}

void WebPlatformApi::login(const QString &baseUrl, const QString &username,
                           const QString &password)
{
    m_http->setBaseUrl(baseUrl);
    m_http->clearToken();
    m_live.clear();
    m_username = username;

    // POST /api/v1/auth/login {username,password}（服务端 bcrypt；契约见 api/README.md）
    const QJsonObject body{
        {QStringLiteral("username"), username},
        {QStringLiteral("password"), password},
    };
    m_http->postJson(api::urlAuthLogin(), body,
        [this](bool ok, const QJsonValue &data, const QString &msg, int) {
            if (!ok) {
                emit loginFailed(msg.isEmpty() ? tr("登录失败") : msg);
                return;
            }
            const api::LoginResult res = api::parseLoginResultFromJson(data.toObject());
            if (res.token.isEmpty()) {
                emit loginFailed(tr("登录响应缺少令牌"));
                return;
            }
            m_http->setToken(res.token);
            m_username = res.user.username.isEmpty() ? m_username : res.user.username;
            m_serverId.clear();

            Session s;
            s.username = m_username;
            s.serverId = m_serverId;
            s.valid = true;
            emit loginSucceeded(s);
        });
}

void WebPlatformApi::logout()
{
    if (!m_http->token().isEmpty()) {
        m_http->postJson(api::urlAuthLogout(), QJsonObject(),
                         [](bool, const QJsonValue &, const QString &, int) {});
    }
    m_live.clear();
    stopHeartbeatIfIdle();
    m_http->clearToken();
}

void WebPlatformApi::setCatalogScope(const QString &scope)
{
    m_catalogScope = (scope == QLatin1String("group")) ? QStringLiteral("group")
                                                       : QStringLiteral("region");
}

void WebPlatformApi::fetchChildren(const QString &parentId)
{
    if (m_http->token().isEmpty()) {
        emit errorOccurred(QStringLiteral("catalog"), tr("尚未登录"));
        return;
    }

    QUrlQuery q;
    QString parentType = QStringLiteral("root");
    QString parentNum;
    if (!parentId.isEmpty() && splitNodeId(parentId, &parentType, &parentNum)) {
        q.addQueryItem(QStringLiteral("parentType"), parentType);
        q.addQueryItem(QStringLiteral("parentId"), parentNum);
    } else if (!parentId.isEmpty()) {
        // 未知前缀：按根处理，避免客户端卡死在半截树上。
        parentType = QStringLiteral("root");
    }
    if (parentType == QLatin1String("root")) {
        q.addQueryItem(QStringLiteral("parentType"), QStringLiteral("root"));
        q.addQueryItem(QStringLiteral("scope"), m_catalogScope);
    }

    m_http->getJson(api::urlClientCatalogChildren(), q,
        [this, parentId](bool ok, const QJsonValue &data, const QString &msg, int) {
            if (!ok) {
                emit errorOccurred(QStringLiteral("catalog"), msg);
                emit childrenReady(parentId, {}); // unblock UI in any case
                return;
            }
            emit childrenReady(parentId, parseNodes(data));
        });
}

void WebPlatformApi::fetchCatalogSummary()
{
    if (m_http->token().isEmpty()) {
        return;
    }
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("scope"), m_catalogScope);
    const QString scope = m_catalogScope;
    m_http->getJson(api::urlClientCatalogSummary(), q,
        [this, scope](bool ok, const QJsonValue &data, const QString &, int) {
            // 徽标是辅助信息：失败保持不显示数字，不弹错误打扰用户。
            if (!ok) {
                return;
            }
            // 快速切换维度时，丢弃旧 scope 的迟到响应，避免徽标显示错维度数字。
            if (scope != m_catalogScope) {
                return;
            }
            const api::CatalogSummary sum =
                api::parseCatalogSummaryFromJson(data.toObject());
            emit catalogSummaryReady(sum.channelTotal, sum.channelOnline);
        });
}

QList<DeviceNode> WebPlatformApi::parseNodes(const QJsonValue &data)
{
    QList<DeviceNode> out;
    const api::TreeNodeList list = api::parseTreeNodeListFromJson(data.toObject());
    out.reserve(list.list.size());
    for (const api::TreeNode &t : list.list) {
        DeviceNode n;
        n.id = t.id;
        n.name = t.name;
        n.online = t.online;
        if (t.type == QLatin1String("channel")) {
            n.type = QStringLiteral("channel");
            // 通道资源 id 是唯一控制键（旧接口的 resourceId 语义）。
            n.ref.resourceId = QString::number(t.channelId);
            n.ref.channelId = t.gbCode;
            n.ref.deviceId = t.deviceCode;
            n.ref.deviceCode = t.deviceCode;
            n.ref.channelCode = t.channelCode;
            n.capabilities = t.capabilities;
            // 云台能力以平台能力集为准（不支持/未接云台的设备不亮此开关）。
            n.ptzCapable = t.capabilities.contains(QStringLiteral("ptz"));
        } else if (t.type == QLatin1String("device")) {
            n.type = QStringLiteral("device");
            n.deviceType = t.deviceType;
            n.ref.deviceId = QString::number(t.deviceId);
            n.ref.deviceCode = t.deviceCode;
            n.hasChildren = t.hasChildren;
        } else {
            // region / group 都按目录分支展示。
            n.type = QStringLiteral("group");
            n.online = true;
            n.hasChildren = t.hasChildren;
        }
        out.append(n);
    }
    return out;
}

// 判断两个流地址是否指向同一路流：只比较 scheme/host/port/path，忽略 query 与
// fragment。加密/签名之后，token、过期时间、签名等易变参数每次心跳都会刷新，但
// 指向的仍是同一路流；若按整串比较，会导致每 20s 把流重新打开一次（画面闪白）。
// 只有真正切到别的媒体节点（host/port 变）或别的流路径时才算「换了流」。
static bool sameStreamPath(const QString &a, const QString &b)
{
    const QUrl ua(a);
    const QUrl ub(b);
    if (!ua.isValid() || !ub.isValid()) {
        return false;
    }
    return ua.scheme().compare(ub.scheme(), Qt::CaseInsensitive) == 0
           && ua.host().compare(ub.host(), Qt::CaseInsensitive) == 0
           && ua.port() == ub.port()
           && ua.path() == ub.path();
}

QString WebPlatformApi::pickUrl(const QMap<QString, QString> &urls, QString *transport)
{
    struct Cand { const char *key; const char *label; };
    static const Cand cands[] = {
        {"rtsp", "RTSP"},
        {"flv", "HTTP-FLV"},
        {"hls", "HLS"},
    };
    for (const Cand &c : cands) {
        const QString v = urls.value(QLatin1String(c.key));
        if (!v.isEmpty()) {
            if (transport) {
                *transport = QLatin1String(c.label);
            }
            return v;
        }
    }
    if (transport) {
        transport->clear();
    }
    return QString();
}

void WebPlatformApi::startPlay(const ChannelRef &ch)
{
    if (!ch.isValid()) {
        emit streamFailed(ch, tr("通道信息不完整"));
        return;
    }
    // POST /api/v1/client/channels/{id}/live/start（body 可选 role，这里用主码流）
    m_http->postJson(api::urlClientChannelsChannelIdLiveStart(ch.resourceId),
                     QJsonObject(),
        [this, ch](bool ok, const QJsonValue &data, const QString &msg, int) {
            if (!ok) {
                emit streamFailed(ch, msg.isEmpty() ? tr("取流失败") : msg);
                return;
            }
            const api::StreamResult res = api::parseStreamResultFromJson(data.toObject());
            QString transport;
            const QString url = pickUrl(res.urls, &transport);
            if (url.isEmpty()) {
                emit streamFailed(ch, tr("平台未返回可用流地址"));
                return;
            }
            LiveSession s;
            s.ref = ch;
            s.url = url;
            m_live.insert(ch.resourceId, s);
            startHeartbeat();
            emit playStarted(ch, QUrl(url), transport);
        });
}

void WebPlatformApi::stopPlay(const ChannelRef &ch)
{
    if (!ch.isValid() || m_http->token().isEmpty()) {
        return;
    }
    m_live.remove(ch.resourceId);
    stopHeartbeatIfIdle();
    m_http->postJson(api::urlClientChannelsChannelIdLiveStop(ch.resourceId),
                     QJsonObject(), [](bool, const QJsonValue &, const QString &, int) {});
}

void WebPlatformApi::startHeartbeat()
{
    if (!m_heartTimer->isActive()) {
        m_heartTimer->start();
    }
}

void WebPlatformApi::stopHeartbeatIfIdle()
{
    if (m_live.isEmpty() && m_heartTimer->isActive()) {
        m_heartTimer->stop();
    }
}

void WebPlatformApi::heartbeatTick()
{
    if (m_live.isEmpty()) {
        m_heartTimer->stop();
        return;
    }
    const QList<QString> keys = m_live.keys();
    for (const QString &key : keys) {
        if (!m_live.contains(key)) {
            continue;
        }
        const ChannelRef ch = m_live.value(key).ref;
        m_http->postJson(api::urlClientChannelsChannelIdLiveHeartbeat(key), QJsonObject(),
            [this, key, ch](bool ok, const QJsonValue &data, const QString &, int) {
                if (!m_live.contains(key)) {
                    return; // 期间已停止
                }
                if (!ok) {
                    // 会话已不在（服务重启/被回收）：重新取流重建。
                    LiveSession s = m_live.take(key);
                    stopHeartbeatIfIdle();
                    Q_UNUSED(s)
                    startPlay(ch);
                    return;
                }
                const api::StreamResult res = api::parseStreamResultFromJson(data.toObject());
                QString transport;
                const QString url = pickUrl(res.urls, &transport);
                if (url.isEmpty()) {
                    return;
                }
                LiveSession &s = m_live[key];
                if (url != s.url) {
                    // 地址整串变了不代表换了流：签名/加密后 query 每次心跳都会变。
                    // 同一路流只更新保存的地址（供下次比较、重连用），不重新拉流，
                    // 避免每 20s 把画面重开一次造成闪白；只有真正换了媒体节点或流
                    // 路径时才通知上层切播。
                    const bool switched = !sameStreamPath(url, s.url);
                    s.url = url;
                    if (switched) {
                        emit playStarted(ch, QUrl(url), transport);
                    }
                }
            });
    }
}

void WebPlatformApi::ptzControl(const ChannelRef &ch, const PtzCommand &cmd)
{
    if (!ch.isValid()) {
        return;
    }
    const int cmdType = static_cast<int>(cmd.type);
    const int speed = cmd.speed;
    QJsonObject body{
        {QStringLiteral("direction"), ptzCommandName(cmd.type)},
        {QStringLiteral("speed"), speed},
        {QStringLiteral("zoom"), speed},
    };
    m_http->postJson(api::urlClientChannelsChannelIdPtz(ch.resourceId), body,
        [this, ch, cmdType, speed](bool ok, const QJsonValue &, const QString &msg, int) {
            if (!ok) {
                emit errorOccurred(QStringLiteral("ptz"), msg);
                return;
            }
            emit ptzAcknowledged(ch, cmdType, speed);
        });
}

QString WebPlatformApi::ptzCommandName(PtzCommand::Type type)
{
    switch (type) {
    case PtzCommand::Up:        return QStringLiteral("up");
    case PtzCommand::Down:      return QStringLiteral("down");
    case PtzCommand::Left:      return QStringLiteral("left");
    case PtzCommand::Right:     return QStringLiteral("right");
    case PtzCommand::UpLeft:    return QStringLiteral("upleft");
    case PtzCommand::UpRight:   return QStringLiteral("upright");
    case PtzCommand::DownLeft:  return QStringLiteral("downleft");
    case PtzCommand::DownRight: return QStringLiteral("downright");
    case PtzCommand::ZoomIn:    return QStringLiteral("zoomin");
    case PtzCommand::ZoomOut:   return QStringLiteral("zoomout");
    case PtzCommand::Stop:
    default:                    return QStringLiteral("stop");
    }
}

void WebPlatformApi::queryPresets(const ChannelRef &ch)
{
    if (!ch.isValid()) {
        return;
    }
    m_http->getJson(api::urlClientChannelsChannelIdPresets(ch.resourceId),
        [this, ch](bool ok, const QJsonValue &data, const QString &msg, int) {
            if (!ok) {
                emit errorOccurred(QStringLiteral("preset"), msg);
                emit presetsReady(ch, {});
                return;
            }
            const api::PresetList res = api::parsePresetListFromJson(data.toObject());
            QList<PresetInfo> list;
            for (const api::PresetItem &p : res.list) {
                PresetInfo info;
                info.id = p.id.toInt();
                info.name = p.name.isEmpty() ? tr("预置位 %1").arg(info.id) : p.name;
                list.append(info);
            }
            emit presetsReady(ch, list);
        });
}

void WebPlatformApi::callPreset(const ChannelRef &ch, int presetId)
{
    if (!ch.isValid()) {
        return;
    }
    m_http->postJson(api::urlClientChannelsChannelIdPresetsPresetIdGoto(
                         ch.resourceId, QString::number(presetId)),
                     QJsonObject(),
        [this](bool ok, const QJsonValue &, const QString &msg, int) {
            if (!ok) {
                emit errorOccurred(QStringLiteral("preset"), msg);
            }
        });
}

void WebPlatformApi::addPreset(const ChannelRef &ch, int presetId)
{
    if (!ch.isValid()) {
        return;
    }
    const QJsonObject body{
        {QStringLiteral("presetId"), presetId},
        {QStringLiteral("name"), QString()},
    };
    m_http->postJson(api::urlClientChannelsChannelIdPresets(ch.resourceId), body,
        [this, ch](bool ok, const QJsonValue &, const QString &msg, int) {
            if (!ok) {
                emit errorOccurred(QStringLiteral("preset"), msg);
                return;
            }
            queryPresets(ch);
        });
}

void WebPlatformApi::deletePreset(const ChannelRef &ch, int presetId)
{
    if (!ch.isValid()) {
        return;
    }
    m_http->deleteJson(api::urlClientChannelsChannelIdPresetsPresetId(
                           ch.resourceId, QString::number(presetId)),
        [this, ch](bool ok, const QJsonValue &, const QString &msg, int) {
            if (!ok) {
                emit errorOccurred(QStringLiteral("preset"), msg);
                return;
            }
            queryPresets(ch);
        });
}

void WebPlatformApi::queryRecordings(const ChannelRef &ch, qint64 startMs, qint64 endMs)
{
    if (!ch.isValid()) {
        emit errorOccurred(QStringLiteral("playback"), tr("通道信息不完整，无法查询云端录像"));
        return;
    }
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("start"), QString::number(startMs));
    q.addQueryItem(QStringLiteral("end"), QString::number(endMs));
    m_http->getJson(api::urlClientChannelsChannelIdPlaybackSegments(ch.resourceId), q,
        [this, ch](bool ok, const QJsonValue &data, const QString &msg, int) {
            if (!ok) {
                emit errorOccurred(QStringLiteral("playback"),
                                   msg.isEmpty() ? tr("查询录像失败") : msg);
                return;
            }
            const api::PlaybackSegmentsResult res =
                api::parsePlaybackSegmentsResultFromJson(data.toObject());
            QList<RecordingSegment> segs;
            for (const api::CloudSegment &s : res.segments) {
                RecordingSegment seg;
                seg.recordId = s.segmentId;
                seg.startMs = s.startMs;
                seg.endMs = s.endMs;
                seg.durationMs = s.durationMs;
                seg.container = QStringLiteral("ps");
                seg.size = s.sizeBytes;
                segs.append(seg);
            }
            emit recordingsReady(ch, segs);
        });
}

void WebPlatformApi::startPlayback(const ChannelRef &ch, qlonglong recordId, qint64 startMs)
{
    if (recordId <= 0) {
        emit errorOccurred(QStringLiteral("playback"), tr("无效的录像片段"));
        return;
    }
    const QJsonObject body{
        {QStringLiteral("segmentId"), recordId},
        {QStringLiteral("startMs"), startMs},
    };
    m_http->postJson(api::urlClientChannelsChannelIdPlaybackStart(ch.resourceId), body,
        [this, ch, recordId](bool ok, const QJsonValue &data, const QString &msg, int) {
            if (!ok) {
                emit errorOccurred(QStringLiteral("playback"),
                                   msg.isEmpty() ? tr("云端回放起播失败") : msg);
                return;
            }
            const api::PlaybackStartResult res =
                api::parsePlaybackStartResultFromJson(data.toObject());
            if (res.url.isEmpty()) {
                emit errorOccurred(QStringLiteral("playback"), tr("平台未返回可用回放地址"));
                return;
            }
            // 平台可能返回 RTSP（rtsp://...?start=ms）、WebSocket-FLV 或
            // HTTP-FLV 地址；按 scheme 标注 transport 供 UI/日志区分，
            // url 原样透传给播放引擎。RTSP 走 mpv 的 RTP 重排/抖动窗口，
            // 是旧版回放丝滑的来源。
            const QUrl playbackUrl(res.url);
            const QString scheme = playbackUrl.scheme().toLower();
            QString transport;
            if (scheme == QLatin1String("rtsp")) {
                transport = QStringLiteral("RTSP");
            } else if (scheme == QLatin1String("ws") || scheme == QLatin1String("wss")) {
                transport = QStringLiteral("WS-FLV");
            } else {
                transport = QStringLiteral("HTTP-FLV");
            }
            emit playbackStarted(ch, recordId, playbackUrl, transport,
                                 res.startMs, res.durationMs);
        });
}

void WebPlatformApi::stopPlayback(const ChannelRef &ch, qlonglong recordId)
{
    if (recordId <= 0 || !ch.isValid()) {
        return;
    }
    // 带上 segmentId：服务端按片段精确关闭回放源，避免切段时 stop/start 并发
    // 误关刚起的新源（按通道关闭会有此竞态）。
    const QJsonObject body{
        {QStringLiteral("segmentId"), recordId},
    };
    m_http->postJson(api::urlClientChannelsChannelIdPlaybackStop(ch.resourceId),
                     body,
        [this, ch, recordId](bool, const QJsonValue &, const QString &, int) {
            emit playbackStopped(ch, recordId);
        });
}

} // namespace zp
