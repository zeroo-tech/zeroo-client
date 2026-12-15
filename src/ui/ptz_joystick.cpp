#include "ui/ptz_joystick.h"
#include "ui/icons.h"
#include "ui/theme.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QtMath>

namespace zp {

PtzJoystick::PtzJoystick(QWidget *parent)
    : QWidget(parent)
{
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);
    setMinimumSize(150, 150);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

QSize PtzJoystick::sizeHint() const
{
    return QSize(184, 184);
}

QPointF PtzJoystick::center() const
{
    return QPointF(width() / 2.0, height() / 2.0);
}

qreal PtzJoystick::radius() const
{
    return qMax(0.0, qMin(width(), height()) / 2.0 - 4.0);
}

int PtzJoystick::dirAt(const QPointF &pos) const
{
    const QPointF c = center();
    const qreal r = radius();
    const QPointF v = pos - c;
    const qreal dist = std::hypot(v.x(), v.y());
    if (dist < r * 0.30) {
        return -1; // inside the hub / dead zone
    }
    // 0 deg = up, increasing clockwise. atan2(dx, -dy) gives that directly.
    qreal deg = qRadiansToDegrees(std::atan2(v.x(), -v.y()));
    if (deg < 0) {
        deg += 360.0;
    }
    int idx = static_cast<int>(qRound(deg / 45.0)) % 8;
    return (idx + 8) % 8;
}

PtzCommand::Type PtzJoystick::typeForDir(int dir)
{
    switch (dir) {
    case 0: return PtzCommand::Up;
    case 1: return PtzCommand::UpRight;
    case 2: return PtzCommand::Right;
    case 3: return PtzCommand::DownRight;
    case 4: return PtzCommand::Down;
    case 5: return PtzCommand::DownLeft;
    case 6: return PtzCommand::Left;
    case 7: return PtzCommand::UpLeft;
    default: return PtzCommand::Stop;
    }
}

void PtzJoystick::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const ThemeTokens t = ThemeManager::instance().tokens();
    const bool on = isEnabled();

    const QPointF c = center();
    const qreal r = radius();
    const QRectF disc(c.x() - r, c.y() - r, r * 2, r * 2);

    const QColor edge = on ? t.border : t.divider;
    const QColor ink = on ? t.text2 : t.muted;

    // ---- Disc face: soft radial fill ----
    QRadialGradient face(c, r);
    face.setColorAt(0.0, t.bgElevated);
    face.setColorAt(0.72, t.bgInput);
    face.setColorAt(1.0, t.bgPanel);
    p.setPen(Qt::NoPen);
    p.setBrush(face);
    p.drawEllipse(disc);

    // Outer ring.
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(edge, 1.4));
    p.drawEllipse(disc);

    // ---- 8 direction triangles (web PTZ icon font) ----
    static const icons::Glyph kDir[8] = {
        icons::PtzDirUp,    icons::PtzDirUpRight,
        icons::PtzDirRight, icons::PtzDirDownRight,
        icons::PtzDirDown,  icons::PtzDirDownLeft,
        icons::PtzDirLeft,  icons::PtzDirUpLeft,
    };
    const qreal ring = r * 0.62;
    const int glyphPx = qMax(14, qRound(r * 0.30));   // web: 24 px in a 174 px pad
    for (int i = 0; i < 8; ++i) {
        const qreal a = qDegreesToRadians(i * 45.0);
        const QPointF at(c.x() + ring * std::sin(a), c.y() - ring * std::cos(a));
        const bool hot = on && ((m_pressed && m_dir == i) || (!m_pressed && m_hover == i));

        if (hot) {
            // Soft accent glow behind the active direction.
            QRadialGradient glow(at, glyphPx * 0.85);
            QColor g = t.accent;
            g.setAlpha(m_pressed ? 120 : 70);
            glow.setColorAt(0.0, g);
            g.setAlpha(0);
            glow.setColorAt(1.0, g);
            p.setPen(Qt::NoPen);
            p.setBrush(glow);
            p.drawEllipse(at, glyphPx * 0.85, glyphPx * 0.85);
        }

        const QColor chevColor = hot ? t.accent : ink;
        const QPixmap pm = icons::glyph(kDir[i], chevColor, glyphPx);
        p.drawPixmap(QPointF(at.x() - glyphPx / 2.0, at.y() - glyphPx / 2.0), pm);
    }

    // ---- Center hub: web shows the auto-rotate mark here; our platform has
    // no auto-rotate command, so the hub keeps its "stop" behaviour ----
    const bool hubHot = on && (m_pressed ? m_dir < 0 : m_hubHover);
    if (hubHot) {
        QRadialGradient glow(c, glyphPx * 0.9);
        QColor g = t.accent;
        g.setAlpha(m_pressed ? 120 : 70);
        glow.setColorAt(0.0, g);
        g.setAlpha(0);
        glow.setColorAt(1.0, g);
        p.setPen(Qt::NoPen);
        p.setBrush(glow);
        p.drawEllipse(c, glyphPx * 0.9, glyphPx * 0.9);
    }
    const QPixmap hubPm = icons::glyph(icons::PtzRotate,
                                       hubHot ? t.accent : ink, glyphPx);
    p.drawPixmap(QPointF(c.x() - glyphPx / 2.0, c.y() - glyphPx / 2.0), hubPm);
}

void PtzJoystick::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || !isEnabled()) {
        event->ignore();
        return;
    }
    m_pressed = true;
    const int d = dirAt(event->localPos());
    if (d != m_dir) {
        m_dir = d;
        emit directionPressed(d < 0 ? PtzCommand::Stop : typeForDir(d));
    }
    update();
}

void PtzJoystick::mouseMoveEvent(QMouseEvent *event)
{
    if (!isEnabled()) {
        return;
    }
    const int d = dirAt(event->localPos());
    if (m_pressed) {
        if (d != m_dir) {
            m_dir = d;
            emit directionPressed(d < 0 ? PtzCommand::Stop : typeForDir(d));
        }
        update();
    } else {
        // Hover highlight only.
        if (d != m_hover || (m_hubHover != (d < 0))) {
            m_hover = d;
            m_hubHover = (d < 0);
            update();
        }
    }
}

void PtzJoystick::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        return;
    }
    if (m_pressed) {
        m_pressed = false;
        m_dir = -1;
        emit released();
        update();
    }
}

void PtzJoystick::leaveEvent(QEvent *event)
{
    Q_UNUSED(event);
    if (!m_pressed && (m_hover != -1 || m_hubHover)) {
        m_hover = -1;
        m_hubHover = false;
        update();
    }
}

} // namespace zp
