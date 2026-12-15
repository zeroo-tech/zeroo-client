#include "app/PlayerWindow.h"
#include "app/SessionManager.h"
#include "ui/theme.h"
#include "ui/icons.h"
#include "ui/login_dialog.h"
#include "platform/platform_api.h"
#include "platform/web_platform_api.h"
#include "platform/mock_platform_api.h"
#include "platform/security.h"
#include "config/app_config.h"
#include "config/watermark.h"
#include "player/media_player.h"

#include <QApplication>
#include <QDateTime>
#include <QGuiApplication>
#include <QIcon>
#include <QScreen>
#include <QPointer>
#include <QTimer>
#include <QWidget>
#include <QDialog>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QMutex>
#include <QMutexLocker>
#include <QTextStream>
#include <QSettings>

namespace {

// ---------------------------------------------------------------------------
// Dev only: ZP_LOG=<file> mirrors every qDebug/qInfo/qWarning into a file.
// The app is a GUI-subsystem binary, so on Windows nothing written by Qt's
// default handler reaches a redirected stderr; this is the only way to see
// what the media engine / analyzer actually reported when launched from a
// shell or a shortcut.
// ---------------------------------------------------------------------------
QFile *g_logFile = nullptr;
QMutex g_logMutex;

void fileMessageHandler(QtMsgType type, const QMessageLogContext &, const QString &msg)
{
    const char *level = "info";
    switch (type) {
    case QtDebugMsg: level = "debug"; break;
    case QtInfoMsg: level = "info"; break;
    case QtWarningMsg: level = "warn"; break;
    case QtCriticalMsg: level = "crit"; break;
    case QtFatalMsg: level = "fatal"; break;
    }
    QMutexLocker lock(&g_logMutex);
    if (!g_logFile) {
        return;
    }
    QTextStream ts(g_logFile);
    ts.setCodec("UTF-8");
    ts << QDateTime::currentDateTime().toString(Qt::ISODateWithMs)
       << " [" << level << "] " << msg << '\n';
    ts.flush();
}

void installFileLogger()
{
    if (g_logFile) {
        return;
    }
    // 优先级：环境变量 ZP_LOG（开发调试）> zclient.ini 的 [log]。
    QString path = qEnvironmentVariable("ZP_LOG");
    if (path.isEmpty()) {
        if (!zp::AppConfig::instance().logEnabled()) {
            return;
        }
        path = zp::AppConfig::instance().logPath();
        if (path.isEmpty()) {
            path = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("zclient.log"));
        }
    }
    // Leaked on purpose: the handler may still fire while Qt itself unwinds.
    g_logFile = new QFile(path);
    if (!g_logFile->open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        delete g_logFile;
        g_logFile = nullptr;
        return;
    }
    qInstallMessageHandler(fileMessageHandler);
}

// Drives the login -> player -> logout cycle.
class AppController : public QObject {
public:
    explicit AppController(QApplication &app) : m_app(app) {}

    void start()
    {
        // Dev/demo hook: jump straight into the player with mock data.
        if (!qEnvironmentVariableIsEmpty("ZP_DEMO")) {
            beginLogin(QString(), QStringLiteral("demo"), QString(), true);
            return;
        }
        // Dev auto-login: ZP_BASE + ZP_USER + ZP_PASS -> log in against a real server.
        const QString autoBase = qEnvironmentVariable("ZP_BASE");
        if (!autoBase.isEmpty()) {
            beginLogin(autoBase, qEnvironmentVariable("ZP_USER"),
                       qEnvironmentVariable("ZP_PASS"), false);
            return;
        }
        showLogin();
    }

private:
    void showLogin()
    {
        m_login = new zp::LoginDialog();
        m_login->setAuthHandler([this](const QString &baseUrl, const QString &user,
                                       const QString &pwd, bool offline) {
            beginLogin(baseUrl, user, pwd, offline);
        });
        // Centre on screen.
        if (QScreen *screen = QGuiApplication::primaryScreen()) {
            const QRect g = screen->availableGeometry();
            m_login->move(g.center() - QPoint(m_login->width() / 2, m_login->height() / 2));
        }
        connect(m_login, &QDialog::finished, this, [this](int r) {
            if (r != QDialog::Accepted) {
                m_app.quit();
            }
        });
        m_login->show();
        scheduleShot();
    }

    // Dev only: grab a widget to a PNG after it has laid out (ZP_SHOT=path).
    // A modal dialog (e.g. settings) takes precedence so it can be inspected.
    QWidget *shotTarget() const
    {
        if (QWidget *modal = QApplication::activeModalWidget()) return modal;
        // The training tool is a non-modal window; give it priority so it can
        // be captured headlessly (ZP_TRAINTOOL + ZP_SHOT).
        for (QWidget *w : QApplication::topLevelWidgets()) {
            if (w->isVisible() && w->objectName() == QLatin1String("TrainingTool")) return w;
        }
        if (m_player) return m_player;
        if (m_login) return m_login;
        return nullptr;
    }
    void scheduleShot()
    {
        const QString path = qEnvironmentVariable("ZP_SHOT");
        if (path.isEmpty()) {
            return;
        }
        // ZP_SHOT_DELAY=<ms> lets a test that waits for AI results (~1-3 s after
        // playback starts) grab a later frame; default matches the old timing.
        int delayMs = 1200;
        if (!qEnvironmentVariableIsEmpty("ZP_SHOT_DELAY")) {
            delayMs = qMax(0, qEnvironmentVariableIntValue("ZP_SHOT_DELAY"));
        }
        QTimer::singleShot(delayMs, this, [this, path]() {
            if (QWidget *w = shotTarget()) {
                // Timestamp so latency tests can line the screenshot up with
                // the wall clock (burned-in timecode vs this instant).
                qInfo("[shot] ts=%lld", static_cast<long long>(
                                             QDateTime::currentMSecsSinceEpoch()));
                w->grab().save(path, "PNG");
            }
        });
    }

    void beginLogin(const QString &baseUrl, const QString &user,
                    const QString &pwd, bool offline)
    {
        if (m_api) {
            m_api->deleteLater();
            m_api = nullptr;
        }
        m_offline = offline;
        if (offline) {
            m_api = new zp::MockPlatformApi(this);
        } else {
            m_api = new zp::WebPlatformApi(this);
        }

        connect(m_api, &zp::IPlatformApi::loginSucceeded, this,
                [this, baseUrl, user, pwd](const zp::Session &session) {
                    zp::SessionManager::instance().rememberOnSuccess(
                        baseUrl, user, pwd, m_login && m_login->rememberPassword());
                    m_session = session;
                    if (m_login) {
                        m_login->accept();
                    }
                    openPlayer();
                });
        connect(m_api, &zp::IPlatformApi::loginFailed, this, [this](const QString &msg) {
            if (m_login) {
                m_login->setBusy(false);
                m_login->showError(msg);
            }
        });

        m_api->login(baseUrl, user, pwd);
    }

    void openPlayer()
    {
        // 水印上下文：登录用户（IP 在渲染时取本机网卡）。须在建立播放器前设置。
        zp::watermark::setUsername(m_session.username);
        m_player = new zp::PlayerWindow(m_api, m_session);
        connect(m_player, &zp::PlayerWindow::logoutRequested, this, [this]() {
            if (m_player) {
                m_player->close();
                m_player->deleteLater();
                m_player = nullptr;
            }
            if (m_api) {
                m_api->logout();
            }
            if (m_login) {
                m_login->deleteLater();
                m_login = nullptr;
            }
            showLogin();
        });
        m_player->show();

        // Dev: ZP_DEMO_FILL=<n> opens n demo tiles so headless screenshots
        // (ZP_SHOT) can capture the per-tile control bar.
        if (const int demoCount = qEnvironmentVariableIntValue("ZP_DEMO_FILL")) {
            m_player->fillDemo(QUrl(), demoCount);
        }

        if (m_login) {
            m_login->deleteLater();
            m_login = nullptr;
        }
        scheduleShot();
    }

    QApplication &m_app;
    QPointer<zp::LoginDialog> m_login;
    QPointer<zp::PlayerWindow> m_player;
    zp::IPlatformApi *m_api = nullptr;
    zp::Session m_session;
    bool m_offline = false;
};

} // namespace

int main(int argc, char *argv[])
{
    // High-DPI: laptops often run at 125%/150% scaling. Without this Qt renders
    // at 96 DPI and the OS bitmap-scales the whole window, which makes the
    // layout look squeezed/overlapping. Set the rounding policy to PassThrough
    // so fractional factors lay out accurately. Opt out with ZP_NO_HIDPI=1.
    if (!qEnvironmentVariableIsSet("ZP_NO_HIDPI")) {
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
        QGuiApplication::setHighDpiScaleFactorRoundingPolicy(
            Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
#endif
        QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
        QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
    }

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("zclient"));
    app.setOrganizationName(QStringLiteral("zero"));
    // 日志：从 zclient.ini 的 [log] 或 ZP_LOG 环境变量决定（需在 QApplication 之后）。
    installFileLogger();
    // 改名迁移：旧版本应用名为 zero-player，QSettings 落在旧路径下。
    // 新应用名还没有任何配置时，把旧版的服务器地址/登录偏好整体复制过来，
    // 保证从 zero-player 升级到 zclient 不丢配置。
    {
        QSettings cur;
        if (cur.allKeys().isEmpty()) {
            QSettings legacy(QStringLiteral("zero"), QStringLiteral("zero-player"));
            const QStringList keys = legacy.allKeys();
            for (const QString &k : keys) cur.setValue(k, legacy.value(k));
            if (!keys.isEmpty()) cur.sync();
        }
    }
    // 传输安全（默认关闭）：若配置了私有 CA 证书，加载进 Qt 默认信任链，
    // 使内网自签 HTTPS 可用；未配置则沿用系统根证书。
    {
        QString sslErr;
        if (!zp::security::installConfiguredCa(&sslErr)) {
            qWarning("[security] %s", qPrintable(sslErr));
        }
        if (zp::security::forceHttps() && !zp::security::tlsAvailable()) {
            qWarning("[security] 已开启强制 HTTPS，但当前 Qt 构建不支持 TLS（QT_NO_SSL），"
                     "网络请求将失败；请使用带 OpenSSL 的 Qt 构建。");
        }
    }
    app.setWindowIcon(QIcon(zp::icons::appLogo(256)));

    qRegisterMetaType<zp::ChannelRef>("zp::ChannelRef");
    qRegisterMetaType<zp::Session>("zp::Session");
    qRegisterMetaType<zp::DeviceNode>("zp::DeviceNode");
    qRegisterMetaType<zp::PresetInfo>("zp::PresetInfo");
    qRegisterMetaType<zp::MediaState>("zp::MediaState");

    zp::ThemeManager::instance().apply(app);
    // Dev: ZP_THEME=light|dark pins the theme for headless screenshots.
    const QString themeOverride = qEnvironmentVariable("ZP_THEME");
    zp::ThemeManager::instance().setPreset(
        themeOverride.isEmpty() ? zp::SessionManager::instance().theme() : themeOverride);

    AppController controller(app);
    controller.start();

    return app.exec();
}
