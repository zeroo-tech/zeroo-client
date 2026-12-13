#ifndef ZP_PTZ_JOYSTICK_H
#define ZP_PTZ_JOYSTICK_H

#include <QWidget>

#include "platform/platform_api.h"

namespace zp {

// Circular PTZ joystick: a round disc with 8 chevrons around a center hub.
// Press anywhere and hold to move in that direction (decided by the angle from
// the center); drag to smoothly switch direction without lifting; drag back to
// the hub or release to stop. The hub itself acts as a Stop button.
//
// The widget only reports intent — it emits directionPressed(Type) on press /
// direction change and released() on release. The owning panel wraps these into
// a PtzCommand with the current speed and forwards them through the platform.
class PtzJoystick : public QWidget {
    Q_OBJECT
public:
    explicit PtzJoystick(QWidget *parent = nullptr);

    QSize sizeHint() const override;

signals:
    void directionPressed(zp::PtzCommand::Type type);
    void released();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    // Geometry helpers.
    QPointF center() const;
    qreal radius() const;
    int dirAt(const QPointF &pos) const; // -1 = hub / dead zone, else 0..7

    static PtzCommand::Type typeForDir(int dir);

    bool m_pressed = false;
    int m_dir = -1;       // active direction 0..7 while pressed (-1 = hub/none)
    int m_hover = -1;     // sector under the cursor for a subtle glow
    bool m_hubHover = false;
};

} // namespace zp

#endif // ZP_PTZ_JOYSTICK_H
