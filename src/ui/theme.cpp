#include "ui/theme.h"

#include <QApplication>
#include <QPalette>
#include <QFile>
#include <QMap>

namespace zp {

namespace {

QColor c(const char *hex) { return QColor(QString::fromLatin1(hex)); }

} // namespace

ThemeTokens ThemeTokens::light()
{
    ThemeTokens t;
    t.name = QStringLiteral("light");

    // 设计参考 · 浅色分层（冷调浅灰画布 + 冷灰侧栏 + 纯白工具栏）
    // 明度阶梯拉开：画布更深一档，让白色顶/底栏与卡片真正"浮"起来，
    // 层次靠明度差而非到处描边（对齐海康那套的克制感）。
    t.bgRoot     = c("#E4E8EE");   // 层级 0：主画布 / 分屏间隙
    t.bgPanel    = c("#F3F5F9");   // 层级 1：侧边栏 / 抽屉
    t.bgElevated = c("#FFFFFF");   // 层级 2：顶栏 / 底栏 / 卡片
    t.bgInput    = c("#F2F4F8");   // 层级 3：输入框 / 次级控件
    t.bgHover    = c("#E9ECF1");   // 悬停态
    t.border       = c("#E4E8ED");
    t.borderStrong = c("#CFD6DF");
    t.divider      = c("#E9EDF2");
    t.frameBorder  = c("#D6DCE4");

    t.text  = c("#1F2329");
    t.text2 = c("#646A73");
    t.muted = c("#8F959E");

    t.accent      = c("#2563EB");
    t.accent2     = c("#1D4ED8");
    t.accentText  = c("#2563EB");
    t.accentSoft  = QColor(37, 99, 235, 23);   // rgba(37,99,235,0.09)
    t.accentSoft2 = QColor(37, 99, 235, 46);   // rgba(37,99,235,0.18)
    t.brandRed    = c("#EA4335");

    t.success     = c("#16A34A");
    t.successSoft = QColor(22, 163, 74, 26);   // rgba(22,163,74,0.10)
    t.warning     = c("#D97706");
    t.warningSoft = QColor(217, 119, 6, 26);   // rgba(217,119,6,0.10)
    t.danger      = c("#DC2626");
    t.dangerSoft  = QColor(220, 38, 38, 26);   // rgba(220,38,38,0.10)

    t.videoBg = c("#F1F5F9");   // 浅色主题：窗格加载底用浅灰，不露黑底（深色主题仍用深底）

    // 视频窗格 / 胶囊角色色。
    // 空窗格：底色贴近画布、几乎无边框，让"空"安静后退；只有选中态才上蓝色。
    t.slotBg        = c("#EAEDF2");
    t.slotBorder    = c("#E4E8ED");
    t.slotActiveBg  = QColor(37, 99, 235, 20);  // rgba(37,99,235,0.08)
    t.pillBg        = c("#F7F8FA");
    t.pillBorder    = c("#E2E6EC");
    t.treeFolder    = c("#8492A6");
    t.treeDevice    = c("#2563EB");
    t.treeChannel   = c("#0D9488");
    t.treeOffline   = c("#94A3B8");

    t.segmentedTrack   = c("#E2E6EC");
    t.segmentedThumb   = c("#2563EB");
    t.segmentedTextOff = c("#646A73");
    t.timelineBg       = c("#FFFFFF");
    t.timelineTrack    = c("#F7F8FA");
    t.timelineTick     = c("#646A73");
    t.timelineClip     = c("#2563EB");
    t.timelinePlayhead = c("#EF4444");
    return t;
}

ThemeTokens ThemeTokens::dark()
{
    ThemeTokens t;
    t.name = QStringLiteral("dark");

    // 设计参考 · 深色中性灰（四层明度阶梯 + 克制主蓝）
    t.bgRoot     = c("#121417");   // 层级 0：主画布 / 分屏间隙
    t.bgPanel    = c("#1A1D21");   // 层级 1：侧边栏 / 抽屉
    t.bgElevated = c("#22262B");   // 层级 2：顶栏 / 底栏 / 卡片
    t.bgInput    = c("#2B3036");   // 层级 3：输入框 / 次级控件
    t.bgHover    = c("#323840");   // 悬停态
    t.border       = c("#2E343C");
    t.borderStrong = c("#3C444F");
    t.divider      = c("#2E343C");
    t.frameBorder  = c("#3C444F");

    t.text  = c("#E6E8EB");
    t.text2 = c("#9AA1AB");
    t.muted = c("#636B75");

    t.accent      = c("#3875F6");
    t.accent2     = c("#4B84FF");
    t.accentText  = c("#6A9DFF");
    t.accentSoft  = QColor(56, 117, 246, 41);   // rgba(56,117,246,0.16)
    t.accentSoft2 = QColor(56, 117, 246, 61);   // rgba(56,117,246,0.24)
    t.brandRed    = c("#EA4335");

    t.success     = c("#22C55E");
    t.successSoft = QColor(34, 197, 94, 41);    // rgba(34,197,94,0.16)
    t.warning     = c("#F59E0B");
    t.warningSoft = QColor(245, 158, 11, 41);   // rgba(245,158,11,0.16)
    t.danger      = c("#EF4444");
    t.dangerSoft  = QColor(239, 68, 68, 41);    // rgba(239,68,68,0.16)

    t.videoBg = c("#0D1014");

    // 视频窗格 / 胶囊角色色。
    t.slotBg        = c("#16191E");
    t.slotBorder    = c("#2E343C");
    t.slotActiveBg  = QColor(56, 117, 246, 31);  // rgba(56,117,246,0.12)
    t.pillBg        = c("#2B3036");
    t.pillBorder    = c("#2E343C");
    t.treeFolder    = c("#6E7A8A");
    t.treeDevice    = c("#60A5FA");
    t.treeChannel   = c("#2DD4BF");
    t.treeOffline   = c("#475569");

    t.segmentedTrack   = c("#2B3036");
    t.segmentedThumb   = c("#3875F6");
    t.segmentedTextOff = c("#9AA1AB");
    t.timelineBg       = c("#22262B");
    t.timelineTrack    = c("#2B3036");
    t.timelineTick     = c("#9AA1AB");
    t.timelineClip     = c("#2D6CDF");
    t.timelinePlayhead = c("#EF4444");
    return t;
}

ThemeTokens ThemeTokens::preset(const QString &name)
{
    if (name.compare(QLatin1String("dark"), Qt::CaseInsensitive) == 0) {
        return dark();
    }
    return light();
}

ThemeManager &ThemeManager::instance()
{
    static ThemeManager m;
    return m;
}

void ThemeManager::apply(QApplication &app)
{
    m_app = &app;
    app.setStyle(QStringLiteral("Fusion"));
    restyle();
}

void ThemeManager::setPreset(const QString &name)
{
    m_tokens = ThemeTokens::preset(name);
    restyle();
    emit themeChanged();
}

void ThemeManager::restyle()
{
    if (!m_app) {
        return;
    }

    QPalette pal;
    pal.setColor(QPalette::Window, m_tokens.bgRoot);
    pal.setColor(QPalette::WindowText, m_tokens.text);
    pal.setColor(QPalette::Base, m_tokens.bgInput);
    pal.setColor(QPalette::AlternateBase, m_tokens.bgPanel);
    pal.setColor(QPalette::Text, m_tokens.text);
    pal.setColor(QPalette::Button, m_tokens.bgInput);
    pal.setColor(QPalette::ButtonText, m_tokens.text);
    pal.setColor(QPalette::Highlight, m_tokens.accent);
    pal.setColor(QPalette::HighlightedText, QColor(Qt::white));
    pal.setColor(QPalette::ToolTipBase, m_tokens.bgElevated);
    pal.setColor(QPalette::ToolTipText, m_tokens.text);
    pal.setColor(QPalette::PlaceholderText, m_tokens.muted);
    // Bevel roles: the Fusion style paints tab/frame edges from Light/Mid/Dark.
    // Left at Qt's defaults they stay bright, which shows up as a stray white
    // 1px highlight along tab bars in the dark theme (invisible in light mode).
    pal.setColor(QPalette::Light, m_tokens.bgPanel.lighter(115));
    pal.setColor(QPalette::Midlight, m_tokens.border);
    pal.setColor(QPalette::Mid, m_tokens.border);
    pal.setColor(QPalette::Dark, m_tokens.borderStrong);
    pal.setColor(QPalette::Shadow, m_tokens.bgRoot.darker(130));
    pal.setColor(QPalette::Disabled, QPalette::Text, m_tokens.muted);
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, m_tokens.muted);
    pal.setColor(QPalette::Disabled, QPalette::WindowText, m_tokens.muted);
    m_app->setPalette(pal);

    m_app->setStyleSheet(buildStyleSheet());
}

QString ThemeManager::buildStyleSheet() const
{
    QFile f(QStringLiteral(":/resources/theme.qss"));
    if (!f.open(QFile::ReadOnly | QFile::Text)) {
        return QString();
    }
    QString qss = QString::fromUtf8(f.readAll());

    // Template placeholders: %bgRoot%, %accent%, ... replaced by token values.
    QMap<QString, QString> rep;
    auto put = [&rep](const char *key, const QColor &col) {
        rep.insert(QStringLiteral("%%1%").arg(QString::fromLatin1(key)), col.name(QColor::HexArgb));
    };
    put("bgRoot", m_tokens.bgRoot);
    put("bgPanel", m_tokens.bgPanel);
    put("bgElevated", m_tokens.bgElevated);
    put("bgInput", m_tokens.bgInput);
    put("bgHover", m_tokens.bgHover);
    put("border", m_tokens.border);
    put("borderStrong", m_tokens.borderStrong);
    put("divider", m_tokens.divider);
    put("frameBorder", m_tokens.frameBorder);
    put("text", m_tokens.text);
    put("text2", m_tokens.text2);
    put("muted", m_tokens.muted);
    put("accent", m_tokens.accent);
    put("accent2", m_tokens.accent2);
    put("accentText", m_tokens.accentText);
    put("accentSoft", m_tokens.accentSoft);
    put("accentSoft2", m_tokens.accentSoft2);
    put("success", m_tokens.success);
    put("successSoft", m_tokens.successSoft);
    put("warning", m_tokens.warning);
    put("warningSoft", m_tokens.warningSoft);
    put("danger", m_tokens.danger);
    put("dangerSoft", m_tokens.dangerSoft);
    put("videoBg", m_tokens.videoBg);
    put("slotBg", m_tokens.slotBg);
    put("slotBorder", m_tokens.slotBorder);
    put("slotActiveBg", m_tokens.slotActiveBg);
    put("pillBg", m_tokens.pillBg);
    put("pillBorder", m_tokens.pillBorder);
    rep.insert(QStringLiteral("%radiusPanel%"), QString::number(m_tokens.radiusPanel));
    rep.insert(QStringLiteral("%radiusCard%"), QString::number(m_tokens.radiusCard));
    rep.insert(QStringLiteral("%radiusBtn%"), QString::number(m_tokens.radiusBtn));
    rep.insert(QStringLiteral("%fontFamily%"), m_tokens.fontFamily);
    rep.insert(QStringLiteral("%monoFamily%"), m_tokens.monoFamily);

    for (auto it = rep.constBegin(); it != rep.constEnd(); ++it) {
        qss.replace(it.key(), it.value());
    }
    return qss;
}

} // namespace zp
