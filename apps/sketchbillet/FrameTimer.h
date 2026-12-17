#pragma once

// sketchbillet --time-frames <n>: how fast the 3D view draws the open design.
// It turns the camera once around the design in n frames, times each, prints
// what it found and quits. Run by hand on a real computer (tools/load/frames.py);
// CI has no graphics card, so it only checks this works on a virtual screen.

class QWidget;

namespace sb::app {

/// Times n frames of the first 3D view in `window`, which must be showing.
/// Prints one line for each of: frames a second, the slowest frame, the view's
/// size and its graphics driver.
/// @param window The app's window, with a design open.
/// @param frames How many frames to draw, 1 to 10000.
/// @return 0 when it timed them, 1 if there's no 3D view (the flat stand-in is
///         showing because this computer can't draw in 3D).
int timeFrames(QWidget& window, int frames);

}  // namespace sb::app
