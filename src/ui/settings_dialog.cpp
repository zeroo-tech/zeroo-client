#include "ui/settings_dialog.h"
#include "ui/video_settings_page.h"
#include "config/app_config.h"
#include "player/media_factory.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSlider>
#include <QStackedWidget>
#include <QVBoxLayout>

#include <functional>

namespace zp {

namespace {

QLabel *groupTitle(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    l->setObjectName(QStringLiteral("VsGroupTitle"));
    return l;
}

QLabel *fieldLabel(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    l->setObjectName(QStringLiteral("VsFieldLabel"));
    return l;
}

QLabel *hintLabel(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    l->setObjectName(QStringLiteral("VsHint"));
    l->setWordWrap(true);
    return l;
}

// 一行「标签 + 路径输入框 + 浏览…」，内容变化时通过 save 回调写回 zclient.ini。
QLineEdit *addPathRow(QWidget *page, QVBoxLayout *v, const QString &label,
                      const QString &value, const QString &placeholder,
                      const QString &browseTitle, bool directory,
                      const QString &filter,
                      const std::function<void(const QString &)> &save)
{
    auto *row = new QHBoxLayout();
    row->addWidget(fieldLabel(label, page));
    auto *edit = new QLineEdit(page);
    edit->setObjectName(QStringLiteral("VsCombo"));  // reuse combo styling
    edit->setText(value);
    edit->setPlaceholderText(placeholder);
    auto *browse = new QPushButton(QObject::tr("浏览…"), page);
    browse->setObjectName(QStringLiteral("GhostBtn"));
    browse->setCursor(Qt::PointingHandCursor);
    row->addWidget(edit, 1);
    row->addWidget(browse);
    v->addLayout(row);

    QObject::connect(edit, &QLineEdit::editingFinished, page,
                     [edit, save]() { save(edit->text().trimmed()); });
    QObject::connect(browse, &QPushButton::clicked, page,
                     [page, edit, browseTitle, directory, filter, save]() {
        const QString picked = directory
            ? QFileDialog::getExistingDirectory(page, browseTitle, edit->text())
            : QFileDialog::getOpenFileName(page, browseTitle, edit->text(), filter);
        if (!picked.isEmpty()) {
            edit->setText(picked);
            save(picked);
        }
    });
    return edit;
}

} // namespace

SettingsDialog::SettingsDialog(const QString &themeName, QWidget *parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("SettingsDialog"));
    setWindowTitle(tr("设置"));
    resize(720, 520);

    // ---- Left: category nav（与 zclient.ini 段落一一对应）----
    m_nav = new QListWidget(this);
    m_nav->setObjectName(QStringLiteral("SettingsNav"));
    m_nav->setFixedWidth(170);
    m_nav->addItem(tr("视频"));
    m_nav->addItem(tr("录制"));
    m_nav->addItem(tr("水印"));
    m_nav->addItem(tr("网络与安全"));
    m_nav->addItem(tr("日志"));
    m_nav->addItem(tr("外观"));
    m_nav->addItem(tr("关于"));

    // ---- Right: detail pages ----
    m_stack = new QStackedWidget(this);

    // 视频页直接读 zclient.ini 的 [video]：手工改 ini 后打开本页也能看到。
    m_video = new VideoSettingsPage(this);
    m_video->setSettings(AppConfig::instance().videoSettings());
    connect(m_video, &VideoSettingsPage::settingsChanged, this,
            [this](const VideoSettings &s) {
                AppConfig::instance().setVideoSettings(s);
                emit videoSettingsChanged(s);
            });
    m_stack->addWidget(m_video);
    m_stack->addWidget(buildRecordPage());
    m_stack->addWidget(buildWatermarkPage());
    m_stack->addWidget(buildNetworkPage());
    m_stack->addWidget(buildLogPage());
    m_stack->addWidget(buildAppearancePage(themeName));
    m_stack->addWidget(buildAboutPage());

    connect(m_nav, &QListWidget::currentRowChanged, m_stack, &QStackedWidget::setCurrentIndex);
    m_nav->setCurrentRow(0);

    // ---- Footer ----
    auto *footer = new QHBoxLayout();
    footer->addWidget(hintLabel(tr("修改会写入 zclient.ini，重启后生效"), this));
    footer->addStretch(1);
    auto *closeBtn = new QPushButton(tr("关闭"), this);
    closeBtn->setObjectName(QStringLiteral("GhostBtn"));
    closeBtn->setCursor(Qt::PointingHandCursor);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    footer->addWidget(closeBtn);

    auto *top = new QHBoxLayout();
    top->setContentsMargins(0, 0, 0, 0);
    top->setSpacing(16);
    top->addWidget(m_nav);
    top->addWidget(m_stack, 1);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(18, 18, 18, 14);
    root->setSpacing(14);
    root->addLayout(top, 1);
    root->addLayout(footer);
}

void SettingsDialog::setPage(int index)
{
    if (m_nav) {
        m_nav->setCurrentRow(index);
    }
}

int SettingsDialog::pageCount() const
{
    return m_stack ? m_stack->count() : 0;
}

QWidget *SettingsDialog::buildRecordPage()
{
    AppConfig &cfg = AppConfig::instance();
    auto *page = new QWidget(this);
    auto *v = new QVBoxLayout(page);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(12);

    v->addWidget(groupTitle(tr("录制"), page));

    auto *enabled = new QCheckBox(tr("启用 MP4 录制"), page);
    enabled->setChecked(cfg.recordEnabled());
    v->addWidget(enabled);

    addPathRow(page, v, tr("保存目录"), cfg.recordDir(),
               tr("留空 = exe 目录下 records"), tr("选择录制目录"), true, QString(),
               [](const QString &s) { AppConfig::instance().setRecordDir(s); });

    auto *remux = new QCheckBox(tr("无损封装（remux，不重编码，几乎不占 CPU）"), page);
    remux->setChecked(cfg.recordUseRemux());
    v->addWidget(remux);

    auto *burn = new QCheckBox(tr("录制时烧录水印（交给 ffmpeg 重编码，较耗 CPU）"), page);
    burn->setChecked(cfg.recordBurnWatermark());
    v->addWidget(burn);

    addPathRow(page, v, tr("ffmpeg 路径"), cfg.recordFfmpegPath(),
               tr("留空 = exe 目录下 ffmpeg.exe，再退回系统 PATH"),
               tr("选择 ffmpeg.exe"), false,
               tr("可执行文件 (*.exe);;所有文件 (*.*)"),
               [](const QString &s) { AppConfig::instance().setRecordFfmpegPath(s); });

    v->addWidget(hintLabel(tr("开启烧录水印或关闭无损封装时，录制改由 ffmpeg 重编码。"), page));
    v->addStretch(1);

    connect(enabled, &QCheckBox::toggled, this, [](bool on) { AppConfig::instance().setRecordEnabled(on); });
    connect(remux, &QCheckBox::toggled, this, [](bool on) { AppConfig::instance().setRecordUseRemux(on); });
    connect(burn, &QCheckBox::toggled, this, [](bool on) { AppConfig::instance().setRecordBurnWatermark(on); });
    return page;
}

QWidget *SettingsDialog::buildWatermarkPage()
{
    AppConfig &cfg = AppConfig::instance();
    auto *page = new QWidget(this);
    auto *v = new QVBoxLayout(page);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(12);

    v->addWidget(groupTitle(tr("屏显水印"), page));

    auto *enabled = new QCheckBox(tr("启用屏显水印"), page);
    enabled->setChecked(cfg.watermarkEnabled());
    v->addWidget(enabled);

    auto *showUser = new QCheckBox(tr("显示当前登录用户"), page);
    showUser->setChecked(cfg.watermarkShowUser());
    v->addWidget(showUser);

    auto *showIp = new QCheckBox(tr("显示本机 IP"), page);
    showIp->setChecked(cfg.watermarkShowIp());
    v->addWidget(showIp);

    auto *opacityRow = new QHBoxLayout();
    opacityRow->addWidget(fieldLabel(tr("不透明度"), page));
    auto *opacity = new QSlider(Qt::Horizontal, page);
    opacity->setRange(0, 100);
    opacity->setValue(cfg.watermarkOpacity());
    auto *opacityVal = new QLabel(QString::number(cfg.watermarkOpacity()), page);
    opacityVal->setObjectName(QStringLiteral("VsValue"));
    opacityVal->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    opacityRow->addWidget(opacity, 1);
    opacityRow->addWidget(opacityVal);
    v->addLayout(opacityRow);

    auto *posRow = new QHBoxLayout();
    posRow->addWidget(fieldLabel(tr("位置"), page));
    auto *pos = new QComboBox(page);
    pos->setObjectName(QStringLiteral("VsCombo"));
    pos->addItem(tr("左上"), QStringLiteral("top-left"));
    pos->addItem(tr("右上"), QStringLiteral("top-right"));
    pos->addItem(tr("左下"), QStringLiteral("bottom-left"));
    pos->addItem(tr("右下"), QStringLiteral("bottom-right"));
    const int posIdx = pos->findData(cfg.watermarkPosition());
    if (posIdx >= 0) {
        pos->setCurrentIndex(posIdx);
    }
    posRow->addWidget(pos, 1);
    v->addLayout(posRow);

    v->addWidget(hintLabel(tr("屏显水印实时叠加在画面上；录制烧录需在“录制”页开启。"), page));
    v->addStretch(1);

    connect(enabled, &QCheckBox::toggled, this, [](bool on) { AppConfig::instance().setWatermarkEnabled(on); });
    connect(showUser, &QCheckBox::toggled, this, [](bool on) { AppConfig::instance().setWatermarkShowUser(on); });
    connect(showIp, &QCheckBox::toggled, this, [](bool on) { AppConfig::instance().setWatermarkShowIp(on); });
    connect(opacity, &QSlider::valueChanged, this, [opacityVal](int val) {
        opacityVal->setText(QString::number(val));
        AppConfig::instance().setWatermarkOpacity(val);
    });
    connect(pos, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [pos]() {
        AppConfig::instance().setWatermarkPosition(pos->currentData().toString());
    });
    return page;
}

QWidget *SettingsDialog::buildNetworkPage()
{
    AppConfig &cfg = AppConfig::instance();
    auto *page = new QWidget(this);
    auto *v = new QVBoxLayout(page);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(12);

    v->addWidget(groupTitle(tr("视频流"), page));
    auto *trRow = new QHBoxLayout();
    trRow->addWidget(fieldLabel(tr("RTSP 传输"), page));
    auto *transport = new QComboBox(page);
    transport->setObjectName(QStringLiteral("VsCombo"));
    transport->addItem(QStringLiteral("UDP"), QStringLiteral("udp"));
    transport->addItem(QStringLiteral("TCP"), QStringLiteral("tcp"));
    const int tIdx = transport->findData(cfg.rtspTransport());
    if (tIdx >= 0) {
        transport->setCurrentIndex(tIdx);
    }
    trRow->addWidget(transport, 1);
    v->addLayout(trRow);
    v->addWidget(hintLabel(tr("默认 UDP；个别网络环境丢包严重时可改 TCP。"), page));

    v->addWidget(groupTitle(tr("安全"), page));
    auto *https = new QCheckBox(tr("强制 HTTPS"), page);
    https->setChecked(cfg.forceHttps());
    v->addWidget(https);
    addPathRow(page, v, tr("CA 证书"), cfg.caFile(),
               tr("私有 CA 证书（PEM）路径，可留空"), tr("选择 CA 证书"), false,
               tr("证书文件 (*.pem *.crt);;所有文件 (*.*)"),
               [](const QString &s) { AppConfig::instance().setCaFile(s); });
    v->addWidget(hintLabel(tr("开启后平台请求强制走 HTTPS，并用指定的私有 CA 证书校验。"), page));
    v->addStretch(1);

    connect(transport, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [transport]() {
        AppConfig::instance().setRtspTransport(transport->currentData().toString());
    });
    connect(https, &QCheckBox::toggled, this, [](bool on) { AppConfig::instance().setForceHttps(on); });
    return page;
}

QWidget *SettingsDialog::buildLogPage()
{
    AppConfig &cfg = AppConfig::instance();
    auto *page = new QWidget(this);
    auto *v = new QVBoxLayout(page);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(12);

    v->addWidget(groupTitle(tr("日志"), page));

    auto *enabled = new QCheckBox(tr("把日志写入文件"), page);
    enabled->setChecked(cfg.logEnabled());
    v->addWidget(enabled);

    addPathRow(page, v, tr("日志路径"), cfg.logPath(),
               tr("留空 = exe 目录下 zclient.log"), tr("选择日志文件"), false,
               tr("日志文件 (*.log);;所有文件 (*.*)"),
               [](const QString &s) { AppConfig::instance().setLogPath(s); });

    v->addWidget(hintLabel(tr("环境变量 ZP_LOG 仍可临时覆盖这里的设置。"), page));
    v->addStretch(1);

    connect(enabled, &QCheckBox::toggled, this, [](bool on) { AppConfig::instance().setLogEnabled(on); });
    return page;
}

QWidget *SettingsDialog::buildAppearancePage(const QString &themeName)
{
    auto *page = new QWidget(this);
    auto *v = new QVBoxLayout(page);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(14);

    v->addWidget(groupTitle(tr("外观"), page));

    auto *row = new QHBoxLayout();
    row->addWidget(fieldLabel(tr("主题"), page));
    auto *theme = new QComboBox(page);
    theme->setObjectName(QStringLiteral("VsCombo"));
    theme->addItem(tr("浅色"), QStringLiteral("light"));
    theme->addItem(tr("深色"), QStringLiteral("dark"));
    // zclient.ini 的 [ui] theme 优先：手工改 ini 后打开本页也能看到。
    const QString iniTheme = AppConfig::instance().theme();
    const QString current = iniTheme.isEmpty() ? themeName : iniTheme;
    const int idx = theme->findData(current);
    if (idx >= 0) {
        theme->setCurrentIndex(idx);
    }
    row->addWidget(theme, 1);
    v->addLayout(row);

    v->addWidget(hintLabel(tr("切换后立即生效，并写入 zclient.ini；也可用工具栏右上角的图标快速切换"), page));
    v->addStretch(1);

    connect(theme, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, theme]() {
        emit themeChanged(theme->currentData().toString());
    });
    return page;
}

QWidget *SettingsDialog::buildAboutPage()
{
    auto *page = new QWidget(this);
    auto *v = new QVBoxLayout(page);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(10);

    v->addWidget(groupTitle(tr("关于"), page));

    auto addLine = [v, page](const QString &k, const QString &val) {
        auto *l = new QLabel(QStringLiteral("%1  %2").arg(k, val), page);
        l->setObjectName(QStringLiteral("VsFieldLabel"));
        v->addWidget(l);
    };
    addLine(tr("产品"), QStringLiteral("Zeroo Client"));
    addLine(tr("媒体引擎"),
            media::resolveBackendName(MediaBackend::Auto));
    addLine(tr("授权"), tr("对接 zero-web-server 平台"));
    addLine(tr("配置文件"), AppConfig::instance().filePath());
    v->addStretch(1);
    return page;
}

} // namespace zp
