#ifndef ZP_TIMELINE_SLIDER_H
#define ZP_TIMELINE_SLIDER_H

#include <QSlider>

namespace zp {

// Transport slider with a precise scrub tooltip under the pointer, like
// desktop players.
class TimelineSlider : public QSlider {
    Q_OBJECT
public:
    explicit TimelineSlider(Qt::Orientation orientation, QWidget *parent = nullptr);

    void setMediaDuration(double seconds) { m_duration = seconds; update(); }

protected:
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    // Media time under an x position, or -1 when the groove is not laid out.
    double timeAt(int x) const;
    static QString formatTime(double seconds);

    double m_duration = 0.0;
};

} // namespace zp

#endif // ZP_TIMELINE_SLIDER_H
