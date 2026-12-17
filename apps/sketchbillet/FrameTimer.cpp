#include "FrameTimer.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QPaintEvent>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <vector>

#include "sb/view/ViewWidget.h"

namespace sb::app {

namespace {

// v turned by `angle` radians about the unit axis k (Rodrigues).
kernel::Vec3 turn(const kernel::Vec3& v, const kernel::Vec3& k, double angle) {
    const double c = std::cos(angle), s = std::sin(angle);
    const double dot = k.x * v.x + k.y * v.y + k.z * v.z;
    const kernel::Vec3 cross{k.y * v.z - k.z * v.y, k.z * v.x - k.x * v.z, k.x * v.y - k.y * v.x};
    return {v.x * c + cross.x * s + k.x * dot * (1 - c), v.y * c + cross.y * s + k.y * dot * (1 - c),
            v.z * c + cross.z * s + k.z * dot * (1 - c)};
}

}  // namespace

int timeFrames(QWidget& window, int frames) {
    // Give the 3D views time to start and draw, as --screenshot does.
    QElapsedTimer waited;
    waited.start();
    while (waited.elapsed() < 1500) QApplication::processEvents(QEventLoop::AllEvents, 50);
    view::ViewWidget* pane = nullptr;
    for (auto* v : window.findChildren<view::ViewWidget*>())
        if (v->isVisible() && v->isValid()) {
            pane = v;
            break;
        }
    if (!pane) {
        std::fprintf(
            stderr,
            "error: there's no 3D view to time. This computer can't draw in 3D (or there's no screen), "
            "so the app shows its flat view instead. Run it on a computer with a screen and graphics "
            "drivers.\n");
        return 1;
    }

    const auto start = pane->cameraPlace();
    const kernel::Vec3 arm{start.eye.x - start.at.x, start.eye.y - start.at.y, start.eye.z - start.at.z};
    // One frame drawn and finished: the work the graphics card does for it, not
    // just the asking.
    auto draw = [pane] {
        QPaintEvent paint(pane->rect());
        QCoreApplication::sendEvent(pane, &paint);
        pane->makeCurrent();
        pane->context()->functions()->glFinish();
        pane->doneCurrent();
    };
    draw();  // the first frame sets things up; it isn't counted

    std::vector<double> times;
    times.reserve(static_cast<std::size_t>(frames));
    QElapsedTimer all;
    all.start();
    for (int i = 1; i <= frames; ++i) {
        const double angle = 2 * std::numbers::pi * i / frames;
        auto place = start;
        const auto eye = turn(arm, start.up, angle);
        place.eye = {start.at.x + eye.x, start.at.y + eye.y, start.at.z + eye.z};
        pane->setCameraPlace(place);
        QElapsedTimer one;
        one.start();
        draw();
        times.push_back(static_cast<double>(one.nsecsElapsed()) / 1e9);
    }
    const double total = static_cast<double>(all.nsecsElapsed()) / 1e9;
    pane->setCameraPlace(start);

    const double slowest = *std::max_element(times.begin(), times.end());
    std::sort(times.begin(), times.end());
    const double middle = times[times.size() / 2];
    pane->makeCurrent();
    const auto* renderer =
        reinterpret_cast<const char*>(pane->context()->functions()->glGetString(GL_RENDERER));
    const auto* version =
        reinterpret_cast<const char*>(pane->context()->functions()->glGetString(GL_VERSION));
    pane->doneCurrent();
    const qreal ratio = pane->devicePixelRatioF();
    std::printf("frames: %d in %.2f s, %.0f a second\n", frames, total, frames / total);
    std::printf("middle frame: %.1f ms\n", middle * 1000);
    std::printf("slowest frame: %.1f ms\n", slowest * 1000);
    std::printf("view: %d x %d pixels\n", static_cast<int>(pane->width() * ratio),
                static_cast<int>(pane->height() * ratio));
    std::printf("graphics: %s, OpenGL %s\n", renderer ? renderer : "unknown", version ? version : "unknown");
    return 0;
}

}  // namespace sb::app
