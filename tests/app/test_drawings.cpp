// Tests for the Drawing panel (sb.drawings): a design's sheets next to the 3D
// view, the sheet tabs and +, dragging views, the Drawing toolbar's views and
// exports, and File > Export as PDF or DXF.

#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QApplication>
#include <QMouseEvent>
#include <QSettings>
#include <QTabBar>
#include <QTemporaryDir>
#include <QToolButton>

#include <cmath>
#include <fstream>
#include <memory>
#include <string>

#include "AppSettings.h"
#include "AppUi.h"
#include "Shell.h"
#include "sb/kernel_occt/OcctKernel.h"
#include "sb/model/Commands.h"
#include "sb/model/Document.h"
#include "sb/plugin/PluginHost.h"
#include "sb/plugins/Drawings.h"
#include "sb/plugins/Modeling.h"
#include "sb/plugins/Viewer.h"
#include "sb/sketch_planegcs/PlaneGcsSolver.h"

using namespace sb;

namespace {

void settle() {
    for (int i = 0; i < 5; ++i) QApplication::processEvents();
}

struct App {
    QTemporaryDir dir;
    QSettings settings{dir.filePath(QStringLiteral("settings.ini")), QSettings::IniFormat};
    std::unique_ptr<kernel::IKernel> kernel = kernel::makeOcctKernel();
    std::unique_ptr<sketch::ISketchSolver> solver = sketch::makePlaneGcsSolver();
    app::AppSettings pluginSettings{settings};
    app::AppUi ui;
    plugin::PluginHost host{kernel.get(), solver.get()};
    std::unique_ptr<app::Shell> shell;

    App() {
        model::setDrawingDefaults(model::defaultsForCountry("US"));
        host.provide<ui::UiRegistry>(ui);
        host.setSettings(pluginSettings);
        host.addBuiltin(plugins::modelingPlugin());
        host.addBuiltin(plugins::viewerPlugin());
        host.addBuiltin(plugins::drawingsPlugin());
        host.loadAll();
        shell = std::make_unique<app::Shell>(host, ui, settings);
        shell->askUnsaved = [](const QString&) { return app::Shell::Unsaved::Discard; };
        shell->resize(1280, 800);
        shell->show();
        settle();
        // A 60 x 30 x 4 mm plate.
        REQUIRE(host.documents()
                    .execute(file(),
                             std::make_unique<model::AddFeatureCommand>(std::make_unique<model::BoxFeature>(
                                 "Box1", kernel::Vec3{}, kernel::Vec3{60, 30, 4})))
                    .empty());
        settle();
    }
    ~App() { model::setDrawingDefaults({}); }

    DocId file() { return host.documents().activeDesign(); }
    const model::Document& doc() { return *host.documents().find(file()); }
    QWidget* panel() { return shell->panelWidget(QStringLiteral("sb.drawings.panel")); }
    // SheetCanvas has no Q_OBJECT (no moc), so it's found as a QWidget by its name.
    plugins::SheetCanvas* canvas() {
        return static_cast<plugins::SheetCanvas*>(
            panel()->findChild<QWidget*>(QStringLiteral("sb.drawings.canvas")));
    }
    QTabBar* tabs() { return panel()->findChild<QTabBar*>(QStringLiteral("sb.drawings.sheets")); }
    void trigger(const char* id) {
        auto* a = shell->action(id);
        REQUIRE(a);
        REQUIRE(a->isEnabled());
        a->trigger();
        settle();
    }
    const model::DrawnView& drawnView(const char* name) {
        const auto* drawn = canvas()->drawn();
        REQUIRE(drawn);
        for (const auto& v : drawn->views)
            if (v.name == name) return v;
        FAIL("no view " << name);
        return drawn->views.front();
    }
    // Drags with the left button, as the student does.
    void drag(QPointF from, QPointF by) {
        auto* c = canvas();
        auto send = [c](QEvent::Type type, QPointF at, Qt::MouseButton button, Qt::MouseButtons held) {
            QMouseEvent e(type, at, c->mapToGlobal(at), button, held, Qt::NoModifier);
            QApplication::sendEvent(c, &e);
        };
        send(QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
        for (int i = 1; i <= 4; ++i)
            send(QEvent::MouseMove, from + by * (i / 4.0), Qt::NoButton, Qt::LeftButton);
        send(QEvent::MouseButtonRelease, from + by, Qt::LeftButton, Qt::NoButton);
        settle();
    }
};

}  // namespace

TEST_CASE("the Drawing panel is a tab next to the 3D view, and says how to add a sheet", "[app][drawing]") {
    App app;
    REQUIRE(app.panel());
    // The 3D view shows first; the Drawing is the tab beside it.
    CHECK_FALSE(app.panel()->isVisible());
    CHECK(app.host.toolbarMode().empty());
    app.ui.showPanel("sb.drawings.panel");
    settle();
    CHECK(app.panel()->isVisible());
    // While the sheet shows, so does the Drawing toolbar tab.
    CHECK(app.host.toolbarMode() == plugins::kDrawingMode);
    CHECK_FALSE(app.canvas()->drawn());  // no sheets yet
    CHECK_FALSE(app.tabs()->isVisible());
    // Back to the 3D view: the usual toolbar.
    app.ui.showPanel("sb.viewer.main");
    settle();
    CHECK(app.host.toolbarMode().empty());
}

TEST_CASE("New drawing sheet adds a sheet and shows it, with a tab for each sheet", "[app][drawing]") {
    App app;
    app.trigger("sb.drawings.new_sheet_model");
    REQUIRE(app.doc().drawings().sheets.size() == 1);
    CHECK(app.panel()->isVisible());
    const auto* drawn = app.canvas()->drawn();
    REQUIRE(drawn);
    CHECK(drawn->views.size() == 3);
    CHECK(drawn->size.x == 279.4);  // Letter, from a US computer
    REQUIRE(app.tabs()->count() == 1);
    CHECK(app.tabs()->tabText(0) == "Sheet 1");

    // + adds another, and shows it.
    auto* plus = app.panel()->findChild<QToolButton*>(QStringLiteral("sb.drawings.add_sheet"));
    REQUIRE(plus);
    plus->click();
    settle();
    REQUIRE(app.doc().drawings().sheets.size() == 2);
    CHECK(app.tabs()->count() == 2);
    CHECK(app.tabs()->currentIndex() == 1);
    CHECK(app.canvas()->sheet() == app.doc().drawings().sheets[1].id);
    // Clicking a tab shows its sheet.
    app.tabs()->setCurrentIndex(0);
    settle();
    CHECK(app.canvas()->sheet() == app.doc().drawings().sheets[0].id);

    // Show drawing sheets brings the sheets back from the 3D view.
    app.ui.showPanel("sb.viewer.main");
    settle();
    CHECK_FALSE(app.panel()->isVisible());
    app.trigger("sb.drawings.show");
    CHECK(app.panel()->isVisible());

    // Undo takes the sheet away, and its tab.
    REQUIRE(app.host.documents().undo(app.file()));
    settle();
    CHECK(app.tabs()->count() == 1);
}

TEST_CASE("dragging a view moves it, and a view made from it stays lined up", "[app][drawing]") {
    App app;
    app.trigger("sb.drawings.new_sheet_model");
    auto* c = app.canvas();
    const auto front = app.drawnView("Front");
    const auto top = app.drawnView("Top");
    const double zoom = c->zoom();

    // Drag the front 60 pixels right and 40 up.
    app.drag(c->toScreen(front.at), {60, -40});
    const auto* moved = app.doc().drawings().sheets[0].findView(std::string_view("Front"));
    REQUIRE(moved->at);
    CHECK(std::abs(moved->at->x - (front.at.x + 60 / zoom)) < 1e-6);
    CHECK(std::abs(moved->at->y - (front.at.y + 40 / zoom)) < 1e-6);
    CHECK(app.doc().undoLabel() == "Move Front");
    // The top, placed by itself above it, comes along.
    CHECK(std::abs(app.drawnView("Top").at.x - moved->at->x) < 1e-6);
    CHECK(app.drawnView("Top").at.y > top.at.y);

    // The top dragged sideways and up only goes up: it stays above the front.
    const auto topNow = app.drawnView("Top");
    app.drag(c->toScreen(topNow.at), {80, -30});
    CHECK(std::abs(app.drawnView("Top").at.x - moved->at->x) < 1e-6);
    CHECK(std::abs(app.drawnView("Top").at.y - (topNow.at.y + 30 / zoom)) < 1e-6);

    // A click on the paper picks nothing; dragging it pans, and moves no view.
    const auto before = app.doc().drawings();
    app.drag(c->toScreen({5, 5}), {30, 30});
    CHECK(c->pickedView() == DrawingViewId{});
    CHECK(app.doc().drawings() == before);
}

TEST_CASE("the Drawing toolbar adds base and projected views, and deletes the picked one", "[app][drawing]") {
    App app;
    app.trigger("sb.drawings.new_sheet_model");
    // Projected views need a picked view.
    CHECK_FALSE(app.shell->action("sb.drawings.projected_view.iso")->isEnabled());
    CHECK_FALSE(app.shell->action("sb.drawings.delete_view")->isEnabled());

    app.trigger("sb.drawings.base_view.back");
    CHECK(app.doc().drawings().sheets[0].findView(std::string_view("Back")));

    const auto* right = app.doc().drawings().sheets[0].findView(std::string_view("Right"));
    REQUIRE(right);
    const DrawingViewId rightId = right->id;  // the drawings are replaced by each change
    app.canvas()->pickView(rightId);
    settle();
    // From the right side: the back is next to it, the left isn't.
    CHECK(app.shell->action("sb.drawings.projected_view.back")->isEnabled());
    CHECK_FALSE(app.shell->action("sb.drawings.projected_view.left")->isEnabled());
    app.trigger("sb.drawings.projected_view.back");
    const auto& views = app.doc().drawings().sheets[0].views;
    CHECK(views.back().name == "Back 2");
    CHECK(views.back().from == rightId);

    app.trigger("sb.drawings.iso_view");
    CHECK(app.doc().drawings().sheets[0].findView(std::string_view("Iso")));

    // Delete View takes the right side off, and the back made from it.
    app.canvas()->pickView(app.doc().drawings().sheets[0].findView(std::string_view("Right"))->id);
    settle();
    app.trigger("sb.drawings.delete_view");
    CHECK_FALSE(app.doc().drawings().sheets[0].findView(std::string_view("Right")));
    CHECK_FALSE(app.doc().drawings().sheets[0].findView(std::string_view("Back 2")));
    CHECK(app.canvas()->pickedView() == DrawingViewId{});
}

TEST_CASE("a drawing exports as PDF and DXF, from the Drawing tab and File > Export", "[app][drawing]") {
    App app;
    // Without sheets, File > Export can't make a PDF, and says how to add one.
    const auto none = app.shell->exportDesign(app.dir.filePath(QStringLiteral("none.pdf")).toStdWString());
    REQUIRE(none.size() == 1);
    CHECK(none.front().code == "export.no_sheet");

    app.trigger("sb.drawings.new_sheet_model");
    QString asked;
    app.ui.answerSaveFile = [&](const QString&, const QString& filter, const QString& suggested) {
        asked = filter;
        return app.dir.filePath(suggested);
    };
    app.trigger("sb.drawings.export_pdf");
    CHECK(asked.contains(QStringLiteral("*.pdf")));
    const auto read = [&](const QString& name) {
        std::ifstream in(app.dir.filePath(name).toStdString(), std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    CHECK(read(QStringLiteral("Untitled.pdf")).rfind("%PDF-1.4", 0) == 0);
    app.trigger("sb.drawings.export_dxf");
    CHECK(read(QStringLiteral("Untitled Sheet 1.dxf")).find("AC1009") != std::string::npos);

    // File > Export, by the name's ending.
    CHECK(app.shell->exportDesign(app.dir.filePath(QStringLiteral("all.pdf")).toStdWString()).empty());
    CHECK(read(QStringLiteral("all.pdf")).find("/Count 1") != std::string::npos);
    CHECK(app.shell->exportDesign(app.dir.filePath(QStringLiteral("first.dxf")).toStdWString()).empty());
    CHECK(read(QStringLiteral("first.dxf")).find("ENTITIES") != std::string::npos);
}
