#pragma once

class QWidget;
class QPainter;
class QPainterPath;
class QColor;
#include <QPointF>

// The movement of the interface: short, eased, never in the way. Off on the offscreen platform (the tests read
// pixels) and with VORTEX_NO_ANIM set.
namespace Vortex
{
namespace Motion
{
bool Enabled();
// What the widget shows now fades out over what it shows next: call it just before changing the widget
void CrossFade(QWidget * Widget, int Milliseconds = 220);
// One step of a value towards its goal (a smooth approach, frame by frame); snaps when it is close
double Approach(double Value, double Goal, double Rate = 0.22);
// A page change: what was shown fades and drifts away while the new page (already current in its stack) slides in
// from Direction (+1 from below, -1 from above). Call it just before changing the page, with the stack.
void SlideTo(QWidget * Stack, QWidget * NewPage, int Direction, int Milliseconds = 320);

// The ripple of a press: a circle of light that grows from where the button was pressed and fades away
class Ripple
{
public:
    void Start(QWidget * Owner, const QPointF & Center);
    void Paint(QPainter & P, const QPainterPath & Clip, const QColor & Color) const;
    bool Active() const
    {
        return m_Progress >= 0.0 && m_Progress < 1.0;
    }

private:
    QPointF m_Center;
    double m_Progress = -1.0;
    double m_Radius = 0.0;
};
} // namespace Motion
} // namespace Vortex
