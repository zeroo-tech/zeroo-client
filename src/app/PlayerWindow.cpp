#include "app/PlayerWindow.h"
#include "app/SessionManager.h"
#include "ui/device_tree_view.h"
#include "ui/mode_tab_bar.h"
#include "ui/ptz_panel.h"
#include "ui/toast.h"
#include "ui/icons.h"
#include "ui/theme.h"
#include "ui/settings_dialog.h"
#include "ui/playback_timeline.h"
#include "ui/ui_kit.h"
#include "player/video_grid.h"
#include "player/video_tile.h"
#include "config/app_config.h"

#include <QAction>
#include <QApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QAbstractButton>
#include <QButtonGroup>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QDebug>
#include <QEvent>
#include <QColor>
#include <QFrame>
#include <QIcon>
#include <QPainter>
#include <QPixmap>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPushButton>
#include <QResizeEvent>
#include <QSettings>
#include <QSignalBlocker>
#include <QSizeGrip>
#include <QSplitter>
#include <QTabWidget>
#include <QScrollArea>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QVBoxLayout>
#include <QStackedWidget>
#include <QDateEdit>
#include <QTimeEdit>
#include <QAbstractSpinBox>
#include <QComboBox>
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QCoreApplication>
#include <QTime>
#include <QWidget>
#include <limits>

namespace zp {

namespace {
const char *kLayoutNames[] = {"1x1", "2x2", "3x3", "4x4", "1+5"};
const VideoGrid::Layout kLayoutKinds[] = {
    VideoGrid::L1x1, VideoGrid::L2x2, VideoGrid::L3x3, VideoGrid::L4x4, VideoGrid::L1p5
};
} // namespace

void DockStripButton::paintEvent(QPaintEvent *e)
{
    QToolButton::paintEvent(e);
    if (m_count <= 0) {
        return;
    }
    QPainter p(this);
    p.setPen(ThemeManager::instance().tokens().text2);
    QFont f = font();
    f.setPixelSize(10);
    f.setBold(true);
    p.setFont(f);
    p.drawText(QRect(0, height() / 2 + 12, width(), 16),
               Qt::AlignHCenter | Qt::AlignTop, QString::number(m_count));
}

PlayerWindow::PlayerWindow(IPlatformApi *api, const Session &session, QWidget *parent)
    : QMainWindow(parent)
    , m_api(api)
    , m_session(session)
{
    setObjectName(QStringLiteral("PlayerWindow"));
    // Frameless: the native title bar is dropped and replaced by the custom bar
    // built in buildUi() (brand + theme/settings/user + window controls).
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    setWindowTitle(QStringLiteral("Zeroo Client"));
    // Fit the default size to the actual screen: a hard-coded 1440x880 overflows
    // smaller laptop panels (content gets clipped / panels squeezed together).
    QRect avail = QRect(0, 0, 1440, 880);
    if (QScreen *scr = QGuiApplication::primaryScreen()) {
        avail = scr->availableGeometry();
    }
    const int defW = qBound(1024, int(avail.width() * 0.94), 1560);
    const int defH = qBound(640, int(avail.height() * 0.94), 960);
    resize(defW, defH);
    // Never demand more than the screen can give, otherwise the OS clips us.
    setMinimumSize(qMin(1024, avail.width()), qMin(640, avail.height()));
    move(avail.center() - QPoint(defW / 2, defH / 2));

    auto *settingsAct = new QAction(this);
    settingsAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+,")));
    connect(settingsAct, &QAction::triggered, this, &PlayerWindow::openSettings);
    addAction(settingsAct);

    // 录像回放模式（快捷键切到回放页；按新约定切换即清场，需重新选通道再查询）。
    auto *playbackAct = new QAction(this);
    playbackAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+R")));
    connect(playbackAct, &QAction::triggered, this, [this]() {
        setMode(1);
    });
    addAction(playbackAct);

    buildUi();

    // Dev: ZP_MODE=1 opens on the playback page (headless layout screenshots).
    if (qEnvironmentVariableIntValue("ZP_MODE") == 1) {
        QTimer::singleShot(0, this, [this]() { setMode(1); });
    }
    // Dev: ZP_DOCK_EXPANDED=1 starts with the right (PTZ) dock expanded.
    if (qEnvironmentVariableIsSet("ZP_DOCK_EXPANDED")) {
        QTimer::singleShot(0, this, &PlayerWindow::expandToolDock);
    }
    // Default window: adjust once so the live video grid is a true 16:9 area
    // (no letterbox bars under the default "自适应·Fit" aspect).
    QTimer::singleShot(0, this, &PlayerWindow::fitVideoAspect);

    // Frameless windows lose the native resize border; a floating grip in the
    // bottom-right corner keeps manual resizing available.
    m_sizeGrip = new QSizeGrip(this);
    m_sizeGrip->setFixedSize(16, 16);
    m_sizeGrip->raise();

    // Control-bar toggles report their new state through the window toast.
    connect(m_grid, &VideoGrid::tileStatus, this,
            [this](const zp::ChannelRef &, const QString &text) { toastInfo(text); });

    // Dev: ZP_SETTINGS=1 opens the settings dialog shortly after start, so UI
    // can be captured headlessly (see ZP_SHOT in main.cpp).
    if (!qEnvironmentVariableIsEmpty("ZP_SETTINGS")) {
        QTimer::singleShot(500, this, &PlayerWindow::openSettings);
    }

    connect(m_api, &IPlatformApi::childrenReady, this, &PlayerWindow::onChildrenReady);
    connect(m_api, &IPlatformApi::catalogSummaryReady, m_tree,
            &DeviceTreeView::setChannelSummary);
    connect(m_api, &IPlatformApi::playStarted, this, &PlayerWindow::onPlayStarted);
    connect(m_api, &IPlatformApi::streamFailed, this, &PlayerWindow::onStreamFailed);
    connect(m_api, &IPlatformApi::recordingsReady, this, &PlayerWindow::onRecordingsReady);
    connect(m_api, &IPlatformApi::playbackStarted, this, &PlayerWindow::onPlaybackStarted);
    connect(m_api, &IPlatformApi::playbackStopped, this, &PlayerWindow::onPlaybackStopped);
    connect(m_api, &IPlatformApi::ptzAcknowledged, this, &PlayerWindow::onPtzAcknowledged);
    connect(m_api, &IPlatformApi::sessionExpired, this, &PlayerWindow::onSessionExpired);
    connect(m_api, &IPlatformApi::errorOccurred, this, &PlayerWindow::onError);

    // Initial catalog load + restore last layout.
    const int savedLayout = SessionManager::instance().lastLayout();
    m_grid->setLayoutKind(kLayoutKinds[qBound(0, savedLayout, 4)]);
    setActiveLayoutButton(qBound(0, savedLayout, 4));

    toastInfo(tr("正在加载组织目录…"));
    m_api->fetchChildren(QString());
    m_api->fetchCatalogSummary();
}

PlayerWindow::~PlayerWindow()
{
    if (m_grid) {
        m_grid->stopAll();
    }
}

void PlayerWindow::buildUi()
{
    auto *root = new QWidget(this);
    root->setObjectName(QStringLiteral("RootArea"));
    setCentralWidget(root);

    auto *rootLay = new QVBoxLayout(root);
    // 通栏布局零边距、零间距：区域之间只靠 1px 分割线界定，避免夹缝。
    rootLay->setContentsMargins(0, 0, 0, 0);
    rootLay->setSpacing(0);

    // ---------------- Title bar (brand + actions + window controls) ----------------
    auto *topBar = new QWidget(root);
    topBar->setObjectName(QStringLiteral("TitleBar"));
    topBar->setFixedHeight(44);
    m_topBar = topBar;
    topBar->installEventFilter(this);
    auto *tb = new QHBoxLayout(topBar);
    tb->setContentsMargins(16, 0, 8, 0);
    tb->setSpacing(12);

    auto *logo = new QLabel(topBar);
    logo->setPixmap(icons::appLogo(28));
    logo->setFixedSize(28, 28);
    logo->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    auto *appName = new uikit::BrandWordmark(topBar);
    appName->setObjectName(QStringLiteral("AppName"));
    appName->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    tb->addWidget(logo);
    tb->addWidget(appName);

    // ---- 方案二：全局模式 Tab（实时预览 / 录像回放）放在顶栏，紧挨品牌 ----
    {
        auto *divider = new QFrame(topBar);
        divider->setObjectName(QStringLiteral("TopDivider"));
        divider->setFixedSize(1, 20);
        tb->addSpacing(6);
        tb->addWidget(divider);
        tb->addSpacing(6);

        m_modeTabs = new ModeTabBar(topBar);
        m_modeTabs->setFixedWidth(232);
        connect(m_modeTabs, &ModeTabBar::currentModeChanged,
                this, &PlayerWindow::setMode);
        tb->addWidget(m_modeTabs);
    }

    tb->addStretch(1);

    // ---- 顶栏功能图标：细线单色，随主题变色，hover 变主题蓝 ----
    auto mkGlyphIcon = [](icons::Glyph g, int sz, const QColor &normal,
                          const QColor &active) {
        QIcon ic;
        ic.addPixmap(icons::glyph(g, normal, sz), QIcon::Normal, QIcon::Off);
        ic.addPixmap(icons::glyph(g, active, sz), QIcon::Active, QIcon::Off);
        return ic;
    };

    // 日间 / 夜间切换（夜间时显示太阳，日间时显示月亮）
    auto *themeBtn = new QToolButton(topBar);
    themeBtn->setObjectName(QStringLiteral("IconBtn"));
    themeBtn->setIconSize(QSize(18, 18));
    themeBtn->setCursor(Qt::PointingHandCursor);
    themeBtn->setToolTip(tr("切换日间 / 夜间模式"));
    auto refreshThemeIcon = [themeBtn, mkGlyphIcon]() {
        const ThemeTokens &t = ThemeManager::instance().tokens();
        const bool dark = ThemeManager::instance().presetName() == QLatin1String("dark");
        themeBtn->setIcon(mkGlyphIcon(dark ? icons::Sun : icons::Moon, 18, t.text2, t.accent));
    };
    refreshThemeIcon();
    connect(themeBtn, &QToolButton::clicked, this, [this]() {
        const QString cur = ThemeManager::instance().presetName();
        const QString next = (cur == QLatin1String("dark")) ? QStringLiteral("light")
                                                            : QStringLiteral("dark");
        ThemeManager::instance().setPreset(next);
        SessionManager::instance().setTheme(next);
    });
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged,
            themeBtn, refreshThemeIcon);
    tb->addWidget(themeBtn);
    tb->addSpacing(2);

    // 系统设置（齿轮细线图标）
    auto *settingsBtn = new QToolButton(topBar);
    settingsBtn->setObjectName(QStringLiteral("IconBtn"));
    settingsBtn->setIconSize(QSize(18, 18));
    settingsBtn->setCursor(Qt::PointingHandCursor);
    settingsBtn->setToolTip(tr("系统设置"));
    auto refreshSettingsIcon = [settingsBtn, mkGlyphIcon]() {
        const ThemeTokens &t = ThemeManager::instance().tokens();
        settingsBtn->setIcon(mkGlyphIcon(icons::Gear, 18, t.text2, t.accent));
    };
    refreshSettingsIcon();
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged,
            settingsBtn, refreshSettingsIcon);
    connect(settingsBtn, &QToolButton::clicked, this, &PlayerWindow::openSettings);
    tb->addWidget(settingsBtn);

    tb->addSpacing(8);

    // 当前用户胶囊（绿点 + 用户名，点击展开退出登录）
    auto *userBtn = new QToolButton(topBar);
    userBtn->setObjectName(QStringLiteral("UserBtn"));
    userBtn->setText(m_session.username.isEmpty() ? QStringLiteral("user")
                                                   : m_session.username);
    userBtn->setIcon(QIcon(icons::dot(ThemeManager::instance().tokens().success, 8)));
    userBtn->setIconSize(QSize(8, 8));
    userBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    userBtn->setFixedHeight(30);
    userBtn->setCursor(Qt::PointingHandCursor);
    userBtn->setPopupMode(QToolButton::InstantPopup);
    auto *userMenu = new QMenu(userBtn);
    auto *logoutAct = userMenu->addAction(tr("退出登录"));
    connect(logoutAct, &QAction::triggered, this, [this]() {
        if (m_grid) m_grid->stopAll();
        emit logoutRequested();
    });
    userBtn->setMenu(userMenu);
    tb->addWidget(userBtn);

    tb->addSpacing(6);

    // ---- 窗口控制：最小化 / 最大化-还原 / 关闭 ----
    auto makeWinBtn = [&](icons::Glyph g, const QString &tip, const char *name,
                          const QColor &active) {
        auto *b = new QToolButton(topBar);
        b->setObjectName(QString::fromLatin1(name));
        const ThemeTokens &t = ThemeManager::instance().tokens();
        QIcon ic;
        ic.addPixmap(icons::glyph(g, t.text2, 14), QIcon::Normal, QIcon::Off);
        ic.addPixmap(icons::glyph(g, active, 14), QIcon::Active, QIcon::Off);
        b->setIcon(ic);
        b->setIconSize(QSize(14, 14));
        b->setFixedSize(34, 30);
        b->setCursor(Qt::PointingHandCursor);
        b->setToolTip(tip);
        return b;
    };
    auto *minBtn = makeWinBtn(icons::WinMin, tr("最小化"), "WinBtn", ThemeManager::instance().tokens().text2);
    auto *maxBtn = makeWinBtn(icons::WinMax, tr("最大化"), "WinBtn", ThemeManager::instance().tokens().text2);
    auto *closeBtn = makeWinBtn(icons::Close, tr("关闭"), "WinClose", QColor(Qt::white));
    m_maxBtn = maxBtn;

    connect(minBtn, &QToolButton::clicked, this, &QWidget::showMinimized);
    connect(maxBtn, &QToolButton::clicked, this, &PlayerWindow::toggleMaximize);
    connect(closeBtn, &QToolButton::clicked, this, &QWidget::close);
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, [this, minBtn, maxBtn,
                                                                          closeBtn]() {
        updateWindowButtons();
        const ThemeTokens &t = ThemeManager::instance().tokens();
        QIcon mi;
        mi.addPixmap(icons::glyph(icons::WinMin, t.text2, 14), QIcon::Normal, QIcon::Off);
        mi.addPixmap(icons::glyph(icons::WinMin, t.text2, 14), QIcon::Active, QIcon::Off);
        minBtn->setIcon(mi);
        QIcon ci;
        ci.addPixmap(icons::glyph(icons::Close, t.text2, 14), QIcon::Normal, QIcon::Off);
        ci.addPixmap(icons::glyph(icons::Close, QColor(Qt::white), 14), QIcon::Active, QIcon::Off);
        closeBtn->setIcon(ci);
    });

    tb->addSpacing(4);
    tb->addWidget(minBtn);
    tb->addWidget(maxBtn);
    tb->addWidget(closeBtn);

    rootLay->addWidget(topBar);

    // ---------------- Body: 3 columns ----------------
    auto *body = new QWidget(root);
    auto *bodyLay = new QHBoxLayout(body);
    bodyLay->setContentsMargins(0, 0, 0, 0);
    bodyLay->setSpacing(0);

    // ===== 左：组织目录（回放模式额外显示查询条件） =====
    auto *leftCol = new QWidget(body);
    leftCol->setObjectName(QStringLiteral("LeftSidebar"));
    leftCol->setMinimumWidth(260);
    leftCol->setMaximumWidth(360);
    auto *leftLay = new QVBoxLayout(leftCol);
    leftLay->setContentsMargins(0, 0, 0, 0);
    leftLay->setSpacing(0);

    // 一级模式 Tab 已上移到顶栏（方案二）；左栏专注做设备选源目录。

    // 回放查询条件（默认隐藏，进入回放模式显示）
    m_pbFilter = new QWidget(leftCol);
    m_pbFilter->setObjectName(QStringLiteral("PlaybackFilter"));
    {
        auto *pfLay = new QVBoxLayout(m_pbFilter);
        pfLay->setContentsMargins(10, 10, 10, 8);
        pfLay->setSpacing(6);

        // 快捷日期：今天 / 昨天 / 前天 / 自定义（自定义=不预置日期，由日期控件选择）。
        auto *dayRow = new QHBoxLayout;
        dayRow->setSpacing(6);
        m_pbDayGroup = new QButtonGroup(m_pbFilter);
        m_pbDayGroup->setExclusive(true);
        static const char *kDayChips[] = { "今天", "昨天", "前天", "自定义" };
        for (int i = 0; i < 4; ++i) {
            auto *chip = new QToolButton(m_pbFilter);
            chip->setObjectName(QStringLiteral("PlaybackChip"));
            chip->setText(tr(kDayChips[i]));
            chip->setCheckable(true);
            chip->setCursor(Qt::PointingHandCursor);
            chip->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
            m_pbDayGroup->addButton(chip, i);
            dayRow->addWidget(chip);
        }
        m_pbDayGroup->button(0)->setChecked(true);
        pfLay->addLayout(dayRow);

        auto *dateRow = new QHBoxLayout;
        auto *dLbl = new QLabel(tr("查询日期"), m_pbFilter);
        dLbl->setObjectName(QStringLiteral("PlaybackFilterLabel"));
        m_pbDate = new QDateEdit(QDate::currentDate(), m_pbFilter);
        m_pbDate->setObjectName(QStringLiteral("PlaybackDateEdit"));
        m_pbDate->setCalendarPopup(true);
        m_pbDate->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
        dateRow->addWidget(dLbl);
        dateRow->addWidget(m_pbDate, 1);
        pfLay->addLayout(dateRow);

        // 快捷日期点选：设置日期后若已选通道，立即检索；未选通道只改日期，
        // 等用户点「录像查询」。设日期时屏蔽 dateChanged，避免刚选中的 chip 被回落成「自定义」。
        connect(m_pbDayGroup, QOverload<int>::of(&QButtonGroup::buttonClicked),
                this, [this](int id) {
            if (id < 3) {
                const QSignalBlocker blockDate(m_pbDate);
                m_pbDate->setDate(QDate::currentDate().addDays(-id));
            }
            if (m_pbChannel.isValid()) {
                queryPlaybackDay();
            }
        });
        // 手动改日期 → 快捷态回落到「自定义」，选中状态不撒谎。
        connect(m_pbDate, &QDateEdit::dateChanged, this, [this]() {
            if (m_pbDayGroup && m_pbDayGroup->checkedId() != 3) {
                if (QAbstractButton *custom = m_pbDayGroup->button(3)) {
                    custom->setChecked(true);
                }
            }
        });

        auto *timeRow = new QHBoxLayout;
        timeRow->setSpacing(6);
        auto *tLbl = new QLabel(tr("时段范围"), m_pbFilter);
        tLbl->setObjectName(QStringLiteral("PlaybackFilterLabel"));
        m_pbTimeStart = new QTimeEdit(QTime(0, 0), m_pbFilter);
        m_pbTimeEnd = new QTimeEdit(QTime(23, 59), m_pbFilter);
        const QList<QTimeEdit *> timeEdits = { m_pbTimeStart, m_pbTimeEnd };
        for (QTimeEdit *te : timeEdits) {
            te->setObjectName(QStringLiteral("PlaybackTimeEdit"));
            te->setDisplayFormat(QStringLiteral("HH:mm"));
            te->setButtonSymbols(QAbstractSpinBox::NoButtons);
            te->setAlignment(Qt::AlignCenter);
        }
        auto *dash = new QLabel(QStringLiteral("—"), m_pbFilter);
        dash->setObjectName(QStringLiteral("PlaybackFilterLabel"));
        timeRow->addWidget(tLbl);
        timeRow->addWidget(m_pbTimeStart, 1);
        timeRow->addWidget(dash);
        timeRow->addWidget(m_pbTimeEnd, 1);
        pfLay->addLayout(timeRow);

        m_pbQueryBtn = new QPushButton(tr("录像查询"), m_pbFilter);
        m_pbQueryBtn->setObjectName(QStringLiteral("PrimaryButton"));
        m_pbQueryBtn->setCursor(Qt::PointingHandCursor);
        m_pbQueryBtn->setEnabled(false);   // 选中通道后由 updatePbQueryButton() 启用
        connect(m_pbQueryBtn, &QPushButton::clicked, this, &PlayerWindow::queryPlaybackDay);
        pfLay->addWidget(m_pbQueryBtn);
    }
    m_pbFilter->setVisible(false);

    m_tree = new DeviceTreeView(leftCol);
    connect(m_tree, &DeviceTreeView::currentGroupChanged,
            this, &PlayerWindow::onGroupChanged);
    leftLay->addWidget(m_tree, 1);

    // 回放检索抽屉放在左栏最底部（资源树下方），实时模式隐藏。
    leftLay->addWidget(m_pbFilter);

    // ===== 中：实时预览页 =====
    auto *livePage = new QWidget(body);
    auto *centerLay = new QVBoxLayout(livePage);
    centerLay->setContentsMargins(0, 0, 0, 0);
    centerLay->setSpacing(0);

    auto *layoutBar = new QWidget(livePage);
    layoutBar->setObjectName(QStringLiteral("LayoutBar"));
    layoutBar->setFixedHeight(42);
    auto *lb = new QHBoxLayout(layoutBar);
    lb->setContentsMargins(12, 0, 12, 0);
    lb->setSpacing(8);

    m_layoutGroup = new QButtonGroup(this);
    m_layoutGroup->setExclusive(true);
    // Split-layout pictograms instead of bare numbers: a 20 px grid silhouette
    // per option reads at a glance and stays legible when the bar is compact.
    static const icons::Glyph kLayoutGlyphs[] = {
        icons::Layout1, icons::Layout2x2, icons::Layout3x3,
        icons::Layout4x4, icons::Layout1p5
    };
    QList<QToolButton *> layoutBtns;
    static const char *kLayoutHints[] = {
        "单屏", "4 分屏", "9 分屏", "16 分屏", "1+5 分屏"
    };
    for (int i = 0; i < 5; ++i) {
        auto *b = new QToolButton(layoutBar);
        b->setObjectName(QStringLiteral("LayoutBtn"));
        b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
        b->setToolButtonStyle(Qt::ToolButtonIconOnly);
        b->setIconSize(QSize(20, 20));
        // Hover shows the split count briefly, then auto-hides (handled in
        // eventFilter). A persistent tooltip felt noisy over the icons.
        b->setProperty("layoutHint", tr(kLayoutHints[i]));
        b->installEventFilter(this);
        layoutBtns.append(b);
        m_layoutGroup->addButton(b, i);
        lb->addWidget(b);
    }
    auto refreshLayoutIcons = [layoutBtns]() {
        const ThemeTokens &t = ThemeManager::instance().tokens();
        for (int i = 0; i < layoutBtns.size(); ++i) {
            QIcon ic;
            ic.addPixmap(icons::glyph(kLayoutGlyphs[i], t.text2, 20), QIcon::Normal, QIcon::Off);
            ic.addPixmap(icons::glyph(kLayoutGlyphs[i], t.accent, 20), QIcon::Normal, QIcon::On);
            layoutBtns[i]->setIcon(ic);
        }
    };
    refreshLayoutIcons();
    connect(&ThemeManager::instance(), &ThemeManager::themeChanged, this, refreshLayoutIcons);
    if (auto *b = m_layoutGroup->button(2)) b->setChecked(true);  // default 3x3
    connect(m_layoutGroup, QOverload<int>::of(&QButtonGroup::buttonClicked),
            this, &PlayerWindow::onLayoutButtonClicked);
    lb->addStretch(1);

    m_grid = new VideoGrid(livePage);
    centerLay->addWidget(layoutBar);
    centerLay->addWidget(m_grid, 1);

    // 画布底栏：全局抓拍 / 全部关闭 / 画布全屏（按 HTML footer 样式）
    {
        auto *liveBottom = new QWidget(livePage);
        m_liveBottom = liveBottom;
        liveBottom->setObjectName(QStringLiteral("LayoutBar"));
        liveBottom->setFixedHeight(36);
        auto *lo = new QHBoxLayout(liveBottom);
        lo->setContentsMargins(12, 0, 12, 0);
        lo->setSpacing(4);

        auto mkFooter = [&](icons::Glyph g, const QString &text, const char *role) {
            auto *b = new QToolButton(liveBottom);
            b->setObjectName(QStringLiteral("FooterBtn"));
            b->setText(text);
            b->setIconSize(QSize(14, 14));
            b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            b->setCursor(Qt::PointingHandCursor);
            const bool isClose = role && QLatin1String(role) == QLatin1String("close");
            if (role) {
                b->setProperty("role", QString::fromLatin1(role));
            }
            auto refresh = [b, g, isClose]() {
                const ThemeTokens &t = ThemeManager::instance().tokens();
                const QColor active = isClose ? QColor(Qt::white) : t.accent;
                QIcon ic;
                ic.addPixmap(icons::glyph(g, t.text2, 14), QIcon::Normal, QIcon::Off);
                ic.addPixmap(icons::glyph(g, active, 14), QIcon::Active, QIcon::Off);
                b->setIcon(ic);
            };
            refresh();
            connect(&ThemeManager::instance(), &ThemeManager::themeChanged, b, refresh);
            lo->addWidget(b);
            return b;
        };
        m_globalSnapBtn = mkFooter(icons::Snapshot, tr("全局抓拍"), nullptr);
        connect(m_globalSnapBtn, &QToolButton::clicked, this, &PlayerWindow::onGlobalSnapshot);

        // 全局录制：样式与「全局抓拍」一致（图标 + 文字），录制中才转警示红。
        m_recordBtn = new QToolButton(liveBottom);
        m_recordBtn->setObjectName(QStringLiteral("FooterBtn"));
        m_recordBtn->setProperty("role", QStringLiteral("record"));
        m_recordBtn->setText(tr("全局录制"));
        m_recordBtn->setIconSize(QSize(14, 14));
        m_recordBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        m_recordBtn->setCursor(Qt::PointingHandCursor);
        m_recordBtn->setCheckable(true);
        auto refreshRec = [this]() {
            const ThemeTokens &t = ThemeManager::instance().tokens();
            QIcon ic;
            ic.addPixmap(icons::glyph(icons::GlobalRecord, t.text2, 14), QIcon::Normal, QIcon::Off);
            ic.addPixmap(icons::glyph(icons::GlobalRecord, t.accent, 14), QIcon::Active, QIcon::Off);
            ic.addPixmap(icons::glyph(icons::GlobalRecord, t.danger, 14), QIcon::Normal, QIcon::On);
            ic.addPixmap(icons::glyph(icons::GlobalRecord, t.danger, 14), QIcon::Active, QIcon::On);
            if (m_recordBtn) m_recordBtn->setIcon(ic);
        };
        refreshRec();
        connect(&ThemeManager::instance(), &ThemeManager::themeChanged, m_recordBtn, refreshRec);
        connect(m_recordBtn, &QToolButton::clicked, this, &PlayerWindow::toggleRecord);
        lo->addWidget(m_recordBtn);

        m_globalCloseBtn = mkFooter(icons::CloseAlt, tr("全部关闭"), "close");
        connect(m_globalCloseBtn, &QToolButton::clicked, this, &PlayerWindow::onCloseAll);

        lo->addStretch(1);
        // 状态提示文字固定在底栏右端（原「画布全屏」按钮腾出的位置）。
        m_liveStatusLabel = new QLabel(liveBottom);
        lo->addWidget(m_liveStatusLabel);
        centerLay->addWidget(liveBottom);
    }

    // ===== 中：录像回放页 =====
    auto *pbPage = new QWidget(body);
    auto *pl = new QVBoxLayout(pbPage);
    pl->setContentsMargins(0, 0, 0, 0);
    pl->setSpacing(0);
    {
        auto *pbBar = new QWidget(pbPage);
        m_pbBar = pbBar;
        pbBar->setObjectName(QStringLiteral("LayoutBar"));
        pbBar->setFixedHeight(42);
        auto *pbl = new QHBoxLayout(pbBar);
        pbl->setContentsMargins(12, 0, 12, 0);
        pbl->setSpacing(8);
        // 回放布局：与预览同样式的图标按钮；目前只保留单画面占位
        // （每路录像计划/时间独立，4 路同步待后续需要再加）。
        auto *oneBtn = new QToolButton(pbBar);
        oneBtn->setObjectName(QStringLiteral("LayoutBtn"));
        oneBtn->setCheckable(true);
        oneBtn->setChecked(true);
        oneBtn->setCursor(Qt::PointingHandCursor);
        oneBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);
        oneBtn->setIconSize(QSize(20, 20));
        {
            const ThemeTokens &t = ThemeManager::instance().tokens();
            QIcon ic;
            ic.addPixmap(icons::glyph(icons::Layout1, t.text2, 20), QIcon::Normal, QIcon::Off);
            ic.addPixmap(icons::glyph(icons::Layout1, t.accent, 20), QIcon::Normal, QIcon::On);
            oneBtn->setIcon(ic);
        }
        oneBtn->setToolTip(tr("单画面回放"));
        oneBtn->setProperty("layoutHint", tr("单画面"));
        oneBtn->installEventFilter(this);
        connect(oneBtn, &QToolButton::clicked, this, [this]() {
            if (m_pbGrid) m_pbGrid->setLayoutKind(VideoGrid::L1x1);
        });
        pbl->addWidget(oneBtn);
        pbl->addStretch(1);
        m_pbStatusLabel = new QLabel(pbBar);
        pbl->addWidget(m_pbStatusLabel);
        pl->addWidget(pbBar);

        m_pbGrid = new VideoGrid(pbPage);
        m_pbGrid->setLayoutKind(VideoGrid::L1x1);
        pl->addWidget(m_pbGrid, 1);

        // 时间轴容器：控制条 + 可拖拽时间轴
        auto *tlBox = new QWidget(pbPage);
        tlBox->setObjectName(QStringLiteral("TimelineBar"));
        auto *tlLay = new QVBoxLayout(tlBox);
        tlLay->setContentsMargins(0, 0, 0, 0);
        tlLay->setSpacing(0);
        auto *ctrl = new QWidget(tlBox);
        ctrl->setObjectName(QStringLiteral("LayoutBar"));
        ctrl->setFixedHeight(40);
        auto *cl = new QHBoxLayout(ctrl);
        cl->setContentsMargins(14, 0, 14, 0);
        cl->setSpacing(8);
        // 控制条（按 HTML 回放样式）：圆形播放键 · 时间 · 倍速
        m_pbPlayBtn = new QToolButton(ctrl);
        m_pbPlayBtn->setObjectName(QStringLiteral("PlayRound"));
        m_pbPlayBtn->setCheckable(true);
        m_pbPlayBtn->setCursor(Qt::PointingHandCursor);
        m_pbPlayBtn->setFixedSize(30, 30);
        m_pbPlayBtn->setIconSize(QSize(16, 16));
        connect(m_pbPlayBtn, &QToolButton::clicked, this, &PlayerWindow::onPbPlayPause);
        connect(m_pbPlayBtn, &QToolButton::toggled, this, &PlayerWindow::refreshPbPlayIcon);
        cl->addWidget(m_pbPlayBtn);

        m_pbTimeLabel = new QLabel(QStringLiteral("---- --:--:--"), ctrl);
        m_pbTimeLabel->setObjectName(QStringLiteral("TimeDisplay"));
        cl->addWidget(m_pbTimeLabel);
        cl->addStretch(1);

        auto *speed = new QComboBox(ctrl);
        speed->setObjectName(QStringLiteral("SpeedPill"));
        speed->addItems({QStringLiteral("0.5x"), QStringLiteral("1.0x"),
                         QStringLiteral("2.0x"), QStringLiteral("4.0x"),
                         QStringLiteral("8.0x")});
        speed->setCurrentIndex(1);
        speed->setToolTip(tr("回放倍速"));
        connect(speed, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
                [this, speed](int idx) {
                    const double rate = speed->itemData(idx, Qt::UserRole)
                                            .toDouble();
                    if (VideoTile *t = m_pbGrid ? m_pbGrid->activeTile() : nullptr) {
                        if (IMediaPlayer *p = t->player()) {
                            p->setSpeed(rate > 0 ? rate : 1.0);
                        }
                    }
                });
        for (int i = 0; i < speed->count(); ++i) {
            speed->setItemData(i, speed->itemText(i).remove(QStringLiteral("x")).toDouble(),
                               Qt::UserRole);
        }
        cl->addWidget(speed);
        refreshPbPlayIcon();
        tlLay->addWidget(ctrl);
        m_pbTimeline = new PlaybackTimeline(tlBox);
        connect(m_pbTimeline, &PlaybackTimeline::seekRequested,
                this, &PlayerWindow::onPbSeek);
        tlLay->addWidget(m_pbTimeline);
        m_pbTimer = new QTimer(this);
        m_pbTimer->setInterval(500);
        connect(m_pbTimer, &QTimer::timeout, this, &PlayerWindow::onPbTick);
        pl->addWidget(tlBox);
    }

    // ===== 中央堆叠：实时(0) / 回放(1) =====
    auto *centerStack = new QStackedWidget(body);
    m_centerStack = centerStack;
    centerStack->addWidget(livePage);
    centerStack->addWidget(pbPage);

    m_ptz = new PtzPanel(body);
    m_ptz->setMinimumWidth(220);
    m_ptz->setMaximumWidth(360);

    // ===== 右：实时模式——云台面板（样本列表已移除；顶栏含收起按钮） =====
    auto *liveRight = new QWidget(body);
    m_liveRight = liveRight;
    liveRight->setObjectName(QStringLiteral("RightSidebar"));
    liveRight->setMinimumWidth(280);
    liveRight->setMaximumWidth(380);
    {
        auto *lrLay = new QVBoxLayout(liveRight);
        lrLay->setContentsMargins(0, 0, 0, 0);
        lrLay->setSpacing(0);
        // 不再设置标题表头：收起/展开由右侧边缘的箭头细条完成（见 m_dockReopen）。
        lrLay->addWidget(m_ptz, 1);
    }

    // ===== 右：回放模式——录像片段列表 =====
    auto *pbRight = new QWidget(body);
    pbRight->setObjectName(QStringLiteral("RightSidebar"));
    {
        auto *prl = new QVBoxLayout(pbRight);
        prl->setContentsMargins(0, 0, 0, 0);
        prl->setSpacing(0);
        // 不再设置标题表头：收起/展开由右侧边缘的箭头细条完成（见 m_dockReopen）。

        auto *pbBody = new QWidget(pbRight);
        auto *pbBodyLay = new QVBoxLayout(pbBody);
        pbBodyLay->setContentsMargins(12, 12, 12, 12);
        pbBodyLay->setSpacing(8);
        auto *segScroll = new QScrollArea(pbBody);
        segScroll->setObjectName(QStringLiteral("SampleScroll"));
        segScroll->setWidgetResizable(true);
        segScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        segScroll->setFrameShape(QFrame::NoFrame);
        auto *segHost = new QWidget(segScroll);
        segHost->setObjectName(QStringLiteral("SampleListHost"));
        m_pbSegLay = new QVBoxLayout(segHost);
        m_pbSegLay->setContentsMargins(0, 0, 4, 0);
        m_pbSegLay->setSpacing(6);
        m_pbSegLay->addStretch(1);
        segScroll->setWidget(segHost);
        pbBodyLay->addWidget(segScroll, 1);
        prl->addWidget(pbBody, 1);
    }

    // 右侧上下文堆叠：实时(0=云台) / 回放(1=片段列表)
    auto *rightStack = new QStackedWidget(body);
    m_rightStack = rightStack;
    rightStack->setMinimumWidth(280);
    rightStack->setMaximumWidth(380);
    rightStack->addWidget(m_liveRight);
    rightStack->addWidget(pbRight);

    // 右侧边缘的箭头细条：常驻显示，箭头方向随面板开合翻转，点击切换收起/展开。
    m_dockReopen = new DockStripButton(body);
    m_dockReopen->setObjectName(QStringLiteral("DockReopen"));
    m_dockReopen->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_dockReopen->setIcon(QIcon(icons::chevron(false,
                                               ThemeManager::instance().tokens().text2, 16)));
    m_dockReopen->setIconSize(QSize(16, 16));
    m_dockReopen->setCursor(Qt::PointingHandCursor);
    m_dockReopen->setToolTip(tr("展开面板"));
    m_dockReopen->setFixedWidth(36);
    connect(m_dockReopen, &QToolButton::clicked, this, [this]() {
        if (m_dockCollapsed) {
            expandToolDock();
        } else {
            collapseToolDock();
        }
    });

    auto *splitter = new QSplitter(Qt::Horizontal, body);
    splitter->setObjectName(QStringLiteral("BodySplitter"));
    splitter->setHandleWidth(1);
    splitter->addWidget(leftCol);
    splitter->addWidget(m_centerStack);
    splitter->addWidget(m_rightStack);
    splitter->addWidget(m_dockReopen);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    splitter->setStretchFactor(2, 0);
    splitter->setStretchFactor(3, 0);
    // Size the columns relative to the real width so narrow laptops don't get a
    // 1440-wide splitter squeezed into a 1100-wide window.
    {
        const int availW = qMax(720, width());
        const int left = qBound(260, int(availW * 0.205), 340);
        const int right = qBound(280, int(availW * 0.205), 340);
        const int mid = qMax(320, availW - left - right);
        splitter->setSizes({left, mid, right, 0});
    }
    m_bodySplitter = splitter;
    // Default: right (PTZ) dock collapsed so the video grid gets maximum width.
    setDockCollapsed(true);

    bodyLay->addWidget(splitter);
    rootLay->addWidget(body, 1);

    // ---------------- Status feedback ----------------
    // Transient messages are written into the right end of each canvas footer
    // bar (no floating overlay, so nothing covers the tiles or their borders).
    m_toast = new Toast(this);
    m_toast->addTarget(m_liveStatusLabel);
    m_toast->addTarget(m_pbStatusLabel);

    // ---------------- Wiring ----------------
    connect(m_tree, &DeviceTreeView::channelActivated, this, &PlayerWindow::onChannelActivated);
    // 单击通道 = 选中「回放检索对象」（两种模式一致）：记录 m_pbChannel 并刷新
    // 「录像查询」按钮可用态，保证切换回放页时树高亮、按钮、目标三者对齐。
    // 预览模式下单击仍只选中、不播放（双击才播放）。
    connect(m_tree, &DeviceTreeView::channelClicked, this,
            [this](const zp::ChannelRef &ch, const QString &name, bool ptz) {
        if (!ch.isValid()) {
            return;
        }
        m_channelNames.insert(ch.key(), name);
        m_channelPtz.insert(ch.key(), ptz);
        m_pbChannel = ch;
        if (m_pbDate) {
            m_pbDayStart = QDateTime(m_pbDate->date(), QTime(0, 0, 0)).toMSecsSinceEpoch();
            m_pbDayEnd = m_pbDayStart + 24LL * 3600 * 1000;
            if (m_pbTimeline) m_pbTimeline->setDay(m_pbDayStart, m_pbDayEnd);
        }
        updatePbQueryButton();
        if (m_mode == 1) {
            // 回放页：提示点「录像查询」拉取该通道片段（不自动预查）。
            showPbEmptyState(tr("选择日期后点击「录像查询」查看该通道的录像片段"),
                             QString());
        }
    });
    connect(m_tree, &DeviceTreeView::childrenNeeded, this, [this](const QString &parentId) {
        m_api->fetchChildren(parentId);
    });

    connect(m_grid, &VideoGrid::activeChannelChanged, this, &PlayerWindow::onActiveChannelChanged);
    // Channels dragged from the tree onto a pane: the grid already reserved the
    // target slot; we only need to start the platform play session (the URL then
    // flows back through onPlayStarted -> openStream into that pane).
    connect(m_grid, &VideoGrid::streamDropRequested, this,
            [this](const zp::ChannelRef &ch, const QString &name, bool ptzCapable) {
                m_channelNames.insert(ch.key(), name);
                m_channelPtz.insert(ch.key(), ptzCapable);
                m_api->startPlay(ch);
            });
    connect(m_grid, &VideoGrid::tilePlaybackStateChanged, this,
            [this](const zp::ChannelRef &ch, bool) {
                if (ch == m_active) {
                    updatePtzPanel();
                }
            });
    connect(m_grid, &VideoGrid::retryRequested, this, &PlayerWindow::onRetryRequested);
    connect(m_grid, &VideoGrid::maximizeRequested, this, &PlayerWindow::onMaximizeRequested);
    connect(m_grid, &VideoGrid::snapshotTaken, this,
            [this](const zp::ChannelRef &, const QString &path, bool ok) {
        if (ok) {
            toastSuccess(tr("已抓图：%1").arg(path));
        } else {
            toastError(tr("抓图失败"));
        }
    });
    connect(m_grid, &VideoGrid::streamClosed, this, [this](const zp::ChannelRef &ch) {
        m_api->stopPlay(ch);
    });
    connect(m_grid, &VideoGrid::layoutChanged, this, [this](int index) {
        SessionManager::instance().setLastLayout(index);
        setActiveLayoutButton(index);
    });

    connect(m_ptz, &PtzPanel::commandIssued, this, &PlayerWindow::onPtzCommand);
    connect(m_ptz, &PtzPanel::presetQuery, this, [this](const zp::ChannelRef &ch) {
        m_api->queryPresets(ch);
    });
    connect(m_ptz, &PtzPanel::presetCall, this, [this](const zp::ChannelRef &ch, int id) {
        m_api->callPreset(ch, id);
    });
    connect(m_ptz, &PtzPanel::presetAdd, this, [this](const zp::ChannelRef &ch, int id) {
        m_api->addPreset(ch, id);
    });
    connect(m_ptz, &PtzPanel::presetDelete, this, [this](const zp::ChannelRef &ch, int id) {
        m_api->deletePreset(ch, id);
    });
    connect(m_api, &IPlatformApi::presetsReady, m_ptz, [this](const zp::ChannelRef &ch,
                                                             const QList<zp::PresetInfo> &list) {
        if (ch.key() == m_active.key()) {
            m_ptz->setPresets(list);
        }
    });

    m_toast->setPersistentText(tr("已登录：%1").arg(m_session.username));
}

void PlayerWindow::openSettings()
{
    SettingsDialog dlg(ThemeManager::instance().presetName(), this);
    const QString settingsPage = qEnvironmentVariable("ZP_SETTINGS");
    if (settingsPage == QLatin1String("about")) {
        dlg.setPage(dlg.pageCount() - 1);   // dev: capture the about page headlessly
    } else {
        bool ok = false;
        const int idx = settingsPage.toInt(&ok);
        if (ok) {
            dlg.setPage(idx);               // dev: capture a specific page headlessly
        }
    }
    connect(&dlg, &SettingsDialog::videoSettingsChanged, this,
            [this](const VideoSettings &s) {
                if (m_grid) m_grid->setVideoSettings(s);
            });
    connect(&dlg, &SettingsDialog::themeChanged, this, [this](const QString &name) {
        ThemeManager::instance().setPreset(name);
        SessionManager::instance().setTheme(name);
    });
    dlg.exec();
}

// Apply the right dock's open/closed visual state (splitter sizes + visibility).
void PlayerWindow::setDockCollapsed(bool collapsed)
{
    if (!m_bodySplitter || !m_rightStack || !m_dockReopen) {
        return;
    }
    const QList<int> sz = m_bodySplitter->sizes();
    const int stripW = 36;   // 右侧边缘箭头细条常驻宽度
    if (collapsed) {
        if (sz.size() == 4 && sz.at(2) > 0) {
            m_dockWidth = sz.at(2);
        }
        m_dockCollapsed = true;
        m_bodySplitter->setSizes({sz.value(0, 280), sz.value(1, 840), 0, stripW});
        m_rightStack->hide();
    } else {
        m_dockCollapsed = false;
        const int target = qBound(240, m_dockWidth, 380);
        const int middle = qMax(0, sz.value(1, 840) + sz.value(2, 0) - target);
        m_bodySplitter->setSizes({sz.value(0, 280), middle, target, stripW});
        m_rightStack->show();
    }
    // 细条始终可见，箭头指向反映当前状态：收起时 ‹（展开），展开时 ›（收起）。
    m_dockReopen->show();
    m_dockReopen->setIcon(QIcon(icons::chevron(!collapsed,
                                               ThemeManager::instance().tokens().text2, 16)));
    m_dockReopen->setToolTip(collapsed ? tr("展开面板") : tr("收起面板"));
}

void PlayerWindow::collapseToolDock()
{
    if (m_dockCollapsed) {
        return;
    }
    if (m_mode == 0) {
        m_liveDockCollapsed = true;   // remember the user's live-mode preference
    } else {
        m_pbDockCollapsed = true;     // remember the user's playback preference
    }
    setDockCollapsed(true);
}

void PlayerWindow::expandToolDock()
{
    if (!m_dockCollapsed) {
        return;
    }
    if (m_mode == 0) {
        m_liveDockCollapsed = false;  // user explicitly opened the live dock
    } else {
        m_pbDockCollapsed = false;    // user explicitly opened the clip dock
    }
    setDockCollapsed(false);
    // 约定：用户显式打开云台面板时才拉取预置位（双击起播不触发 PTZ 接口）。
    if (m_mode == 0 && m_ptz) {
        m_ptz->requestPresetsIfNeeded();
    }
}

// Resize the window once at startup so the live video grid lands on a 16:9 area.
// A square split (2x2 / 3x3 / 4x4) whose every cell is 16:9 has a 16:9 grid, so
// with the default "自适应(Fit)" aspect the picture fills with no letterbox bars.
void PlayerWindow::fitVideoAspect()
{
    if (m_mode != 0 || !m_grid) {
        return;
    }
    const int gw = m_grid->width();
    const int gh = m_grid->height();
    if (gw <= 0 || gh <= 0) {
        // Layout not settled yet — retry shortly, bounded.
        if (++m_fitTries < 40) {
            QTimer::singleShot(50, this, &PlayerWindow::fitVideoAspect);
        }
        return;
    }
    const int targetH = qRound(gw * 9.0 / 16.0);
    const int delta = targetH - gh;
    if (qAbs(delta) < 4) {
        return;
    }
    QRect avail = QRect(0, 0, 1440, 880);
    if (QScreen *scr = QGuiApplication::primaryScreen()) {
        avail = scr->availableGeometry();
    }
    const int newH = qBound(minimumHeight(), height() + delta, avail.height());
    if (newH == height()) {
        return;
    }
    resize(width(), newH);
    // Keep the window fully on-screen after growing.
    if (frameGeometry().bottom() > avail.bottom()) {
        move(x(), qMax(avail.top(), avail.bottom() - height()));
    }
}

void PlayerWindow::setActiveLayoutButton(int index)
{
    if (QAbstractButton *b = m_layoutGroup->button(index)) {
        b->setChecked(true);
    }
}

void PlayerWindow::toggleMaximize()
{
    if (isMaximized()) {
        setWindowState(windowState() & ~Qt::WindowMaximized);
    } else {
        m_restoreGeom = geometry();
        showMaximized();
    }
    updateWindowButtons();
}

void PlayerWindow::updateWindowButtons()
{
    if (!m_maxBtn) {
        return;
    }
    const ThemeTokens &t = ThemeManager::instance().tokens();
    QIcon ic;
    ic.addPixmap(icons::glyph(isMaximized() ? icons::WinRestore : icons::WinMax, t.text2, 14),
                 QIcon::Normal, QIcon::Off);
    ic.addPixmap(icons::glyph(isMaximized() ? icons::WinRestore : icons::WinMax, t.text2, 14),
                 QIcon::Active, QIcon::Off);
    m_maxBtn->setIcon(ic);
    m_maxBtn->setToolTip(isMaximized() ? tr("向下还原") : tr("最大化"));
}

void PlayerWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    if (m_sizeGrip) {
        m_sizeGrip->move(width() - m_sizeGrip->width() - 2,
                         height() - m_sizeGrip->height() - 2);
        m_sizeGrip->setVisible(!isMaximized());
        m_sizeGrip->raise();
    }
}

bool PlayerWindow::eventFilter(QObject *watched, QEvent *event)
{
    // Layout buttons: show the split count on hover for a moment, then let it
    // auto-hide after ~1.6 s even while the pointer stays on the button.
    if (auto *btn = qobject_cast<QToolButton *>(watched)) {
        const QVariant hint = btn->property("layoutHint");
        if (hint.isValid()) {
            if (event->type() == QEvent::Enter) {
                QToolTip::showText(btn->mapToGlobal(QPoint(btn->width() / 2,
                                                           btn->height() + 6)),
                                   hint.toString(), btn, QRect(), 1600);
            } else if (event->type() == QEvent::Leave) {
                QToolTip::hideText();
            }
        }
    }

    if (watched != m_topBar) {
        return QMainWindow::eventFilter(watched, event);
    }

    switch (event->type()) {
    case QEvent::MouseButtonPress: {
        auto *me = static_cast<QMouseEvent *>(event);
        if (me->button() != Qt::LeftButton) {
            break;
        }
        m_dragging = true;
        m_pressGlobal = me->globalPos();
        m_dragOffset = me->globalPos() - frameGeometry().topLeft();
        return true;
    }
    case QEvent::MouseButtonDblClick: {
        auto *me = static_cast<QMouseEvent *>(event);
        if (me->button() == Qt::LeftButton) {
            m_dragging = false;
            toggleMaximize();
            return true;
        }
        break;
    }
    case QEvent::MouseMove: {
        auto *me = static_cast<QMouseEvent *>(event);
        if (!m_dragging || !(me->buttons() & Qt::LeftButton)) {
            break;
        }
        const QPoint g = me->globalPos();
        if (isMaximized()) {
            // Dragging a maximized window first restores it, keeping the cursor
            // at the same relative spot along the title bar.
            if ((g - m_pressGlobal).manhattanLength() < QApplication::startDragDistance()) {
                return true;
            }
            const QRect ng = m_restoreGeom.isValid() ? m_restoreGeom
                                                     : QRect(QPoint(0, 0), size());
            const qreal rx = width() > 0 ? qreal(m_pressGlobal.x()) / width() : 0.5;
            const qreal ry = m_topBar ? qreal(m_pressGlobal.y() - frameGeometry().top())
                                            / qMax(1, m_topBar->height())
                                      : 0.5;
            setWindowState(windowState() & ~Qt::WindowMaximized);
            resize(ng.size());
            const QPoint tl(g.x() - int(ng.width() * rx),
                            g.y() - int(m_topBar ? m_topBar->height() * ry : 0));
            move(tl);
            m_dragOffset = g - tl;
            updateWindowButtons();
        } else {
            move(g - m_dragOffset);
        }
        return true;
    }
    case QEvent::MouseButtonRelease:
        m_dragging = false;
        break;
    default:
        break;
    }

    return QMainWindow::eventFilter(watched, event);
}

void PlayerWindow::onLayoutButtonClicked(int index)
{
    if (index < 0 || index >= 5) {
        return;
    }
    m_grid->setLayoutKind(kLayoutKinds[index]);
    toastInfo(tr("分屏布局：%1").arg(QLatin1String(kLayoutNames[index])));
}

void PlayerWindow::onChildrenReady(const QString &parentId, const QList<DeviceNode> &nodes)
{
    if (parentId.isEmpty()) {
        // The tree always shows a synthetic "根资源组" root, so an empty
        // catalog is still a navigable directory — no error toast needed.
        m_tree->setRootNodes(nodes);
    } else {
        m_tree->addChildren(parentId, nodes);
    }
}

void PlayerWindow::onChannelActivated(const ChannelRef &ch, const QString &name, bool ptzCapable,
                                      bool online)
{
    if (!ch.isValid()) {
        return;
    }
    m_channelNames.insert(ch.key(), name);
    m_channelPtz.insert(ch.key(), ptzCapable);

    // 回放模式：选中通道只记录回放对象，不自动查全部录像。
    // 查询由「录像查询」按钮 / 日期变更按需触发，避免切通道时全量预查拖慢界面。
    if (m_mode == 1) {
        m_pbChannel = ch;
        if (m_pbDate) {
            m_pbDayStart = QDateTime(m_pbDate->date(), QTime(0, 0, 0)).toMSecsSinceEpoch();
            m_pbDayEnd = m_pbDayStart + 24LL * 3600 * 1000;
            if (m_pbTimeline) m_pbTimeline->setDay(m_pbDayStart, m_pbDayEnd);
        }
        updatePbQueryButton();
        showPbEmptyState(tr("选择日期后点击「录像查询」查看该通道的录像片段"),
                         QString());
        return;
    }

    if (m_grid->contains(ch)) {
        // Already playing: just focus it.
        m_grid->focusChannel(ch);
        return;
    }

    // Live preview of an offline device can't pull a stream — bail out early.
    // (Recording playback above is intentionally left unguarded: an offline
    // device may still have recordings on the server.)
    if (!online) {
        toastInfo(tr("设备离线，无法预览：%1").arg(name));
        return;
    }

    m_pending = ch;
    m_pendingName = name;
    m_pendingPtz = ptzCapable;
    m_grid->showLoadingPlaceholder(ch, name);
    toastInfo(tr("正在取流：%1").arg(name));
    m_api->startPlay(ch);
}

void PlayerWindow::onPlayStarted(const ChannelRef &ch, const QUrl &url, const QString &transport)
{
    Q_UNUSED(transport)
    const QString name = m_channelNames.value(ch.key(), ch.channelId);
    const bool ptz = m_channelPtz.value(ch.key(), false);
    m_grid->openStream(ch, name, ptz, url);
}

void PlayerWindow::onStreamFailed(const ChannelRef &ch, const QString &message)
{
    m_grid->markFailed(ch, message);
    toastError(tr("播放失败：%1").arg(message));
}

void PlayerWindow::updatePtzPanel()
{
    // 云台面板不再是 Tab：不支持 PTZ 时面板内部显示内联说明并禁用控件。
    // 收起/展开由用户通过右侧细条控制，选通道不强制展开。
    Q_UNUSED(m_activePtzCapable);
}

void PlayerWindow::onActiveChannelChanged(const ChannelRef &ch, const QString &name, bool ptzCapable)
{
    m_active = ch;
    m_activePtzCapable = ptzCapable;
    m_ptz->setTarget(ch, name, ptzCapable);
    updatePtzPanel();
    // 面板已展开时切换通道：跟随当前通道按需拉取预置位（仍未在双击起播路径上）。
    if (m_mode == 0 && !m_dockCollapsed && m_ptz) {
        m_ptz->requestPresetsIfNeeded();
    }
    if (ch.isValid()) {
        setWindowTitle(QString::fromUtf8("Zeroo Client — %1").arg(name));
        m_toast->setPersistentText(tr("当前通道：%1  [%2/%3]").arg(name, ch.deviceId, ch.channelId));
    } else {
        setWindowTitle(QStringLiteral("Zeroo Client"));
    }
}

void PlayerWindow::onPtzCommand(const ChannelRef &ch, const PtzCommand &cmd)
{
    if (!ch.isValid()) {
        return;
    }
    m_api->ptzControl(ch, cmd);
}

void PlayerWindow::onPtzAcknowledged(const ChannelRef &, int, int)
{
    // Silent success; PTZ is fire-and-forget with immediate feedback.
}

void PlayerWindow::onMaximizeRequested(const ChannelRef &ch)
{
    // Toggle single view <-> previous split. VideoGrid emits layoutChanged for
    // both directions, which keeps the layout bar button in sync.
    m_grid->setSingleChannel(ch);
}

void PlayerWindow::onRetryRequested(const ChannelRef &ch)
{
    m_grid->markConnecting(ch);
    m_api->startPlay(ch);
}

void PlayerWindow::onSessionExpired()
{
    toastError(tr("登录已过期，请重新登录"));
    if (m_grid) m_grid->stopAll();
    emit logoutRequested();
}

void PlayerWindow::onError(const QString &scope, const QString &message)
{
    if (scope == QLatin1String("playback")) {
        // 查询失败不是严重错误：内容区给可重试空状态 + 状态栏轻提示。
        if (m_pbSegHeader) m_pbSegHeader->setText(tr("录像片段"));
        showPbEmptyState(tr("录像查询失败"), tr("请稍后点击「录像查询」重试"));
        toastInfo(tr("录像查询失败，请重试"));
        return;
    }
    if (scope == QLatin1String("ptz") || scope == QLatin1String("preset")) {
        // 能力/命令类提示：非阻塞，状态栏短暂显示后自动消失。
        toastInfo(message);
        return;
    }
    toastError(message);
}

void PlayerWindow::setMode(int mode)
{
    const bool switching = (m_mode != mode);
    m_mode = mode;
    // 快捷键（Ctrl+R）等外部入口切模式时，同步左栏一级 Tab 的选中态。
    if (m_modeTabs && m_modeTabs->currentIndex() != mode) {
        const QSignalBlocker blocker(m_modeTabs);
        m_modeTabs->setCurrentIndex(mode);
    }
    if (m_centerStack) m_centerStack->setCurrentIndex(mode);
    if (m_rightStack) m_rightStack->setCurrentIndex(mode);
    if (m_pbFilter) m_pbFilter->setVisible(mode == 1);

    if (switching) {
        // 实时预览与录像回放是两套独立业务，切换时清场：关闭两边所有播放窗口，
        // 取消目录树选中并滚回顶部，绝不把通道/高亮从一边带到另一边。
        // 顺序：先停回放（stopPlayback 仍需要 m_pbChannel），再清状态、关瓦片，最后清树。
        if (m_api && m_pbRecordId > 0) {
            m_api->stopPlayback(m_pbChannel, m_pbRecordId);
        }
        m_pbRecordId = 0;
        m_pbPlaying = false;
        if (m_pbTimer) m_pbTimer->stop();
        if (m_pbGrid) m_pbGrid->closeAll();
        if (m_grid) m_grid->closeAll();
        if (m_pbPlayBtn) { m_pbPlayBtn->setChecked(false); }
        if (m_pbTimeline) m_pbTimeline->setActiveSegment(0);
        m_pbChannel = ChannelRef();
        if (m_tree) m_tree->resetSelection();
        updatePbQueryButton();
    }

    if (mode == 1) {
        // 进入回放：总是从零开始，必须先在目录树里单击选一个通道，
        // 按钮才可用、才允许查询。
        if (m_pbSegHeader) m_pbSegHeader->setText(tr("录像片段"));
        showPbEmptyState(tr("请先在左侧选择要回放的通道"),
                         tr("在左侧目录点击一个通道后再查询"));
    }

    // 右栏：回放必须显示片段列表（展开）；实时恢复用户偏好（默认收起）。
    // 回放默认收起右侧「录像片段」栏（与云台一样可展开收起），实时预览用其记忆值。
    setDockCollapsed(mode == 1 ? m_pbDockCollapsed : m_liveDockCollapsed);
    // 用户此前把云台面板设为展开：切回实时即视为显式打开，按需拉取预置位。
    if (mode == 0 && !m_dockCollapsed && m_ptz) {
        m_ptz->requestPresetsIfNeeded();
    }
}

void PlayerWindow::updatePbQueryButton()
{
    // 无选中通道时「录像查询」不可点；选中后启用。按钮态与 m_pbChannel 单一来源，
    // 保证树高亮 / 按钮可用 / 查询目标三者一致。
    if (m_pbQueryBtn) {
        m_pbQueryBtn->setEnabled(m_pbChannel.isValid());
    }
}

void PlayerWindow::queryPlaybackDay()
{
    if (!m_api) {
        return;
    }
    if (!m_pbChannel.isValid()) {
        if (m_pbSegHeader) m_pbSegHeader->setText(tr("录像片段"));
        showPbEmptyState(tr("请先选择要检索的通道"), tr("在左侧目录点击一个通道后再检索"));
        toastInfo(tr("请先在左侧选择要回放的通道"));
        return;
    }
    const QDate d = m_pbDate ? m_pbDate->date() : QDate::currentDate();
    m_pbDayStart = QDateTime(d, QTime(0, 0, 0)).toMSecsSinceEpoch();
    m_pbDayEnd = m_pbDayStart + 24LL * 3600 * 1000;

    // 时段范围：查询窗口左闭右闭，按分钟粒度。终点选到 23:59 视为当天最后一分钟，
    // 否则 23:59:00 之后到 24:00 的片段会被漏掉。
    QTime tStart = m_pbTimeStart ? m_pbTimeStart->time() : QTime(0, 0);
    QTime tEnd = m_pbTimeEnd ? m_pbTimeEnd->time() : QTime(23, 59);
    qint64 qStart = QDateTime(d, QTime(tStart.hour(), tStart.minute())).toMSecsSinceEpoch();
    qint64 qEnd = QDateTime(d, QTime(tEnd.hour(), tEnd.minute())).toMSecsSinceEpoch();
    if (tEnd == QTime(23, 59)) {
        qEnd = m_pbDayEnd;
    }
    if (qStart >= qEnd) {
        toastInfo(tr("时段开始时间需早于结束时间"));
        return;
    }

    if (m_pbTimeline) {
        m_pbTimeline->setDay(m_pbDayStart, m_pbDayEnd);
        m_pbTimeline->setSegments(QList<RecordingSegment>());
        m_pbTimeline->setActiveSegment(0);
    }
    if (m_pbSegHeader) {
        m_pbSegHeader->setText(tr("查询中…"));
    }
    showPbEmptyState(tr("正在检索录像片段…"), QString());
    m_api->queryRecordings(m_pbChannel, qStart, qEnd);
}

void PlayerWindow::onRecordingsReady(const ChannelRef &ch,
                                     const QList<RecordingSegment> &segments)
{
    if (ch.key() != m_pbChannel.key()) {
        return;
    }
    m_pbSegs = segments;
    if (m_pbTimeline) m_pbTimeline->setSegments(segments);
    rebuildSegmentList(segments);

    // 有录像就直接跳到第一段的起点并起播：省掉用户“先检索、再自己拖进度条”
    // 的一步（首次使用常不知道要点时间轴）。仅在一次新的检索返回时触发。
    if (!segments.isEmpty()) {
        seekPlayback(segments.first().startMs, true);
    }
}

void PlayerWindow::showPbEmptyState(const QString &title, const QString &hint)
{
    if (!m_pbSegLay) {
        return;
    }
    QWidget *host = m_pbSegLay->parentWidget();
    while (m_pbSegLay->count() > 1) {
        QLayoutItem *it = m_pbSegLay->takeAt(0);
        if (QWidget *w = it->widget()) w->deleteLater();
        delete it;
    }
    auto *box = new QFrame(host);
    box->setObjectName(QStringLiteral("PbEmptyState"));
    auto *vl = new QVBoxLayout(box);
    vl->setContentsMargins(16, 20, 16, 20);
    vl->setSpacing(8);

    auto *icon = new QLabel(box);
    icon->setObjectName(QStringLiteral("PbEmptyIcon"));
    icon->setText(QStringLiteral("◷"));
    icon->setAlignment(Qt::AlignCenter);
    vl->addWidget(icon);

    auto *titleLbl = new QLabel(title, box);
    titleLbl->setObjectName(QStringLiteral("PbEmptyTitle"));
    titleLbl->setAlignment(Qt::AlignCenter);
    titleLbl->setWordWrap(true);
    vl->addWidget(titleLbl);
    if (!hint.isEmpty()) {
        auto *hintLbl = new QLabel(hint, box);
        hintLbl->setObjectName(QStringLiteral("PbEmptyHint"));
        hintLbl->setAlignment(Qt::AlignCenter);
        hintLbl->setWordWrap(true);
        vl->addWidget(hintLbl);
    }
    vl->addStretch(1);
    m_pbSegLay->insertWidget(0, box);
}

void PlayerWindow::rebuildSegmentList(const QList<RecordingSegment> &segments)
{
    if (!m_pbSegLay) {
        return;
    }
    QWidget *host = m_pbSegLay->parentWidget();
    while (m_pbSegLay->count() > 1) {
        QLayoutItem *it = m_pbSegLay->takeAt(0);
        if (QWidget *w = it->widget()) w->deleteLater();
        delete it;
    }
    if (m_pbSegHeader) {
        // 标题不再显示片段数量，保持简洁。
        m_pbSegHeader->setText(tr("录像片段"));
    }
    if (segments.isEmpty()) {
        showPbEmptyState(tr("该日期暂无录像"), tr("请更换日期或选择其他通道后重新检索"));
        return;
    }
    QList<QPushButton *> segButtons;
    for (const RecordingSegment &s : segments) {
        auto *b = new QPushButton(host);
        b->setObjectName(QStringLiteral("SegItem"));
        b->setCheckable(true);
        b->setProperty("recordId", QVariant::fromValue(s.recordId));
        b->setText(QStringLiteral("%1 - %2    %3")
            .arg(QDateTime::fromMSecsSinceEpoch(s.startMs).toString(QStringLiteral("HH:mm:ss")),
                 QDateTime::fromMSecsSinceEpoch(s.endMs).toString(QStringLiteral("HH:mm:ss")),
                 s.container.isEmpty() ? tr("录像") : s.container.toUpper()));
        b->setCursor(Qt::PointingHandCursor);
        b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        b->setToolTip(tr("点击跳转到该片段起点"));
        const qlonglong rid = s.recordId;
        const qint64 st = s.startMs;
        connect(b, &QPushButton::clicked, this, [this, rid, st]() {
            onPbSegmentClicked(rid, st);
        });
        m_pbSegLay->insertWidget(m_pbSegLay->count() - 1, b);
        segButtons.append(b);
    }
    // 检索结果刷新后恢复当前片段的列表高亮。
    for (QPushButton *b : segButtons) {
        b->setChecked(b->property("recordId").toLongLong() == m_pbRecordId);
    }
}

void PlayerWindow::highlightSegmentInList(qlonglong recordId)
{
    if (!m_pbSegLay) return;
    for (int i = 0; i < m_pbSegLay->count(); ++i) {
        if (QPushButton *b = qobject_cast<QPushButton *>(m_pbSegLay->itemAt(i)->widget())) {
            b->setChecked(b->property("recordId").toLongLong() == recordId);
        }
    }
}

void PlayerWindow::onPbSegmentClicked(qlonglong recordId, qint64 startMs)
{
    if (recordId <= 0) {
        return;
    }
    // 列表点击等价于时间轴 seek：统一走一条路径，保证高亮/状态一致。
    seekPlayback(startMs);
}

const RecordingSegment *PlayerWindow::pbSegmentFor(qint64 absMs) const
{
    for (const RecordingSegment &s : m_pbSegs) {
        if (absMs >= s.startMs && absMs < s.endMs) {
            return &s;
        }
    }
    // 空隙里取最近的一段（左侧优先），拖动时总能给出可播放目标。
    const RecordingSegment *best = nullptr;
    qint64 bestGap = std::numeric_limits<qint64>::max();
    for (const RecordingSegment &s : m_pbSegs) {
        const qint64 gap = absMs < s.startMs ? s.startMs - absMs : absMs - s.endMs;
        if (gap < bestGap) {
            bestGap = gap;
            best = &s;
        }
    }
    return best;
}

void PlayerWindow::seekPlayback(qint64 absMs, bool fromTimeline)
{
    if (!m_pbChannel.isValid()) {
        toastInfo(tr("请先在左侧选择要回放的通道"));
        return;
    }
    if (m_pbSegs.isEmpty()) {
        if (!fromTimeline) {
            queryPlaybackDay();
            toastInfo(tr("请先查询录像，然后点击时间轴选择播放位置"));
        } else {
            toastInfo(tr("当前日期没有可播放的录像片段"));
        }
        return;
    }
    const RecordingSegment *seg = pbSegmentFor(absMs);
    if (!seg || seg->recordId <= 0) {
        toastInfo(tr("该时刻没有可播放的录像片段"));
        return;
    }
    // 目标时刻可能不在片段内（空隙）：钳到片段边界，避免服务端拒绝非法 startTime。
    const qint64 target = qBound(seg->startMs, absMs, qMax(seg->startMs, seg->endMs - 1));
    // 已打开的旧会话（用于按旧 id 精确关闭）。必须在改 m_pbRecordId 之前取，
    // 否则 stopPlayback 会指向即将起播的新段。
    const qlonglong oldRecordId = m_pbRecordId;
    m_pbRecordId = seg->recordId;
    m_pbSegStart = target;
    // 从段首起播时服务端恰好落在该段首关键帧，绝对时间映射是准的；段中起播
    // 则服务端会回退到更早的 I 帧（最多一个 GOP），pos 会超前，段尾需走停滞兜底。
    m_pbSegAligned = (target == seg->startMs);
    m_pbSegDur = seg->durationMs > 0 ? seg->durationMs
                                     : qMax<qint64>(1, seg->endMs - seg->startMs);
    if (m_pbTimeline) {
        m_pbTimeline->setPosition(target);
        m_pbTimeline->setActiveSegment(seg->recordId);
    }
    highlightSegmentInList(seg->recordId);
    if (m_pbTimeLabel) {
        m_pbTimeLabel->setText(QDateTime::fromMSecsSinceEpoch(target)
                                   .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
    }

    // 平台没有运行中 seek：停旧会话，以目标绝对时间重新起播。
    // 注意：这里不再 closeStream 销毁回放瓦片——保留同一个瓦片/mpv 实例，
    // 让它停在上一段最后一帧，等新地址回来后直接 loadfile 切换，避免
    // 「销毁重建 mpv」造成的整屏黑/闪。
    if (oldRecordId > 0) {
        m_api->stopPlayback(m_pbChannel, oldRecordId);
    }
    // 抓住当前这一帧盖在画面上，挡住新流加载/解码期间的黑帧（切片段过渡）。
    if (m_pbGrid) {
        if (VideoTile *t = m_pbGrid->activeTile()) {
            t->freezeFrame();
        }
    }
    m_pbPlaying = false;
    m_pbLastRealPos = -1.0;
    m_pbStallTicks = 0;
    m_pbStallNotified = false;
    m_pbEndStallTicks = 0;
    if (m_pbTimer) m_pbTimer->stop();
    if (m_pbPlayBtn) { m_pbPlayBtn->setChecked(false); }
    m_api->startPlayback(m_pbChannel, seg->recordId, target);
}

void PlayerWindow::onPbSeek(qint64 absMs)
{
    seekPlayback(absMs, true);
}

void PlayerWindow::onPlaybackStarted(const ChannelRef &ch, qlonglong recordId,
                                     const QUrl &url, const QString &transport,
                                     qint64 segStartMs, qint64 segDurationMs)
{
    Q_UNUSED(transport)
    if (ch.key() != m_pbChannel.key()) {
        return;
    }
    m_pbRecordId = recordId;
    m_pbSegStart = segStartMs;
    m_pbSegDur = segDurationMs > 0 ? segDurationMs : m_pbSegDur;
    m_pbPlaying = true;
    m_pbLastRealPos = -1.0;
    m_pbStallTicks = 0;
    m_pbStallNotified = false;
    m_pbEndStallTicks = 0;
    if (m_pbPlayBtn) { m_pbPlayBtn->setChecked(false); }
    if (m_pbTimer) m_pbTimer->start(500);

    m_pbRef = m_pbChannel;
    // 回放瓦片与实时瓦片互不冲突：resourceId 是 key 的主键，必须一并加后缀，
    // 否则两者 key 相同会被 VideoGrid 当成同一路。
    m_pbRef.resourceId = m_pbChannel.resourceId + QStringLiteral("@playback");
    m_pbRef.channelId = m_pbChannel.channelId + QStringLiteral("@playback");
    const QString name = m_channelNames.value(m_pbChannel.key(), m_pbChannel.channelId);
    if (m_pbGrid) {
        // 复用回放瓦片：openStream 若发现同 key 的瓦片已存在，会直接在同一个
        // mpv 上 loadfile 新地址，而不是销毁重建（见 seekPlayback 的说明）。
        m_pbGrid->openStream(m_pbRef, name, false, url, false);
    }
    if (m_pbTimeline) {
        m_pbTimeline->setPosition(segStartMs);
        m_pbTimeline->setActiveSegment(recordId);
    }
    if (m_pbTimeLabel) {
        m_pbTimeLabel->setText(QDateTime::fromMSecsSinceEpoch(segStartMs)
                                   .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
    }
}

void PlayerWindow::refreshPbPlayIcon()
{
    if (!m_pbPlayBtn) {
        return;
    }
    const bool paused = m_pbPlayBtn->isChecked();
    // playing == !paused: pause bars while playing, a play triangle when paused.
    m_pbPlayBtn->setIcon(QIcon(icons::playPause(!paused, QColor(Qt::white), 16)));
    m_pbPlayBtn->setToolTip(paused ? tr("继续") : tr("暂停"));
}

void PlayerWindow::onPbPlayPause()
{
    VideoTile *tile = m_pbGrid ? m_pbGrid->activeTile() : nullptr;
    IMediaPlayer *player = tile ? tile->player() : nullptr;
    if (m_pbRecordId <= 0 || !player || !player->supportsPlaybackControl()) {
        toastInfo(tr("请先拖动时间轴选择录像位置"));
        if (m_pbPlayBtn) m_pbPlayBtn->setChecked(false);
        return;
    }
    if (player->state() == MediaState::Paused) {
        player->play();
        m_pbPlaying = true;
        m_pbLastRealPos = -1.0;
        m_pbStallTicks = 0;
        m_pbEndStallTicks = 0;
        if (m_pbTimer) m_pbTimer->start(500);
        if (m_pbPlayBtn) { m_pbPlayBtn->setChecked(false); }
    } else {
        player->pause();
        m_pbPlaying = false;
        if (m_pbTimer) m_pbTimer->stop();
        if (m_pbPlayBtn) { m_pbPlayBtn->setChecked(true); }
        const double pos = player->position();
        if (pos >= 0.0 && m_pbTimeline) {
            m_pbTimeline->setPosition(m_pbSegStart + qint64(pos * 1000.0));
        }
    }
}

void PlayerWindow::onPbTick()
{
    if (!m_pbPlaying) {
        return;
    }
    VideoTile *tile = m_pbGrid ? m_pbGrid->activeTile() : nullptr;
    IMediaPlayer *player = tile ? tile->player() : nullptr;
    if (!player) {
        return;
    }
    double posSec = player->position();
    if (posSec < 0.0) {
        // 流播到文件末尾后 mpv 可能不再提供 time-pos（服务端停发 RTP、不发
        // RTSP EOF）。已经出过画的话沿用上次位置继续判断段尾，否则这里会
        // 一直提前返回，永远走不到"停滞 -> 续播"。起播阶段仍直接返回。
        if (m_pbLastRealPos < 0.0) {
            return; // 流还未真正建立，不要把假位置写到界面上
        }
        posSec = m_pbLastRealPos;
    }
    const qint64 pos = m_pbSegStart + qint64(posSec * 1000.0);

    // 当前片段与紧邻的下一段（用于段尾边界）。
    const RecordingSegment *curSeg = nullptr;
    int curIdx = -1;
    for (int i = 0; i < m_pbSegs.size(); ++i) {
        if (m_pbSegs.at(i).recordId == m_pbRecordId) {
            curSeg = &m_pbSegs.at(i);
            curIdx = i;
            break;
        }
    }
    const RecordingSegment *nextSeg =
        (curIdx >= 0 && curIdx + 1 < m_pbSegs.size()) ? &m_pbSegs.at(curIdx + 1)
                                                      : nullptr;

    // 段尾边界优先取"下一段的首关键帧时间"：zstorage 切片按 I 帧对齐，本段
    // 真实内容一直播到下一个切片首关键帧之前。只接受紧邻的下一段（<=8s），
    // 更大的间隔视为真实空洞，回退到本段 endMs。
    qint64 boundaryMs = curSeg ? curSeg->endMs : -1;
    if (curSeg && nextSeg && nextSeg->startMs > curSeg->startMs
        && nextSeg->startMs - curSeg->endMs <= 8000) {
        boundaryMs = nextSeg->startMs;
    }

    // 单段播完的判定：
    //  1) mpv keep-open 可能转 Paused/Stopped；
    //  2) 服务端播到文件 EOF 只停发 RTP、不发 RTSP EOF，所以从段首起播的会话
    //     用"位置到达边界"判断；段中起播时服务端会回退到更早的 I 帧，绝对时间
    //     映射超前，这种会话用"边界附近位置停滞"兜底；
    //  3) 手动暂停不会走到这里 —— 用户暂停时 m_pbPlaying 已置 false。
    const MediaState st = player->state();
    const bool stalled = m_pbLastRealPos >= 0.0 && posSec <= m_pbLastRealPos + 0.01;
    const bool nearBoundary = boundaryMs > 0 && pos >= boundaryMs - 3000;
    if (stalled && nearBoundary) {
        ++m_pbEndStallTicks;
    } else {
        m_pbEndStallTicks = 0;
    }
    const bool reachedEnd =
        (st == MediaState::Paused || st == MediaState::Stopped)
        || (boundaryMs > 0 && m_pbSegAligned && pos >= boundaryMs - 100)
        || (nearBoundary && m_pbEndStallTicks >= 2)
        // 兜底：极端情况下时钟仍在缓慢前进（位置不停），越过边界一个宽裕量
        // 后强制续播，避免永远停在段尾。
        || (boundaryMs > 0 && pos >= boundaryMs + 15000);
    if (reachedEnd && m_pbPlaying) {
        // 只有「确实播放过一段时间」才认为是播完；起播即失败时不要级联跳段。
        if (m_pbLastRealPos > 0.5 && advancePlaybackToNext()) {
            qInfo().noquote() << "[playback] 段尾续播"
                              << "posMs=" << pos << "boundary=" << boundaryMs
                              << "aligned=" << m_pbSegAligned
                              << "endStall=" << m_pbEndStallTicks
                              << "state=" << int(st);
            return;   // seekPlayback 已停旧起新，onPlaybackStarted 会重启计时器
        }
        // 没有可续的下一段（或起播失败）：停在段尾并同步按钮状态。
        qInfo().noquote() << "[playback] 停在段尾"
                          << "posMs=" << pos << "boundary=" << boundaryMs
                          << "aligned=" << m_pbSegAligned
                          << "endStall=" << m_pbEndStallTicks
                          << "state=" << int(st)
                          << "lastPos=" << m_pbLastRealPos;
        m_pbPlaying = false;
        if (m_pbTimer) m_pbTimer->stop();
        if (m_pbPlayBtn) { m_pbPlayBtn->setChecked(true); }
        toastInfo(m_pbLastRealPos > 0.5 ? tr("本段回放结束") : tr("回放未能播放"));
    }
    if (m_pbTimeline) m_pbTimeline->setPosition(pos);
    if (m_pbTimeLabel) {
        m_pbTimeLabel->setText(QDateTime::fromMSecsSinceEpoch(pos)
                                   .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
    }

    // 位置连续不动说明底层流没有前进：明确告诉用户，而不是继续画假时钟。
    if (stalled) {
        if (++m_pbStallTicks >= 12 && !m_pbStallNotified) { // 约 6 秒无进展
            m_pbStallNotified = true;
            toastInfo(tr("推流端异常，请重新拖动时间轴"));
        }
    } else {
        m_pbStallTicks = 0;
    }
    m_pbLastRealPos = posSec;
}

// 当前片段播完 → 自动续播「紧邻」的下一段（间隔 ≤3s 才算连续播放，
// 避免跨越数小时空档突然跳转）。整条链的推进由客户端负责：平台每次只按
// recordId + 起始时间提供单段流，切段要客户端重新发起 startPlayback。
bool PlayerWindow::advancePlaybackToNext()
{
    int idx = -1;
    for (int i = 0; i < m_pbSegs.size(); ++i) {
        if (m_pbSegs.at(i).recordId == m_pbRecordId) { idx = i; break; }
    }
    if (idx < 0 || idx + 1 >= m_pbSegs.size()) {
        qInfo().noquote() << "[playback] 无下一段 idx=" << idx
                          << "count=" << m_pbSegs.size()
                          << "recordId=" << m_pbRecordId;
        return false;
    }
    const RecordingSegment &cur = m_pbSegs.at(idx);
    const RecordingSegment &next = m_pbSegs.at(idx + 1);
    if (next.endMs <= next.startMs) {
        qInfo().noquote() << "[playback] 下一段退化 recordId=" << next.recordId;
        return false;   // 退化片段，防死循环
    }
    const qint64 gap = next.startMs - cur.endMs;
    // 相邻切片的元数据间隔通常只有几十到几百毫秒；按 I 帧对齐切分时，
    // 元数据 endMs 可能停在末关键帧附近，间隔可接近一个 GOP（这里观测到的
    // 关键帧间隔约 10s）。放宽到 8s 仍能挡住跨小时的真空洞。
    if (gap < -8000 || gap > 8000) {
        qInfo().noquote() << "[playback] 段间隔过大，不续播 gap=" << gap
                          << "cur.end=" << cur.endMs << "next.start=" << next.startMs;
        return false;   // 空档过大：不自动跳转
    }
    seekPlayback(next.startMs);
    return true;
}

void PlayerWindow::onPlaybackStopped(const ChannelRef &ch, qlonglong recordId)
{
    Q_UNUSED(ch)
    Q_UNUSED(recordId)
}

void PlayerWindow::snapshotActiveTile()
{
    if (VideoTile *t = m_grid->activeTile()) {
        t->requestSnapshot();
    } else {
        toastInfo(tr("请先选择一路通道"));
    }
}

void PlayerWindow::onGroupChanged(int index)
{
    // 二级维度变化只刷新目录树，绝不触碰顶层模式（m_mode / centerStack）。
    // 约定契约：scope=region（行政区划）/ group（业务分组），服务端按 scope 输出根树。
    if (m_api) {
        m_api->setCatalogScope(index == 1 ? QStringLiteral("group")
                                          : QStringLiteral("region"));
        // 维度切换：先清掉旧维度的徽标汇总，避免短暂显示另一套数字。
        m_tree->clearChannelSummary();
        // 树会整体重建、原高亮丢失：同步清掉回放检索选中，保持树/按钮/目标一致。
        // 正在回放时不清（避免打断会话，stop 仍需要 m_pbChannel）。
        if (m_pbRecordId <= 0) {
            m_pbChannel = ChannelRef();
            updatePbQueryButton();
        }
        m_api->fetchChildren(QString());
        m_api->fetchCatalogSummary();
    }
}

void PlayerWindow::onGlobalSnapshot()
{
    // 全局抓图：实时页抓当前焦点窗格；回放页抓回放窗格。
    VideoGrid *g = m_mode == 1 ? m_pbGrid : m_grid;
    if (VideoTile *t = g ? g->activeTile() : nullptr) {
        t->requestSnapshot();
    } else {
        toastInfo(tr("请先选择一路通道"));
    }
}

void PlayerWindow::toggleRecord()
{
    if (!m_grid) {
        if (m_recordBtn) m_recordBtn->setChecked(false);
        return;
    }

    // 全局录制：对当前所有正在播放的窗格一起 开始/停止 录制
    // （libmpv stream-record 无损 remux → mp4，每路各自一个文件）。
    const QVector<VideoTile *> &tiles = m_grid->tiles();

    bool anyRecording = false;
    for (VideoTile *t : tiles) {
        if (t && t->isRecording()) { anyRecording = true; break; }
    }

    if (anyRecording) {
        int stopped = 0;
        for (VideoTile *t : tiles) {
            if (t && t->isRecording()) { t->stopRecording(); ++stopped; }
        }
        if (m_recordBtn) {
            m_recordBtn->setChecked(false);
            m_recordBtn->setText(tr("全局录制"));
        }
        toastInfo(tr("已停止 %1 路录制").arg(stopped));
        return;
    }

    int started = 0;
    for (VideoTile *t : tiles) {
        if (t && t->startRecording()) { ++started; }
    }
    if (started > 0) {
        if (m_recordBtn) {
            m_recordBtn->setChecked(true);
            m_recordBtn->setText(tr("停止全局录制"));
        }
        toastInfo(tr("已开始 %1 路录制").arg(started));
    } else {
        if (m_recordBtn) m_recordBtn->setChecked(false);
        toastError(tr("没有可录制的通道（请先打开并确保画面在播放）"));
    }
}

void PlayerWindow::onCloseAll()
{
    if (m_mode == 1) {
        if (m_pbRecordId > 0) {
            m_api->stopPlayback(m_pbChannel, m_pbRecordId);
        }
        m_pbRecordId = 0;
        m_pbPlaying = false;
        if (m_pbTimer) m_pbTimer->stop();
        if (m_pbGrid) m_pbGrid->closeAll();
        if (m_pbPlayBtn) { m_pbPlayBtn->setChecked(false); }
        showPbEmptyState(tr("已关闭全部回放"), tr("重新选择通道后点击「录像查询」"));
        toastInfo(tr("已关闭全部回放"));
    } else {
        m_grid->closeAll();
        toastInfo(tr("已关闭全部预览通道"));
    }
}

void PlayerWindow::fillDemo(const QUrl &url, int count)
{
    for (int i = 0; i < count; ++i) {
        ChannelRef ref;
        ref.deviceId = QStringLiteral("_demo%1").arg(i);
        ref.channelId = QStringLiteral("ch%1").arg(i);
        ref.resourceId = ref.channelId; // synthetic identity so isValid()/key() work
        m_grid->openStream(ref, tr("演示通道 %1").arg(i + 1), true, url);
    }

    // ZP_ZOOM=1: zoom every demo tile.
    if (qEnvironmentVariableIsSet("ZP_ZOOM")) {
        for (VideoTile *t : m_grid->tiles()) {
            if (t) {
                t->setZoomEnabled(true);
            }
        }
    }

    toastInfo(tr("已填充 %1 路演示通道").arg(count));
}

void PlayerWindow::setDemoLayout(int index)
{
    onLayoutButtonClicked(qBound(0, index, 4));
}

void PlayerWindow::toastInfo(const QString &text)    { m_toast->showMessage(text, Toast::Info); }
void PlayerWindow::toastSuccess(const QString &text) { m_toast->showMessage(text, Toast::Success); }
void PlayerWindow::toastError(const QString &text)   { m_toast->showMessage(text, Toast::Error); }

} // namespace zp
