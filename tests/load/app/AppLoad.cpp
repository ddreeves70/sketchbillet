#include "AppLoad.h"

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QDeadlineTimer>
#include <QTreeWidget>

#include <algorithm>
#include <cstdio>

#include "sb/kernel_occt/OcctKernel.h"
#include "sb/plugins/Axes.h"
#include "sb/plugins/Drawings.h"
#include "sb/plugins/FeatureTree.h"
#include "sb/plugins/Grid.h"
#include "sb/plugins/Measure.h"
#include "sb/plugins/Modeling.h"
#include "sb/plugins/MoveHandles.h"
#include "sb/plugins/Parameters.h"
#include "sb/plugins/Properties.h"
#include "sb/plugins/Sketcher.h"
#include "sb/plugins/Timeline.h"
#include "sb/plugins/ViewOptions.h"
#include "sb/plugins/Viewer.h"
#include "sb/sketch_planegcs/PlaneGcsSolver.h"

namespace sb::load {

void settle() {
    for (int i = 0; i < 5; ++i) QApplication::processEvents();
}

App::App() : kernel(kernel::makeOcctKernel()), solver(sketch::makePlaneGcsSolver()) {
    host = std::make_unique<plugin::PluginHost>(kernel.get(), solver.get());
    host->provide<ui::UiRegistry>(ui);
    host->setSettings(pluginSettings);
    for (auto make :
         {plugins::modelingPlugin, plugins::featureTreePlugin, plugins::propertiesPlugin,
          plugins::viewOptionsPlugin, plugins::axesPlugin, plugins::gridPlugin, plugins::viewerPlugin,
          plugins::sketcherPlugin, plugins::moveHandlesPlugin, plugins::parametersPlugin,
          plugins::timelinePlugin, plugins::measurePlugin, plugins::drawingsPlugin})
        host->addBuiltin(make());
    host->loadAll();
    // Rebuilding in the background, as the app does (apps/sketchbillet/main.cpp).
    host->documents().setBackground([](std::function<void()> work) {
        QMetaObject::invokeMethod(qApp, std::move(work), Qt::QueuedConnection);
    });
    shell = std::make_unique<app::Shell>(*host, ui, settings);
    shell->askUnsaved = [](const QString&) { return app::Shell::Unsaved::Discard; };
    shell->resize(1280, 800);
    shell->show();
    settle();
}

App::~App() {
    shell.reset();
}

const model::Document& App::doc() const {
    return *host->documents().find(shell->activeDesign());
}

const model::RebuildReport* App::rebuild() const {
    return host->documents().lastRebuild(shell->activeDesign());
}

QTreeWidget* App::tree() const {
    auto* panel = shell->panelWidget(QStringLiteral("sb.featuretree.panel"));
    REQUIRE(panel);
    return panel->findChild<QTreeWidget*>(QStringLiteral("sb.featuretree.tree"));
}

QWidget* App::properties() const {
    return shell->panelWidget(QStringLiteral("sb.properties.panel"));
}

FreezeWatch::FreezeWatch() {
    timer_.setInterval(10);
    timer_.setTimerType(Qt::PreciseTimer);
    QObject::connect(&timer_, &QTimer::timeout, [this] { tick(); });
}

void FreezeWatch::tick() {
    const qint64 now = clock_.nsecsElapsed();
    worst_ = std::max(worst_, now - last_);
    last_ = now;
}

FreezeWatch::Times FreezeWatch::run(const std::function<void()>& work, const std::function<bool()>& done) {
    clock_.start();
    last_ = 0;
    worst_ = 0;
    timer_.start();
    work();  // like a click: the window does nothing else until it returns
    tick();
    const QDeadlineTimer limit(600'000);
    while (!done()) {
        if (limit.hasExpired()) FAIL("it didn't finish in 10 minutes");
        // Sleeps until something happens (the watch's timer wakes it every 10 ms):
        // spinning would take a core from a rebuild in the background.
        QApplication::processEvents(QEventLoop::AllEvents | QEventLoop::WaitForMoreEvents);
        tick();
    }
    Times times;
    times.seconds = static_cast<double>(clock_.nsecsElapsed()) / 1e9;
    // The repaints and anything else it set off, still watched.
    for (int i = 0; i < 5; ++i) {
        QApplication::processEvents();
        tick();
    }
    timer_.stop();
    times.freeze = static_cast<double>(worst_) / 1e9;
    return times;
}

void timeIt(Results& results, FreezeWatch& watch, const std::string& name, int n,
            const std::function<void()>& work, const std::function<bool()>& done) {
    std::fprintf(stderr, "  %s (n = %d)...\n", name.c_str(), n);
    const auto times = watch.run(work, done);
    results.record(name, n, times.seconds);
    results.record(name + "_freeze", n, times.freeze);
}

}  // namespace sb::load
