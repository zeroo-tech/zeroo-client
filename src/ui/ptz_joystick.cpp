#include "ui/ptz_joystick.h"
#include "ui/theme.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QtMath>

namespace zp {

namespace {

// Draw a rounded chevron pointing "up" (toward -y), centered at `at`, rotated by
// `rotDeg` clockwise. `size` is the chevron box in pixels.
void drawChevron(QPainter &p, const QPointF &at, qreal rotDeg, qreal size,
                 const QColor &color, qreal strokeW)
{
    p.save();
    p.translate(at);
    p.rotate(rotDeg);
    const qreal k = size / 24.0;
    p.scale(k, k);

    QPainterPath chevron;
    chevron.moveTo(-5.0, 1.6);
    chevron.lineTo(0.0, -3.6);
    chevron.lineTo(5.0, 1.6);

    QPen pen(color, strokeW);
    pen.setJoinStyle(Qt::RoundJoin);
    pen.setCapStyle(Qt::RoundCap);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    p.drawPath(chevron);
    p.restore();
}

} // namespace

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

    // Inner guide ring just inside the chevron band.
    p.setPen(QPen(edge, 1.0));
    const qreal guide = r * 0.90;
    p.drawEllipse(QRectF(c.x() - guide, c.y() - guide, guide * 2, guide * 2));

    // ---- 8 directional chevrons ----
    const qreal chevR = r * 0.66;
    const qreal chevSize = qMax(14.0, r * 0.34);
    for (int i = 0; i < 8; ++i) {
        const qreal a = qDegreesToRadians(i * 45.0);
        const QPointF at(c.x() + chevR * std::sin(a), c.y() - chevR * std::cos(a));
        const bool hot = on && ((m_pressed && m_dir == i) || (!m_pressed && m_hover == i));

        if (hot) {
            // Soft accent glow behind the active chevron.
            QRadialGradient glow(at, chevSize * 0.95);
            QColor g = t.accent;
            g.setAlpha(m_pressed ? 120 : 70);
            glow.setColorAt(0.0, g);
            g.setAlpha(0);
            glow.setColorAt(1.0, g);
            p.setPen(Qt::NoPen);
            p.setBrush(glow);
            p.drawEllipse(at, chevSize * 0.95, chevSize * 0.95);
        }

        const QColor chevColor = hot ? t.accent : ink;
        drawChevron(p, at, i * 45.0, chevSize, chevColor, qMax(1.8, chevSize * 0.16));
    }

    // ---- Center hub (acts as Stop) ----
    const qreal hubR = r * 0.30;
    const bool hubHot = on && (m_pressed ? m_dir < 0 : m_hubHover);
    QRadialGradient hubGrad(c, hubR);
    hubGrad.setColorAt(0.0, t.bgElevated);
    hubGrad.setColorAt(1.0, t.bgInput);
    p.setPen(QPen(hubHot ? t.accent : edge, hubHot ? 1.6 : 1.2));
    p.setBrush(hubGrad);
    p.drawEllipse(c, hubR, hubR);

    // Stop glyph: a small rounded square.
    const qreal sq = hubR * 0.82;
    QRectF sqr(c.x() - sq / 2, c.y() - sq / 2, sq, sq);
    p.setPen(Qt::NoPen);
    p.setBrush(hubHot ? t.accent : (on ? t.text2 : t.muted));
    p.drawRoundedRect(sqr, sq * 0.16, sq * 0.16);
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
