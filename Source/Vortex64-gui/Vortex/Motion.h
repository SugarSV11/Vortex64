#pragma once

class QWidget;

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
} // namespace Motion
} // namespace Vortex
