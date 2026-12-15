#include "ui/ptz_panel.h"
#include "ui/icons.h"
#include "ui/ptz_joystick.h"
#include "ui/theme.h"

#include <QHBoxLayout>
#include <QFrame>
#include <QLabel>
#include <QListWidget>
#include <QSlider>
#include <QStackedWidget>
#include <QTabBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace zp {

PtzPanel::PtzPanel(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("RightPanel"));
    setMinimumWidth(280);
    setMaximumWidth(360);

    const ThemeTokens t = ThemeManager::instance().tokens();

    // ---- Header: 云台控制 ----
    auto *head = new QWidget(this);
    auto *hl = new QHBoxLayout(head);
    hl->setContentsMargins(16, 0, 16, 0);
    auto *title = new QLabel(tr("云台控制"), head);
    title->setObjectName(QStringLiteral("PanelTitle"));
    hl->addWidget(title);
    hl->addStretch(1);
    head->setFixedHeight(52);
    head->setStyleSheet(QStringLiteral("border-bottom:1px solid %1;").arg(t.divider.name()));

    // ---- Target line (hidden until a channel is selected) ----
    m_target = new QLabel(this);
    m_target->setObjectName(QStringLiteral("TargetLabel"));
    m_target->setWordWrap(true);
    m_target->setContentsMargins(16, 10, 16, 10);
    m_target->setVisible(false);

    // 能力说明条：通道不支持 PTZ 时显示内联提示并禁用控制区，
    // 取代生硬的悬浮错误提示。
    m_notice = new QLabel(this);
    m_notice->setObjectName(QStringLiteral("PtzNotice"));
    m_notice->setContentsMargins(16, 8, 16, 8);
    m_notice->setWordWrap(true);
    m_notice->setVisible(false);

    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(0);
    vl->addWidget(head);
    vl->addWidget(m_target);
    vl->addWidget(m_notice);

    auto *body = new QWidget(this);
    auto *bv = new QVBoxLayout(body);
    bv->setContentsMargins(16, 14, 16, 16);
    bv->setSpacing(12);

    // ================= Joystick + zoom =================
    using T = PtzCommand::Type;
    const QColor ic = t.text2;

    // Circular joystick, centered on its own row. Press/drag to move in the
    // pressed direction; the center hub or a release stops.
    m_joystick = new PtzJoystick(body);
    m_joystick->setFixedSize(190, 190);
    connect(m_joystick, &PtzJoystick::directionPressed, this,
            [this](PtzCommand::Type type) { emitDir(type); });
    connect(m_joystick, &PtzJoystick::released, this,
            [this]() { emitDir(PtzCommand::Stop); });
    auto *joyRow = new QHBoxLayout();
    joyRow->addStretch(1);
    joyRow->addWidget(m_joystick);
    joyRow->addStretch(1);
    bv->addLayout(joyRow);

    // Zoom row: web-style pill with two glyph buttons (shrink | amplify),
    // press-and-hold to zoom, release to stop.
    m_zoomHost = new QWidget(body);
    auto *zh = new QHBoxLayout(m_zoomHost);
    zh->setContentsMargins(0, 0, 0, 0);
    zh->addStretch(1);

    auto *pill = new QFrame(m_zoomHost);
    pill->setObjectName(QStringLiteral("PtzPill"));
    pill->setFixedHeight(30);
    auto *pl = new QHBoxLayout(pill);
    pl->setContentsMargins(2, 2, 2, 2);
    pl->setSpacing(0);
    auto makePillBtn = [this, pill, ic](icons::Glyph g, PtzCommand::Type type,
                                        const QString &tip) {
        auto *b = new QToolButton(pill);
        b->setObjectName(QStringLiteral("PtzPillBtn"));
        b->setIcon(QIcon(icons::glyph(g, ic, 22)));
        b->setIconSize(QSize(22, 22));
        b->setFixedSize(26, 26);
        b->setToolTip(tip);
        b->setCursor(Qt::PointingHandCursor);
        b->setAutoRepeat(false);
        connect(b, &QToolButton::pressed, this, [this, type]() { emitDir(type); });
        connect(b, &QToolButton::released, this, [this]() { emitDir(T::Stop); });
        return b;
    };
    pl->addWidget(makePillBtn(icons::PtzZoomOut, T::ZoomOut, tr("缩小")));
    auto *pillSep = new QFrame(pill);
    pillSep->setObjectName(QStringLiteral("PtzPillSep"));
    pillSep->setFixedSize(1, 18);
    pl->addWidget(pillSep, 0, Qt::AlignVCenter);
    pl->addWidget(makePillBtn(icons::PtzZoomIn, T::ZoomIn, tr("放大")));
    zh->addWidget(pill);
    zh->addStretch(1);
    bv->addWidget(m_zoomHost);

    // ================= Speed =================
    m_speedHost = new QWidget(body);
    auto *sv = new QVBoxLayout(m_speedHost);
    sv->setContentsMargins(0, 0, 0, 0);
    sv->setSpacing(6);
    m_speedSlider = new QSlider(Qt::Horizontal, m_speedHost);
    m_speedSlider->setRange(1, 10);
    m_speedSlider->setValue(m_baseSpeed);
    m_speedValue = new QLabel(tr("%1 级").arg(m_baseSpeed), m_speedHost);
    m_speedValue->setObjectName(QStringLiteral("SpeedValue"));
    connect(m_speedSlider, &QSlider::valueChanged, this, [this](int v) {
        m_baseSpeed = v;
        m_speedValue->setText(tr("%1 级").arg(v));
    });
    auto *speedRow = new QHBoxLayout();
    auto *speedCol = new QVBoxLayout();
    speedCol->setContentsMargins(0, 0, 0, 0);
    speedCol->setSpacing(6);
    speedCol->addWidget(m_speedSlider);
    auto *speedHints = new QHBoxLayout();
    speedHints->setContentsMargins(0, 0, 0, 0);
    auto *slowLab = new QLabel(tr("慢"), m_speedHost);
    slowLab->setObjectName(QStringLiteral("PtzSpeedHint"));
    auto *fastLab = new QLabel(tr("快"), m_speedHost);
    fastLab->setObjectName(QStringLiteral("PtzSpeedHint"));
    speedHints->addWidget(slowLab);
    speedHints->addStretch(1);
    speedHints->addWidget(fastLab);
    speedCol->addLayout(speedHints);
    speedRow->addLayout(speedCol, 1);
    speedRow->addWidget(m_speedValue, 0, Qt::AlignTop);
    sv->addLayout(speedRow);
    bv->addWidget(m_speedHost);

    // ================= Tabs: 预置位 / 巡航 / 守望 =================
    auto *tabBar = new QTabBar(body);
    tabBar->setObjectName(QStringLiteral("PtzTabs"));
    tabBar->setIconSize(QSize(16, 16));
    tabBar->setExpanding(true);
    tabBar->setUsesScrollButtons(false);
    tabBar->setElideMode(Qt::ElideNone);
    tabBar->addTab(QIcon(icons::glyph(icons::PtzPreset, ic, 16)), tr("预置位"));
    tabBar->addTab(QIcon(icons::glyph(icons::PtzCruise, ic, 16)), tr("巡航"));
    tabBar->addTab(QIcon(icons::glyph(icons::PtzTrack, ic, 16)), tr("守望"));
    bv->addWidget(tabBar);

    m_tabs = new QStackedWidget(body);

    // --- Presets page ---
    auto *presetPage = new QWidget(m_tabs);
    auto *pp = new QVBoxLayout(presetPage);
    pp->setContentsMargins(0, 4, 0, 0);
    pp->setSpacing(8);

    auto *presetTools = new QHBoxLayout();
    auto *addBtn = new QToolButton(presetPage);
    addBtn->setObjectName(QStringLiteral("GhostBtn"));
    addBtn->setText(tr("＋ 新增"));
    addBtn->setCursor(Qt::PointingHandCursor);
    connect(addBtn, &QToolButton::clicked, this, [this]() {
        if (m_ptzEnabled && m_channel.isValid()) {
            emit presetAdd(m_channel, nextPresetId());
        }
    });
    auto *delBtn = new QToolButton(presetPage);
    delBtn->setObjectName(QStringLiteral("GhostBtn"));
    delBtn->setText(tr("删除"));
    delBtn->setToolTip(tr("删除选中的预置位"));
    delBtn->setCursor(Qt::PointingHandCursor);
    delBtn->setEnabled(false);
    presetTools->addWidget(addBtn);
    presetTools->addWidget(delBtn);
    presetTools->addStretch(1);
    pp->addLayout(presetTools);

    m_presetList = new QListWidget(presetPage);
    m_presetList->setObjectName(QStringLiteral("PresetList"));
    connect(m_presetList, &QListWidget::itemClicked, this, [this](QListWidgetItem *it) {
        if (it && m_ptzEnabled && m_channel.isValid()) {
            emit presetCall(m_channel, it->data(Qt::UserRole).toInt());
        }
    });
    connect(m_presetList, &QListWidget::itemSelectionChanged, this, [this, delBtn]() {
        delBtn->setEnabled(m_ptzEnabled && m_presetList->currentItem() != nullptr);
    });
    connect(delBtn, &QToolButton::clicked, this, [this]() {
        if (auto *it = m_presetList->currentItem()) {
            if (m_ptzEnabled && m_channel.isValid()) {
                emit presetDelete(m_channel, it->data(Qt::UserRole).toInt());
            }
        }
    });
    pp->addWidget(m_presetList, 1);
    m_tabs->addWidget(presetPage);

    // --- Cruise / Guard placeholders ---
    auto makePlaceholder = [this](const QString &text) {
        auto *w = new QWidget(m_tabs);
        auto *l = new QVBoxLayout(w);
        l->addStretch(1);
        auto *lab = new QLabel(text, w);
        lab->setAlignment(Qt::AlignCenter);
        lab->setWordWrap(true);
        lab->setObjectName(QStringLiteral("VsHint"));
        l->addWidget(lab);
        l->addStretch(1);
        return w;
    };
    m_tabs->addWidget(makePlaceholder(tr("巡航功能暂未接入平台")));
    m_tabs->addWidget(makePlaceholder(tr("守望功能暂未接入平台")));

    connect(tabBar, &QTabBar::currentChanged, m_tabs, &QStackedWidget::setCurrentIndex);
    bv->addWidget(m_tabs, 1);

    vl->addWidget(body, 1);

    updateEnabled();
}

QToolButton *PtzPanel::makeDirButton(QWidget *parent, const QPixmap &icon,
                                     PtzCommand::Type type, const QString &tip)
{
    auto *b = new QToolButton(parent);
    b->setObjectName(QStringLiteral("PtzDirBtn"));
    b->setIcon(QIcon(icon));
    b->setIconSize(icon.size() / icon.devicePixelRatio());
    b->setToolTip(tip);
    b->setCursor(Qt::PointingHandCursor);
    b->setAutoRepeat(false);
    // Press-and-hold to move; release stops.
    connect(b, &QToolButton::pressed, this, [this, type]() { emitDir(type); });
    connect(b, &QToolButton::released, this, [this, type]() {
        if (type != PtzCommand::Stop) {
            emitDir(PtzCommand::Stop);
        }
    });
    return b;
}

void PtzPanel::emitDir(PtzCommand::Type type)
{
    if (!m_ptzEnabled || !m_channel.isValid()) {
        return;
    }
    PtzCommand c;
    c.type = type;
    c.speed = m_baseSpeed;
    emit commandIssued(m_channel, c);
}

int PtzPanel::nextPresetId() const
{
    int maxId = 0;
    for (const PresetInfo &p : m_presets) {
        maxId = qMax(maxId, p.id);
    }
    return maxId + 1;
}

void PtzPanel::setTarget(const ChannelRef &ch, const QString &name, bool ptzCapable)
{
    m_channel = ch;
    m_name = name;
    m_ptzEnabled = ch.isValid() && ptzCapable;

    const ThemeTokens t = ThemeManager::instance().tokens();
    if (!ch.isValid()) {
        m_target->setText(QString());
        m_target->setVisible(false);
        m_notice->setText(tr("请先选择一路通道，再使用云台控制"));
        m_notice->setVisible(true);
    } else if (ptzCapable) {
        m_target->setText(name.isEmpty() ? ch.channelId : name);
        m_target->setStyleSheet(QStringLiteral("color:%1;font-size:12.5px;font-weight:600;").arg(t.accent.name()));
        m_target->setVisible(true);
        m_notice->setVisible(false);
    } else {
        m_target->setText(name.isEmpty() ? ch.channelId : name);
        m_target->setStyleSheet(QStringLiteral("color:%1;font-size:12px;").arg(t.text2.name()));
        m_target->setVisible(true);
        m_notice->setText(tr("当前通道不支持 PTZ，请换用支持云台的通道"));
        m_notice->setVisible(true);
    }
    updateEnabled();

    // 云台/预置位只在用户显式操作时拉取：这里只清掉上一个通道的列表，
    // 真正查询由 requestPresetsIfNeeded()（面板展开 / 面板内切换）触发。
    if (ch.key() != m_presetKey) {
        m_presetKey = ch.key();
        m_presetLoadedFor.clear();
        m_presets.clear();
        refreshPresets();
    }
}

void PtzPanel::requestPresetsIfNeeded()
{
    if (!m_ptzEnabled || !m_channel.isValid()) {
        return;
    }
    if (m_presetLoadedFor == m_channel.key()) {
        return; // 已拉过（含失败），不重复打扰设备
    }
    m_presetLoadedFor = m_channel.key();
    emit presetQuery(m_channel);
}

void PtzPanel::setPresets(const QList<PresetInfo> &presets)
{
    m_presetLoadedFor = m_channel.key();
    m_presets = presets;
    refreshPresets();
}

void PtzPanel::refreshPresets()
{
    if (!m_presetList) {
        return;
    }
    m_presetList->clear();
    for (const PresetInfo &p : m_presets) {
        auto *it = new QListWidgetItem(
            QStringLiteral("%1  %2").arg(p.id, 2, 10, QLatin1Char('0')).arg(p.name), m_presetList);
        it->setData(Qt::UserRole, p.id);
    }
}

void PtzPanel::updateEnabled()
{
    if (m_joystick) m_joystick->setEnabled(m_ptzEnabled);
    if (m_zoomHost) m_zoomHost->setEnabled(m_ptzEnabled);
    if (m_speedHost) m_speedHost->setEnabled(m_ptzEnabled);
    if (m_tabs) m_tabs->setEnabled(m_ptzEnabled);
}

} // namespace zp
