#ifndef ZP_WEB_PLATFORM_API_H
#define ZP_WEB_PLATFORM_API_H

#include "platform/platform_api.h"

#include <QHash>
#include <QJsonValue>
#include <QString>

QT_BEGIN_NAMESPACE
class QTimer;
QT_END_NAMESPACE

namespace zp {

class PlatformHttpClient;

// Real IPlatformApi implementation talking to zero-web-server over HTTP/JSON.
// Endpoint mapping follows the contract in zweb-server/api/openapi.json
// (generated types in platform/api/zws_models.h). Summary:
//   POST /api/v1/auth/login|logout
//   GET  /api/v1/client/catalog/children            (统一目录树)
//   GET  /api/v1/client/catalog/summary             (根节点徽标：通道在线/总数)
//   POST /api/v1/client/channels/{id}/live/start|heartbeat|stop
//   POST /api/v1/client/channels/{id}/ptz
//   GET/POST/DELETE .../presets                     (仅用户手动触发)
//   GET  .../playback/segments
//   POST .../playback/start|stop
class WebPlatformApi : public IPlatformApi {
    Q_OBJECT
public:
    explicit WebPlatformApi(QObject *parent = nullptr);

    void login(const QString &baseUrl, const QString &username,
               const QString &password) override;
    void logout() override;
    QString token() const override;

    void fetchChildren(const QString &parentId) override;
    void setCatalogScope(const QString &scope) override;
    void fetchCatalogSummary() override;

    void startPlay(const zp::ChannelRef &ch) override;
    void stopPlay(const zp::ChannelRef &ch) override;

    void ptzControl(const zp::ChannelRef &ch, const zp::PtzCommand &cmd) override;

    void queryPresets(const zp::ChannelRef &ch) override;
    void callPreset(const zp::ChannelRef &ch, int presetId) override;
    void addPreset(const zp::ChannelRef &ch, int presetId) override;
    void deletePreset(const zp::ChannelRef &ch, int presetId) override;

    void queryRecordings(const zp::ChannelRef &ch, qint64 startMs,
                         qint64 endMs) override;
    void startPlayback(const zp::ChannelRef &ch, qlonglong recordId,
                       qint64 startMs) override;
    void stopPlayback(const zp::ChannelRef &ch, qlonglong recordId) override;

private:
    // 一条活动的实时观看会话：观看者心跳续租 + 媒体节点切换时自动切播。
    struct LiveSession {
        ChannelRef ref;
        QString role;
        QString url;
    };

    static QList<DeviceNode> parseNodes(const QJsonValue &data);
    static QString ptzCommandName(PtzCommand::Type type);
    static QString pickUrl(const QMap<QString, QString> &urls, QString *transport);

    void startHeartbeat();
    void stopHeartbeatIfIdle();
    void heartbeatTick();

    PlatformHttpClient *m_http = nullptr;
    QString m_serverId;
    QString m_username;
    // 根树维度：region（行政区划）/ group（业务分组）。
    QString m_catalogScope = QStringLiteral("region");
    QTimer *m_heartTimer = nullptr;
    // resourceId -> 活动会话（心跳续租用）。
    QHash<QString, LiveSession> m_live;
};

} // namespace zp

#endif // ZP_WEB_PLATFORM_API_H
