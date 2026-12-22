// The app with designs rebuilding in the background (apps/sketchbillet/main.cpp,
// plugin::DocumentList::setBackground()): the window stays live, says so after
// 0.3 s, and catches up when the rebuild finishes. A sketch solver that takes
// 0.8 s a sketch makes the rebuilds long enough to watch.

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QLabel>
#include <QSettings>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QTreeWidget>

#include <algorithm>
#include <filesystem>
#include <functional>
#include <memory>

#include "AppSettings.h"
#include "AppUi.h"
#include "Shell.h"
#include "sb/kernel_occt/OcctKernel.h"
#include "sb/plugin/PluginHost.h"
#include "sb/plugins/Axes.h"
#include "sb/plugins/FeatureTree.h"
#include "sb/plugins/Grid.h"
#include "sb/plugins/Modeling.h"
#include "sb/plugins/Properties.h"
#include "sb/plugins/Sketcher.h"
#include "sb/plugins/ViewOptions.h"
#include "sb/plugins/Viewer.h"
#include "sb/sketch/Solver.h"
#include "sb/sketch_planegcs/PlaneGcsSolver.h"

using namespace sb;

namespace {

// The real solver, taking its time.
struct SlowSolver final : sketch::ISketchSolver {
    std::unique_ptr<sketch::ISketchSolver> real = sketch::makePlaneGcsSolver();
    sketch::SolveResult solve(const sketch::Sketch& s) override {
        QThread::msleep(800);
        return real->solve(s);
    }
    sketch::SolveResult drag(const sketch::Sketch& s, const std::vector<sketch::Pull>& pulls) override {
        return real->drag(s, pulls);
    }
};

struct App {
    QTemporaryDir dir;
    QSettings settings{dir.filePath(QStringLiteral("settings.ini")), QSettings::IniFormat};
    std::unique_ptr<kernel::IKernel> kernel = kernel::makeOcctKernel();
    SlowSolver solver;
    app::AppSettings pluginSettings{settings};
    app::AppUi ui;
    plugin::PluginHost host{kernel.get(), &solver};
    std::unique_ptr<app::Shell> shell;

    App() {
        host.provide<ui::UiRegistry>(ui);
        host.setSettings(pluginSettings);
        for (auto make : {plugins::modelingPlugin, plugins::featureTreePlugin, plugins::propertiesPlugin,
                          plugins::viewOptionsPlugin, plugins::axesPlugin, plugins::gridPlugin,
                          plugins::viewerPlugin, plugins::sketcherPlugin})
            host.addBuiltin(make());
        host.loadAll();
        host.documents().setBackground([](std::function<void()> work) {
            QMetaObject::invokeMethod(qApp, std::move(work), Qt::QueuedConnection);
        });
        shell = std::make_unique<app::Shell>(host, ui, settings);
        shell->askUnsaved = [](const QString&) { return app::Shell::Unsaved::Discard; };
        shell->show();
        waitFor([this] { return !shell->rebuilding(); });
    }
    ~App() { shell.reset(); }

    // Runs the window's events for `ms`, and returns the longest it went
    // without handling one (s), as a timer due every 10 ms sees it.
    double live(int ms, const std::function<bool()>& stopWhen = [] { return false; }) {
        QElapsedTimer clock;
        clock.start();
        qint64 last = 0, worst = 0;
        QTimer tick;
        tick.setInterval(10);
        QObject::connect(&tick, &QTimer::timeout, [&] {
            worst = std::max(worst, clock.elapsed() - last);
            last = clock.elapsed();
        });
        tick.start();
        while (clock.elapsed() < ms && !stopWhen())
            QApplication::processEvents(QEventLoop::AllEvents | QEventLoop::WaitForMoreEvents);
        worst = std::max(worst, clock.elapsed() - last);
        return static_cast<double>(worst) / 1000;
    }
    void waitFor(const std::function<bool()>& done) {
        live(20'000, done);
        REQUIRE(done());
    }
    void run(std::string_view command, const model::Args& args) {
        REQUIRE(host.documents().run(shell->activeDesign(), command, args).empty());
    }
    FeatureId last() {
        const auto* doc = host.documents().find(shell->activeDesign());
        return doc->featureAt(doc->featureCount() - 1).id();
    }
    QWidget* busy() { return shell->findChild<QWidget*>(QStringLiteral("sb.shell.rebuilding")); }
    QLabel* freedom() {
        return shell->panelWidget(QStringLiteral("sb.properties.panel"))
            ->findChild<QLabel*>(QStringLiteral("freedom"));
    }
};

}  // namespace

TEST_CASE("the window stays live while a design rebuilds, and says so after 0.3 s", "[app][background]") {
    App app;
    REQUIRE(app.busy());
    app.run("feature.add_sketch", {});  // 0.8 s to solve
    CHECK(app.shell->rebuilding());
    // Quick changes don't flicker it: nothing for the first 0.3 s.
    const double first = app.live(150);
    CHECK_FALSE(app.busy()->isVisible());
    // Then it says so, and the window has kept handling events all along.
    const double then = app.live(350);
    CHECK(app.shell->rebuilding());
    CHECK(app.busy()->isVisible());
    CHECK(std::max(first, then) < 0.6);  // 0.8 s or more if it waited for the solver
    app.waitFor([&] { return !app.shell->rebuilding(); });
    app.live(50);
    CHECK_FALSE(app.busy()->isVisible());
    // The feature tree caught up.
    auto* tree = app.shell->panelWidget(QStringLiteral("sb.featuretree.panel"))
                     ->findChild<QTreeWidget*>(QStringLiteral("sb.featuretree.tree"));
    REQUIRE(tree->topLevelItemCount() == 1);
    CHECK(tree->topLevelItem(0)->text(0).startsWith(QStringLiteral("Sketch1")));
}

TEST_CASE("Properties says it's working out a step that isn't built yet", "[app][background]") {
    App app;
    app.run("feature.add_sketch", {});  // 0.8 s to solve
    app.host.selection().set(app.shell->activeDesign(), {app.last()});
    app.live(100);
    REQUIRE(app.shell->rebuilding());
    REQUIRE(app.freedom());
    CHECK(app.freedom()->text() == QStringLiteral("working it out..."));
    app.waitFor([&] { return !app.shell->rebuilding(); });
    app.live(50);
    CHECK(app.freedom()->text().startsWith(QStringLiteral("0")));
}

TEST_CASE("exporting waits for the rebuild, so the file is the design as it is now", "[app][background]") {
    App app;
    app.run("feature.add_sketch", {});
    app.waitFor([&] { return !app.shell->rebuilding(); });
    app.run("feature.add_box", {{"size", kernel::Vec3{10, 20, 30}}});
    app.run("feature.add_sketch", {{"plane", std::string("xz")}});  // 0.8 s
    REQUIRE(app.shell->rebuilding());
    const auto file = std::filesystem::path(app.dir.filePath(QStringLiteral("box.stl")).toStdWString());
    CHECK(app.shell->exportDesign(file).empty());
    CHECK_FALSE(app.shell->rebuilding());
    CHECK(std::filesystem::file_size(file) > 0);
}
