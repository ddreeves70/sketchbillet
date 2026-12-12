// Tests for the desktop shell and its built-in panels, driven like a student would:
// menu items, picking rows, typing numbers.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QColorDialog>
#include <QComboBox>
#include <QCompleter>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPalette>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QShortcut>
#include <QSpinBox>
#include <QStatusBar>
#include <QTabBar>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QWidgetAction>

#include <cstring>
#include <memory>
#include <numbers>

#include "AppSettings.h"
#include "AppUi.h"
#include "Icons.h"
#include "Ribbon.h"
#include "Shell.h"
#include "sb/grid/Grid.h"
#include "sb/io/SketchBilletFile.h"
#include "sb/kernel_occt/OcctKernel.h"
#include "sb/model/AssemblyCommands.h"
#include "sb/model/Commands.h"
#include "sb/model/ConstructionPlane.h"
#include "sb/model/Draft.h"
#include "sb/model/Feature.h"
#include "sb/model/Holes.h"
#include "sb/model/Loft.h"
#include "sb/model/Mirror.h"
#include "sb/model/Pattern.h"
#include "sb/model/Rib.h"
#include "sb/model/Shell.h"
#include "sb/model/Sweep.h"
#include "sb/model/Thread.h"
#include "sb/plugin/PluginHost.h"
#include "sb/plugins/Axes.h"
#include "sb/plugins/FeatureTree.h"
#include "sb/plugins/Grid.h"
#include "sb/plugins/Modeling.h"
#include "sb/plugins/Properties.h"
#include "sb/plugins/Sketcher.h"
#include "sb/plugins/ViewOptions.h"
#include "sb/plugins/Viewer.h"
#include "sb/sketch_planegcs/PlaneGcsSolver.h"
#include "sb/ui/FormulaBox.h"
#include "sb/ui/UiRegistry.h"
#include "sb/view/FlatView.h"
#include "sb/view/ViewWidget.h"
#include "sb/viewer/Viewer.h"

using namespace sb;
using Catch::Approx;

namespace {

void settle() {
    for (int i = 0; i < 5; ++i) QApplication::processEvents();
}

// A plugin that adds a panel and then fails: its panel must not appear.
void panelThenFail(plugin::PluginContext& ctx) {
    if (auto* ui = ctx.service<ui::UiRegistry>()) {
        ui->addPanel({"test.broken.panel", QStringLiteral("Broken"), ui::PanelArea::Left,
                      [] { return new QLabel(QStringLiteral("should not show")); }});
    }
    ctx.fail("Testing a plugin that fails.");
}

// A plugin with a setting, a check-mark item in a View submenu, and a status-bar
// item, like the plugin guide's examples.
bool tapeReady = false;  // something SketchBillet can't see, for the "enabled" rule
void units(plugin::PluginContext& ctx) {
    auto& settings = ctx.settings();
    ctx.addAction(
        {.id = "test.units.inches",
         .text = "Inches",
         .menu = "View/Units",
         .tip = "Show sizes in inches.",
         .run = [&settings] { settings.set("inches", !settings.flag("inches")); },
         .checked = [&settings] { return settings.flag("inches"); },
         .currentText =
             [&settings] { return std::string(settings.flag("inches") ? "Inches (on)" : "Inches"); }});
    ctx.addAction({.id = "test.units.measure",
                   .text = "Measure",
                   .menu = "View/Units",
                   .toolbar = true,
                   .run = [] {},
                   .enabled = [] { return tapeReady; }});
    ctx.addAction({.id = "test.units.broken_rule",
                   .text = "Broken rule",
                   .menu = "View/Units",
                   .run = [] {},
                   .enabled = []() -> bool { throw std::runtime_error("no tape"); }});
    ctx.addAction({.id = "test.units.oops", .text = "Oops", .menu = "View/Units", .run = [] {
                       throw std::runtime_error("no tape");
                   }});
    if (auto* ui = ctx.service<ui::UiRegistry>()) {
        ui->addStatusItem({"test.units.status", [&settings] {
                               return new QLabel(settings.flag("inches") ? QStringLiteral("in")
                                                                         : QStringLiteral("mm"));
                           }});
    }
}

// A plugin that uses the grid through its contract, like a sketcher would.
const grid::IGrid* seenGrid = nullptr;
viewoptions::IViewOptions* seenOptions = nullptr;
viewer::IViewer* seenViewer = nullptr;
void gridClient(plugin::PluginContext& ctx) {
    ctx.onStart([&ctx] {
        seenGrid = ctx.service<grid::IGrid>();
        seenOptions = ctx.service<viewoptions::IViewOptions>();
        seenViewer = ctx.service<viewer::IViewer>();
    });
}

// The grid, among the overlays a view draws (the axes are overlays too).
const view::ViewOverlay* lattice(const view::FlatView* v) {
    for (const auto& o : v->overlays()) {
        if (o.shape == view::OverlayShape::Lattice) return &o;
    }
    return nullptr;
}

// What a view draws for the axes: lines and labels, by color.
int countShape(const view::FlatView* v, view::OverlayShape shape) {
    int n = 0;
    for (const auto& o : v->overlays()) n += o.shape == shape ? 1 : 0;
    return n;
}

// Whether a button is on screen: some toolbar button runs it, in the tab that's
// showing (a QAction stays "visible" while its tab is hidden).
bool onScreen(QWidget* window, QAction* button) {
    if (!button) return false;
    for (auto* b : window->findChildren<QToolButton*>()) {
        if (b->defaultAction() == button && b->isVisible()) return true;
    }
    return false;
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
        host.provide<ui::UiRegistry>(ui);
        host.setSettings(pluginSettings);
        host.addBuiltin(plugins::modelingPlugin());
        host.addBuiltin(plugins::featureTreePlugin());
        host.addBuiltin(plugins::propertiesPlugin());
        host.addBuiltin(plugins::viewOptionsPlugin());
        host.addBuiltin(plugins::axesPlugin());
        host.addBuiltin(plugins::gridPlugin());
        host.addBuiltin(plugins::viewerPlugin());
        host.addBuiltin(plugins::sketcherPlugin());
        host.addBuiltin({R"({"id":"test.broken","name":"Broken","version":"1","apiVersion":)" +
                             std::to_string(plugin::kPluginApiVersion) + "}",
                         &panelThenFail});
        host.addBuiltin(
            {R"({"id":"test.gridclient","name":"Grid client","version":"1","uses":["sb.grid","sb.viewoptions","sb.viewer"],"apiVersion":)" +
                 std::to_string(plugin::kPluginApiVersion) + "}",
             &gridClient});
        host.addBuiltin({R"({"id":"test.units","name":"Units","version":"1","apiVersion":)" +
                             std::to_string(plugin::kPluginApiVersion) + "}",
                         &units});
        host.loadAll();
        open();
    }

    void open() {
        shell = std::make_unique<app::Shell>(host, ui, settings);
        shell->askUnsaved = [](const QString&) { return app::Shell::Unsaved::Discard; };
        shell->show();
        settle();
    }

    QAction* menu(const char* id) { return shell->findChild<QAction*>(QString::fromLatin1(id)); }
    view::FlatView* flat() { return shell->findChild<view::FlatView*>(QStringLiteral("sb.view.flat")); }

    const model::Document& doc() { return *host.documents().find(shell->activeDesign()); }
    QTreeWidget* tree() {
        return shell->panelWidget(QStringLiteral("sb.featuretree.panel"))
            ->findChild<QTreeWidget*>(QStringLiteral("sb.featuretree.tree"));
    }
    QWidget* properties() { return shell->panelWidget(QStringLiteral("sb.properties.panel")); }
    template <typename W>
    W* field(const char* name) {
        return properties()->findChild<W*>(QString::fromLatin1(name));
    }
    void click(const char* actionId) {
        auto* a = shell->action(actionId);
        REQUIRE(a);
        REQUIRE(a->isEnabled());
        a->trigger();
        settle();
    }
    void pickRows(std::initializer_list<int> rows) {
        tree()->clearSelection();
        for (int r : rows) tree()->topLevelItem(r)->setSelected(true);
        settle();
    }
};

}  // namespace

TEST_CASE("the shell is built from plugins", "[app]") {
    App app;
    CHECK(app.shell->dockIds() ==
          QStringList({"sb.featuretree.panel", "sb.properties.panel", "sb.sketcher.panel", "sb.viewer.main",
                       "sb.viewoptions.panel"}));  // no test.broken.panel
    CHECK(app.shell->action("sb.modeling.box"));
    CHECK(app.shell->action("sb.modeling.cut"));
    CHECK_FALSE(app.shell->action("sb.modeling.cut")->isEnabled());  // needs two steps picked
    CHECK(app.doc().featureCount() == 0);
    CHECK(app.shell->windowTitle() == QStringLiteral("Untitled[*] - SketchBillet"));
}

TEST_CASE("SketchBillet's own plugins follow the rules: no warnings, and each has a tier", "[app]") {
    App app;
    int builtins = 0;
    for (const auto& p : app.host.plugins()) {
        if (p.manifest.id.rfind("sb.", 0) != 0) continue;
        ++builtins;
        INFO(p.manifest.id);
        CHECK(p.state == plugin::PluginState::Loaded);
        CHECK(p.issues.empty());  // as strict as sketchbillet_cli plugins --strict
        CHECK_FALSE(p.manifest.tier.empty());
    }
    CHECK(builtins == 8);
}

TEST_CASE("every toolbar button has a picture", "[app][icons]") {
    App app;
    auto* ribbon = app.shell->findChild<QWidget*>(QStringLiteral("sb.ribbon"));
    REQUIRE(ribbon);
    int buttons = 0;
    for (auto* b : ribbon->findChildren<QToolButton*>()) {
        auto* a = b->defaultAction();
        if (!a || a->objectName().startsWith(QStringLiteral("test."))) continue;  // SketchBillet's own only
        if (b->isHidden()) continue;  // a tool not on its panel (until a student pins it)
        ++buttons;
        INFO(a->text().toStdString());
        CHECK_FALSE(a->icon().isNull());
        CHECK_FALSE(a->icon().pixmap(24, 24).isNull());
        // Words under the pictures, for new users (the top row's and the main button's are their own).
        if (b->parent() != ribbon->findChild<QWidget*>(QStringLiteral("sb.ribbon.top")) &&
            !b->objectName().endsWith(QStringLiteral(".primary")))
            CHECK(b->toolButtonStyle() == Qt::ToolButtonTextUnderIcon);
    }
    // The top row (5), Import, Export and Check print (3), sb.modeling (21 on Model,
    // 14 on Assemble), sb.sketcher (2 on Model, 1 main, 5 drawing, 3 editing, 5
    // constraints), View options (1), the grid (2), the axes (2), the feature tree and
    // Properties panels (2), and Save and Reset layout (2).
    CHECK(buttons == 5 + 3 + 21 + 14 + 16 + 1 + 2 + 2 + 2 + 2);
    // The dropdown item shows the same picture as its button.
    CHECK_FALSE(app.shell->action("sb.modeling.box")->icon().isNull());
}

TEST_CASE("the toolbar has tabs of panels, each with a dropdown of everything in it", "[app][ribbon]") {
    App app;
    auto* tabs = app.shell->findChild<QTabBar*>(QStringLiteral("sb.ribbon.tabs"));
    REQUIRE(tabs);
    QStringList shown;
    for (int i = 0; i < tabs->count(); ++i) {
        if (tabs->isTabVisible(i)) shown << tabs->tabText(i);
    }
    CHECK(shown == QStringList{QStringLiteral("Model"), QStringLiteral("Inspect"), QStringLiteral("View")});
    CHECK(tabs->tabText(tabs->currentIndex()) == QStringLiteral("Model"));
    // The Model tab's panels, most-used first.
    auto* model = app.shell->findChild<QWidget*>(QStringLiteral("sb.ribbon.model"));
    REQUIRE(model);
    QStringList panels;
    for (auto* b : model->findChildren<QToolButton*>()) {
        if (b->menu()) panels << b->text();
    }
    std::sort(panels.begin(), panels.end(), [&](const QString& x, const QString& y) {
        auto left = [&](const QString& name) {
            auto* b = model->findChild<QToolButton*>(QStringLiteral("sb.ribbon.model.") + name.toLower());
            return b->mapTo(model, QPoint(0, 0)).x();
        };
        return left(x) < left(y);
    });
    CHECK(panels == QStringList{QStringLiteral("Sketch"), QStringLiteral("Create"), QStringLiteral("Modify"),
                                QStringLiteral("Combine"), QStringLiteral("Pattern"),
                                QStringLiteral("Select"), QStringLiteral("Insert"), QStringLiteral("Make"),
                                QStringLiteral("Steps")});
    // Every tool is in its panel's dropdown; the most-used are buttons too.
    auto* create = app.shell->findChild<QMenu*>(QStringLiteral("sb.ribbon.model.create.menu"));
    REQUIRE(create);
    CHECK(create->actions().contains(app.shell->action("sb.modeling.box")));
    CHECK(create->actions().contains(app.shell->action("sb.modeling.cylinder")));
    CHECK(onScreen(app.shell.get(), app.shell->button("sb.modeling.box")));
    CHECK_FALSE(
        onScreen(app.shell.get(), app.shell->button("sb.modeling.cylinder")));  // only in the dropdown
    // A submenu of a dropdown: View > Grid > Grid style.
    auto* grid = app.shell->findChild<QMenu*>(QStringLiteral("sb.ribbon.view.grid.menu"));
    REQUIRE(grid);
    const auto subs = grid->findChildren<QMenu*>(QString(), Qt::FindDirectChildrenOnly);
    CHECK(std::any_of(subs.begin(), subs.end(),
                      [](QMenu* m) { return m->title() == QStringLiteral("Grid style"); }));
    // Shortcuts work for items in tabs that aren't showing, and only in dropdowns.
    CHECK(app.shell->actions().contains(app.shell->action("sb.modeling.cylinder")));
    // File and Help are dropdowns in the top row.
    REQUIRE(app.shell->findChild<QMenu*>(QStringLiteral("sb.ribbon.file.menu")));
    CHECK(app.shell->findChild<QMenu*>(QStringLiteral("sb.ribbon.file.menu"))
              ->actions()
              .contains(app.shell->findChild<QAction*>(QStringLiteral("sb.shell.export"))));
    REQUIRE(app.shell->findChild<QMenu*>(QStringLiteral("sb.ribbon.help.menu")));
}

TEST_CASE("a student can pin a tool to its panel, or unpin a button, and it's remembered", "[app][ribbon]") {
    App app;
    auto* window = app.shell.get();
    auto* ribbon = app.shell->findChild<app::Ribbon*>();
    REQUIRE(ribbon);
    auto* cylinder = app.shell->action("sb.modeling.cylinder");
    auto* box = app.shell->action("sb.modeling.box");
    CHECK_FALSE(onScreen(window, app.shell->button("sb.modeling.cylinder")));
    // Every dropdown with tools says how.
    auto* create = app.shell->findChild<QMenu*>(QStringLiteral("sb.ribbon.model.create.menu"));
    REQUIRE(create);
    CHECK(create->actions().back()->text() == QStringLiteral("Right-click a tool to pin it to the panel"));
    CHECK_FALSE(create->actions().back()->isEnabled());

    ribbon->pin(QStringLiteral("Model"), QStringLiteral("Create"), cylinder, true);
    settle();
    CHECK(onScreen(window, app.shell->button("sb.modeling.cylinder")));
    ribbon->pin(QStringLiteral("Model"), QStringLiteral("Create"), box, false);
    settle();
    CHECK_FALSE(onScreen(window, app.shell->button("sb.modeling.box")));
    CHECK(box->isEnabled());  // still in the dropdown, and its shortcut still works
    // Only what's different from the start is kept, in the settings.
    CHECK(app.settings.value(QStringLiteral("toolbar/pinned")).toStringList() ==
          QStringList{QStringLiteral("Model/Create/sb.modeling.cylinder")});
    CHECK(app.settings.value(QStringLiteral("toolbar/unpinned")).toStringList() ==
          QStringList{QStringLiteral("Model/Create/sb.modeling.box")});

    app.open();  // a new window, as on the next run
    window = app.shell.get();
    CHECK(onScreen(window, app.shell->button("sb.modeling.cylinder")));
    CHECK_FALSE(onScreen(window, app.shell->button("sb.modeling.box")));

    // Pinning one of SketchBillet's own tools works the same way.
    ribbon = app.shell->findChild<app::Ribbon*>();
    auto* copy = app.shell->findChild<QAction*>(QStringLiteral("sb.shell.copy"));
    ribbon->pin(QStringLiteral("Model"), QStringLiteral("Steps"), copy, true);
    settle();
    CHECK(onScreen(window, copy));

    // Layout > Reset toolbar buttons puts every panel back as it started.
    app.shell->findChild<QAction*>(QStringLiteral("sb.shell.reset_toolbar"))->trigger();
    settle();
    CHECK_FALSE(onScreen(window, app.shell->button("sb.modeling.cylinder")));
    CHECK(onScreen(window, app.shell->button("sb.modeling.box")));
    CHECK_FALSE(onScreen(window, copy));
    CHECK(app.settings.value(QStringLiteral("toolbar/pinned")).toStringList().isEmpty());
    CHECK(app.settings.value(QStringLiteral("toolbar/unpinned")).toStringList().isEmpty());
}

TEST_CASE("Search tools finds a tool by its name or what it does, and runs it", "[app][ribbon]") {
    App app;
    auto* ribbon = app.shell->findChild<app::Ribbon*>();
    REQUIRE(ribbon);
    auto* box = ribbon->searchBox();
    REQUIRE(box);
    CHECK(box->placeholderText() == QStringLiteral("Search tools (S)"));
    // S, from anywhere in the window, goes to the box.
    auto* s = app.shell->findChild<QShortcut*>(QStringLiteral("sb.ribbon.search.shortcut"));
    REQUIRE(s);
    CHECK(s->key() == QKeySequence(Qt::Key_S));
    emit s->activated();
    settle();
    CHECK(box->hasFocus());
    // Every tool on the tabs that show, and File and Help; once each.
    const auto terms = ribbon->searchTerms();
    for (const char* name : {"Box", "Cylinder", "Fillet", "Export...", "Check for Printing...", "Show grid",
                             "About SketchBillet"}) {
        INFO(name << " in " << terms.join(QStringLiteral(", ")).toStdString());
        CHECK(terms.contains(QString::fromLatin1(name)));
    }
    CHECK(terms.count(QStringLiteral("Check for Printing...")) == 1);  // on two tabs, listed once
    CHECK_FALSE(terms.contains(QStringLiteral("Line")));               // the Sketch tab isn't showing
    // What can't be used yet is listed greyed out.
    auto* model = box->completer()->model();
    bool unionGrey = false;
    for (int r = 0; r < model->rowCount(); ++r) {
        if (model->index(r, 0).data().toString().startsWith(QStringLiteral("Union ")))
            unionGrey = !(model->flags(model->index(r, 0)) & Qt::ItemIsEnabled);
    }
    CHECK(unionGrey);

    // Part of a name, then Enter, runs it.
    CHECK(ribbon->runSearch(QStringLiteral("cyl")) == app.shell->action("sb.modeling.cylinder"));
    settle();
    REQUIRE(app.doc().featureCount() == 1);
    CHECK(app.doc().featureAt(0).type() == model::FeatureType::Cylinder);
    CHECK_FALSE(box->hasFocus());
    // What a tool does finds it too: "bevel" is in Chamfer's tip.
    CHECK(ribbon->searchTerms().contains(QStringLiteral("Chamfer")));
    CHECK(ribbon->runSearch(QStringLiteral("bevel")) == app.shell->action("sb.modeling.chamfer"));
    // Something that can't be used isn't run, and nothing at all for no match.
    CHECK(ribbon->runSearch(QStringLiteral("Union")) == nullptr);
    CHECK(ribbon->runSearch(QStringLiteral("xyzzy")) == nullptr);
}

TEST_CASE("an SVG icon follows the theme's text color, and greys out when disabled", "[app][icons]") {
    const char* svg = R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24">)"
                      R"(<rect width="24" height="24" fill="currentColor"/></svg>)";
    const QIcon icon = app::svgIcon(svg);
    REQUIRE_FALSE(icon.isNull());
    const QColor text = QApplication::palette().color(QPalette::ButtonText);
    const QImage on = icon.pixmap(24, 24).toImage();
    CHECK(QColor(on.pixel(12, 12)).name() == text.name());
    CHECK(qAlpha(on.pixel(12, 12)) == 255);
    const QImage off = icon.pixmap(QSize(24, 24), QIcon::Disabled).toImage();
    CHECK(off.pixel(12, 12) != on.pixel(12, 12));
    // Sharp on a high-DPI screen: drawn at twice the pixels, not stretched.
    const QPixmap hi = icon.pixmap(QSize(24, 24), 2.0);
    CHECK(hi.width() == 48);
    CHECK(hi.devicePixelRatio() == 2.0);

    CHECK(app::svgIcon("").isNull());               // no picture: words only
    CHECK(app::svgIcon("not a picture").isNull());  // not SVG: words only, no crash
}

TEST_CASE("Create > Box adds a step, selects it, and shows its numbers", "[app]") {
    App app;
    app.click("sb.modeling.box");
    REQUIRE(app.doc().featureCount() == 1);
    CHECK(app.tree()->topLevelItemCount() == 1);
    CHECK(app.tree()->topLevelItem(0)->text(0) == QStringLiteral("Box1"));
    CHECK(app.tree()->topLevelItem(0)->text(2) == QStringLiteral("ok"));
    CHECK(app.tree()->topLevelItem(0)->isSelected());
    CHECK(app.field<QDoubleSpinBox>("size.x")->value() == Approx(20.0));
    CHECK(app.shell->undoAction()->text() == QStringLiteral("Undo Add Box1"));
    CHECK(app.shell->isWindowModified());
}

TEST_CASE("typing a number in Properties edits the step, and undo puts it back", "[app]") {
    App app;
    app.click("sb.modeling.box");
    const auto id = app.doc().featureAt(0).id();
    auto size = [&] { return static_cast<const model::BoxFeature*>(app.doc().find(id))->size(); };

    app.field<QDoubleSpinBox>("size.x")->setValue(35.0);
    settle();
    CHECK(size().x == 35.0);

    app.shell->undoAction()->trigger();
    settle();
    CHECK(size().x == 20.0);
    CHECK(app.field<QDoubleSpinBox>("size.x")->value() == Approx(20.0));  // the panel follows
    app.shell->redoAction()->trigger();
    settle();
    CHECK(size().x == 35.0);
}

TEST_CASE("quick changes to one number are one undo step", "[app]") {
    App app;
    app.click("sb.modeling.cylinder");
    auto* radius = app.field<QDoubleSpinBox>("radius");
    radius->setValue(11.0);
    radius->setValue(12.0);
    radius->setValue(13.0);  // like holding the up arrow
    settle();
    app.shell->undoAction()->trigger();
    settle();
    CHECK(static_cast<const model::CylinderFeature&>(app.doc().featureAt(0)).radius() == 10.0);
}

TEST_CASE("picking two steps enables Combine, which makes a Cut", "[app]") {
    App app;
    app.click("sb.modeling.box");
    app.click("sb.modeling.cylinder");
    CHECK_FALSE(app.shell->action("sb.modeling.cut")->isEnabled());
    app.pickRows({0, 1});
    CHECK(app.host.selection().features().size() == 2);
    app.click("sb.modeling.cut");
    REQUIRE(app.doc().featureCount() == 3);
    CHECK(app.doc().featureAt(2).name() == "Cut1");
    CHECK(app.tree()->topLevelItem(2)->text(1) == QStringLiteral("Cut"));
    CHECK(app.field<QComboBox>("operation")->currentText().startsWith(QStringLiteral("Cut")));
}

TEST_CASE("renaming in the tree, and refusing a taken name", "[app]") {
    App app;
    app.click("sb.modeling.box");
    app.click("sb.modeling.box");
    app.tree()->topLevelItem(0)->setText(0, QStringLiteral("Plate"));
    settle();
    CHECK(app.doc().featureAt(0).name() == "Plate");

    app.tree()->topLevelItem(1)->setText(0, QStringLiteral("Plate"));  // taken
    settle();
    CHECK(app.doc().featureAt(1).name() == "Box2");
    CHECK(app.tree()->topLevelItem(1)->text(0) == QStringLiteral("Box2"));  // put back
    REQUIRE_FALSE(app.shell->lastProblems().empty());
    CHECK(app.shell->lastProblems()[0].code == "feature.name_taken");
}

TEST_CASE("Edit > Duplicate step copies the picked step and the steps it uses", "[app][copy]") {
    App app;
    app.click("sb.modeling.box");
    app.click("sb.modeling.cylinder");
    app.pickRows({0, 1});
    app.click("sb.modeling.cut");
    CHECK(app.shell->action("sb.modeling.duplicate")->isEnabled());  // Cut1 is picked
    app.click("sb.modeling.duplicate");
    REQUIRE(app.doc().featureCount() == 6);
    CHECK(app.doc().featureAt(3).name() == "Box2");
    CHECK(app.doc().featureAt(4).name() == "Cylinder2");
    CHECK(app.doc().featureAt(5).name() == "Cut2");
    REQUIRE(app.host.selection().features().size() == 1);
    CHECK(app.host.selection().features()[0] == app.doc().featureAt(5).id());  // the copy is picked
    app.shell->undoAction()->trigger();
    settle();
    CHECK(app.doc().featureCount() == 3);
}

TEST_CASE("Copy and Paste put steps into another design", "[app][copy]") {
    App app;
    CHECK_FALSE(app.menu("sb.shell.copy")->isEnabled());  // nothing picked
    app.click("sb.modeling.box");                         // Box1 is picked
    app.tree()->topLevelItem(0)->setText(0, QStringLiteral("Plate"));
    settle();
    app.pickRows({0});
    REQUIRE(app.menu("sb.shell.copy")->isEnabled());
    app.menu("sb.shell.copy")->trigger();
    settle();
    CHECK(app.menu("sb.shell.paste")->isEnabled());
    CHECK(app.shell->statusBar()->currentMessage() == QStringLiteral("Copied 1 step."));

    REQUIRE(app.shell->newDesign());
    settle();
    CHECK(app.doc().featureCount() == 0);
    app.menu("sb.shell.paste")->trigger();
    settle();
    REQUIRE(app.doc().featureCount() == 1);
    CHECK(app.doc().featureAt(0).name() == "Plate");
    CHECK(app.tree()->topLevelItem(0)->text(0) == QStringLiteral("Plate"));
    CHECK(app.host.selection().features() == std::vector<FeatureId>{app.doc().featureAt(0).id()});
    CHECK(app.doc().undoLabel() == "Paste 1 step");

    app.menu("sb.shell.paste")->trigger();  // again: a second, renamed copy
    settle();
    REQUIRE(app.doc().featureCount() == 2);
    CHECK(app.doc().featureAt(1).name() == "Plate1");
    CHECK(app.doc().featureAt(1).id() != app.doc().featureAt(0).id());
}

TEST_CASE("Edit > Turn off and Turn on change every picked step, as one undo", "[app][suppress]") {
    App app;
    app.click("sb.modeling.box");
    app.click("sb.modeling.cylinder");
    app.click("sb.modeling.box");
    app.tree()->clearSelection();
    settle();
    CHECK_FALSE(app.shell->action("sb.modeling.turn_off")->isEnabled());  // nothing picked
    app.pickRows({0, 2});
    app.click("sb.modeling.turn_off");
    CHECK(app.doc().featureAt(0).suppressed());
    CHECK_FALSE(app.doc().featureAt(1).suppressed());
    CHECK(app.doc().featureAt(2).suppressed());
    CHECK(app.tree()->topLevelItem(0)->text(2) == QStringLiteral("off"));
    CHECK(app.tree()->topLevelItem(2)->text(2) == QStringLiteral("off"));
    CHECK(app.tree()->topLevelItem(1)->text(2) == QStringLiteral("ok"));
    CHECK(app.shell->undoAction()->text() == QStringLiteral("Undo Turn off 2 steps"));

    app.click("sb.modeling.turn_off");  // again: they're already off
    REQUIRE(app.shell->lastProblems().size() == 1);
    CHECK(app.shell->lastProblems()[0].code == "feature.already_off");

    app.pickRows({0});
    app.click("sb.modeling.turn_on");
    CHECK_FALSE(app.doc().featureAt(0).suppressed());
    CHECK(app.doc().featureAt(2).suppressed());

    app.shell->undoAction()->trigger();
    settle();
    CHECK(app.doc().featureAt(0).suppressed());
    app.shell->undoAction()->trigger();
    settle();
    CHECK_FALSE(app.doc().featureAt(0).suppressed());
    CHECK_FALSE(app.doc().featureAt(2).suppressed());
    CHECK(app.doc().featureCount() == 3);
}

TEST_CASE("Edit > New folder puts the picked steps in a folder in the tree", "[app][folders]") {
    App app;
    app.click("sb.modeling.box");
    app.click("sb.modeling.cylinder");
    app.click("sb.modeling.box");
    app.pickRows({0, 1});
    app.click("sb.modeling.new_folder");
    REQUIRE(app.doc().folders().size() == 1);
    CHECK(app.doc().folders()[0].name == "Folder1");

    // The tree: Folder1 (with Box1 and Cylinder1 under it), then Box2.
    REQUIRE(app.tree()->topLevelItemCount() == 2);
    auto* folder = app.tree()->topLevelItem(0);
    CHECK(folder->text(0) == QStringLiteral("Folder1"));
    CHECK(folder->text(1) == QStringLiteral("Folder"));
    REQUIRE(folder->childCount() == 2);
    CHECK(folder->child(0)->text(0) == QStringLiteral("Box1"));
    CHECK(folder->child(1)->text(0) == QStringLiteral("Cylinder1"));
    CHECK(folder->isExpanded());
    CHECK(app.tree()->topLevelItem(1)->text(0) == QStringLiteral("Box2"));

    // Picking the folder row picks its steps.
    app.tree()->clearSelection();
    folder->setSelected(true);
    settle();
    CHECK(app.host.selection().features() ==
          std::vector<FeatureId>{app.doc().featureAt(0).id(), app.doc().featureAt(1).id()});
    CHECK(app.tree()->topLevelItem(0)->child(0)->isSelected());

    // Turning the folder's steps off shows the folder as off.
    app.click("sb.modeling.turn_off");
    CHECK(app.tree()->topLevelItem(0)->text(2) == QStringLiteral("off"));

    // Renaming the folder row renames the folder.
    app.tree()->topLevelItem(0)->setText(0, QStringLiteral("Base"));
    settle();
    CHECK(app.doc().folders()[0].name == "Base");
    CHECK(app.shell->undoAction()->text() == QStringLiteral("Undo Rename folder Folder1 to Base"));

    // Undo three times: rename, turn off, then the folder itself.
    for (int i = 0; i < 3; ++i) app.shell->undoAction()->trigger();
    settle();
    CHECK(app.doc().folders().empty());
    CHECK(app.tree()->topLevelItemCount() == 3);
}

TEST_CASE("a closed folder stays closed when the tree is rebuilt", "[app][folders]") {
    App app;
    app.click("sb.modeling.box");
    app.click("sb.modeling.box");
    app.pickRows({0});
    app.click("sb.modeling.new_folder");
    app.tree()->topLevelItem(0)->setExpanded(false);
    settle();
    app.click("sb.modeling.box");  // changes the design, so the tree is rebuilt
    CHECK(app.tree()->topLevelItem(0)->text(0) == QStringLiteral("Folder1"));
    CHECK_FALSE(app.tree()->topLevelItem(0)->isExpanded());
}

TEST_CASE("steps that aren't next to each other can't share a folder", "[app][folders]") {
    App app;
    app.click("sb.modeling.box");
    app.click("sb.modeling.box");
    app.click("sb.modeling.box");
    app.pickRows({0, 2});
    app.click("sb.modeling.new_folder");
    CHECK(app.doc().folders().empty());
    REQUIRE(app.shell->lastProblems().size() == 1);
    CHECK(app.shell->lastProblems()[0].code == "folder.not_together");
}

TEST_CASE("Modify > Move adds a Move step, and Properties changes how far", "[app][move]") {
    App app;
    CHECK_FALSE(app.shell->action("sb.modeling.move")->isEnabled());  // nothing picked
    app.click("sb.modeling.box");                                     // Box1 is picked
    app.click("sb.modeling.move");
    REQUIRE(app.doc().featureCount() == 2);
    const auto& move = dynamic_cast<const model::MoveFeature&>(app.doc().featureAt(1));
    CHECK(move.name() == "Move1");
    CHECK(move.body() == app.doc().featureAt(0).id());
    CHECK(app.tree()->topLevelItem(1)->text(1) == QStringLiteral("Move"));
    // The new step is picked, so Properties shows its fields.
    CHECK(app.field<QLabel>("body")->text() == QStringLiteral("Box1"));
    auto* x = app.field<QDoubleSpinBox>("offset.x");
    REQUIRE(x);
    x->setValue(30);
    settle();
    CHECK(dynamic_cast<const model::MoveFeature&>(app.doc().featureAt(1)).motion().offset.x == 30.0);
    auto* turn = app.field<QDoubleSpinBox>("turn");
    REQUIRE(turn);
    CHECK(turn->suffix() == QStringLiteral("°"));
    turn->setValue(90);
    settle();
    CHECK(dynamic_cast<const model::MoveFeature&>(app.doc().featureAt(1)).motion().angle ==
          Approx(std::numbers::pi / 2));
    CHECK(app.tree()->topLevelItem(1)->text(2) == QStringLiteral("ok"));
}

TEST_CASE("Modify > Linked Copy keeps the body, and Properties can make it a plain move",
          "[app][move][linked]") {
    App app;
    CHECK_FALSE(app.shell->action("sb.modeling.linked_copy")->isEnabled());  // nothing picked
    app.click("sb.modeling.box");                                            // Box1 is picked
    app.click("sb.modeling.linked_copy");
    REQUIRE(app.doc().featureCount() == 2);
    const auto box = app.doc().featureAt(0).id();
    auto copy = [&] { return dynamic_cast<const model::MoveFeature&>(app.doc().featureAt(1)); };
    CHECK(copy().name() == "Copy1");
    CHECK(copy().copy());
    CHECK(copy().motion().offset.x == 20.0);  // beside the original, not on top of it
    CHECK(app.tree()->topLevelItem(1)->text(1) == QStringLiteral("Linked copy"));
    const auto* rebuilt = app.host.documents().lastRebuild(app.shell->activeDesign());
    REQUIRE(rebuilt);
    CHECK(rebuilt->bodies() == std::vector{box, copy().id()});

    auto* keep = app.field<QCheckBox>("copy");
    REQUIRE(keep);
    CHECK(keep->isChecked());
    keep->click();
    settle();
    CHECK_FALSE(copy().copy());
    CHECK(app.doc().undoLabel() == "Edit Copy1");
    CHECK(app.tree()->topLevelItem(1)->text(1) == QStringLiteral("Move"));
    rebuilt = app.host.documents().lastRebuild(app.shell->activeDesign());
    CHECK(rebuilt->bodies() == std::vector{copy().id()});  // a plain move uses Box1 up
}

TEST_CASE("Modify > Unlink Copy gives a linked copy steps of its own", "[app][move][linked]") {
    App app;
    app.click("sb.modeling.box");                                       // Box1 is picked
    CHECK_FALSE(app.shell->action("sb.modeling.unlink")->isEnabled());  // not a linked copy
    app.click("sb.modeling.linked_copy");                               // Copy1 is picked
    REQUIRE(app.shell->action("sb.modeling.unlink")->isEnabled());
    app.click("sb.modeling.unlink");
    REQUIRE(app.doc().featureCount() == 3);
    CHECK(app.doc().featureAt(1).name() == "Box2");
    CHECK(app.doc().undoLabel() == "Unlink Copy1");
    const auto& copy = dynamic_cast<const model::MoveFeature&>(app.doc().featureAt(2));
    CHECK_FALSE(copy.copy());
    settle();
    CHECK(app.tree()->topLevelItem(2)->text(1) == QStringLiteral("Move"));
    const auto* rebuilt = app.host.documents().lastRebuild(app.shell->activeDesign());
    REQUIRE(rebuilt);
    CHECK(rebuilt->bodies() == std::vector{app.doc().featureAt(0).id(), copy.id()});
    CHECK_FALSE(app.shell->action("sb.modeling.unlink")->isEnabled());  // a plain move now
}

TEST_CASE("a sketch shows in the tree, and Properties shows how free it still is", "[app][sketch]") {
    App app;
    auto& docs = app.host.documents();
    const auto doc = app.shell->activeDesign();
    REQUIRE(docs.run(doc, "feature.add_sketch", {}).empty());
    const auto sketchId = app.doc().featureAt(0).id();
    auto sk = [&](std::string_view name, model::Args args) {
        args["sketch"] = sketchId;
        return docs.run(doc, name, args);
    };
    REQUIRE(sk("sketch.add_line", {{"from", sketch::Point2{0, 0}}, {"to", sketch::Point2{30, 2}}}).empty());
    REQUIRE(sk("sketch.add_circle", {{"center", sketch::Point2{15, 10}}, {"radius", 4.0}}).empty());
    REQUIRE(
        sk("sketch.constrain", {{"kind", std::string("horizontal")}, {"on", std::string("Line1")}}).empty());
    settle();
    CHECK(app.tree()->topLevelItem(0)->text(1) == QStringLiteral("Sketch"));
    CHECK(app.tree()->topLevelItem(0)->text(2) == QStringLiteral("ok"));
    app.pickRows({0});
    CHECK(app.field<QLabel>("plane")->text().startsWith(QStringLiteral("XY")));
    CHECK(app.field<QLabel>("drawn")->text() == QStringLiteral("1 line(s), 1 circle(s)"));
    CHECK(app.field<QLabel>("constraints")->text() == QStringLiteral("1"));
    CHECK(app.field<QLabel>("freedom")->text() ==
          QStringLiteral("6"));                     // a horizontal line (3) and a circle (3)
    CHECK_FALSE(app.field<QComboBox>("material"));  // a sketch isn't a body

    REQUIRE(
        sk("sketch.constrain", {{"kind", std::string("fix")}, {"on", std::string("Line1.start")}}).empty());
    REQUIRE(sk("sketch.constrain",
               {{"kind", std::string("length")}, {"on", std::string("Line1")}, {"value", 30.0}})
                .empty());
    REQUIRE(sk("sketch.constrain",
               {{"kind", std::string("radius")}, {"on", std::string("Circle1")}, {"value", 4.0}})
                .empty());
    REQUIRE(sk("sketch.constrain",
               {{"kind", std::string("midpoint")}, {"on", std::string("Circle1.center,Line1")}})
                .empty());
    settle();
    CHECK(app.field<QLabel>("freedom")->text() == QStringLiteral("0: fully constrained"));
}

namespace {

// Clicks the flat view at a point of the design, in mm, as the student would.
void clickAt(view::FlatView* v, kernel::Vec3 at) {
    const QPointF p = v->toScreen(at);
    QMouseEvent move(QEvent::MouseMove, p, v->mapToGlobal(p), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(v, &move);
    QMouseEvent press(QEvent::MouseButtonPress, p, v->mapToGlobal(p), Qt::LeftButton, Qt::LeftButton,
                      Qt::NoModifier);
    QApplication::sendEvent(v, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, p, v->mapToGlobal(p), Qt::LeftButton, Qt::NoButton,
                        Qt::NoModifier);
    QApplication::sendEvent(v, &release);
    settle();
}

// A left drag in the flat view, in a few steps, as the mouse would.
void dragAt(view::FlatView* v, kernel::Vec3 from, kernel::Vec3 to,
            Qt::KeyboardModifiers keys = Qt::NoModifier) {
    const QPointF a = v->toScreen(from), b = v->toScreen(to);
    auto send = [&](QEvent::Type type, QPointF at, Qt::MouseButton button, Qt::MouseButtons held) {
        QMouseEvent e(type, at, v->mapToGlobal(at), button, held, keys);
        QApplication::sendEvent(v, &e);
    };
    send(QEvent::MouseMove, a, Qt::NoButton, Qt::NoButton);
    send(QEvent::MouseButtonPress, a, Qt::LeftButton, Qt::LeftButton);
    for (int i = 1; i <= 4; ++i) send(QEvent::MouseMove, a + (b - a) * i / 4, Qt::NoButton, Qt::LeftButton);
    send(QEvent::MouseButtonRelease, b, Qt::LeftButton, Qt::NoButton);
    settle();
}

// A click with Ctrl held (adds to what's picked).
void ctrlClickAt(view::FlatView* v, kernel::Vec3 at) {
    const QPointF p = v->toScreen(at);
    QMouseEvent press(QEvent::MouseButtonPress, p, v->mapToGlobal(p), Qt::LeftButton, Qt::LeftButton,
                      Qt::ControlModifier);
    QApplication::sendEvent(v, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, p, v->mapToGlobal(p), Qt::LeftButton, Qt::NoButton,
                        Qt::ControlModifier);
    QApplication::sendEvent(v, &release);
    settle();
}

void pressEscape(QWidget* w) {
    QKeyEvent key(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent(w, &key);
    settle();
}

const model::SketchFeature& sketchAt(App& app, std::size_t i) {
    return static_cast<const model::SketchFeature&>(app.doc().featureAt(i));
}

}  // namespace

TEST_CASE("Sketch > New sketch, then clicks draw a closed shape, one undo step per line", "[app][sketcher]") {
    App app;
    app.menu("sb.grid.snap")->trigger();  // so clicks land exactly on whole millimeters
    app.click("sb.sketcher.new_xy");
    REQUIRE(app.doc().featureCount() == 1);
    CHECK(app.doc().featureAt(0).type() == model::FeatureType::Sketch);
    auto* viewer = seenViewer;
    REQUIRE(viewer);
    CHECK(viewer->tool() != nullptr);  // drawing
    CHECK(app.shell->statusBar()->currentMessage() ==
          QStringLiteral("Drawing in Sketch1. Line: click where it starts."));

    auto* flat = app.flat();
    REQUIRE(flat);
    for (auto p : {kernel::Vec3{0, 0, 0}, {40, 0, 0}, {40, 20, 0}, {0, 20, 0}, {0, 0, 0}}) clickAt(flat, p);

    const auto& s = sketchAt(app, 0).sketch();
    REQUIRE(s.entities.size() == 4);
    const auto& l1 = std::get<sketch::LineShape>(s.entities[0].shape);
    const auto& l4 = std::get<sketch::LineShape>(s.entities[3].shape);
    CHECK(l1.start.x == 0);
    CHECK(l1.end.x == 40);
    CHECK(l4.end.y == 0);
    // Each line joins the one before, and the last closes onto the first; the
    // lines drawn level or upright are kept that way (the last one closes onto a
    // point, which wins).
    std::vector<sketch::ConstraintKind> kinds;
    for (const auto& c : s.constraints) kinds.push_back(c.kind);
    using K = sketch::ConstraintKind;
    CHECK(kinds == std::vector<K>{K::Horizontal, K::Coincident, K::Vertical, K::Coincident, K::Horizontal,
                                  K::Coincident, K::Coincident});
    CHECK(s.constraints[6].points[1].entity == s.entities[0].id);
    CHECK(app.doc().undoLabel() == "Add Line4");
    const auto* r =
        app.host.documents().lastRebuild(app.shell->activeDesign())->result(sketchAt(app, 0).id());
    REQUIRE(r->sketch);
    CHECK(r->sketch->freedom == 5);  // 4 lines (16), 4 corners (8 taken), 3 level or upright

    // Closing the shape ended the chain: the next click starts a new line.
    CHECK(app.shell->statusBar()->currentMessage() ==
          QStringLiteral("Drawing in Sketch1. Line: click where it starts."));

    // The viewer draws it: 4 lines, 4 corners.
    const auto* lines = app.host.overlays().find("sb.sketcher.edit.lines");
    REQUIRE(lines);
    CHECK(lines->points.size() == 8);
    CHECK(app.host.overlays().find("sb.sketcher.edit.points")->points.size() == 8);

    // One undo takes away one line.
    app.shell->undoAction()->trigger();
    settle();
    CHECK(sketchAt(app, 0).sketch().entities.size() == 3);
}

TEST_CASE("the Circle, Arc and Point tools draw with clicks", "[app][sketcher]") {
    App app;
    app.menu("sb.grid.snap")->trigger();
    app.click("sb.sketcher.new_xy");
    auto* flat = app.flat();
    app.click("sb.sketcher.circle");
    CHECK(app.shell->action("sb.sketcher.circle")->isChecked());
    clickAt(flat, {10, 10, 0});
    clickAt(flat, {20, 10, 0});
    app.click("sb.sketcher.arc");
    clickAt(flat, {30, 0, 0});   // center
    clickAt(flat, {40, 0, 0});   // start: radius 10, pointing right
    clickAt(flat, {30, 10, 0});  // end: straight up, a quarter turn counterclockwise
    app.click("sb.sketcher.point");
    clickAt(flat, {-10, -10, 0});
    const auto& s = sketchAt(app, 0).sketch();
    REQUIRE(s.entities.size() == 3);
    const auto& c = std::get<sketch::CircleShape>(s.entities[0].shape);
    CHECK(c.center.x == 10);
    CHECK(c.radius == Approx(10));
    const auto& a = std::get<sketch::ArcShape>(s.entities[1].shape);
    CHECK(a.radius == Approx(10));
    CHECK(a.startAngle == Approx(0).margin(1e-12));
    CHECK(a.endAngle == Approx(std::numbers::pi / 2));
    CHECK(std::get<sketch::PointShape>(s.entities[2].shape).at.x == -10);
    CHECK(s.entities[1].name == "Arc1");
}

TEST_CASE("an end close to a point snaps onto it and joins it", "[app][sketcher]") {
    App app;
    app.click("sb.sketcher.new_xy");
    auto* flat = app.flat();
    clickAt(flat, {0, 0, 0});
    clickAt(flat, {20, 0, 0});
    pressEscape(flat);  // stop the chain
    // Start a line 1 mm away from the first line's end: within 8 pixels, so it snaps.
    clickAt(flat, {21, 1, 0});
    clickAt(flat, {20, 15, 0});
    const auto& s = sketchAt(app, 0).sketch();
    REQUIRE(s.entities.size() == 2);
    const auto& l1 = std::get<sketch::LineShape>(s.entities[0].shape);
    const auto& l2 = std::get<sketch::LineShape>(s.entities[1].shape);
    CHECK(l2.start.x == l1.end.x);  // exactly on it
    CHECK(l2.start.y == l1.end.y);
    const auto joined = std::ranges::find_if(s.constraints, [](const sketch::Constraint& c) {
        return c.kind == sketch::ConstraintKind::Coincident;
    });
    REQUIRE(joined != s.constraints.end());
    CHECK(joined->points[1].entity == s.entities[0].id);
    CHECK(joined->points[1].role == sketch::PointRole::End);
}

TEST_CASE("Escape stops the shape being drawn, then goes to Select, then stops editing", "[app][sketcher]") {
    App app;
    app.click("sb.sketcher.new_xy");
    auto* flat = app.flat();
    auto* viewer = seenViewer;
    clickAt(flat, {0, 0, 0});
    pressEscape(flat);  // the line that was started goes away
    CHECK(viewer->tool() != nullptr);
    clickAt(flat, {5, 5, 0});
    clickAt(flat, {10, 5, 0});
    CHECK(sketchAt(app, 0).sketch().entities.size() == 1);  // a new line, not one from 0, 0
    pressEscape(flat);                                      // stops the chain of lines
    pressEscape(flat);                                      // Line tool -> Select
    CHECK(app.shell->action("sb.sketcher.select")->isChecked());
    CHECK(viewer->tool() != nullptr);
    pressEscape(flat);  // nothing picked: finish
    CHECK(viewer->tool() == nullptr);
    CHECK(app.shell->statusBar()->currentMessage() == QStringLiteral("Finished the sketch."));
    clickAt(flat, {20, 20, 0});  // not drawing any more
    CHECK(sketchAt(app, 0).sketch().entities.size() == 1);
}

namespace {

// A design with Sketch1 holding a 60 x 40 mm rectangle (Line1 to Line4, joined
// corners, from 0, 0) and Circle1 at 20, 20 (radius 10 mm), being edited in Select.
struct Drawn {
    App app;
    view::FlatView* flat = nullptr;
    Drawn() {
        app.menu("sb.grid.snap")->trigger();
        app.menu("sb.sketcher.auto")->trigger();  // off: just the corners join, for these tests
        app.click("sb.sketcher.new_xy");
        flat = app.flat();
        for (auto p : {kernel::Vec3{0, 0, 0}, {60, 0, 0}, {60, 40, 0}, {0, 40, 0}, {0, 0, 0}})
            clickAt(flat, p);
        app.click("sb.sketcher.circle");
        clickAt(flat, {20, 20, 0});
        clickAt(flat, {30, 20, 0});
        app.click("sb.sketcher.select");
    }
    const sketch::Sketch& sketch() { return sketchAt(app, 0).sketch(); }
    const sketch::LineShape& line(std::size_t i) {
        return std::get<sketch::LineShape>(sketch().entities[i].shape);
    }
    std::size_t overlayPoints(const char* name) {
        const auto* o = app.host.overlays().find(std::string("sb.sketcher.") + name);
        return o ? o->points.size() : 0;
    }
};

}  // namespace

TEST_CASE("Select: a click picks a line or point, Ctrl-click adds, a click on nothing lets go",
          "[app][sketcher]") {
    Drawn d;
    CHECK(d.overlayPoints("edit.picked") == 0);
    CHECK_FALSE(d.app.shell->action("sb.sketcher.delete")->isEnabled());
    clickAt(d.flat, {30, 0, 0});                 // the middle of Line1
    CHECK(d.overlayPoints("edit.picked") == 2);  // one line: two ends
    CHECK(d.app.shell->statusBar()->currentMessage().startsWith(QStringLiteral("Picked Line1.")));
    CHECK(d.app.shell->action("sb.sketcher.delete")->isEnabled());
    ctrlClickAt(d.flat, {60, 20, 0});  // and Line2
    CHECK(d.overlayPoints("edit.picked") == 4);
    ctrlClickAt(d.flat, {30, 0, 0});  // Ctrl-click again: Line1 is let go
    CHECK(d.overlayPoints("edit.picked") == 2);
    clickAt(d.flat, {60, 40, 0});  // a corner: picks that point, not a line
    CHECK(d.overlayPoints("edit.picked") == 0);
    CHECK(d.overlayPoints("edit.picked_points") == 1);
    clickAt(d.flat, {45, 20, 0});  // nothing there
    CHECK(d.overlayPoints("edit.picked_points") == 0);
    CHECK_FALSE(d.app.shell->action("sb.sketcher.delete")->isEnabled());
    // Esc lets go of what's picked before it finishes the sketch.
    clickAt(d.flat, {30, 0, 0});
    pressEscape(d.flat);
    CHECK(d.overlayPoints("edit.picked") == 0);
    CHECK(seenViewer->tool() != nullptr);
}

TEST_CASE("Delete deletes the picked lines and their constraints, in one undo step", "[app][sketcher]") {
    Drawn d;
    REQUIRE(d.sketch().entities.size() == 5);
    REQUIRE(d.sketch().constraints.size() == 4);  // the rectangle's corners
    clickAt(d.flat, {30, 0, 0});
    ctrlClickAt(d.flat, {30, 20, 0});  // Circle1's edge
    // While editing, the Delete key deletes what's picked in the sketch, not the step.
    CHECK(d.app.shell->action("sb.sketcher.delete")->shortcut() == QKeySequence(QKeySequence::Delete));
    CHECK(d.app.shell->action("sb.modeling.delete")->shortcut().isEmpty());
    d.app.click("sb.sketcher.delete");
    CHECK(d.sketch().entities.size() == 3);
    CHECK(d.sketch().constraints.size() == 2);  // the corners on Line1 went with it
    CHECK(d.app.doc().undoLabel() == "Delete 2 things");
    CHECK_FALSE(d.app.shell->action("sb.sketcher.delete")->isEnabled());  // nothing picked now
    d.app.shell->undoAction()->trigger();
    settle();
    CHECK(d.sketch().entities.size() == 5);
    d.app.click("sb.sketcher.finish");
    CHECK_FALSE(d.app.shell->action("sb.modeling.delete")->shortcut().isEmpty());  // Delete is back
}

TEST_CASE("dragging a corner moves it, and the lines joined to it follow", "[app][sketcher]") {
    Drawn d;
    dragAt(d.flat, {60, 40, 0}, {70, 50, 0});
    CHECK(d.line(1).end.x == Approx(70).margin(0.1));  // Line2's end
    CHECK(d.line(1).end.y == Approx(50).margin(0.1));
    CHECK(d.line(2).start.x == Approx(70).margin(0.1));  // Line3's start, joined to it
    CHECK(d.line(0).start.x == Approx(0).margin(1e-6));  // the far corner stays
    CHECK(d.app.doc().undoLabel() == "Move Line2's end");
    d.app.shell->undoAction()->trigger();  // one undo step
    settle();
    CHECK(d.line(1).end.x == Approx(60).margin(1e-6));
}

TEST_CASE("dropping an end onto another point joins them, in one undo step", "[app][sketcher]") {
    App app;
    app.click("sb.sketcher.new_xy");
    app.menu("sb.sketcher.auto")->trigger();  // plain lines, to keep the count simple
    auto* flat = app.flat();
    clickAt(flat, {0, 0, 0});  // Line1, level
    clickAt(flat, {40, 0, 0});
    pressEscape(flat);
    clickAt(flat, {50, 10, 0});  // Line2, separate: its start is 10 mm away
    clickAt(flat, {50, 40, 0});
    pressEscape(flat);
    pressEscape(flat);  // to Select
    const auto& s = sketchAt(app, 0).sketch();
    REQUIRE(s.constraints.empty());
    // Drag Line2's start to 1.4 mm from Line1's end: within 8 pixels (2 mm), so it snaps.
    dragAt(flat, {50, 10, 0}, {41, 1, 0});
    const auto& l1 = std::get<sketch::LineShape>(s.entities[0].shape);
    const auto& l2 = std::get<sketch::LineShape>(s.entities[1].shape);
    CHECK(l2.start.x == Approx(l1.end.x).margin(1e-9));  // exactly on it
    CHECK(l2.start.y == Approx(l1.end.y).margin(1e-9));
    REQUIRE(s.constraints.size() == 1);
    CHECK(s.constraints[0].kind == sketch::ConstraintKind::Coincident);
    CHECK(app.doc().undoLabel() == "Join Line2's start to Line1's end");
    const auto* ends = app.host.overlays().find("sb.sketcher.edit.open_ends");
    REQUIRE(ends);
    CHECK(ends->points.size() == 2);     // 4 open ends before, 2 now
    app.shell->undoAction()->trigger();  // one step: back apart, no constraint
    settle();
    CHECK(s.constraints.empty());
    CHECK(std::get<sketch::LineShape>(s.entities[1].shape).start.x == Approx(50));
    // Dropped farther away, it just moves.
    dragAt(flat, {50, 10, 0}, {44, 4, 0});
    CHECK(s.constraints.empty());
    CHECK(app.doc().undoLabel() == "Move Line2's start");
}

TEST_CASE("dragging a line moves all of it; dragging a circle's edge changes its size", "[app][sketcher]") {
    Drawn d;
    dragAt(d.flat, {30, 0, 0}, {30, -5, 0});  // Line1, down 5 mm
    CHECK(d.line(0).start.y == Approx(-5).margin(0.1));
    CHECK(d.line(0).end.y == Approx(-5).margin(0.1));
    CHECK(d.app.doc().undoLabel() == "Move Line1");
    dragAt(d.flat, {30, 20, 0}, {32, 20, 0});  // Circle1's edge, out 2 mm
    const auto& c = std::get<sketch::CircleShape>(d.sketch().entities[4].shape);
    CHECK(c.radius == Approx(12).margin(0.1));
    CHECK(c.center.x == Approx(20).margin(0.1));  // it grows where it is
}

TEST_CASE("dragging inside a closed shape moves all of it, in one undo step", "[app][sketcher]") {
    Drawn d;
    const auto undo = d.app.doc().undoLabel();
    // Inside the rectangle, away from its lines and the circle: the rectangle moves.
    dragAt(d.flat, {45, 30, 0}, {50, 25, 0});
    for (std::size_t i = 0; i < 4; ++i) {
        INFO("Line" << i + 1);
        const auto& l = d.line(i);
        const kernel::Vec3 was[4] = {{0, 0, 0}, {60, 0, 0}, {60, 40, 0}, {0, 40, 0}};
        CHECK(l.start.x == Approx(was[i].x + 5).margin(0.1));
        CHECK(l.start.y == Approx(was[i].y - 5).margin(0.1));
    }
    auto circle = [&] { return std::get<sketch::CircleShape>(d.sketch().entities[4].shape); };
    CHECK(circle().center.x == Approx(20).margin(1e-6));  // the circle isn't part of it
    CHECK(d.app.doc().undoLabel() == "Move shape (Line1 to Line4)");
    CHECK(d.overlayPoints("edit.picked") == 8);  // its four lines are picked
    d.app.shell->undoAction()->trigger();        // one step
    settle();
    CHECK(d.line(0).start.x == Approx(0).margin(1e-6));

    // Inside the circle (not on its center): the circle moves; it keeps its size.
    dragAt(d.flat, {24, 24, 0}, {28, 22, 0});
    CHECK(circle().center.x == Approx(24).margin(0.1));
    CHECK(circle().center.y == Approx(18).margin(0.1));
    CHECK(circle().radius == Approx(10).margin(1e-6));
    CHECK(d.line(0).start.x == Approx(0).margin(1e-6));
    CHECK(d.app.doc().undoLabel() == "Move Circle1");

    // Outside every shape: nothing to drag.
    d.app.shell->undoAction()->trigger();
    settle();
    dragAt(d.flat, {80, 60, 0}, {90, 70, 0});
    CHECK(d.app.doc().undoLabel() == undo);
}

TEST_CASE("a fully constrained sketch is drawn black, and dragging it moves nothing", "[app][sketcher]") {
    Drawn d;
    CHECK(d.overlayPoints("edit.lines") > 0);  // all blue: free to move
    CHECK(d.overlayPoints("edit.fixed") == 0);
    auto& docs = d.app.host.documents();
    const auto doc = d.app.shell->activeDesign();
    const auto sketchId = d.app.doc().featureAt(0).id();
    auto con = [&](const char* kind, const char* on, double value = 0) {
        model::Args a{{"sketch", sketchId}, {"kind", std::string(kind)}, {"on", std::string(on)}};
        if (value != 0) a["value"] = value;
        REQUIRE(docs.run(doc, "sketch.constrain", a).empty());
    };
    con("fix", "Line1.start");
    con("horizontal", "Line1");
    con("horizontal", "Line3");
    con("vertical", "Line2");
    con("vertical", "Line4");
    con("length", "Line1", 60);
    con("length", "Line2", 40);
    settle();
    CHECK(d.overlayPoints("edit.fixed") == 8);  // the rectangle: 4 lines
    CHECK(d.overlayPoints("edit.fixed_points") == 8);
    CHECK(d.overlayPoints("edit.points") == 1);  // Circle1's center is still free
    const auto undo = d.app.doc().undoLabel();
    dragAt(d.flat, {60, 40, 0}, {70, 50, 0});
    CHECK(d.line(1).end.x == Approx(60).margin(1e-6));
    CHECK(d.app.doc().undoLabel() == undo);  // nothing moved, so nothing to undo
}

TEST_CASE("Escape during a drag puts it back", "[app][sketcher]") {
    Drawn d;
    const QPointF a = d.flat->toScreen({60, 40, 0}), b = d.flat->toScreen({70, 50, 0});
    auto send = [&](QEvent::Type type, QPointF at, Qt::MouseButton button, Qt::MouseButtons held) {
        QMouseEvent e(type, at, d.flat->mapToGlobal(at), button, held, Qt::NoModifier);
        QApplication::sendEvent(d.flat, &e);
        settle();
    };
    send(QEvent::MouseButtonPress, a, Qt::LeftButton, Qt::LeftButton);
    send(QEvent::MouseMove, b, Qt::NoButton, Qt::LeftButton);
    CHECK(d.app.host.overlays().find("sb.sketcher.edit.lines")->points.size() > 0);
    pressEscape(d.flat);
    send(QEvent::MouseButtonRelease, b, Qt::LeftButton, Qt::NoButton);
    CHECK(d.line(1).end.x == Approx(60).margin(1e-6));
    CHECK(d.app.doc().undoLabel() == "Add Circle1");
    CHECK(seenViewer->tool() != nullptr);  // still editing
}

namespace {

// The texts of one of the sketcher's label overlays.
std::vector<std::string> labelTexts(App& app, const char* name) {
    const auto* o = app.host.overlays().find(std::string("sb.sketcher.") + name);
    return o ? o->texts : std::vector<std::string>{};
}

// The edited sketch's dimensions (drawn as on a drawing): their numbers, in
// order; with `red`, only the ones that can't all be true.
std::vector<std::string> dimensionTexts(App& app, bool red = false) {
    std::vector<std::string> out;
    for (const auto& o : app.host.overlays().all()) {
        if (o.id.rfind("sb.sketcher.edit.dimension.", 0) != 0 || o.texts.empty()) continue;
        if (red && !(o.color == plugin::OverlayColor{207, 34, 46})) continue;
        out.push_back(o.texts[0]);
    }
    return out;
}

QDoubleSpinBox* numberBox(App& app, const char* constraint) {
    auto* panel = app.shell->panelWidget(QStringLiteral("sb.sketcher.panel"));
    return panel ? panel->findChild<QDoubleSpinBox*>(QString::fromLatin1(constraint)) : nullptr;
}

void typeNumber(QDoubleSpinBox* box, double value) {
    box->setValue(value);
    emit box->editingFinished();
    settle();
}

}  // namespace

TEST_CASE("constraints are greyed out until they fit what's picked", "[app][sketcher][constrain]") {
    Drawn d;
    // The buttons (Coincident, Horizontal, Vertical, Equal, Dimension) and the
    // rest in Constrain's and Dimension's dropdowns are enabled when they fit.
    auto shown = [&](const char* id) { return d.app.shell->action(id)->isEnabled(); };
    CHECK(onScreen(d.app.shell.get(), d.app.shell->button("sb.sketcher.horizontal")));
    CHECK_FALSE(onScreen(d.app.shell.get(), d.app.shell->button("sb.sketcher.parallel")));  // in the dropdown
    CHECK_FALSE(shown("sb.sketcher.horizontal"));  // nothing picked: no constraint buttons
    CHECK_FALSE(shown("sb.sketcher.dimension"));
    clickAt(d.flat, {30, 0, 0});  // Line1
    CHECK(shown("sb.sketcher.horizontal"));
    CHECK(shown("sb.sketcher.dimension"));
    CHECK(shown("sb.sketcher.horizontal_dimension"));
    CHECK(d.app.shell->action("sb.sketcher.horizontal_dimension")->text() ==
          QStringLiteral("Width (horizontal dimension)"));
    CHECK_FALSE(shown("sb.sketcher.parallel"));
    ctrlClickAt(d.flat, {30, 40, 0});  // and Line3
    CHECK(shown("sb.sketcher.parallel"));
    CHECK_FALSE(shown("sb.sketcher.coincident"));
    d.app.click("sb.sketcher.finish");
    CHECK_FALSE(shown("sb.sketcher.parallel"));
}

TEST_CASE("Horizontal adds a constraint labeled H, as one undo step, and only once",
          "[app][sketcher][constrain]") {
    Drawn d;
    clickAt(d.flat, {30, 0, 0});
    ctrlClickAt(d.flat, {30, 40, 0});
    d.app.click("sb.sketcher.horizontal");  // both lines, one step
    REQUIRE(d.sketch().constraints.size() == 6);
    CHECK(d.sketch().constraints[4].name == "Horizontal1");
    CHECK(d.app.doc().undoLabel() == "Add 2 constraints");
    CHECK(labelTexts(d.app, "edit.labels") == std::vector<std::string>{"H", "H"});
    CHECK(d.overlayPoints("edit.picked") == 0);  // picks are let go
    clickAt(d.flat, {30, 0, 0});
    d.app.click("sb.sketcher.horizontal");
    REQUIRE_FALSE(d.app.shell->lastProblems().empty());
    CHECK(d.app.shell->lastProblems()[0].code == "sketch.already");
    CHECK(d.app.shell->lastProblems()[0].message.find("Horizontal1") != std::string::npos);
    d.app.shell->undoAction()->trigger();
    settle();
    CHECK(d.sketch().constraints.size() == 4);
}

TEST_CASE("Dimension: the number is ready to type in the Sketch panel, and typing changes the sketch",
          "[app][sketcher][constrain]") {
    Drawn d;
    clickAt(d.flat, {30, 0, 0});
    d.app.click("sb.sketcher.dimension");
    const auto* length = d.sketch().findConstraint("Length1");
    REQUIRE(length);
    CHECK(length->value == Approx(60));  // today's size: nothing moved
    CHECK(dimensionTexts(d.app) == std::vector<std::string>{"60 mm"});
    auto* box = numberBox(d.app, "Length1");
    REQUIRE(box);
    CHECK(box->value() == Approx(60));
    CHECK(box->property("justAdded").toBool());  // the cursor went there
    typeNumber(box, 45);
    CHECK(d.sketch().findConstraint("Length1")->value == Approx(45));
    CHECK(d.app.doc().undoLabel() == "Change Length1");
    CHECK(dimensionTexts(d.app) == std::vector<std::string>{"45 mm"});
    // The solved line really is 45 mm now.
    const auto* r = d.app.host.documents()
                        .lastRebuild(d.app.shell->activeDesign())
                        ->result(d.app.doc().featureAt(0).id());
    REQUIRE(r->sketch->ok());
    const auto& l = std::get<sketch::LineShape>(r->sketch->entities[0].shape);
    CHECK(std::hypot(l.end.x - l.start.x, l.end.y - l.start.y) == Approx(45).margin(1e-6));
}

TEST_CASE("a dimension's box in the Sketch panel takes a formula, and shows it has one",
          "[app][sketcher][constrain][formula]") {
    Drawn d;
    auto& docs = d.app.host.documents();
    const auto doc = d.app.shell->activeDesign();
    REQUIRE(docs.run(doc, "parameter.set", {{"name", std::string("wall")}, {"value", std::string("5 mm")}})
                .empty());
    clickAt(d.flat, {30, 0, 0});
    d.app.click("sb.sketcher.dimension");  // Length1 = 60
    // The newest box by that name: the list is made again after each change, and the
    // old boxes are only deleted once the app's event loop runs, which a test's doesn't.
    auto formulaBox = [&] {
        const auto boxes = d.app.shell->panelWidget(QStringLiteral("sb.sketcher.panel"))
                               ->findChildren<QDoubleSpinBox*>(QStringLiteral("Length1"));
        return boxes.isEmpty() ? nullptr : dynamic_cast<ui::FormulaBox*>(boxes.last());
    };
    REQUIRE(formulaBox());
    CHECK(formulaBox()->formula().isEmpty());

    // A formula with a parameter in it becomes the dimension's formula.
    formulaBox()->type(QStringLiteral("wall * 8"));
    settle();
    CHECK(d.sketch().findConstraint("Length1")->expression == "wall * 8");
    CHECK(d.sketch().findConstraint("Length1")->value == Approx(40));
    CHECK(formulaBox()->formula() == QStringLiteral("wall * 8"));
    CHECK(formulaBox()->value() == Approx(40));
    CHECK(d.app.doc().undoLabel() == "Change Length1");

    // Enter on the box as it is changes nothing: the formula stays.
    // (A change would empty Redo, so Redo still being there shows nothing was changed.)
    REQUIRE(docs.run(doc, "parameter.set", {{"name", std::string("wall")}, {"value", std::string("6 mm")}})
                .empty());
    d.app.shell->undoAction()->trigger();
    settle();
    REQUIRE(d.app.doc().canRedo());
    formulaBox()->type(formulaBox()->formula());  // what the box shows while typing
    settle();
    CHECK(d.sketch().findConstraint("Length1")->expression == "wall * 8");
    CHECK(d.app.doc().canRedo());

    // One with no parameters is just a number in another unit.
    formulaBox()->type(QStringLiteral("1 in + 4.6 mm"));
    settle();
    CHECK(d.sketch().findConstraint("Length1")->expression.empty());
    CHECK(d.sketch().findConstraint("Length1")->value == Approx(30));
    CHECK(formulaBox()->formula().isEmpty());

    // One that can't be worked out says why, and changes nothing.
    formulaBox()->type(QStringLiteral("wall + 2"));
    settle();
    REQUIRE_FALSE(d.app.shell->lastProblems().empty());
    CHECK(d.sketch().findConstraint("Length1")->value == Approx(30));
}

TEST_CASE("click a dimension in the drawing, type a new size and press Enter",
          "[app][sketcher][dimensions]") {
    Drawn d;
    clickAt(d.flat, {30, 0, 0});
    d.app.click("sb.sketcher.dimension");  // Length1 = 60
    clickAt(d.flat, {200, 200, 0});        // let go of it
    // Drawn as on a drawing: from the line's ends, its line off to one side.
    const auto* dim = d.app.host.overlays().find("sb.sketcher.edit.dimension.1");
    REQUIRE(dim);
    CHECK(dim->shape == plugin::OverlayShape::Dimension);
    CHECK(dim->texts == std::vector<std::string>{"60 mm"});
    REQUIRE(dim->points.size() == 3);
    CHECK(dim->points[2].y < 0);  // below the rectangle, outside it
    CHECK_FALSE(d.flat->input("dimension"));

    // Click its number: a box there, with the size in it, ready to type over.
    clickAt(d.flat, dim->points[2]);
    auto* box = d.flat->input("dimension");
    REQUIRE(box);
    CHECK(box->text() == QStringLiteral("60 mm"));
    CHECK(box->hasFocus());
    CHECK(box->selectedText() == box->text());
    box->setText(QStringLiteral("45"));  // a plain number: mm, the design's unit
    emit box->textEdited(box->text());
    emit box->returnPressed();
    settle();
    CHECK(d.sketch().findConstraint("Length1")->value == Approx(45));
    CHECK(d.app.doc().undoLabel() == "Change Length1");
    CHECK_FALSE(d.flat->input("dimension"));  // the box goes
    CHECK(dimensionTexts(d.app) == std::vector<std::string>{"45 mm"});

    // Another unit, or a formula, works too.
    clickAt(d.flat, d.app.host.overlays().find("sb.sketcher.edit.dimension.1")->points[2]);
    box = d.flat->input("dimension");
    REQUIRE(box);
    box->setText(QStringLiteral("2 in"));
    emit box->textEdited(box->text());
    emit box->returnPressed();
    settle();
    CHECK(d.sketch().findConstraint("Length1")->value == Approx(50.8));

    // Escape leaves it as it is.
    clickAt(d.flat, d.app.host.overlays().find("sb.sketcher.edit.dimension.1")->points[2]);
    box = d.flat->input("dimension");
    REQUIRE(box);
    box->setText(QStringLiteral("10"));
    emit box->textEdited(box->text());
    QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent(box, &esc);
    settle();
    CHECK_FALSE(d.flat->input("dimension"));
    CHECK(d.sketch().findConstraint("Length1")->value == Approx(50.8));

    // Something it can't be says why, and changes nothing.
    clickAt(d.flat, d.app.host.overlays().find("sb.sketcher.edit.dimension.1")->points[2]);
    box = d.flat->input("dimension");
    REQUIRE(box);
    box->setText(QStringLiteral("-5"));
    emit box->textEdited(box->text());
    emit box->returnPressed();
    settle();
    CHECK(d.sketch().findConstraint("Length1")->value == Approx(50.8));
    CHECK_FALSE(d.app.shell->lastProblems().empty());
}

TEST_CASE("constraints that can't all be true are red, and SketchBillet says which",
          "[app][sketcher][constrain]") {
    Drawn d;
    clickAt(d.flat, {30, 0, 0});
    d.app.click("sb.sketcher.horizontal");
    clickAt(d.flat, {30, 0, 0});
    d.app.click("sb.sketcher.dimension");  // Length1 = 60
    clickAt(d.flat, {30, 0, 0});
    d.app.click("sb.sketcher.horizontal_dimension");  // Width1 = 60, same thing for a horizontal line
    CHECK(dimensionTexts(d.app, true).empty());
    typeNumber(numberBox(d.app, "HorizontalDistance1"), 50);  // can't be 60 long and 50 wide
    CHECK_FALSE(dimensionTexts(d.app, true).empty());
    CHECK(d.overlayPoints("edit.conflict") > 0);  // the line is red too
    REQUIRE_FALSE(d.app.shell->lastProblems().empty());
    CHECK(d.app.shell->lastProblems()[0].message.find("can't all be true at once") != std::string::npos);
    auto* status = d.app.shell->panelWidget(QStringLiteral("sb.sketcher.panel"))
                       ->findChild<QLabel*>(QStringLiteral("status"));
    CHECK(status->text().contains(QStringLiteral("can't all be true")));
    d.app.shell->undoAction()->trigger();  // back to 60: fine again
    settle();
    CHECK(dimensionTexts(d.app, true).empty());
}

TEST_CASE("a constraint's label can be picked and deleted, and the panel follows",
          "[app][sketcher][constrain]") {
    Drawn d;
    clickAt(d.flat, {30, 0, 0});
    d.app.click("sb.sketcher.horizontal");
    const auto* labels = d.app.host.overlays().find("sb.sketcher.edit.labels");
    REQUIRE(labels);
    REQUIRE(labels->points.size() == 1);
    clickAt(d.flat, labels->points[0]);  // click the "H"
    CHECK(labelTexts(d.app, "edit.labels_picked") == std::vector<std::string>{"H"});
    auto* table = d.app.shell->panelWidget(QStringLiteral("sb.sketcher.panel"))
                      ->findChild<QTableWidget*>(QStringLiteral("constraints"));
    REQUIRE(table);
    CHECK(table->selectionModel()->selectedRows().size() == 1);  // its row is picked in the panel too
    d.app.click("sb.sketcher.delete");
    CHECK(d.sketch().constraints.size() == 4);
    CHECK(d.app.doc().undoLabel() == "Delete Horizontal1");
    // A click on a row in the panel picks that constraint in the viewer.
    table->selectRow(0);  // Coincident1
    settle();
    CHECK(d.app.shell->statusBar()->currentMessage().startsWith(QStringLiteral("Picked Coincident1")));
}

namespace {

// Moves the mouse over the flat view, without clicking (for the hints).
void hoverAt(view::FlatView* v, kernel::Vec3 at) {
    const QPointF p = v->toScreen(at);
    QMouseEvent move(QEvent::MouseMove, p, v->mapToGlobal(p), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(v, &move);
    settle();
}

std::vector<sketch::ConstraintKind> kindsIn(const sketch::Sketch& s) {
    std::vector<sketch::ConstraintKind> out;
    for (const auto& c : s.constraints) out.push_back(c.kind);
    return out;
}

}  // namespace

// The flat view draws 4 pixels to the mm, so the 6-pixel "nearly" is 1.5 mm.
TEST_CASE("a line drawn nearly level or upright is made so, with H or V; the hint shows first",
          "[app][sketcher][auto]") {
    App app;
    app.click("sb.sketcher.new_xy");
    auto* flat = app.flat();
    clickAt(flat, {0, 0, 0});
    hoverAt(flat, {30, 1, 0});  // 1 mm off level
    CHECK(labelTexts(app, "edit.hint") == std::vector<std::string>{"H"});
    clickAt(flat, {30, 1, 0});
    const auto& s = sketchAt(app, 0).sketch();
    CHECK(std::get<sketch::LineShape>(s.entities[0].shape).end.y == 0);  // exactly level
    hoverAt(flat, {31, 25, 0});
    CHECK(labelTexts(app, "edit.hint") == std::vector<std::string>{"V"});
    clickAt(flat, {31, 25, 0});
    CHECK(std::get<sketch::LineShape>(s.entities[1].shape).end.x == 30);
    using K = sketch::ConstraintKind;
    CHECK(kindsIn(s) == std::vector<K>{K::Horizontal, K::Coincident, K::Vertical});
    CHECK(app.doc().undoLabel() == "Add Line2");  // with its constraints: one undo step
    hoverAt(flat, {10, 10, 0});                   // far from level or upright: no hint
    CHECK(labelTexts(app, "edit.hint").empty());
}

TEST_CASE("a click next to a line or circle snaps onto it, with On", "[app][sketcher][auto]") {
    App app;
    app.click("sb.sketcher.new_xy");
    auto* flat = app.flat();
    clickAt(flat, {0, 0, 0});
    clickAt(flat, {40, 0, 0});
    pressEscape(flat);
    app.click("sb.sketcher.circle");
    clickAt(flat, {20, 30, 0});
    clickAt(flat, {30, 30, 0});
    app.click("sb.sketcher.point");
    hoverAt(flat, {20, 1, 0});
    CHECK(labelTexts(app, "edit.hint") == std::vector<std::string>{"On"});
    clickAt(flat, {20, 1, 0});   // 1 mm from the line
    clickAt(flat, {20, 41, 0});  // 1 mm outside the circle, at its top
    const auto& s = sketchAt(app, 0).sketch();
    REQUIRE(s.entities.size() == 4);
    const auto& p1 = std::get<sketch::PointShape>(s.entities[2].shape).at;
    CHECK(p1.y == Approx(0).margin(1e-9));  // on the line
    const auto& p2 = std::get<sketch::PointShape>(s.entities[3].shape).at;
    CHECK(p2.y == Approx(40));  // on the circle
    using K = sketch::ConstraintKind;
    CHECK(kindsIn(s) == std::vector<K>{K::Horizontal, K::PointOnLine, K::PointOnCircle});
}

TEST_CASE("a line drawn off the end of an arc, in its direction, is made tangent", "[app][sketcher][auto]") {
    App app;
    app.click("sb.sketcher.new_xy");
    auto* flat = app.flat();
    app.click("sb.sketcher.arc");
    clickAt(flat, {0, 0, 0});   // center
    clickAt(flat, {20, 0, 0});  // start
    clickAt(flat, {0, 20, 0});  // end: a quarter turn, heading left at the end
    app.click("sb.sketcher.line");
    clickAt(flat, {0, 20, 0});  // the arc's end
    hoverAt(flat, {-25, 21, 0});
    CHECK(labelTexts(app, "edit.hint") == std::vector<std::string>{"T"});
    clickAt(flat, {-25, 21, 0});
    const auto& s = sketchAt(app, 0).sketch();
    const auto& l = std::get<sketch::LineShape>(s.entities[1].shape);
    CHECK(l.end.y == Approx(20));  // straight on from the arc
    using K = sketch::ConstraintKind;
    CHECK(kindsIn(s) == std::vector<K>{K::Coincident, K::Tangent});
    const auto* r =
        app.host.documents().lastRebuild(app.shell->activeDesign())->result(sketchAt(app, 0).id());
    CHECK(r->sketch->ok());
}

TEST_CASE("with Add constraints while drawing off, lines go where they're clicked", "[app][sketcher][auto]") {
    App app;
    app.click("sb.sketcher.new_xy");
    CHECK(app.menu("sb.sketcher.auto")->isChecked());
    app.menu("sb.sketcher.auto")->trigger();
    CHECK_FALSE(app.menu("sb.sketcher.auto")->isChecked());
    auto* flat = app.flat();
    clickAt(flat, {0, 0, 0});
    clickAt(flat, {30, 1, 0});
    const auto& s = sketchAt(app, 0).sketch();
    CHECK(std::get<sketch::LineShape>(s.entities[0].shape).end.y == Approx(1));
    CHECK(s.constraints.empty());
}

TEST_CASE("the Sketch panel counts closed shapes, and open ends are marked", "[app][sketcher][profiles]") {
    Drawn d;  // a closed rectangle with a circle inside
    auto* status = d.app.shell->panelWidget(QStringLiteral("sb.sketcher.panel"))
                       ->findChild<QLabel*>(QStringLiteral("status"));
    REQUIRE(status);
    CHECK(status->text().contains(QStringLiteral("1 closed shape, with 1 hole.")));
    CHECK(d.overlayPoints("edit.open_ends") == 0);
    clickAt(d.flat, {30, 0, 0});  // Line1
    d.app.click("sb.sketcher.delete");
    CHECK(status->text().contains(QStringLiteral("1 closed shape.")));  // just the circle now
    CHECK(status->text().contains(QStringLiteral("2 ends aren't joined")));
    CHECK(d.overlayPoints("edit.open_ends") == 2);  // where Line1 was
}

TEST_CASE("Edit sketch starts with Select; New sketch starts with Line", "[app][sketcher]") {
    App app;
    app.click("sb.sketcher.new_xy");
    CHECK(app.shell->action("sb.sketcher.line")->isChecked());
    app.click("sb.sketcher.finish");
    app.pickRows({0});
    app.click("sb.sketcher.edit");
    CHECK(app.shell->action("sb.sketcher.select")->isChecked());
    CHECK(app.shell->button("sb.sketcher.select")->isChecked());
    CHECK(app.shell->statusBar()->currentMessage().startsWith(QStringLiteral("Editing Sketch1.")));
}

TEST_CASE("Sketch menu items are grey when they can't be used", "[app][sketcher]") {
    App app;
    auto enabled = [&](const char* id) { return app.shell->action(id)->isEnabled(); };
    auto toolsOn = [&] {
        return enabled("sb.sketcher.line") && enabled("sb.sketcher.circle") && enabled("sb.sketcher.arc") &&
               enabled("sb.sketcher.point");
    };
    auto toolsOff = [&] {
        return !enabled("sb.sketcher.line") && !enabled("sb.sketcher.circle") &&
               !enabled("sb.sketcher.arc") && !enabled("sb.sketcher.point");
    };
    // Nothing picked, not editing: only the New sketch items work.
    CHECK(enabled("sb.sketcher.new_xy"));
    CHECK_FALSE(enabled("sb.sketcher.edit"));
    CHECK_FALSE(enabled("sb.sketcher.finish"));
    CHECK(toolsOff());

    app.click("sb.modeling.box");  // Box1 is picked: not a sketch
    CHECK_FALSE(enabled("sb.sketcher.edit"));

    app.click("sb.sketcher.new_xy");  // editing Sketch2
    CHECK(enabled("sb.sketcher.finish"));
    CHECK_FALSE(enabled("sb.sketcher.edit"));  // already editing
    CHECK(toolsOn());

    app.click("sb.sketcher.finish");
    CHECK_FALSE(enabled("sb.sketcher.finish"));
    CHECK(toolsOff());
    app.pickRows({1});  // Sketch1
    CHECK(enabled("sb.sketcher.edit"));
    app.pickRows({0, 1});  // two steps
    CHECK_FALSE(enabled("sb.sketcher.edit"));
    app.pickRows({0});  // Box1
    CHECK_FALSE(enabled("sb.sketcher.edit"));
}

TEST_CASE("picking in a sketch doesn't move the view (the toolbar keeps its height)",
          "[app][sketcher][constrain]") {
    Drawn d;
    d.app.shell->resize(760, 700);
    settle();
    const QRect before(d.flat->mapTo(d.app.shell.get(), QPoint(0, 0)), d.flat->size());
    clickAt(d.flat, {30, 0, 0});  // Line1: its constraints can be used now
    CHECK(d.app.shell->button("sb.sketcher.horizontal")->isEnabled());
    const QRect after(d.flat->mapTo(d.app.shell.get(), QPoint(0, 0)), d.flat->size());
    CHECK(before == after);
    // And a drag that picks something lands where the mouse went (this failed on
    // Windows when the old second toolbar row appeared mid-drag).
    dragAt(d.flat, {30, 20, 0}, {32, 20, 0});  // Circle1's edge
    CHECK(std::get<sketch::CircleShape>(d.sketch().entities[4].shape).radius == Approx(12).margin(0.1));
}

TEST_CASE("the Sketch tab shows while editing, and the Model tab otherwise", "[app][sketcher]") {
    App app;
    auto shown = [&](const char* id) { return onScreen(app.shell.get(), app.shell->button(id)); };
    auto* tabs = app.shell->findChild<QTabBar*>(QStringLiteral("sb.ribbon.tabs"));
    REQUIRE(tabs);
    auto current = [&] { return tabs->tabText(tabs->currentIndex()); };
    const char* sketchButtons[] = {"sb.sketcher.finish", "sb.sketcher.select", "sb.sketcher.line",
                                   "sb.sketcher.circle", "sb.sketcher.arc",    "sb.sketcher.trim"};
    const char* usualButtons[] = {"sb.modeling.box", "sb.modeling.move", "sb.sketcher.new",
                                  "sb.sketcher.edit"};
    CHECK(current() == QStringLiteral("Model"));
    for (const char* id : usualButtons) CHECK(shown(id));
    for (const char* id : sketchButtons) CHECK_FALSE(shown(id));
    CHECK(app.shell->button("sb.sketcher.new")->text() == QStringLiteral("New sketch"));
    CHECK_FALSE(shown("sb.sketcher.new_xy"));  // in the Sketch panel's dropdown
    CHECK_FALSE(shown("sb.sketcher.new_xz"));  // in the Sketch panel's dropdown

    app.click("sb.sketcher.new_xy");
    CHECK(current() == QStringLiteral("Sketch"));  // picked by itself
    for (int i = 0; i < tabs->count(); ++i) {
        if (tabs->tabText(i) == QStringLiteral("Model")) CHECK_FALSE(tabs->isTabVisible(i));
    }
    for (const char* id : usualButtons) CHECK_FALSE(shown(id));
    for (const char* id : sketchButtons) CHECK(shown(id));
    CHECK(onScreen(app.shell.get(), app.shell->undoAction()));  // the top row stays
    // Finish sketch is the Sketch tab's main button, at its right end.
    auto* finish = app.shell->findChild<QToolButton*>(QStringLiteral("sb.ribbon.sketch.primary"));
    REQUIRE(finish);
    CHECK(finish->defaultAction() == app.shell->button("sb.sketcher.finish"));

    // A button does what its dropdown item does, and shows the same check mark.
    app.shell->button("sb.sketcher.circle")->trigger();
    settle();
    CHECK(app.shell->button("sb.sketcher.circle")->isChecked());
    CHECK(app.shell->action("sb.sketcher.circle")->isChecked());
    CHECK_FALSE(app.shell->button("sb.sketcher.line")->isChecked());

    // The View tab can be used while drawing (to snap to the grid), and back.
    tabs->setCurrentIndex([&] {
        for (int i = 0; i < tabs->count(); ++i) {
            if (tabs->tabText(i) == QStringLiteral("View")) return i;
        }
        return -1;
    }());
    CHECK(current() == QStringLiteral("View"));
    app.shell->button("sb.sketcher.finish")->trigger();
    settle();
    CHECK(current() == QStringLiteral("Model"));  // the tab the student had before the sketch
    for (const char* id : usualButtons) CHECK(shown(id));
    for (const char* id : sketchButtons) CHECK_FALSE(shown(id));
    CHECK(app.host.find("sb.sketcher")->issues.empty());  // sending ActionsChanged is allowed
}

TEST_CASE("Edit sketch draws in the picked sketch, and stops if the sketch goes away", "[app][sketcher]") {
    App app;
    app.click("sb.modeling.box");
    app.click("sb.sketcher.new_yz");
    auto* viewer = seenViewer;
    CHECK(viewer->tool() != nullptr);
    CHECK(sketchAt(app, 1).plane() == model::SketchPlane::YZ);
    app.shell->undoAction()->trigger();  // the sketch is gone
    settle();
    CHECK(viewer->tool() == nullptr);
    CHECK_FALSE(app.shell->action("sb.sketcher.finish")->isEnabled());

    app.pickRows({0});
    app.click("sb.sketcher.new_xy");
    app.click("sb.sketcher.finish");
    app.pickRows({1});
    app.click("sb.sketcher.edit");
    CHECK(viewer->tool() != nullptr);
}

TEST_CASE("Create > Extrude makes a solid from the picked sketch; Properties changes how far and which way",
          "[app][extrude]") {
    App app;
    auto& docs = app.host.documents();
    const auto doc = app.shell->activeDesign();
    REQUIRE(docs.run(doc, "feature.add_box",
                     {{"size", kernel::Vec3{5, 5, 5}}, {"corner", kernel::Vec3{100, 0, 0}}})
                .empty());
    REQUIRE(docs.run(doc, "feature.add_sketch", {}).empty());
    const auto sketchId = app.doc().featureAt(1).id();
    for (auto [a, b] : {std::pair{sketch::Point2{0, 0}, sketch::Point2{40, 0}},
                        {{40, 0}, {40, 20}},
                        {{40, 20}, {0, 20}},
                        {{0, 20}, {0, 0}}}) {
        REQUIRE(docs.run(doc, "sketch.add_line", {{"sketch", sketchId}, {"from", a}, {"to", b}}).empty());
    }
    settle();
    auto* extrude = app.shell->action("sb.modeling.extrude");
    app.pickRows({0});  // Box1: not a sketch
    CHECK_FALSE(extrude->isEnabled());
    app.pickRows({1});  // Sketch1
    REQUIRE(extrude->isEnabled());
    app.click("sb.modeling.extrude");
    REQUIRE(app.doc().featureCount() == 3);
    const auto id = app.doc().featureAt(2).id();
    CHECK(app.doc().featureAt(2).name() == "Extrude1");
    auto solid = [&] { return docs.lastRebuild(doc)->shapeOf(id); };
    REQUIRE(solid());
    CHECK(docs.kernel()->massProps(*solid()).volume == Approx(8000));  // 40 x 20 x 10 mm
    CHECK(docs.kernel()->bounds(*solid()).max.z == Approx(10));

    // Properties: the new step is picked, so its fields show.
    auto* distance = app.field<QDoubleSpinBox>("distance");
    REQUIRE(distance);
    CHECK(distance->value() == Approx(10));
    distance->setValue(5);
    settle();
    CHECK(docs.kernel()->massProps(*solid()).volume == Approx(4000));
    CHECK(app.doc().undoLabel() == "Edit Extrude1");
    auto* side = app.field<QComboBox>("side");
    REQUIRE(side);
    side->setCurrentIndex(2);  // both sides
    emit side->activated(2);
    settle();
    CHECK(docs.kernel()->bounds(*solid()).min.z == Approx(-2.5));
    CHECK(docs.kernel()->bounds(*solid()).max.z == Approx(2.5));
    CHECK(app.field<QLabel>("sketch")->text() == QStringLiteral("Sketch1"));
}

TEST_CASE("Create > Sweep carries the first sketch picked along the second", "[app][sweep]") {
    App app;
    auto& docs = app.host.documents();
    const auto doc = app.shell->activeDesign();
    // A circle of radius 4 on the ground, and a path straight up 30 mm on the front plane.
    REQUIRE(
        docs.run(doc, "feature.add_sketch", {{"plane", std::string("xy")}, {"name", std::string("Round")}})
            .empty());
    const auto round = app.doc().featureAt(0).id();
    REQUIRE(docs.run(doc, "sketch.add_circle",
                     {{"sketch", round}, {"center", sketch::Point2{0, 0}}, {"radius", 4.0}})
                .empty());
    REQUIRE(docs.run(doc, "feature.add_sketch", {{"plane", std::string("xz")}, {"name", std::string("Up")}})
                .empty());
    const auto up = app.doc().featureAt(1).id();
    REQUIRE(docs.run(doc, "sketch.add_line",
                     {{"sketch", up}, {"from", sketch::Point2{0, 0}}, {"to", sketch::Point2{0, 30}}})
                .empty());
    settle();
    auto* sweep = app.shell->action("sb.modeling.sweep");
    REQUIRE(sweep);
    CHECK_FALSE(sweep->isEnabled());  // nothing picked
    app.pickRows({0});
    CHECK(sweep->isEnabled());  // one sketch: it follows a helix (its own test)
    app.pickRows({0, 1});
    REQUIRE(sweep->isEnabled());
    app.click("sb.modeling.sweep");
    REQUIRE(app.doc().featureCount() == 3);
    const auto id = app.doc().featureAt(2).id();
    CHECK(app.doc().featureAt(2).name() == "Sweep1");
    const auto* solid = docs.lastRebuild(doc)->shapeOf(id);
    REQUIRE(solid);
    CHECK(docs.kernel()->massProps(*solid).volume == Approx(std::numbers::pi * 16 * 30));  // a rod 30 mm tall
    // Properties: the shape's sketch and the path's.
    CHECK(app.field<QLabel>("sketch")->text() == QStringLiteral("Round"));
    CHECK(app.field<QLabel>("path")->text() == QStringLiteral("Up"));
    REQUIRE(app.field<QComboBox>("operation"));
}

TEST_CASE("Create > Sweep with one sketch picked follows a helix: a spring", "[app][sweep][helix]") {
    App app;
    auto& docs = app.host.documents();
    const auto doc = app.shell->activeDesign();
    // A wire 2 mm thick, 10 mm out from the front sketch's y axis (z).
    REQUIRE(docs.run(doc, "feature.add_sketch", {{"plane", std::string("xz")}, {"name", std::string("Wire")}})
                .empty());
    const auto w = app.doc().featureAt(0).id();
    REQUIRE(docs.run(doc, "sketch.add_circle",
                     {{"sketch", w}, {"center", sketch::Point2{10, 0}}, {"radius", 1.0}})
                .empty());
    settle();
    app.pickRows({0});
    auto* sweep = app.shell->action("sb.modeling.sweep");
    REQUIRE(sweep->isEnabled());
    app.click("sb.modeling.sweep");
    REQUIRE(app.doc().featureCount() == 2);
    const auto id = app.doc().featureAt(1).id();
    const auto volume = [&] { return docs.kernel()->massProps(*docs.lastRebuild(doc)->shapeOf(id)).volume; };
    // 5 turns of pitch 10, by default.
    CHECK(volume() == Approx(std::numbers::pi * 2 * std::numbers::pi * 10 * 5).epsilon(1e-4));
    // Properties: a helix, its axis, pitch, turns and hand.
    CHECK(app.field<QLabel>("path")->text() == QStringLiteral("A helix"));
    REQUIRE(app.field<QComboBox>("axis"));
    CHECK(app.field<QComboBox>("axis")->currentText() == QStringLiteral("Sketch's y axis"));
    REQUIRE(app.field<QDoubleSpinBox>("pitch"));
    CHECK(app.field<QDoubleSpinBox>("pitch")->value() == Approx(10));
    auto* turns = app.field<QDoubleSpinBox>("turns");
    REQUIRE(turns);
    CHECK(turns->value() == Approx(5));
    turns->setValue(2);
    settle();
    CHECK(volume() == Approx(std::numbers::pi * 2 * std::numbers::pi * 10 * 2).epsilon(1e-4));
    auto* hand = app.field<QComboBox>("hand");
    REQUIRE(hand);
    hand->setCurrentIndex(1);
    emit hand->activated(1);
    settle();
    CHECK(static_cast<const model::SweepFeature&>(app.doc().featureAt(1)).helix()->leftHanded);
}

TEST_CASE("Create > Loft blends the picked sketches in order; Properties shows them and its sides",
          "[app][loft]") {
    App app;
    auto& docs = app.host.documents();
    const auto doc = app.shell->activeDesign();
    // A circle of radius 10 on the ground, one of radius 5 15 mm up, and one of
    // radius 10 30 mm up.
    const auto circle = [&](const std::string& name, double z, double r) {
        if (z > 0) {
            REQUIRE(docs.run(doc, "feature.add_plane", {{"offset", z}}).empty());
            const auto plane = app.doc().featureAt(app.doc().featureCount() - 1).id();
            REQUIRE(docs.run(doc, "feature.add_sketch", {{"on", plane}, {"name", name}}).empty());
        } else {
            REQUIRE(
                docs.run(doc, "feature.add_sketch", {{"plane", std::string("xy")}, {"name", name}}).empty());
        }
        const auto s = app.doc().featureAt(app.doc().featureCount() - 1).id();
        REQUIRE(docs.run(doc, "sketch.add_circle",
                         {{"sketch", s}, {"center", sketch::Point2{0, 0}}, {"radius", r}})
                    .empty());
    };
    circle("Base", 0, 10);
    circle("Waist", 15, 5);
    circle("Rim", 30, 10);
    settle();
    auto* loft = app.shell->action("sb.modeling.loft");
    REQUIRE(loft);
    CHECK_FALSE(loft->isEnabled());  // nothing picked
    app.pickRows({0});
    CHECK_FALSE(loft->isEnabled());  // one sketch: it needs two or more
    app.pickRows({0, 1});
    CHECK_FALSE(loft->isEnabled());  // a plane isn't a sketch
    app.pickRows({0, 2, 4});
    REQUIRE(loft->isEnabled());
    app.click("sb.modeling.loft");
    REQUIRE(app.doc().featureCount() == 6);
    const auto id = app.doc().featureAt(5).id();
    CHECK(app.doc().featureAt(5).name() == "Loft1");
    const auto volume = [&] { return docs.kernel()->massProps(*docs.lastRebuild(doc)->shapeOf(id)).volume; };
    // Smooth: the parabola through radii 10, 5 and 10 mm, turned round.
    CHECK(volume() == Approx(std::numbers::pi * 1400).epsilon(1e-6));
    CHECK(app.field<QLabel>("sections")->text() == QStringLiteral("Base, then Waist, then Rim"));
    auto* sides = app.field<QComboBox>("sides");
    REQUIRE(sides);
    CHECK(sides->currentText() == QStringLiteral("Smooth"));
    sides->setCurrentIndex(1);
    emit sides->activated(1);
    settle();
    CHECK(static_cast<const model::LoftFeature&>(app.doc().featureAt(5)).straight());
    // Straight: two frustums, 15 mm tall each.
    CHECK(volume() == Approx(2 * std::numbers::pi * 15 / 3 * (100 + 50 + 25)).epsilon(1e-6));
    REQUIRE(app.field<QComboBox>("operation"));
}

TEST_CASE("Create > Rib fills under the picked sketch's line; Properties changes its thickness",
          "[app][rib]") {
    App app;
    auto& docs = app.host.documents();
    const auto doc = app.shell->activeDesign();
    // An L bracket, and a slanted line on a plane through its middle.
    const auto run = [&](std::string_view command, model::Args args) {
        REQUIRE(docs.run(doc, command, std::move(args)).empty());
        return app.doc().featureAt(app.doc().featureCount() - 1).id();
    };
    const auto base =
        run("feature.add_box", {{"size", kernel::Vec3{40, 20, 5}}, {"name", std::string("Base")}});
    const auto upright =
        run("feature.add_box", {{"size", kernel::Vec3{5, 20, 40}}, {"name", std::string("Upright")}});
    run("feature.add_boolean",
        {{"operation", std::string("union")}, {"a", base}, {"b", upright}, {"name", std::string("Bracket")}});
    const auto middle = run("feature.add_plane", {{"plane", std::string("xz")}, {"offset", -10.0}});
    const auto line = run("feature.add_sketch", {{"on", middle}, {"name", std::string("RibLine")}});
    run("sketch.add_line",
        {{"sketch", line}, {"from", sketch::Point2{5, 35}}, {"to", sketch::Point2{35, 5}}});
    settle();
    const auto row = [&](const QString& name) {
        for (int i = 0; i < app.tree()->topLevelItemCount(); ++i)
            if (app.tree()->topLevelItem(i)->text(0) == name) return i;
        FAIL("no row " << name.toStdString());
        return -1;
    };
    auto* rib = app.shell->action("sb.modeling.rib");
    REQUIRE(rib);
    CHECK_FALSE(rib->isEnabled());  // nothing picked
    app.pickRows({row(QStringLiteral("Bracket"))});
    CHECK_FALSE(rib->isEnabled());  // a body alone: it needs the line's sketch
    app.pickRows({row(QStringLiteral("RibLine"))});
    REQUIRE(rib->isEnabled());
    app.click("sb.modeling.rib");
    const auto id = app.doc().featureAt(app.doc().featureCount() - 1).id();
    CHECK(app.doc().find(id)->name() == "Rib1");
    const auto volume = [&] { return docs.kernel()->massProps(*docs.lastRebuild(doc)->shapeOf(id)).volume; };
    CHECK(volume() == Approx(7500 + 450 * 4).epsilon(1e-9));
    CHECK(app.field<QLabel>("sketch")->text() == QStringLiteral("RibLine"));
    CHECK(app.field<QComboBox>("body")->currentText() == QStringLiteral("Bracket"));
    auto* thickness = app.field<QDoubleSpinBox>("thickness");
    REQUIRE(thickness);
    CHECK(thickness->value() == Approx(4));
    thickness->setValue(6);
    settle();
    CHECK(volume() == Approx(7500 + 450 * 6).epsilon(1e-9));
    REQUIRE(app.field<QComboBox>("side"));
    CHECK(app.field<QComboBox>("side")->currentText() == QStringLiteral("Centered on the sketch"));
    REQUIRE(app.field<QComboBox>("grow"));
    CHECK(app.field<QComboBox>("grow")->currentText() == QStringLiteral("Toward the body"));
}

TEST_CASE("Create > Revolve turns the picked sketch; Properties changes its axis, angle and side",
          "[app][revolve]") {
    App app;
    auto& docs = app.host.documents();
    const auto doc = app.shell->activeDesign();
    REQUIRE(docs.run(doc, "feature.add_sketch", {}).empty());
    const auto sketchId = app.doc().featureAt(0).id();
    // A 5 x 20 mm rectangle, 10 mm right of the sketch's y axis.
    REQUIRE(docs.run(doc, "sketch.add_rectangle",
                     {{"sketch", sketchId}, {"from", sketch::Point2{10, 0}}, {"to", sketch::Point2{15, 20}}})
                .empty());
    settle();
    auto* revolve = app.shell->action("sb.modeling.revolve");
    REQUIRE(revolve);
    CHECK_FALSE(revolve->isEnabled());  // nothing picked
    app.pickRows({0});
    REQUIRE(revolve->isEnabled());
    app.click("sb.modeling.revolve");
    REQUIRE(app.doc().featureCount() == 2);
    const auto id = app.doc().featureAt(1).id();
    CHECK(app.doc().featureAt(1).name() == "Revolve1");
    auto solid = [&] { return docs.lastRebuild(doc)->shapeOf(id); };
    REQUIRE(solid());
    CHECK(docs.kernel()->massProps(*solid()).volume == Approx(std::numbers::pi * 125 * 20));  // a tube

    // Properties: the new step is picked, so its fields show.
    CHECK(app.field<QLabel>("sketch")->text() == QStringLiteral("Sketch1"));
    auto* axis = app.field<QComboBox>("axis");
    REQUIRE(axis);
    CHECK(axis->currentText() == QStringLiteral("Sketch's y axis"));
    CHECK(axis->count() == 2 + 4);  // the two axes and the rectangle's four lines
    auto* angle = app.field<QDoubleSpinBox>("angle");
    REQUIRE(angle);
    CHECK(angle->value() == Approx(360));

    // Half a turn, in degrees: half the tube, one undo step.
    angle->setValue(180);
    settle();
    CHECK(docs.kernel()->massProps(*solid()).volume == Approx(std::numbers::pi * 125 * 10));
    CHECK(app.doc().undoLabel() == "Edit Revolve1");
    // +x turns toward -z; flipped, toward +z.
    CHECK(docs.kernel()->bounds(*solid()).max.z == Approx(0).margin(1e-6));
    auto* side = app.field<QComboBox>("side");
    REQUIRE(side);
    side->setCurrentIndex(1);
    emit side->activated(1);
    settle();
    CHECK(docs.kernel()->bounds(*solid()).min.z == Approx(0).margin(1e-6));

    // About Line4 (the rectangle's left side, x = 10): a solid half rod 5 mm round.
    const int line4 = axis->findText(QStringLiteral("Line4"));
    REQUIRE(line4 >= 0);
    axis->setCurrentIndex(line4);
    emit axis->activated(line4);
    settle();
    const auto& step = static_cast<const model::RevolveFeature&>(*app.doc().find(id));
    CHECK(step.axis().kind == model::RevolveAxis::Kind::Line);
    CHECK(docs.kernel()->massProps(*solid()).volume == Approx(std::numbers::pi * 25 * 20 / 2));
    CHECK(app.field<QComboBox>("axis")->currentText() == QStringLiteral("Line4"));

    // The sketch's x axis: the rectangle sits on it, so it turns into half a rod
    // 20 mm round and 5 mm long.
    const int x = axis->findData(QStringLiteral("x"));
    axis->setCurrentIndex(x);
    emit axis->activated(x);
    settle();
    REQUIRE(docs.lastRebuild(doc)->result(id)->status == model::FeatureStatus::Ok);
    CHECK(docs.kernel()->massProps(*solid()).volume == Approx(std::numbers::pi * 400 * 5 / 2));
}

TEST_CASE("Create > Hole drills at a sketch's points; Properties changes its kind, size and depth",
          "[app][hole]") {
    App app;
    auto& docs = app.host.documents();
    const auto doc = app.shell->activeDesign();
    REQUIRE(docs.run(doc, "feature.add_box", {{"size", kernel::Vec3{40, 20, 10}}}).empty());
    // A sketch on the ground with two points.
    REQUIRE(docs.run(doc, "feature.add_sketch", {}).empty());
    const auto sketchId = app.doc().featureAt(1).id();
    for (const auto p : {sketch::Point2{10, 10}, sketch::Point2{30, 10}})
        REQUIRE(docs.run(doc, "sketch.add_point", {{"sketch", sketchId}, {"at", p}}).empty());
    settle();
    auto* hole = app.shell->action("sb.modeling.hole");
    REQUIRE(hole);
    app.pickRows({0});  // Box1: not a sketch
    CHECK_FALSE(hole->isEnabled());
    app.pickRows({1});
    REQUIRE(hole->isEnabled());
    // A sketch on a base plane says which body to drill: here the command asks.
    hole->trigger();
    settle();
    CHECK(app.doc().featureCount() == 2);

    // On a face of the block, it knows: put the sketch on the block's top.
    const auto& names = *docs.lastRebuild(doc)->result(app.doc().featureAt(0).id())->names;
    int top = -1;
    for (std::size_t i = 0; i < names.elements.faces.size(); ++i)
        if (names.elements.faces[i].direction.z > 0.999) top = static_cast<int>(i);
    REQUIRE(docs.run(doc, "feature.set_sketch_face",
                     {{"feature", sketchId},
                      {"body", app.doc().featureAt(0).id()},
                      {"face", model::referTo(names, kernel::TopoKind::Face, top)}})
                .empty());
    settle();
    app.pickRows({1});
    app.click("sb.modeling.hole");
    REQUIRE(app.doc().featureCount() == 3);
    const auto id = app.doc().featureAt(2).id();
    CHECK(app.doc().featureAt(2).name() == "Hole1");
    auto volume = [&] { return docs.kernel()->massProps(*docs.lastRebuild(doc)->shapeOf(id)).volume; };
    const double m3 = std::numbers::pi * 1.7 * 1.7 * 10;
    CHECK(volume() == Approx(8000 - 2 * m3));

    // Properties: an M3 hole, all the way through; no counterbore rows yet.
    CHECK(app.field<QLabel>("placement")->text() == QStringLiteral("At the points of Sketch1 (2 holes)"));
    CHECK(app.field<QComboBox>("size")->currentText() == QStringLiteral("M3"));
    CHECK(app.field<QCheckBox>("through")->isChecked());
    CHECK_FALSE(app.field<QDoubleSpinBox>("depth")->isVisible());
    CHECK_FALSE(app.field<QDoubleSpinBox>("counterbore_diameter")->isVisible());

    // Counterbore: its rows show, and the screw's sizes are used.
    auto* kind = app.field<QComboBox>("kind");
    kind->setCurrentIndex(1);
    emit kind->activated(1);
    settle();
    CHECK(app.field<QDoubleSpinBox>("counterbore_diameter")->isVisible());
    CHECK(app.field<QDoubleSpinBox>("counterbore_diameter")->value() == Approx(6.5));
    CHECK(volume() == Approx(8000 - 2 * std::numbers::pi * (3.25 * 3.25 * 3.5 + 1.7 * 1.7 * 6.5)));

    // M4 to tap, then 6 mm deep: one undo step each.
    auto* size = app.field<QComboBox>("size");
    const int m4 = size->findText(QStringLiteral("M4"));
    size->setCurrentIndex(m4);
    emit size->activated(m4);
    settle();
    auto* fit = app.field<QComboBox>("fit");
    fit->setCurrentIndex(1);
    emit fit->activated(1);
    settle();
    CHECK(static_cast<const model::HoleFeature&>(*app.doc().find(id)).diameter() == 3.3);
    app.field<QCheckBox>("through")->click();
    settle();
    REQUIRE(app.field<QDoubleSpinBox>("depth")->isVisible());
    app.field<QDoubleSpinBox>("depth")->setValue(6);
    settle();
    const auto& step = static_cast<const model::HoleFeature&>(*app.doc().find(id));
    CHECK_FALSE(step.through());
    CHECK(step.depth() == 6);
    CHECK(volume() == Approx(8000 - 2 * std::numbers::pi * (4 * 4 * 4.5 + 3.3 * 3.3 / 4 * 1.5)));
    CHECK(app.doc().undoLabel() == "Edit Hole1");

    // A diameter of its own: the screw shows "Its own size".
    app.field<QDoubleSpinBox>("diameter")->setValue(3);
    settle();
    CHECK(app.field<QComboBox>("size")->currentIndex() == 0);
    CHECK_FALSE(app.field<QComboBox>("fit")->isEnabled());
}

TEST_CASE("Create > Hole from two edges: pick two edges of a face, then click it", "[app][hole]") {
    App app;
    auto& docs = app.host.documents();
    const auto doc = app.shell->activeDesign();
    REQUIRE(docs.run(doc, "feature.add_box", {{"size", kernel::Vec3{40, 20, 10}}}).empty());
    settle();
    const auto box = app.doc().featureAt(0).id();
    auto& sel = app.host.selection();
    // With no edges picked, it starts picking edges.
    app.click("sb.modeling.hole_edges");
    CHECK(sel.pickMode() == plugin::PickMode::Edges);
    CHECK(app.doc().featureCount() == 1);
    const auto edgeAt = [&](kernel::Vec3 p) {
        const auto& names = *docs.lastRebuild(doc)->result(box)->names;
        for (std::size_t i = 0; i < names.elements.edges.size(); ++i) {
            const auto& c = names.elements.edges[i].center;
            if (std::abs(c.x - p.x) < 1e-9 && std::abs(c.y - p.y) < 1e-9 && std::abs(c.z - p.z) < 1e-9)
                return plugin::PickedElement{
                    box, model::referTo(names, kernel::TopoKind::Edge, static_cast<int>(i))};
        }
        FAIL("no edge there");
        return plugin::PickedElement{};
    };
    sel.setElements(doc, {edgeAt({20, 0, 10}), edgeAt({0, 10, 10})});  // the top's front and left edges
    settle();
    app.click("sb.modeling.hole_edges");
    REQUIRE(app.doc().featureCount() == 2);
    const auto id = app.doc().featureAt(1).id();
    const auto* r = docs.lastRebuild(doc)->result(id);
    REQUIRE(r->status == model::FeatureStatus::Ok);
    CHECK(docs.kernel()->massProps(*docs.lastRebuild(doc)->shapeOf(id)).volume ==
          Approx(8000 - std::numbers::pi * 1.7 * 1.7 * 10));
    // Properties shows how far in from each edge.
    CHECK(app.field<QLabel>("placement")->text() == QStringLiteral("In from two edges"));
    REQUIRE(app.field<QDoubleSpinBox>("distance_a"));
    CHECK(app.field<QDoubleSpinBox>("distance_a")->value() == Approx(10));
    app.field<QDoubleSpinBox>("distance_b")->setValue(25);
    settle();
    CHECK(static_cast<const model::HoleFeature&>(*app.doc().find(id)).placement().distanceB == 25);
}

TEST_CASE("Circular pattern repeats the picked hole; Properties changes how many and the kind",
          "[app][pattern]") {
    App app;
    auto& docs = app.host.documents();
    const auto doc = app.shell->activeDesign();
    REQUIRE(docs.run(doc, "feature.add_box",
                     {{"corner", kernel::Vec3{-30, -30, 0}}, {"size", kernel::Vec3{60, 60, 5}}})
                .empty());
    REQUIRE(docs.run(doc, "feature.add_sketch", {}).empty());
    const auto sketchId = app.doc().featureAt(1).id();
    REQUIRE(docs.run(doc, "sketch.add_point", {{"sketch", sketchId}, {"at", sketch::Point2{20, 0}}}).empty());
    REQUIRE(docs.run(doc, "feature.add_hole",
                     {{"sketch", sketchId}, {"body", app.doc().featureAt(0).id()}, {"flip", true}})
                .empty());
    settle();
    auto* circular = app.shell->action("sb.modeling.pattern_circular");
    REQUIRE(circular);
    app.pickRows({1});  // a sketch can't be patterned
    CHECK_FALSE(circular->isEnabled());
    app.pickRows({2});  // Hole1
    REQUIRE(circular->isEnabled());
    app.click("sb.modeling.pattern_circular");
    REQUIRE(app.doc().featureCount() == 4);
    const auto id = app.doc().featureAt(3).id();
    CHECK(app.doc().featureAt(3).name() == "Pattern1");
    auto volume = [&] { return docs.kernel()->massProps(*docs.lastRebuild(doc)->shapeOf(id)).volume; };
    const double hole = std::numbers::pi * 1.7 * 1.7 * 5;
    CHECK(volume() == Approx(18000 - 6 * hole));

    // Properties: what it repeats, how many; the circle's rows, not the row's.
    CHECK(app.field<QLabel>("repeats")->text() == QStringLiteral("Hole1"));
    auto* count = app.field<QSpinBox>("count");
    REQUIRE(count);
    CHECK(count->value() == 6);
    CHECK(app.field<QDoubleSpinBox>("angle")->isVisible());
    CHECK_FALSE(app.field<QDoubleSpinBox>("spacing")->isVisible());
    count->setValue(4);
    settle();
    CHECK(volume() == Approx(18000 - 4 * hole));
    CHECK(app.doc().undoLabel() == "Edit Pattern1");

    // A row instead: 4 along x, 10 mm apart, from the hole at x = 20. Copy 2 is on
    // the plate's edge (half a hole), and copies 3 and 4 run off it.
    auto* kind = app.field<QComboBox>("kind");
    kind->setCurrentIndex(0);
    emit kind->activated(0);
    settle();
    CHECK(app.field<QDoubleSpinBox>("spacing")->isVisible());
    CHECK_FALSE(app.field<QDoubleSpinBox>("angle")->isVisible());
    CHECK(volume() == Approx(18000 - 1.5 * hole));
    CHECK(docs.lastRebuild(doc)->result(id)->issues.size() == 2);
    // The other way along x, 12 mm apart: all four on the plate.
    app.field<QDoubleSpinBox>("direction.x")->setValue(-1);
    app.field<QDoubleSpinBox>("spacing")->setValue(12);
    settle();
    CHECK(volume() == Approx(18000 - 4 * hole));
    CHECK(docs.lastRebuild(doc)->result(id)->issues.empty());
}

TEST_CASE("Linear pattern of a picked body copies it", "[app][pattern]") {
    App app;
    auto& docs = app.host.documents();
    const auto doc = app.shell->activeDesign();
    REQUIRE(docs.run(doc, "feature.add_box", {{"size", kernel::Vec3{5, 5, 5}}}).empty());
    settle();
    app.pickRows({0});
    app.click("sb.modeling.pattern_linear");
    REQUIRE(app.doc().featureCount() == 2);
    const auto id = app.doc().featureAt(1).id();
    CHECK(app.field<QLabel>("repeats")->text() == QStringLiteral("Copies of Box1"));
    CHECK(docs.kernel()->massProps(*docs.lastRebuild(doc)->shapeOf(id)).volume == Approx(375));
    CHECK(docs.lastRebuild(doc)->bodies() == std::vector{id});
}

TEST_CASE("Mirror the picked body across a plane; Properties changes the plane and offset", "[app][mirror]") {
    App app;
    auto& docs = app.host.documents();
    const auto doc = app.shell->activeDesign();
    REQUIRE(docs.run(doc, "feature.add_box", {{"size", kernel::Vec3{20, 10, 5}}}).empty());
    settle();
    auto* mirror = app.shell->action("sb.modeling.mirror");
    REQUIRE(mirror);
    CHECK_FALSE(mirror->isEnabled());  // nothing picked
    app.pickRows({0});
    REQUIRE(mirror->isEnabled());
    app.click("sb.modeling.mirror");
    REQUIRE(app.doc().featureCount() == 2);
    const auto id = app.doc().featureAt(1).id();
    CHECK(app.doc().featureAt(1).name() == "Mirror1");
    auto bounds = [&] { return docs.kernel()->bounds(*docs.lastRebuild(doc)->shapeOf(id)); };
    CHECK(bounds().min.x == Approx(-20).margin(1e-6));  // across YZ: left and right
    CHECK(docs.lastRebuild(doc)->bodies() == std::vector{id});

    CHECK(app.field<QLabel>("mirrors")->text() == QStringLiteral("The whole of Box1"));
    CHECK(app.field<QDoubleSpinBox>("offset")->value() == 0);  // 0 shows as 0, not the smallest length
    auto* plane = app.field<QComboBox>("plane");
    REQUIRE(plane);
    CHECK(plane->count() == 3);
    plane->setCurrentIndex(2);  // XY: top and bottom
    emit plane->activated(2);
    settle();
    CHECK(bounds().min.z == Approx(-5).margin(1e-6));
    app.field<QDoubleSpinBox>("offset")->setValue(5);  // across z = 5: a stack 10 mm tall
    settle();
    CHECK(bounds().min.z == Approx(0).margin(1e-6));
    CHECK(bounds().max.z == Approx(10).margin(1e-6));
    CHECK(app.doc().undoLabel() == "Edit Mirror1");
    app.field<QDoubleSpinBox>("offset")->setValue(
        -5);  // below 0 too: across z = -5, the image is at -15 to -10
    settle();
    CHECK(bounds().min.z == Approx(-15).margin(1e-6));
}

TEST_CASE("New plane, then New sketch on it; Properties moves and tilts it", "[app][plane]") {
    App app;
    auto& docs = app.host.documents();
    const auto doc = app.shell->activeDesign();
    // Nothing picked: a plane 20 mm above the ground, picked, and drawn in the view.
    app.click("sb.sketcher.new_plane");
    REQUIRE(app.doc().featureCount() == 1);
    const auto plane = app.doc().featureAt(0).id();
    CHECK(app.doc().featureAt(0).name() == "Plane1");
    CHECK(app.host.selection().features() == std::vector{plane});
    const auto* r = docs.lastRebuild(doc)->result(plane);
    REQUIRE(r->plane);
    CHECK(r->plane->origin.z == 20);
    const auto* drawn = app.host.overlays().find("sb.modeling.planes.picked");
    REQUIRE(drawn);
    CHECK(drawn->points.size() == 8);  // a square: four lines
    const auto* names = app.host.overlays().find("sb.modeling.planes.names");
    REQUIRE(names);
    CHECK(names->texts == std::vector<std::string>{"Plane1"});

    // Properties: from the ground, 20 mm, not tilted.
    CHECK(app.field<QComboBox>("from")->currentText() == QStringLiteral("XY (the ground)"));
    CHECK(app.field<QDoubleSpinBox>("offset")->value() == Approx(20));
    CHECK(app.properties()->findChild<QComboBox*>(QStringLiteral("material")) == nullptr);  // not a body
    app.field<QDoubleSpinBox>("angle")->setValue(-30);
    settle();
    const auto n = [&] {
        const auto& a = *docs.lastRebuild(doc)->result(plane)->plane;
        return a.x.x * a.y.y - a.x.y * a.y.x;  // the normal's z
    };
    CHECK(n() == Approx(std::sqrt(3.0) / 2));
    CHECK(app.doc().undoLabel() == "Edit Plane1");

    // With the plane picked, New sketch goes on it.
    app.pickRows({0});
    app.click("sb.sketcher.new_xy");
    REQUIRE(app.doc().featureCount() == 2);
    const auto& sketch = static_cast<const model::SketchFeature&>(app.doc().featureAt(1));
    CHECK(sketch.onPlane() == plane);
    app.click("sb.sketcher.finish");

    // A plane on from a picked plane: 10 mm further.
    app.pickRows({0});
    app.click("sb.sketcher.new_plane");
    REQUIRE(app.doc().featureCount() == 3);
    CHECK(static_cast<const model::PlaneFeature&>(app.doc().featureAt(2)).from().plane == plane);
    CHECK(app.field<QComboBox>("from")->currentText() == QStringLiteral("Plane1"));
}

TEST_CASE("Paste explains when the clipboard has no steps", "[app][copy]") {
    App app;
    QGuiApplication::clipboard()->setText(QStringLiteral("just some words"));
    settle();
    CHECK_FALSE(app.menu("sb.shell.paste")->isEnabled());
    app.shell->pasteSteps();  // Ctrl+V does this even if the menu item is grey
    REQUIRE(app.shell->lastProblems().size() == 1);
    CHECK(app.shell->lastProblems()[0].code == "paste.not_steps");
    CHECK(app.doc().featureCount() == 0);
}

TEST_CASE("a step that doesn't build shows as failed, with the reason", "[app]") {
    App app;
    app.click("sb.modeling.cylinder");
    // Point the axis nowhere: the kernel can't build it.
    app.field<QDoubleSpinBox>("axis.z")->setValue(0.0);
    settle();
    CHECK(app.tree()->topLevelItem(0)->text(2) == QStringLiteral("failed"));
    CHECK_FALSE(app.field<QLabel>("sb.properties.status")->text().isEmpty());
}

TEST_CASE("save, then open again", "[app]") {
    App app;
    app.click("sb.modeling.box");
    const auto path = app.dir.filePath(QStringLiteral("part.sb")).toStdWString();
    REQUIRE(app.shell->saveDesign(path).empty());
    CHECK_FALSE(app.shell->isWindowModified());
    CHECK(app.shell->activePath() == std::filesystem::path(path));

    REQUIRE(app.shell->newDesign());
    CHECK(app.doc().featureCount() == 0);
    // part.sb is still open in its own tab: opening it again just shows that tab.
    REQUIRE(app.shell->openDesign(path).empty());
    settle();
    CHECK(app.doc().featureCount() == 1);
    CHECK(app.tree()->topLevelItem(0)->text(0) == QStringLiteral("Box1"));
    CHECK(app.host.documents().ids().size() == 2);

    // Closed, then opened from the file.
    REQUIRE(app.shell->closeDesign(app.shell->activeDesign()));
    REQUIRE(app.shell->openDesign(path).empty());
    settle();
    CHECK(app.doc().featureCount() == 1);
    CHECK(app.shell->designTitle(app.shell->activeDesign()) == QStringLiteral("part"));
}

namespace {

// How many triangles an STL file holds, binary or text; -1 if it isn't one.
long stlTriangles(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return -1;
    const QByteArray data = f.readAll();
    if (data.startsWith("solid") && data.contains("endsolid")) return data.count("facet normal");
    if (data.size() < 84) return -1;
    quint32 count = 0;
    std::memcpy(&count, data.constData() + 80, 4);  // little-endian, as STL files are
    return data.size() == 84 + 50 * static_cast<qsizetype>(count) ? static_cast<long>(count) : -1;
}

QByteArray fileStart(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.read(64) : QByteArray();
}

}  // namespace

TEST_CASE("File > Export writes the part as STL, 3MF or STEP", "[app][export]") {
    App app;
    app.click("sb.modeling.box");
    auto* exportAct = app.menu("sb.shell.export");
    REQUIRE(exportAct);
    CHECK(exportAct->shortcut() == QKeySequence(QStringLiteral("Ctrl+E")));
    const QString stl = app.dir.filePath(QStringLiteral("part.stl"));
    QString suggested;
    app.shell->askExportPath = [&](const QString& s) {
        suggested = s;
        return stl;
    };
    exportAct->trigger();
    settle();
    CHECK(suggested == QStringLiteral("Untitled.stl"));
    CHECK(stlTriangles(stl) == 12);  // a box: 6 faces, 2 triangles each
    CHECK(app.shell->lastProblems().empty());
    // The design itself is unchanged, and still needs saving.
    CHECK(app.doc().featureCount() == 1);
    CHECK(app.shell->isWindowModified());

    const QString step = app.dir.filePath(QStringLiteral("part.STEP"));  // any capitals
    REQUIRE(app.shell->exportDesign(step.toStdWString()).empty());
    CHECK(fileStart(step).startsWith("ISO-10303-21"));

    const QString threeMf = app.dir.filePath(QStringLiteral("part.3mf"));
    REQUIRE(app.shell->exportDesign(threeMf.toStdWString()).empty());
    CHECK(fileStart(threeMf).startsWith("PK"));  // a zip
    CHECK(app.shell->statusBar()->currentMessage() == QStringLiteral("Exported Box1 to part.3mf"));
}

TEST_CASE("Combine > Cut with a used-up body picked cuts the body it has become",
          "[app][combine][used_twice]") {
    // Bug: Box1, Cylinder1, Cut1 = Box1 cut Cylinder1, then Cylinder2, then Box1 and
    // Cylinder2 picked in the feature tree and Combine > Cut: Cut2 started again from
    // Box1, so there were two boxes, each with one hole.
    App app;
    auto& docs = app.host.documents();
    const auto doc = app.shell->activeDesign();
    REQUIRE(docs.run(doc, "feature.add_box", {{"size", kernel::Vec3{60, 30, 4}}}).empty());
    REQUIRE(docs.run(doc, "feature.add_cylinder",
                     {{"base", kernel::Vec3{9, 15, -1}}, {"radius", 2.5}, {"height", 6.0}})
                .empty());
    const auto box = app.doc().featureAt(0).id(), first = app.doc().featureAt(1).id();
    app.host.selection().set(doc, {box, first});
    settle();
    app.click("sb.modeling.cut");
    REQUIRE(docs.run(doc, "feature.add_cylinder",
                     {{"base", kernel::Vec3{51, 15, -1}}, {"radius", 2.5}, {"height", 6.0}})
                .empty());
    const auto cut1 = app.doc().featureAt(2).id(), second = app.doc().featureAt(3).id();

    app.host.selection().set(doc, {box, second});  // the slip: Box1, not Cut1
    settle();
    app.click("sb.modeling.cut");
    REQUIRE(app.doc().featureCount() == 5);
    const auto& cut2 = dynamic_cast<const model::BooleanFeature&>(app.doc().featureAt(4));
    CHECK(cut2.a() == cut1);
    CHECK(cut2.b() == second);
    CHECK(app.shell->statusBar()->currentMessage() ==
          QStringLiteral("Box1 is part of Cut1 now, so Cut uses Cut1."));
    const auto* rebuilt = docs.lastRebuild(doc);
    REQUIRE(rebuilt);
    CHECK(rebuilt->bodies() == std::vector{cut2.id()});  // one body, with both holes
    CHECK(app.kernel->massProps(*rebuilt->shapeOf(cut2.id())).volume ==
          Approx(60 * 30 * 4 - 2 * std::numbers::pi * 2.5 * 2.5 * 4));
}

TEST_CASE("File > Import adds a part from a STEP or STL file, picked, with Reload from file",
          "[app][import]") {
    App app;
    // A STEP file of a 30 x 20 x 5 mm plate, as another program would make.
    const QString file = app.dir.filePath(QStringLiteral("plate.step"));
    const auto plate = app.kernel->makeBox({0, 0, 0}, 30, 20, 5);
    REQUIRE(app.kernel->exportFile(plate.shape, kernel::ExportFormat::Step, file.toStdWString()).empty());
    app.shell->askImportPath = [&] { return file; };
    auto* import = app.shell->findChild<QAction*>(QStringLiteral("sb.shell.import"));
    REQUIRE(import);
    CHECK(import->shortcut().toString() == QStringLiteral("Ctrl+I"));
    import->trigger();
    settle();
    REQUIRE(app.doc().featureCount() == 1);
    CHECK(app.doc().featureAt(0).name() == "plate");
    CHECK(app.tree()->topLevelItem(0)->text(1) == QStringLiteral("Import"));
    CHECK(app.tree()->topLevelItem(0)->text(2) == QStringLiteral("ok"));
    CHECK(app.host.selection().features() == std::vector{app.doc().featureAt(0).id()});
    CHECK(app.shell->statusBar()->currentMessage() == QStringLiteral("Imported plate.step"));
    // Properties shows the file, and reads it again after it changes.
    REQUIRE(app.field<QLabel>("file"));
    CHECK(app.field<QLabel>("file")->text() == QStringLiteral("plate.step"));
    const auto thicker = app.kernel->makeBox({0, 0, 0}, 30, 20, 8);
    REQUIRE(app.kernel->exportFile(thicker.shape, kernel::ExportFormat::Step, file.toStdWString()).empty());
    auto* reload = app.field<QPushButton>("reload");
    REQUIRE(reload);
    reload->click();
    settle();
    const auto* report = app.host.documents().lastRebuild(app.shell->activeDesign());
    REQUIRE(report);
    CHECK(app.kernel->massProps(*report->shapeOf(app.doc().featureAt(0).id())).volume == Approx(30 * 20 * 8));

    CHECK_FALSE(app.field<QComboBox>("unit"));  // STEP files say their own unit

    // An STL file: Properties says its unit, and changing it rescales the part.
    const QString stl = app.dir.filePath(QStringLiteral("small.stl"));
    REQUIRE(app.kernel->exportFile(plate.shape, kernel::ExportFormat::Stl, stl.toStdWString()).empty());
    app.shell->askImportPath = [&] { return stl; };
    import->trigger();
    settle();
    REQUIRE(app.doc().featureCount() == 2);
    auto* unit = app.field<QComboBox>("unit");
    REQUIRE(unit);
    CHECK(unit->currentData().toInt() == static_cast<int>(LengthUnit::Millimeter));
    const auto small = app.doc().featureAt(1).id();
    unit->setCurrentIndex(unit->findData(static_cast<int>(LengthUnit::Inch)));
    emit unit->activated(unit->currentIndex());
    settle();
    report = app.host.documents().lastRebuild(app.shell->activeDesign());
    CHECK(app.kernel->massProps(*report->shapeOf(small)).volume == Approx(30 * 20 * 5 * 25.4 * 25.4 * 25.4));
    CHECK(app.doc().undoLabel() == "Edit small");

    // A file SketchBillet can't import says so, and adds nothing.
    const QString other = app.dir.filePath(QStringLiteral("part.dwg"));
    app.shell->askImportPath = [&] { return other; };
    import->trigger();
    settle();
    CHECK(app.doc().featureCount() == 2);
    REQUIRE(app.shell->lastProblems().size() == 1);
    CHECK(app.shell->lastProblems()[0].code == "import.format");
    // Cancelled: nothing happens.
    app.shell->askImportPath = [] { return QString(); };
    import->trigger();
    settle();
    CHECK(app.doc().featureCount() == 2);
}

TEST_CASE("File > Check for Printing says whether the part is ready, and why not", "[app][export][print]") {
    App app;
    model::PrintCheckResult shown;
    int dialogs = 0;
    app.shell->showPrintCheck = [&](const model::PrintCheckResult& r) {
        shown = r;
        ++dialogs;
    };
    auto* check = app.menu("sb.shell.check_print");
    REQUIRE(check);
    CHECK(check->shortcut() == QKeySequence(QStringLiteral("Ctrl+Shift+P")));

    check->trigger();  // nothing made yet
    settle();
    CHECK(dialogs == 1);
    REQUIRE(shown.issues.size() == 1);
    CHECK(shown.issues[0].code == "print.nothing");

    app.click("sb.modeling.box");  // a 20 mm box: fine
    check->trigger();
    settle();
    CHECK(shown.ready());
    CHECK(shown.issues[0].message.find("Box1 is ready to print") == 0);
    CHECK(app.shell->statusBar()->currentMessage() == QStringLiteral("Ready to print."));

    // Squash it to 0.5 mm: too thin.
    const auto box = app.doc().featureAt(0).id();
    REQUIRE(app.host.documents()
                .run(app.shell->activeDesign(), "feature.set_value",
                     {{"feature", box}, {"setting", std::string("size_z")}, {"value", 0.5}})
                .empty());
    settle();
    check->trigger();
    settle();
    REQUIRE(shown.issues.size() == 1);
    CHECK(shown.issues[0].code == "print.thin");
    CHECK(app.shell->statusBar()->currentMessage() ==
          QStringLiteral("Not ready to print: see what the check found."));

    app.click("sb.modeling.cylinder");  // two bodies, none picked
    app.tree()->clearSelection();
    settle();
    check->trigger();
    settle();
    CHECK(shown.issues[0].code == "print.which");
    CHECK(shown.issues[0].message ==
          "This design has 2 bodies, and Check for Printing looks at one. Pick the step to check in the "
          "feature tree, or join them with Combine > Union.");
}

TEST_CASE("Export explains what to do when it can't pick one body", "[app][export]") {
    App app;
    const auto path = [&](const char* name) {
        return app.dir.filePath(QString::fromLatin1(name)).toStdWString();
    };

    auto problems = app.shell->exportDesign(path("empty.stl"));  // nothing made yet
    REQUIRE(problems.size() == 1);
    CHECK(problems[0].code == "export.nothing");
    CHECK(problems[0].message.find("Create > Box") != std::string::npos);

    app.click("sb.modeling.box");
    app.click("sb.modeling.cylinder");  // two separate bodies
    app.tree()->clearSelection();
    settle();
    problems = app.shell->exportDesign(path("two.stl"));
    REQUIRE(problems.size() == 1);
    CHECK(problems[0].code == "export.which");
    CHECK(problems[0].message.find("2 bodies") != std::string::npos);
    CHECK_FALSE(QFile::exists(app.dir.filePath(QStringLiteral("two.stl"))));

    app.pickRows({1});  // pick the cylinder: that's what's exported
    REQUIRE(app.shell->exportDesign(path("cylinder.stl")).empty());
    CHECK(stlTriangles(app.dir.filePath(QStringLiteral("cylinder.stl"))) > 12);

    problems =
        app.shell->exportDesign(app.dir.filePath(QStringLiteral("no-such-folder/part.stl")).toStdWString());
    REQUIRE(problems.size() == 1);
    CHECK(problems[0].code == "export.stl.failed");
    CHECK(problems[0].message ==
          "SketchBillet couldn't write part.stl. Check that the folder is still there and that "
          "you're allowed to save in it.");

    problems = app.shell->exportDesign(path("part.obj"));
    REQUIRE(problems.size() == 1);
    CHECK(problems[0].code == "export.format");
    CHECK(problems[0].message.find(".stl, .3mf or .step") != std::string::npos);
}

TEST_CASE("Phase 0 exit check: box, undo, save, reopen, export STL, all through plugins", "[app][export]") {
    // docs/design/phase0-exit.md: this runs on Windows, macOS and Linux in CI.
    App app;
    // The box tool and the viewer are plugins.
    REQUIRE(app.host.find("sb.modeling"));
    CHECK(app.host.find("sb.modeling")->state == plugin::PluginState::Loaded);
    CHECK(app.host.find("sb.viewer")->state == plugin::PluginState::Loaded);
    CHECK(app.shell->panelWidget(QStringLiteral("sb.viewer.main")));

    app.click("sb.modeling.box");  // Create > Box
    REQUIRE(app.doc().featureCount() == 1);
    app.shell->undoAction()->trigger();  // Edit > Undo
    settle();
    CHECK(app.doc().featureCount() == 0);
    app.shell->redoAction()->trigger();  // Edit > Redo
    settle();
    REQUIRE(app.doc().featureCount() == 1);

    const QString design = app.dir.filePath(QStringLiteral("exit.sb"));
    app.shell->askSavePath = [&](const QString&) { return design; };
    REQUIRE(app.shell->save());  // File > Save
    CHECK_FALSE(app.shell->isWindowModified());

    REQUIRE(app.shell->newDesign());  // File > New, then File > Open
    REQUIRE(app.shell->openDesign(design.toStdWString()).empty());
    settle();
    REQUIRE(app.doc().featureCount() == 1);
    CHECK(app.doc().featureAt(0).name() == "Box1");

    const QString stl = app.dir.filePath(QStringLiteral("exit.stl"));
    app.shell->askExportPath = [&](const QString&) { return stl; };
    app.menu("sb.shell.export")->trigger();  // File > Export
    settle();
    CHECK(stlTriangles(stl) == 12);
}

TEST_CASE("unsaved changes: cancel keeps the design", "[app]") {
    App app;
    app.click("sb.modeling.box");
    app.shell->askUnsaved = [](const QString&) { return app::Shell::Unsaved::Cancel; };
    CHECK_FALSE(app.shell->closeDesign(app.shell->activeDesign()));
    CHECK(app.doc().featureCount() == 1);
    CHECK_FALSE(app.shell->close());  // quitting is cancelled too
    CHECK(app.shell->isVisible());
}

namespace {

QTabBar* designTabs(App& app) {
    return app.shell->findChild<QTabBar*>(QStringLiteral("sb.ribbon.designs"));
}

QStringList tabTexts(QTabBar* tabs) {
    QStringList texts;
    for (int i = 0; i < tabs->count(); ++i) texts << tabs->tabText(i);
    return texts;
}

}  // namespace

TEST_CASE("several designs are open at once, each in its own tab", "[app][designs][gl]") {
    App app;
    auto* tabs = designTabs(app);
    REQUIRE(tabs);
    CHECK(tabTexts(tabs) == QStringList{QStringLiteral("Untitled")});
    // Under the toolbar's panels, just above the view.
    auto* panels = app.shell->findChild<QWidget*>(QStringLiteral("sb.ribbon.pages"));
    REQUIRE(panels);
    CHECK(tabs->mapTo(app.shell.get(), QPoint(0, 0)).y() >=
          panels->mapTo(app.shell.get(), QPoint(0, panels->height())).y());

    app.click("sb.modeling.box");
    const DocId first = app.shell->activeDesign();
    CHECK(tabTexts(tabs) == QStringList{QStringLiteral("Untitled*")});  // * : not saved

    // New keeps the first design open, beside the new one, and gives it a name of its own.
    REQUIRE(app.shell->newDesign());
    settle();
    const DocId second = app.shell->activeDesign();
    CHECK(second != first);
    CHECK(tabTexts(tabs) == QStringList({QStringLiteral("Untitled*"), QStringLiteral("Untitled 2")}));
    CHECK(tabs->currentIndex() == 1);
    CHECK(app.doc().featureCount() == 0);
    CHECK(app.shell->windowTitle() == QStringLiteral("Untitled 2[*] - SketchBillet"));

    // Clicking a tab shows that design: its steps in the tree, its name in the title bar.
    tabs->setCurrentIndex(0);
    settle();
    CHECK(app.shell->activeDesign() == first);
    REQUIRE(app.tree()->topLevelItemCount() == 1);
    CHECK(app.tree()->topLevelItem(0)->text(0) == QStringLiteral("Box1"));
    CHECK(app.shell->windowTitle() == QStringLiteral("Untitled[*] - SketchBillet"));

    // Undo works on the design that's showing.
    app.shell->undoAction()->trigger();
    settle();
    CHECK(app.doc().featureCount() == 0);
    CHECK(app.host.documents().find(second)->featureCount() == 0);
    app.shell->redoAction()->trigger();
    settle();

    // Ctrl+Tab goes round them.
    app.shell->nextDesign(1);
    settle();
    CHECK(app.shell->activeDesign() == second);
    CHECK(tabs->currentIndex() == 1);
    app.shell->nextDesign(1);
    settle();
    CHECK(app.shell->activeDesign() == first);
    app.shell->nextDesign(-1);
    settle();
    CHECK(app.shell->activeDesign() == second);
    CHECK(app.menu("sb.shell.nextdesign")->shortcuts().contains(QKeySequence(Qt::CTRL | Qt::Key_Tab)));

    // Each design keeps its own camera. (Only with 3D graphics, as the app.gl test
    // runs this: the flat view, used without them, has no camera.)
    auto* view = app.shell->findChild<view::ViewWidget*>();
    if (qEnvironmentVariableIsSet("SB_SCREEN")) REQUIRE((view && view->ready()));
    if (view && view->ready()) {
        REQUIRE(app.shell->activeDesign() == second);
        view->setStandardView(view::StandardView::Top);
        settle();
        const auto top = view->camera();
        app.shell->nextDesign(1);  // to the first design
        settle();
        view->setStandardView(view::StandardView::Front);
        settle();
        app.shell->nextDesign(1);  // back to the second: still from the top
        settle();
        CHECK(view->camera().toEye.z == Catch::Approx(top.toEye.z).margin(1e-6));
        app.shell->nextDesign(1);  // and the first: still from the front
        settle();
        CHECK(view->camera().toEye.y == Catch::Approx(-1).margin(1e-6));
        app.shell->nextDesign(1);
        settle();
    }

    // Steps copied in one design paste into another (the user's guide's tip).
    app.shell->nextDesign(1);
    settle();
    REQUIRE(app.shell->activeDesign() == first);
    app.pickRows({0});
    app.shell->copyAction()->trigger();
    app.shell->nextDesign(1);
    settle();
    REQUIRE(app.shell->activeDesign() == second);
    app.shell->pasteAction()->trigger();
    settle();
    CHECK(app.doc().featureCount() == 1);
    CHECK(app.host.documents().find(first)->featureCount() == 1);
    app.shell->undoAction()->trigger();  // the second design empty again
    settle();
    app.shell->nextDesign(1);
    settle();

    // A tab's x closes its design; one with no changes closes without asking.
    int asked = 0;
    app.shell->askUnsaved = [&](const QString&) {
        ++asked;
        return app::Shell::Unsaved::Discard;
    };
    emit tabs->tabCloseRequested(1);
    settle();
    CHECK(asked == 0);
    CHECK(tabTexts(tabs) == QStringList{QStringLiteral("Untitled*")});
    CHECK(app.shell->activeDesign() == first);
}

TEST_CASE("opening a file takes the place of the empty design SketchBillet starts with", "[app][designs]") {
    App app;
    app.click("sb.modeling.box");
    const auto path = app.dir.filePath(QStringLiteral("bracket.sb")).toStdWString();
    REQUIRE(app.shell->saveDesign(path).empty());
    REQUIRE(app.shell->closeDesign(app.shell->activeDesign()));
    settle();
    auto* tabs = designTabs(app);
    // Closing the last design leaves an empty one, so Create still works.
    CHECK(tabTexts(tabs) == QStringList{QStringLiteral("Untitled")});

    REQUIRE(app.shell->openDesign(path).empty());
    settle();
    CHECK(app.host.documents().ids().size() == 1);
    CHECK(tabTexts(tabs) == QStringList{QStringLiteral("bracket")});  // the file's name
    CHECK(tabs->tabToolTip(0) == QString::fromStdWString(path));
    CHECK(app.shell->windowTitle() == QStringLiteral("bracket[*] - SketchBillet"));

    // A design with steps in it isn't replaced: the next one opens beside it.
    REQUIRE(app.shell->newDesign());
    settle();
    CHECK(tabTexts(tabs) == QStringList({QStringLiteral("bracket"), QStringLiteral("Untitled")}));
}

TEST_CASE("closing and quitting ask about each design with unsaved changes", "[app][designs]") {
    App app;
    app.click("sb.modeling.box");
    REQUIRE(app.shell->newDesign());
    settle();
    app.click("sb.modeling.cylinder");
    REQUIRE(app.shell->newDesign());  // a third, with no changes
    settle();
    auto* tabs = designTabs(app);
    REQUIRE(tabs->count() == 3);

    // Quitting asks about each design with changes, showing it while it asks;
    // Cancel on the second stops, and everything stays open.
    QStringList asked;
    app.shell->askUnsaved = [&](const QString& name) {
        asked << name + QStringLiteral(" showing ") + app.shell->designTitle(app.shell->activeDesign());
        return asked.size() == 1 ? app::Shell::Unsaved::Discard : app::Shell::Unsaved::Cancel;
    };
    CHECK_FALSE(app.shell->close());
    CHECK(asked == QStringList({QStringLiteral("Untitled showing Untitled"),
                                QStringLiteral("Untitled 2 showing Untitled 2")}));
    CHECK(app.host.documents().ids().size() == 3);

    // Save, from the question, saves that design and then closes it.
    const auto path = app.dir.filePath(QStringLiteral("round.sb"));
    app.shell->askSavePath = [&](const QString&) { return path; };
    app.shell->askUnsaved = [](const QString&) { return app::Shell::Unsaved::Save; };
    tabs->setCurrentIndex(1);
    settle();
    REQUIRE(app.shell->closeDesign(app.shell->activeDesign()));
    settle();
    CHECK(QFile::exists(path));
    CHECK(tabs->count() == 2);
    // File > Close closes the design that's showing.
    app.shell->askUnsaved = [](const QString&) { return app::Shell::Unsaved::Discard; };
    app.menu("sb.shell.close")->trigger();
    settle();
    CHECK(tabs->count() == 1);
}

TEST_CASE("in a short window, Properties scrolls instead of squeezing its rows together", "[app]") {
    App app;
    app.shell->resize(1280, 520);
    app.click("sb.modeling.cylinder");  // picked: Properties shows its numbers, material and volume
    settle();
    auto* info = app.field<QLabel>("materialinfo");
    auto* volume = app.field<QLabel>("volume");
    REQUIRE(info);
    REQUIRE(volume);
    REQUIRE(info->isVisible());
    // The material's description ends above the Volume row: nothing drawn on top of anything.
    const int infoBottom = info->mapTo(app.properties(), QPoint(0, info->height())).y();
    const int volumeTop = volume->mapTo(app.properties(), QPoint(0, 0)).y();
    CHECK(infoBottom <= volumeTop);
    auto* scroll = qobject_cast<QScrollArea*>(app.properties());  // the panel is the scroll area
    REQUIRE(scroll);
    CHECK(scroll->verticalScrollBar()->maximum() > 0);  // the rest is there to scroll to
}

namespace {

// Does `fill` to the next window of this kind that opens (a QDialog named
// `name`, or a QColorDialog when `name` is empty) once it's open, as a student
// would; the test then does what opens it.
template <typename F>
void whenOpen(const QString& name, F fill) {
    auto* timer = new QTimer;
    QObject::connect(timer, &QTimer::timeout, [timer, name, fill] {
        auto* open = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        const bool match = open && (name.isEmpty() ? qobject_cast<QColorDialog*>(open) != nullptr
                                                   : open->objectName() == name);
        if (!match) return;
        timer->stop();
        timer->deleteLater();
        fill(open);
    });
    timer->start(10);
}

// Picks `color` in the next color window, and clicks OK.
void pickColor(QColor color) {
    whenOpen(QString(), [color](QDialog* d) {
        auto* picker = qobject_cast<QColorDialog*>(d);
        picker->setCurrentColor(color);
        picker->accept();
    });
}

const QString kMaterialWindow = QStringLiteral("sb.properties.materialdialog");

}  // namespace

TEST_CASE("make a material with its own color, then change it with Edit", "[app][materials]") {
    App app;
    app.click("sb.modeling.cylinder");  // picked: Properties shows its material
    auto* material = app.field<QComboBox>("material");
    auto* edit = app.field<QPushButton>("editmaterial");
    REQUIRE(material);
    REQUIRE(edit);
    // PLA is one of SketchBillet's own materials: it can't be changed, and the tip says what to do.
    CHECK_FALSE(edit->isEnabled());
    CHECK(edit->toolTip().contains(QStringLiteral("New material")));
    const FeatureId cylinder = app.doc().featureAt(0).id();

    // New material...: a name, a density and a color.
    whenOpen(kMaterialWindow, [](QDialog* d) {
        CHECK(d->windowTitle() == QStringLiteral("New material"));
        d->findChild<QLineEdit*>(QStringLiteral("name"))->setText(QStringLiteral("Blue PETG"));
        d->findChild<QDoubleSpinBox*>(QStringLiteral("density"))->setValue(1.27);
        pickColor(QColor(20, 60, 230));
        d->findChild<QPushButton*>(QStringLiteral("color"))->click();  // returns once a color is picked
        d->accept();
    });
    emit material->activated(material->findData(QString::fromLatin1("\x01new")));
    settle();
    const auto& made = app.doc().materialOf(cylinder);
    CHECK(made.name == "Blue PETG");
    CHECK(made.density == Catch::Approx(1.27));
    CHECK(made.color == model::Color{20, 60, 230});

    // Edit...: the window shows the material as it is; change its color and price.
    material = app.field<QComboBox>("material");
    edit = app.field<QPushButton>("editmaterial");
    REQUIRE(edit->isEnabled());
    whenOpen(kMaterialWindow, [](QDialog* d) {
        CHECK(d->windowTitle() == QStringLiteral("Edit Blue PETG"));
        auto* name = d->findChild<QLineEdit*>(QStringLiteral("name"));
        CHECK(name->text() == QStringLiteral("Blue PETG"));
        CHECK(name->isReadOnly());  // a material keeps its name
        CHECK(d->findChild<QDoubleSpinBox*>(QStringLiteral("density"))->value() == Catch::Approx(1.27));
        d->findChild<QDoubleSpinBox*>(QStringLiteral("price"))->setValue(25);
        pickColor(QColor(230, 40, 30));
        d->findChild<QPushButton*>(QStringLiteral("color"))->click();
        d->accept();
    });
    edit->click();
    settle();
    REQUIRE(app.doc().customMaterials().size() == 1);  // changed, not added
    const auto& changed = app.doc().materialOf(cylinder);
    CHECK(changed.name == "Blue PETG");
    CHECK(changed.color == model::Color{230, 40, 30});
    CHECK(changed.costPerKg == Catch::Approx(25));
    CHECK(changed.density == Catch::Approx(1.27));
    CHECK(app.doc().undoLabel() == "Change material Blue PETG");

    // Cancel changes nothing; Undo puts the old color back.
    whenOpen(kMaterialWindow, [](QDialog* d) {
        d->findChild<QDoubleSpinBox*>(QStringLiteral("density"))->setValue(9);
        d->reject();
    });
    app.field<QPushButton>("editmaterial")->click();
    settle();
    CHECK(app.doc().materialOf(cylinder).density == Catch::Approx(1.27));
    app.shell->undoAction()->trigger();
    settle();
    CHECK(app.doc().materialOf(cylinder).color == model::Color{20, 60, 230});
}

TEST_CASE("a body is its material's color until it's given its own", "[app][materials][color]") {
    App app;
    app.click("sb.modeling.cylinder");
    const FeatureId cylinder = app.doc().featureAt(0).id();
    auto* color = app.field<QPushButton>("bodycolor");
    auto* reset = app.field<QPushButton>("bodycolorreset");
    REQUIRE(color);
    REQUIRE(reset);
    const auto pla = model::defaultMaterial().color;
    const QString plaName = QColor(pla.r, pla.g, pla.b).name();
    CHECK(color->text() == plaName + QStringLiteral(" (by default)"));
    CHECK_FALSE(reset->isEnabled());  // nothing to go back from

    // Click the color, pick red: the body is red, and still PLA.
    pickColor(QColor(208, 48, 48));
    color->click();
    settle();
    CHECK(app.doc().find(cylinder)->color() == model::Color{208, 48, 48});
    CHECK(app.doc().materialOf(cylinder).name == "PLA");
    CHECK(app.doc().undoLabel() == "Color Cylinder1 #d03030");
    color = app.field<QPushButton>("bodycolor");
    reset = app.field<QPushButton>("bodycolorreset");
    CHECK(color->text() == QStringLiteral("#d03030"));
    CHECK(reset->isEnabled());
    // Cancel in the color window changes nothing.
    whenOpen(QString(), [](QDialog* d) { d->reject(); });
    color->click();
    settle();
    CHECK(app.doc().find(cylinder)->color() == model::Color{208, 48, 48});

    // Use material color: back to PLA's.
    reset->click();
    settle();
    CHECK_FALSE(app.doc().find(cylinder)->color().has_value());
    CHECK(app.field<QPushButton>("bodycolor")->text() == plaName + QStringLiteral(" (by default)"));
    app.shell->undoAction()->trigger();
    settle();
    CHECK(app.doc().colorOf(cylinder) == model::Color{208, 48, 48});
}

TEST_CASE("an assembly opens in the app: the tree lists its components and parts, and they can be picked",
          "[app][assembly]") {
    App app;
    // Car: a Body and two Wheels, one turned to face sideways.
    model::Document car(model::DocKind::Part, "Car");
    REQUIRE(car.execute(std::make_unique<model::MakeAssemblyCommand>()).empty());
    auto part = [](const char* name, kernel::Vec3 size) {
        auto p = std::make_unique<model::Document>(model::DocKind::Part, name);
        REQUIRE(p->execute(std::make_unique<model::AddFeatureCommand>(
                               std::make_unique<model::BoxFeature>("Box1", kernel::Vec3{}, size)))
                    .empty());
        return p;
    };
    REQUIRE(car.execute(std::make_unique<model::InsertPartCommand>(part("Body", {80, 40, 10}), 1)).empty());
    REQUIRE(car
                .execute(std::make_unique<model::InsertPartCommand>(
                    part("Wheel", {10, 10, 4}), 2, kernel::Placement{{10, -5, 0}}, kernel::Vec3{50, 0, 0}))
                .empty());
    const auto path = app.dir.filePath(QStringLiteral("car.sb")).toStdWString();
    REQUIRE(io::writeFile(car, path).empty());
    REQUIRE(app.shell->openDesign(path).empty());
    settle();
    const auto& doc = app.doc();
    REQUIRE(doc.kind() == model::DocKind::Assembly);
    REQUIRE(doc.components().size() == 3);

    // The tree: Components (with each one's part, grounded or free), then Parts.
    auto* tree = app.tree();
    CHECK(tree->headerItem()->text(0) == QStringLiteral("Name"));
    REQUIRE(tree->topLevelItemCount() == 2);
    auto* components = tree->topLevelItem(0);
    CHECK(components->text(0) == QStringLiteral("Components"));
    REQUIRE(components->childCount() == 3);
    CHECK(components->child(0)->text(0) == QStringLiteral("Body 1"));
    CHECK(components->child(0)->text(2) == QStringLiteral("grounded"));
    CHECK(components->child(2)->text(0) == QStringLiteral("Wheel 2"));
    CHECK(components->child(2)->text(1) == QStringLiteral("Wheel"));
    CHECK(components->child(2)->text(2) == QStringLiteral("free"));
    auto* parts = tree->topLevelItem(1);
    CHECK(parts->text(0) == QStringLiteral("Parts"));
    REQUIRE(parts->childCount() == 2);
    CHECK(parts->child(1)->text(0) == QStringLiteral("Wheel"));
    CHECK(parts->child(1)->text(2) == QStringLiteral("inside"));

    // The viewer draws every component's bodies, each placed.
    auto scene = plugins::viewerScene(app.host.documents(), app.host.selection());
    REQUIRE(scene.bodies.size() == 3);
    CHECK(scene.bodies[2].component == doc.components()[2].id);
    CHECK(scene.bodies[2].placement.origin.x == 60);
    CHECK(scene.bodies[1].shape.id() == scene.bodies[2].shape.id());  // the two Wheels share their shape

    // Picking a component's row picks it, and Properties shows it.
    components->child(2)->setSelected(true);
    settle();
    REQUIRE(app.host.selection().components() == std::vector{doc.components()[2].id});
    scene = plugins::viewerScene(app.host.documents(), app.host.selection());
    CHECK(scene.selectedComponents == std::vector{doc.components()[2].id});
    CHECK(app.field<QLineEdit>("component")->text() == QStringLiteral("Wheel 2"));
    CHECK(app.field<QLabel>("part")->text() == QStringLiteral("Wheel"));
    CHECK(app.field<QLabel>("file")->text() == QStringLiteral("Inside this assembly"));
    CHECK(app.field<QLabel>("place")->text() == QStringLiteral("x 60 mm, y -5 mm, z 0 mm"));
    auto* grounded = app.field<QCheckBox>("grounded");
    CHECK_FALSE(grounded->isChecked());

    // Grounding it, and renaming it, from Properties: each a step of undo.
    grounded->click();
    settle();
    CHECK(doc.components()[2].grounded);
    CHECK(tree->topLevelItem(0)->child(2)->text(2) == QStringLiteral("grounded"));  // the tree follows
    CHECK(doc.undoLabel() == "Ground Wheel 2");
    auto* name = app.field<QLineEdit>("component");
    name->setText(QStringLiteral("Back wheel"));
    emit name->editingFinished();
    settle();
    CHECK(doc.components()[2].name == "Back wheel");
    CHECK(tree->topLevelItem(0)->child(2)->text(0) == QStringLiteral("Back wheel"));
    CHECK(app.host.selection().components() == std::vector{doc.components()[2].id});  // still picked
}

TEST_CASE("the Assemble tab: a new assembly, inserting parts, components, and their parts' files",
          "[app][assembly]") {
    App app;
    auto* tabs = app.shell->findChild<QTabBar*>(QStringLiteral("sb.ribbon.tabs"));
    REQUIRE(tabs);
    auto shownTabs = [&] {
        QStringList shown;
        for (int i = 0; i < tabs->count(); ++i) {
            if (tabs->isTabVisible(i)) shown << tabs->tabText(i);
        }
        return shown;
    };
    // A wheel, saved as a file of its own.
    model::Document wheel(model::DocKind::Part, "Wheel");
    REQUIRE(wheel
                .execute(std::make_unique<model::AddFeatureCommand>(
                    std::make_unique<model::BoxFeature>("Box1", kernel::Vec3{}, kernel::Vec3{10, 10, 4})))
                .empty());
    const QString wheelFile = app.dir.filePath(QStringLiteral("Wheel.sb"));
    REQUIRE(io::writeFile(wheel, wheelFile.toStdWString()).empty());
    QString answer;  // what the file window answers
    QString asked;   // and what it was asked
    app.shell->askFilePath = [&](const QString& title, const QString& types, bool save,
                                 const QString& suggested) {
        asked = title + QStringLiteral("|") + types + QStringLiteral("|") +
                (save ? QStringLiteral("save") : QString()) + QStringLiteral("|") + suggested;
        return answer;
    };

    // File > New assembly: the Assemble tab takes the Model tab's place.
    CHECK(shownTabs() ==
          QStringList{QStringLiteral("Model"), QStringLiteral("Inspect"), QStringLiteral("View")});
    REQUIRE(app.shell->newAssembly());
    settle();
    const DocId carId = app.host.documents().active();
    const auto& car = *app.host.documents().find(carId);
    CHECK(car.kind() == model::DocKind::Assembly);
    CHECK(car.name() == "Untitled assembly");
    CHECK_FALSE(car.canUndo());
    CHECK(shownTabs() ==
          QStringList{QStringLiteral("Assemble"), QStringLiteral("Inspect"), QStringLiteral("View")});
    CHECK_FALSE(app.shell->action("sb.modeling.box")->isEnabled());            // steps go in parts
    CHECK_FALSE(app.shell->action("sb.modeling.add_component")->isEnabled());  // nothing picked
    CHECK_FALSE(app.shell->action("sb.modeling.update_links")->isEnabled());   // nothing linked

    // Insert part: picks a file, links it, and picks the new component.
    answer = QString();  // closing the window does nothing
    app.click("sb.modeling.insert_part");
    CHECK(car.components().empty());
    CHECK(asked == QStringLiteral("Insert part|SketchBillet designs (*.sb)||"));
    answer = wheelFile;
    app.click("sb.modeling.insert_part");
    REQUIRE(car.components().size() == 1);
    CHECK(car.components()[0].name == "Wheel 1");
    CHECK(car.partLink(car.components()[0].part));
    CHECK(app.host.selection().components() == std::vector{car.components()[0].id});
    CHECK(app.shell->action("sb.modeling.update_links")->isEnabled());
    CHECK(app.shell->action("sb.modeling.find_file")->isEnabled());        // linked
    CHECK_FALSE(app.shell->action("sb.modeling.save_part")->isEnabled());  // has a file already

    // Add another: one more Wheel.
    app.click("sb.modeling.add_component");
    REQUIRE(car.components().size() == 2);
    CHECK(car.components()[1].part == car.components()[0].part);
    CHECK(car.components()[1].placement.origin.x == 20);  // beside it: the wheel's 10 mm, and 10 mm more
    CHECK(app.host.selection().components() == std::vector{car.components()[1].id});
    REQUIRE(app.host.documents().undo(carId));  // one step
    CHECK(car.components().size() == 1);
    REQUIRE(app.host.documents().redo(carId));
    app.host.selection().setComponents(carId, {car.components()[1].id});
    settle();

    // Ground: a check mark that follows the picked component.
    CHECK_FALSE(app.shell->action("sb.modeling.ground")->isChecked());
    app.click("sb.modeling.ground");
    CHECK(car.components()[1].grounded);
    CHECK(app.shell->action("sb.modeling.ground")->isChecked());
    app.click("sb.modeling.ground");
    CHECK_FALSE(car.components()[1].grounded);

    // Make part inside, then save it as a file of its own again.
    app.click("sb.modeling.make_inside");
    CHECK_FALSE(car.partLink(car.components()[0].part));
    CHECK(app.shell->action("sb.modeling.save_part")->isEnabled());
    const QString saved = app.dir.filePath(QStringLiteral("Wheel copy.sb"));
    answer = saved;
    app.click("sb.modeling.save_part");
    CHECK(asked == QStringLiteral("Save part as file|SketchBillet designs (*.sb)|save|Wheel.sb"));
    REQUIRE(car.partLink(car.components()[0].part));
    CHECK(QFileInfo::exists(saved));

    // Find linked file: back to Wheel.sb.
    answer = wheelFile;
    app.click("sb.modeling.find_file");
    CHECK(QString::fromStdString(car.partLink(car.components()[0].part)->path)
              .endsWith(QStringLiteral("/Wheel.sb")));

    // Insert copy and New part: inside parts.
    app.click("sb.modeling.insert_copy");
    REQUIRE(car.components().size() == 3);
    app.click("sb.modeling.new_part");
    REQUIRE(car.components().size() == 4);
    CHECK(car.parts().size() == 2);  // the copy is the same Wheel, so it's another Wheel component
    CHECK(car.components()[3].name == "Part1 1");

    // Delete component.
    app.click("sb.modeling.delete_component");
    CHECK(car.components().size() == 3);
    CHECK(car.parts().size() == 1);  // Part1 went with its last component

    // A part design: the Model tab is back.
    app.shell->newDesign();
    settle();
    CHECK(shownTabs() ==
          QStringList{QStringLiteral("Model"), QStringLiteral("Inspect"), QStringLiteral("View")});
    CHECK(app.shell->action("sb.modeling.box")->isEnabled());
    app.host.documents().setActive(carId);
    settle();
    CHECK(shownTabs() ==
          QStringList{QStringLiteral("Assemble"), QStringLiteral("Inspect"), QStringLiteral("View")});
}

TEST_CASE("Edit part changes an inside part in the assembly, with the rest faded; Done goes back",
          "[app][assembly]") {
    App app;
    auto* tabs = app.shell->findChild<QTabBar*>(QStringLiteral("sb.ribbon.tabs"));
    auto* bar = app.shell->findChild<QWidget*>(QStringLiteral("sb.ribbon.editing"));
    REQUIRE(tabs);
    REQUIRE(bar);
    auto shownTabs = [&] {
        QStringList shown;
        for (int i = 0; i < tabs->count(); ++i) {
            if (tabs->isTabVisible(i)) shown << tabs->tabText(i);
        }
        return shown;
    };
    // Car: a Body, and two Wheels inside it, the second 50 mm along.
    model::Document car(model::DocKind::Part, "Car");
    REQUIRE(car.execute(std::make_unique<model::MakeAssemblyCommand>()).empty());
    auto part = [](const char* name, kernel::Vec3 size) {
        auto p = std::make_unique<model::Document>(model::DocKind::Part, name);
        REQUIRE(p->execute(std::make_unique<model::AddFeatureCommand>(
                               std::make_unique<model::BoxFeature>("Box1", kernel::Vec3{}, size)))
                    .empty());
        return p;
    };
    REQUIRE(car.execute(std::make_unique<model::InsertPartCommand>(part("Body", {80, 40, 10}), 1)).empty());
    REQUIRE(car
                .execute(std::make_unique<model::InsertPartCommand>(
                    part("Wheel", {10, 10, 4}), 2, kernel::Placement{{10, -5, 0}}, kernel::Vec3{50, 0, 0}))
                .empty());
    const auto path = app.dir.filePath(QStringLiteral("car.sb")).toStdWString();
    REQUIRE(io::writeFile(car, path).empty());
    REQUIRE(app.shell->openDesign(path).empty());
    settle();
    auto& docs = app.host.documents();
    const DocId carId = docs.active();
    const auto& assembly = *docs.find(carId);
    const DocId wheelId = assembly.findPart("Wheel")->id();
    const auto wheel2 = assembly.components()[2].id;
    CHECK(bar->isHidden());

    // Pick Wheel 2, and Edit part: the Wheel is the design being worked on.
    CHECK_FALSE(app.shell->action("sb.modeling.edit_part")->isEnabled());  // nothing picked
    app.host.selection().setComponents(carId, {wheel2});
    settle();
    CHECK(app.shell->action("sb.modeling.edit_part")->isEnabled());
    CHECK_FALSE(app.shell->action("sb.modeling.open_part")->isEnabled());  // an inside part has no file
    app.click("sb.modeling.edit_part");
    CHECK(app.shell->activeDesign() == wheelId);
    CHECK(app.shell->activeFile() == carId);
    CHECK(app.doc().name() == "Wheel");
    CHECK(app.host.selection().components().empty());
    CHECK(bar->isVisibleTo(app.shell.get()));
    CHECK(app.shell->findChild<QLabel*>(QStringLiteral("sb.ribbon.editing.text"))
              ->text()
              .startsWith(QStringLiteral("Editing Wheel in car, where Wheel 2 is.")));
    // The Model tab, for the part's steps; the tree lists them.
    CHECK(shownTabs() ==
          QStringList{QStringLiteral("Model"), QStringLiteral("Inspect"), QStringLiteral("View")});
    CHECK(app.shell->action("sb.modeling.box")->isEnabled());
    auto* tree = app.tree();
    REQUIRE(tree->topLevelItemCount() >= 1);
    CHECK(tree->topLevelItem(0)->text(0) == QStringLiteral("Box1"));

    // The viewer: the Wheel where it is, at its own origin, and the rest of Car
    // around it, faded, from Wheel 2's point of view.
    auto scene = plugins::viewerScene(docs, app.host.selection());
    REQUIRE(scene.bodies.size() == 3);
    CHECK_FALSE(scene.bodies[0].context);
    CHECK(scene.bodies[0].component.isNil());
    CHECK(scene.bodies[1].context);  // Body 1, at 0, 0, 0 in Car: -60, 5, 0 from Wheel 2
    CHECK(scene.bodies[1].placement.origin.x == Approx(-60));
    CHECK(scene.bodies[1].placement.origin.y == Approx(5));
    CHECK(scene.bodies[2].context);  // Wheel 1, 50 mm behind
    CHECK(scene.bodies[2].placement.origin.x == Approx(-50));

    // A box added now goes in the Wheel, as a step of Car: both wheels get it.
    app.click("sb.modeling.box");
    CHECK(app.doc().featureCount() == 2);
    CHECK(assembly.undoLabel() == "Add Box2 in Wheel");
    CHECK(assembly.isModified());
    CHECK(docs.lastRebuild(carId)->part(wheelId)->bodies().size() == 2);
    CHECK(app.shell->undoAction()->text() == QStringLiteral("Undo Add Box2 in Wheel"));
    app.shell->undoAction()->trigger();
    settle();
    CHECK(app.doc().featureCount() == 1);
    CHECK(app.shell->activeDesign() == wheelId);  // still editing

    // Done: back to Car, with Wheel 2 picked.
    app.shell->findChild<QToolButton*>(QStringLiteral("sb.ribbon.editing.done"))->click();
    settle();
    CHECK(app.shell->activeDesign() == carId);
    CHECK(bar->isHidden());
    CHECK(app.host.selection().components() == std::vector{wheel2});
    CHECK(shownTabs() ==
          QStringList{QStringLiteral("Assemble"), QStringLiteral("Inspect"), QStringLiteral("View")});

    // Undo taking the part away while it's edited goes back to Car by itself.
    app.click("sb.modeling.edit_part");
    REQUIRE(app.shell->activeDesign() == wheelId);
    REQUIRE(docs.run(carId, "component.delete", {{"component", "Wheel 2"}}).empty());
    settle();
    CHECK(app.shell->activeDesign() == carId);
    CHECK(bar->isHidden());
}

TEST_CASE("Open part opens a linked part's file beside the assembly; saving it updates the assembly",
          "[app][assembly]") {
    App app;
    model::Document wheel(model::DocKind::Part, "Wheel");
    REQUIRE(wheel
                .execute(std::make_unique<model::AddFeatureCommand>(
                    std::make_unique<model::BoxFeature>("Box1", kernel::Vec3{}, kernel::Vec3{10, 10, 4})))
                .empty());
    const QString wheelFile = app.dir.filePath(QStringLiteral("Wheel.sb"));
    REQUIRE(io::writeFile(wheel, wheelFile.toStdWString()).empty());
    app.shell->askFilePath = [&](const QString&, const QString&, bool, const QString&) { return wheelFile; };
    REQUIRE(app.shell->newAssembly());
    settle();
    const DocId carId = app.shell->activeFile();
    app.click("sb.modeling.insert_part");
    const auto& car = *app.host.documents().find(carId);
    REQUIRE(car.components().size() == 1);
    CHECK_FALSE(app.shell->action("sb.modeling.edit_part")->isEnabled());  // linked: edited in its file
    REQUIRE(app.shell->action("sb.modeling.open_part")->isEnabled());

    // Open part: Wheel.sb in a tab of its own.
    app.click("sb.modeling.open_part");
    CHECK(app.shell->activeDesign() == wheel.id());
    CHECK(app.shell->activeFile() == wheel.id());
    CHECK(app.host.documents().ids().size() == 2);
    CHECK(app.doc().name() == "Wheel");

    // Change it and save it: Car uses the new Wheel, as one step of Car's.
    app.click("sb.modeling.box");
    REQUIRE(app.doc().featureCount() == 2);
    REQUIRE(app.shell->save());
    settle();
    CHECK(app.host.documents().lastRebuild(carId)->part(wheel.id())->bodies().size() == 2);
    CHECK(car.findPart(wheel.id())->featureCount() == 2);
    CHECK(car.isModified());
    CHECK(app.shell->statusBar()->currentMessage() ==
          QStringLiteral("Saved Wheel.sb. Untitled assembly uses the new Wheel now."));

    // Open part again: its tab, not a second one.
    app.host.documents().setActive(carId);
    app.host.selection().setComponents(carId, {car.components()[0].id});
    settle();
    app.click("sb.modeling.open_part");
    CHECK(app.shell->activeDesign() == wheel.id());
    CHECK(app.host.documents().ids().size() == 2);
}

TEST_CASE("a joined component is drawn, and shown in Properties, where its joint puts it",
          "[app][assembly]") {
    App app;
    model::Document car(model::DocKind::Part, "Car");
    REQUIRE(car.execute(std::make_unique<model::MakeAssemblyCommand>()).empty());
    auto part = [](const char* name) {
        auto p = std::make_unique<model::Document>(model::DocKind::Part, name);
        REQUIRE(p->execute(std::make_unique<model::AddFeatureCommand>(std::make_unique<model::BoxFeature>(
                               "Box1", kernel::Vec3{}, kernel::Vec3{10, 10, 4})))
                    .empty());
        return p;
    };
    REQUIRE(car.execute(std::make_unique<model::InsertPartCommand>(part("Body"), 1)).empty());
    REQUIRE(
        car.execute(std::make_unique<model::InsertPartCommand>(part("Lid"), 1, kernel::Placement{{50, 0, 0}}))
            .empty());
    // Lid's origin on Body's origin, the two pointing at each other: Lid turned over.
    model::Joint j;
    j.a.component = car.components()[0].id;
    j.b.component = car.components()[1].id;
    REQUIRE(car.execute(std::make_unique<model::AddJointCommand>(j)).empty());
    const auto path = app.dir.filePath(QStringLiteral("car.sb")).toStdWString();
    REQUIRE(io::writeFile(car, path).empty());
    REQUIRE(app.shell->openDesign(path).empty());
    settle();
    const auto& doc = app.doc();
    REQUIRE(doc.joints().size() == 1);
    const auto lid = doc.components()[1].id;
    const auto scene = plugins::viewerScene(app.host.documents(), app.host.selection());
    REQUIRE(scene.bodies.size() == 2);
    CHECK(scene.bodies[1].component == lid);
    CHECK(kernel::samePlacement(scene.bodies[1].placement,
                                kernel::Placement{{0, 0, 0}, {1, 0, 0}, {0, 0, -1}}, 1e-9));
    // Picked, Properties shows where it is.
    app.host.selection().setComponents(app.shell->activeDesign(), {lid});
    settle();
    CHECK(app.field<QLabel>("place")->text() == QStringLiteral("x 0 mm, y 0 mm, z 0 mm"));
    CHECK(app.field<QLabel>("facing")->text() == QStringLiteral("x along 1, 0, 0; z along 0, 0, -1"));
    // And how it moves: it doesn't, by itself.
    CHECK(
        app.field<QLabel>("moves")->text() ==
        QStringLiteral("Joint1 holds it to Body 1, so it doesn't drag by itself. To move it, move Body 1, or "
                       "change or delete Joint1."));
    app.host.selection().setComponents(app.shell->activeDesign(), {doc.components()[0].id});
    settle();
    CHECK(app.field<QLabel>("moves")->text() == QStringLiteral("It's grounded, so it stays where it is."));
}

TEST_CASE("joints in the app: the tree lists them, Properties changes them, Reset puts them back",
          "[app][assembly][joints]") {
    App app;
    model::Document car(model::DocKind::Part, "Car");
    REQUIRE(car.execute(std::make_unique<model::MakeAssemblyCommand>()).empty());
    auto part = [](const char* name) {
        auto p = std::make_unique<model::Document>(model::DocKind::Part, name);
        REQUIRE(p->execute(std::make_unique<model::AddFeatureCommand>(std::make_unique<model::BoxFeature>(
                               "Box1", kernel::Vec3{}, kernel::Vec3{10, 10, 4})))
                    .empty());
        return p;
    };
    REQUIRE(car.execute(std::make_unique<model::InsertPartCommand>(part("Body"), 1)).empty());
    REQUIRE(car.execute(std::make_unique<model::InsertPartCommand>(part("Lid"), 1)).empty());
    model::Joint hinge;
    hinge.kind = model::JointKind::Revolute;
    hinge.a.component = car.components()[0].id;
    hinge.b.component = car.components()[1].id;
    REQUIRE(car.execute(std::make_unique<model::AddJointCommand>(hinge)).empty());
    const auto path = app.dir.filePath(QStringLiteral("car.sb")).toStdWString();
    REQUIRE(io::writeFile(car, path).empty());
    REQUIRE(app.shell->openDesign(path).empty());
    settle();
    const auto& doc = app.doc();
    const auto joint = doc.joints().front().id;

    // The tree: Components (the lid joined), then Joints, then Parts.
    auto* tree = app.tree();
    REQUIRE(tree->topLevelItemCount() == 3);
    CHECK(tree->topLevelItem(0)->child(1)->text(2) == QStringLiteral("joined"));
    auto* joints = tree->topLevelItem(1);
    CHECK(joints->text(0) == QStringLiteral("Joints"));
    REQUIRE(joints->childCount() == 1);
    CHECK(joints->child(0)->text(0) == QStringLiteral("Joint1"));
    CHECK(joints->child(0)->text(1) == QStringLiteral("Revolute"));
    CHECK(joints->child(0)->text(2) == QStringLiteral("ok"));
    CHECK(joints->child(0)->toolTip(0) == QStringLiteral("Lid 1 on Body 1"));
    CHECK(tree->topLevelItem(2)->text(0) == QStringLiteral("Parts"));

    // Picking its row picks the joint, and Properties shows it.
    tree->setCurrentItem(joints->child(0));
    settle();
    REQUIRE(app.host.selection().joints() == std::vector{joint});
    CHECK(app.field<QLabel>("joins")->text() == QStringLiteral("Lid 1 on Body 1"));
    CHECK(app.field<QComboBox>("jointkind")->currentIndex() == 1);
    auto* value = app.field<QDoubleSpinBox>("jointvalue");
    CHECK(value->isEnabled());
    CHECK(value->suffix() == QStringLiteral("°"));

    // Turning it 30 degrees in Properties: one step.
    value->setValue(30);
    settle();
    CHECK(doc.findJoint(joint)->value == Approx(30 * std::numbers::pi / 180));
    CHECK(doc.undoLabel() == "Change Joint1");
    auto* flip = app.field<QCheckBox>("jointflip");
    flip->click();
    settle();
    CHECK(doc.findJoint(joint)->flip);

    // A limit it's past says so, and changes nothing.
    auto* limits = app.field<QCheckBox>("jointlimits");
    limits->click();
    settle();
    REQUIRE(doc.findJoint(joint)->highest);
    CHECK(*doc.findJoint(joint)->highest == Approx(30 * std::numbers::pi / 180));
    app.field<QDoubleSpinBox>("jointvalue")->setValue(45);
    settle();
    CHECK(doc.findJoint(joint)->value == Approx(30 * std::numbers::pi / 180));
    CHECK(app.shell->lastProblems().front().code == "joint.out_of_limits");

    // Its two sides and its line are drawn while it's picked.
    REQUIRE(app.host.overlays().find("sb.modeling.joints.points"));

    // Reset joints: back to 0.
    REQUIRE(app.shell->action("sb.modeling.reset_joints")->isEnabled());
    app.click("sb.modeling.reset_joints");
    CHECK(doc.findJoint(joint)->value == 0);
    CHECK_FALSE(app.shell->action("sb.modeling.reset_joints")->isEnabled());

    // Renamed in the tree.
    tree = app.tree();
    tree->topLevelItem(1)->child(0)->setText(0, QStringLiteral("Hinge"));
    settle();
    CHECK(doc.findJoint(joint)->name == "Hinge");

    // The lid, picked, says how it moves.
    app.host.selection().setComponents(app.shell->activeDesign(), {doc.components()[1].id});
    settle();
    CHECK(app.field<QLabel>("moves")->text() ==
          QStringLiteral(
              "Hinge turns it on Body 1: drag the purple ring in the 3D view to turn it, from 0\u00B0 "
              "to 30\u00B0."));
}

TEST_CASE("the joint tool: a side on one component, then on another, makes a joint and picks it",
          "[app][assembly][joints]") {
    App app;
    model::Document car(model::DocKind::Part, "Case");
    REQUIRE(car.execute(std::make_unique<model::MakeAssemblyCommand>()).empty());
    auto part = [](const char* name, double height) {
        auto p = std::make_unique<model::Document>(model::DocKind::Part, name);
        REQUIRE(p->execute(std::make_unique<model::AddFeatureCommand>(std::make_unique<model::BoxFeature>(
                               "Box1", kernel::Vec3{}, kernel::Vec3{40, 40, height})))
                    .empty());
        return p;
    };
    REQUIRE(car.execute(std::make_unique<model::InsertPartCommand>(part("Tray", 10), 1)).empty());
    REQUIRE(car.execute(std::make_unique<model::InsertPartCommand>(part("Cover", 4), 1,
                                                                   kernel::Placement{{60, 0, 0}}))
                .empty());
    const auto path = app.dir.filePath(QStringLiteral("case.sb")).toStdWString();
    REQUIRE(io::writeFile(car, path).empty());
    REQUIRE(app.shell->openDesign(path).empty());
    settle();
    const auto& doc = app.doc();
    const DocId id = app.shell->activeDesign();
    const auto tray = doc.components()[0], cover = doc.components()[1];

    // A face of a component, as the viewer picks it: on its part's body.
    auto faceOf = [&](const model::Component& c, double nz, double z) {
        const auto* report = app.host.documents().lastRebuild(id);
        const auto* p = doc.findPart(c.part);
        const FeatureId body = p->featureAt(0).id();
        const auto& names = *report->part(c.part)->result(body)->names;
        for (std::size_t i = 0; i < names.elements.faces.size(); ++i) {
            const auto& e = names.elements.faces[i];
            if (std::abs(e.direction.z - nz) < 1e-9 && std::abs(e.center.z - z) < 1e-9)
                return plugin::PickedElement{
                    body, model::referTo(names, kernel::TopoKind::Face, static_cast<int>(i)), c.id};
        }
        FAIL("no such face");
        return plugin::PickedElement{};
    };

    REQUIRE(app.shell->action("sb.modeling.joint")->isEnabled());
    app.click("sb.modeling.joint");
    CHECK(app.host.selection().pickMode() == plugin::PickMode::Joint);
    CHECK(app.shell->action("sb.modeling.joint")->isChecked());
    auto* step = app.field<QLabel>("jointstep");
    REQUIRE(step);
    CHECK(step->text().startsWith(QStringLiteral("Click a face")));
    CHECK(plugins::viewerScene(app.host.documents(), app.host.selection()).pickMeasure);

    // The tray's top, then a second pick on the tray: it starts again from that one.
    const auto trayTop = faceOf(tray, 1, 10);
    app.host.selection().setElements(id, {trayTop});
    settle();
    CHECK(app.field<QLabel>("jointstep")->text().startsWith(QStringLiteral("Now click")));
    CHECK(app.field<QLabel>("jointstep")->text().contains(QStringLiteral("Tray 1 stays")));
    const auto scene = plugins::viewerScene(app.host.documents(), app.host.selection());
    REQUIRE(scene.picked.size() == 1);
    CHECK(scene.picked.front().component == tray.id);
    app.host.selection().setElements(id, {trayTop, faceOf(tray, -1, 0)});
    settle();
    REQUIRE(app.host.selection().elements().size() == 1);
    CHECK(app.host.selection().elements().front().ref.signature.center.z == 0);

    // Then the cover's bottom: the joint is made, rigid, and picked.
    app.host.selection().setElements(id, {trayTop, faceOf(cover, -1, 0)});
    settle();
    REQUIRE(doc.joints().size() == 1);
    CHECK(doc.joints().front().kind == model::JointKind::Rigid);
    CHECK(doc.joints().front().a.component == tray.id);
    CHECK(doc.joints().front().b.component == cover.id);
    CHECK(app.host.selection().pickMode() == plugin::PickMode::Bodies);
    CHECK(app.host.selection().joints() == std::vector{doc.joints().front().id});
    CHECK(app.field<QLabel>("joins")->text() == QStringLiteral("Cover 1 on Tray 1"));
    // The cover sits on the tray's top.
    const auto* placed = app.host.documents().lastRebuild(id)->placementOf(cover.id);
    REQUIRE(placed);
    CHECK(kernel::samePlacement(*placed, kernel::Placement{{0, 0, 10}}, 1e-9));
    CHECK(doc.undoLabel() == "Add Joint1");

    // Cancel leaves the tool.
    app.click("sb.modeling.joint");
    app.field<QPushButton>("jointcancel")->click();
    settle();
    CHECK(app.host.selection().pickMode() == plugin::PickMode::Bodies);
}

TEST_CASE("opening a file that isn't a design explains why", "[app]") {
    App app;
    const auto problems =
        app.shell->openDesign(app.dir.filePath(QStringLiteral("missing.sb")).toStdWString());
    REQUIRE_FALSE(problems.empty());
    CHECK(problems[0].code == "file.cant_read");
}

TEST_CASE("named layouts save and open", "[app]") {
    App app;
    app.shell->saveNamedLayout(QStringLiteral("Mine"));
    CHECK(app.shell->layoutNames() == QStringList{QStringLiteral("Mine")});
    // Opening it gives the same layout every time. (Not byte for byte the one
    // saved: the panels floating over the view leave their docks closed, and
    // which closed tab is "current" in a dock area isn't kept.)
    CHECK(app.shell->openNamedLayout(QStringLiteral("Mine")));
    const auto opened = app.shell->saveLayout();
    app.shell->resetLayout();
    CHECK(app.shell->openNamedLayout(QStringLiteral("Mine")));
    CHECK(app.shell->saveLayout() == opened);
    CHECK(app.shell->overView(QStringLiteral("sb.featuretree.panel")));
    CHECK_FALSE(app.shell->openNamedLayout(QStringLiteral("Nope")));
    CHECK(app.shell->lastProblems()[0].code == "layout.bad");
}

TEST_CASE("leaving a floating panel's border for the panel puts the arrow back", "[app][overlay]") {
    App app;
    auto* frame = app.shell->overlay(QStringLiteral("sb.featuretree.panel"));
    REQUIRE(frame);
    // On the bottom border: the up-down resize arrows.
    const QPointF edge(frame->width() / 2.0, frame->height() - 2.0);
    QMouseEvent move(QEvent::MouseMove, edge, frame->mapToGlobal(edge), Qt::NoButton, Qt::NoButton,
                     Qt::NoModifier);
    QApplication::sendEvent(frame, &move);
    CHECK(frame->cursor().shape() == Qt::SizeVerCursor);
    CHECK(app.tree()->cursor().shape() == Qt::SizeVerCursor);  // what the student saw stick

    // Straight up onto the tree: the frame gets no move or leave, only the tree's enter.
    for (QWidget* w = app.tree(); w && w != frame; w = w->parentWidget()) {
        QEnterEvent enter(QPointF(5, 5), QPointF(5, 5), w->mapToGlobal(QPointF(5, 5)));
        QApplication::sendEvent(w, &enter);
    }
    CHECK(frame->cursor().shape() == Qt::ArrowCursor);
    CHECK(app.tree()->cursor().shape() == Qt::ArrowCursor);
}

TEST_CASE("the feature tree floats over the view, folds, docks, and SketchBillet remembers",
          "[app][overlay]") {
    App app;
    const QString id = QStringLiteral("sb.featuretree.panel");
    auto* frame = app.shell->overlay(id);
    REQUIRE(frame);
    CHECK(app.shell->overView(id));  // it starts over the view, like Fusion's browser
    CHECK(frame->isVisible());
    CHECK(app.tree()->window() == app.shell.get());
    CHECK(frame->isAncestorOf(app.tree()));
    auto* viewer = app.shell->panelWidget(QStringLiteral("sb.viewer.main"));
    CHECK(frame->parentWidget()->isAncestorOf(viewer));  // it floats over the view's panel
    CHECK(frame->x() == 8);
    // At the top of the view: its bar is at the bottom.
    CHECK(frame->mapTo(app.shell.get(), QPoint(0, 0)).y() -
              viewer->mapTo(app.shell.get(), QPoint(0, 0)).y() ==
          8);
    // Its dock stays closed; Window > Feature tree shows and hides the frame instead.
    auto* show = app.menu("sb.shell.show.sb.featuretree.panel");
    auto* over = app.menu("sb.shell.overview.sb.featuretree.panel");
    REQUIRE(show);
    REQUIRE(over);
    CHECK(show->isVisible());
    CHECK(show->isChecked());
    CHECK(over->isChecked());
    show->trigger();
    CHECK_FALSE(frame->isVisible());
    show->trigger();
    CHECK(frame->isVisible());

    // Folding leaves the title bar.
    const int tall = frame->height();
    frame->findChild<QToolButton*>(QStringLiteral("sb.shell.overlay.fold"))->click();
    CHECK(frame->height() < tall / 2);
    CHECK_FALSE(app.tree()->isVisible());

    // The dock button puts it beside the view as an ordinary panel.
    frame->findChild<QToolButton*>(QStringLiteral("sb.shell.overlay.dock"))->click();
    settle();
    CHECK_FALSE(app.shell->overView(id));
    CHECK_FALSE(frame->isVisible());
    CHECK_FALSE(frame->isAncestorOf(app.tree()));
    CHECK(app.tree()->isVisible());
    CHECK_FALSE(show->isVisible());
    CHECK_FALSE(over->isChecked());
    // It still works there.
    app.click("sb.modeling.box");
    CHECK(app.tree()->topLevelItemCount() == 1);

    // Next time SketchBillet starts, it's still docked; Window > ... over the view floats it again.
    app.shell.reset();
    app.open();
    CHECK_FALSE(app.shell->overView(id));
    app.menu("sb.shell.overview.sb.featuretree.panel")->trigger();
    settle();
    CHECK(app.shell->overView(id));
    CHECK(app.shell->overlay(id)->isAncestorOf(app.tree()));
    CHECK(app.shell->overlay(id)->height() < tall / 2);  // still folded
    // Opening a layout saved while it was docked keeps it floating.
    app.shell->resetLayout();
    settle();
    CHECK(app.shell->overView(id));
    CHECK(app.shell->overlay(id)->height() > tall / 2);  // reset unfolds it
}

TEST_CASE("Properties and the Sketch panel float at the view's top right, one under the other",
          "[app][overlay]") {
    App app;
    const QString props = QStringLiteral("sb.properties.panel");
    const QString sketch = QStringLiteral("sb.sketcher.panel");
    auto* p = app.shell->overlay(props);
    auto* s = app.shell->overlay(sketch);
    REQUIRE(p);
    REQUIRE(s);
    CHECK(app.shell->overView(props));
    CHECK(p->isVisible());
    CHECK_FALSE(s->isVisible());  // the Sketch panel waits for a sketch to be edited
    CHECK_FALSE(app.shell->overlay(QStringLiteral("sb.viewoptions.panel"))->isVisible());
    auto* host = p->parentWidget();
    CHECK(p->geometry().right() == host->width() - 1 - 8);  // at the right
    CHECK(p->y() >= 118);                                   // below the view cube

    // Editing a sketch opens the Sketch panel under Properties; finishing puts it away.
    app.click("sb.sketcher.new_xy");
    CHECK(s->isVisible());
    CHECK(s->y() > p->geometry().bottom());
    CHECK(s->geometry().right() == p->geometry().right());
    CHECK(app.menu("sb.shell.show.sb.sketcher.panel")->isChecked());
    app.click("sb.sketcher.finish");
    CHECK_FALSE(s->isVisible());
    CHECK_FALSE(app.menu("sb.shell.show.sb.sketcher.panel")->isChecked());

    // Properties can be docked beside the view like before, and still works there.
    p->findChild<QToolButton*>(QStringLiteral("sb.shell.overlay.dock"))->click();
    settle();
    CHECK_FALSE(app.shell->overView(props));
    CHECK(app.properties()->isVisible());
    app.click("sb.modeling.box");
    CHECK(app.field<QLineEdit>("name")->text() == QStringLiteral("Box1"));
    // A closed panel stays closed when it's docked: the Sketch panel isn't open.
    app.menu("sb.shell.overview.sb.sketcher.panel")->trigger();
    settle();
    CHECK_FALSE(app.shell->overView(sketch));
    CHECK_FALSE(app.shell->panelWidget(sketch)->isVisible());
}

TEST_CASE("a docked panel that's closed opens again floating over the view", "[app][overlay]") {
    App app;
    const QString id = QStringLiteral("sb.featuretree.panel");
    auto* frame = app.shell->overlay(id);
    REQUIRE(frame);
    frame->findChild<QToolButton*>(QStringLiteral("sb.shell.overlay.dock"))->click();
    settle();
    REQUIRE_FALSE(app.shell->overView(id));
    auto* toggle = app.menu("sb.shell.dock.sb.featuretree.panel");
    REQUIRE(toggle);
    CHECK(toggle->isVisible());
    CHECK(toggle->isChecked());

    // Panels > Feature tree closes it, docked...
    toggle->trigger();
    settle();
    CHECK_FALSE(app.tree()->isVisible());
    CHECK_FALSE(app.shell->overView(id));
    // ...and opens it again where it starts: floating over the view.
    toggle->trigger();
    settle();
    CHECK(app.shell->overView(id));
    CHECK(frame->isVisible());
    CHECK(frame->isAncestorOf(app.tree()));
    CHECK(app.tree()->isVisible());
    CHECK(app.menu("sb.shell.show.sb.featuretree.panel")->isChecked());
    CHECK(app.menu("sb.shell.overview.sb.featuretree.panel")->isChecked());
    // SketchBillet remembers it floats.
    app.shell.reset();
    app.open();
    CHECK(app.shell->overView(id));

    // A docked panel a tool opens and closes (the Sketch panel) stays docked.
    const QString sketch = QStringLiteral("sb.sketcher.panel");
    app.menu("sb.shell.overview.sb.sketcher.panel")->trigger();
    settle();
    REQUIRE_FALSE(app.shell->overView(sketch));
    app.click("sb.sketcher.new_xy");
    CHECK(app.shell->panelWidget(sketch)->isVisible());
    app.click("sb.sketcher.finish");
    settle();
    CHECK_FALSE(app.shell->panelWidget(sketch)->isVisible());
    app.click("sb.sketcher.new_xy");
    settle();
    CHECK_FALSE(app.shell->overView(sketch));
    CHECK(app.shell->panelWidget(sketch)->isVisible());
}

TEST_CASE("the View tab has buttons for panels, axes and the layout", "[app][overlay][toolbar]") {
    App app;
    auto* ribbon = app.shell->findChild<app::Ribbon*>(QStringLiteral("sb.ribbon"));
    REQUIRE(ribbon);
    ribbon->showTab(QStringLiteral("View"));
    settle();
    const auto button = [&](const QString& name) {
        auto* b = app.shell->findChild<QToolButton*>(name + QStringLiteral(".tool"));
        REQUIRE(b);
        CHECK(b->isVisible());
        CHECK_FALSE(b->icon().isNull());
        return b;
    };
    // A button for each panel with a picture, checked while the panel's open.
    auto* tree = button(QStringLiteral("sb.shell.panel.sb.featuretree.panel"));
    auto* props = button(QStringLiteral("sb.shell.panel.sb.properties.panel"));
    CHECK(tree->text() == QStringLiteral("Feature tree"));
    CHECK(tree->isChecked());
    CHECK(props->isChecked());
    // Panels without a picture (the Sketch panel) are only in the dropdown.
    CHECK_FALSE(app.shell->findChild<QToolButton*>(QStringLiteral("sb.shell.panel.sb.sketcher.panel.tool")));

    // Clicking one closes its panel, and clicking again opens it.
    const QString treeId = QStringLiteral("sb.featuretree.panel");
    tree->click();
    settle();
    CHECK_FALSE(app.shell->overlay(treeId)->isVisible());
    CHECK_FALSE(tree->isChecked());
    CHECK_FALSE(app.menu("sb.shell.show.sb.featuretree.panel")->isChecked());
    tree->click();
    settle();
    CHECK(app.shell->overlay(treeId)->isVisible());
    CHECK(tree->isChecked());
    props->click();
    settle();
    CHECK_FALSE(app.shell->overlay(QStringLiteral("sb.properties.panel"))->isVisible());
    CHECK_FALSE(props->isChecked());

    // A docked panel too; closed from the menu, its button opens it floating over the view.
    app.shell->overlay(treeId)->findChild<QToolButton*>(QStringLiteral("sb.shell.overlay.dock"))->click();
    settle();
    REQUIRE_FALSE(app.shell->overView(treeId));
    CHECK(tree->isChecked());
    app.menu("sb.shell.dock.sb.featuretree.panel")->trigger();
    settle();
    CHECK_FALSE(tree->isChecked());
    tree->click();
    settle();
    CHECK(app.shell->overView(treeId));
    CHECK(app.tree()->isVisible());
    CHECK(tree->isChecked());

    // Layout: Save layout and Reset layout, which opens the panels that start open.
    button(QStringLiteral("sb.shell.save_layout"));
    auto* reset = button(QStringLiteral("sb.shell.reset_layout"));
    tree->click();
    settle();
    reset->click();
    settle();
    CHECK(tree->isChecked());
    CHECK(props->isChecked());
    CHECK(app.shell->overlay(treeId)->isVisible());

    // Axes: Show axes and Show axis labels.
    auto* axes = button(QStringLiteral("sb.axes.show.button"));
    button(QStringLiteral("sb.axes.labels.button"));
    CHECK(axes->isChecked());
    axes->click();
    settle();
    CHECK_FALSE(axes->isChecked());
}

TEST_CASE("Document settings in the feature tree shows the design's settings in Properties",
          "[app][overlay]") {
    App app;
    app.click("sb.modeling.box");
    auto* panel = app.shell->panelWidget(QStringLiteral("sb.featuretree.panel"));
    CHECK(panel->findChild<QLabel*>(QStringLiteral("sb.featuretree.design"))->text() ==
          QStringLiteral("Untitled"));
    auto* settings = panel->findChild<QToolButton*>(QStringLiteral("sb.featuretree.settings"));
    REQUIRE(settings);
    settings->click();
    settle();
    CHECK(settings->isChecked());
    CHECK(app.host.selection().designPicked());
    CHECK_FALSE(app.tree()->topLevelItem(0)->isSelected());
    CHECK(app.properties()->findChild<QLabel*>(QStringLiteral("sb.properties.title"))->text() ==
          QStringLiteral("Document settings"));
    CHECK(app.field<QComboBox>("units")->currentText() == QStringLiteral("Millimeters (mm)"));
    CHECK(app.field<QLabel>("angles")->text() == QStringLiteral("Degrees"));
    CHECK(app.field<QLabel>("steps")->text() == QStringLiteral("1 step"));
    // Picking a step goes back to the step.
    app.pickRows({0});
    CHECK_FALSE(settings->isChecked());
    CHECK(app.properties()->findChild<QLabel*>(QStringLiteral("sb.properties.title"))->text() ==
          QStringLiteral("Box1"));
}

TEST_CASE(
    "a spline made with sketchbillet_cli's command shows in the sketcher; its control points can be dragged",
    "[app][sketcher][spline]") {
    App app;
    app.click("sb.sketcher.new_xy");  // Sketch1, being edited
    auto* flat = app.flat();
    const auto sketchId = app.doc().featureAt(0).id();
    REQUIRE(app.host.documents()
                .run(app.shell->activeDesign(), "sketch.add_spline",
                     {{"sketch", sketchId},
                      {"poles", std::vector<sketch::Point2>{{0, 0}, {0, 30}, {40, 30}, {40, 0}}}})
                .empty());
    settle();
    app.click("sb.sketcher.select");
    // Drawn as a curve, with its control polygon and its 4 control points.
    const auto* free = app.host.overlays().find("sb.sketcher.edit.points");
    REQUIRE(free);
    CHECK(free->points.size() == 4);  // blue: nothing holds them yet
    const auto* helpers = app.host.overlays().find("sb.sketcher.edit.helpers");
    REQUIRE(helpers);
    CHECK(helpers->points.size() == 6);  // the control polygon: 3 lines, 2 ends each
    const auto* lines = app.host.overlays().find("sb.sketcher.edit.lines");
    REQUIRE(lines);
    CHECK(lines->points.size() == 2 * 16);  // the curve, as 16 short lines
    // Drag the second control point from (0, 30) to (10, 40).
    dragAt(flat, {0, 30, 0}, {10, 40, 0});
    const auto& sp = std::get<sketch::SplineShape>(sketchAt(app, 0).sketch().entities[0].shape);
    CHECK(sp.poles[1].x == Approx(10).margin(1e-6));
    CHECK(sp.poles[1].y == Approx(40).margin(1e-6));
    CHECK(app.doc().undoLabel() == "Move Spline1's control point 2");
    // Picking it names it.
    clickAt(flat, {10, 40, 0});
    CHECK(app.shell->statusBar()->currentMessage().startsWith(
        QStringLiteral("Picked Spline1's control point 2")));
}

TEST_CASE("drawing a spline by its control points: click them, then the last one again",
          "[app][sketcher][spline]") {
    App app;
    app.click("sb.sketcher.new_xy");
    auto* flat = app.flat();
    app.click("sb.sketcher.spline");
    CHECK(app.menu("sb.sketcher.spline")->isChecked());
    CHECK(app.shell->statusBar()->currentMessage().contains(QStringLiteral("click its first control point")));
    clickAt(flat, {0, 0, 0});
    clickAt(flat, {0, 30, 0});
    // While drawing: the curve so far follows the mouse, with its control points joined.
    const QPointF p = flat->toScreen({40, 30, 0});
    QMouseEvent move(QEvent::MouseMove, p, flat->mapToGlobal(p), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(flat, &move);
    settle();
    REQUIRE(app.host.overlays().find("sb.sketcher.edit.preview_guides"));
    CHECK(app.host.overlays().find("sb.sketcher.edit.preview_guides")->points.size() == 4);  // 2 lines
    CHECK(app.host.overlays().find("sb.sketcher.edit.preview_points")->points.size() == 2);
    REQUIRE(app.host.overlays().find("sb.sketcher.edit.preview"));
    clickAt(flat, {40, 30, 0});
    clickAt(flat, {40, 0, 0});
    CHECK(sketchAt(app, 0).sketch().entities.empty());  // not until it's finished
    CHECK(app.shell->statusBar()->currentMessage().contains(
        QStringLiteral("click the first one to make a loop")));
    clickAt(flat, {40, 0, 0});  // the last one again: done
    const auto& s = sketchAt(app, 0).sketch();
    REQUIRE(s.entities.size() == 1);
    const auto& sp = std::get<sketch::SplineShape>(s.entities[0].shape);
    const std::vector<sketch::Point2> clicked{{0, 0}, {0, 30}, {40, 30}, {40, 0}};
    REQUIRE(sp.poles.size() == 4);
    for (std::size_t k = 0; k < 4; ++k) {
        CHECK(sp.poles[k].x == Approx(clicked[k].x).margin(1e-9));
        CHECK(sp.poles[k].y == Approx(clicked[k].y).margin(1e-9));
    }
    CHECK(sp.degree == 3);
    CHECK_FALSE(sp.closed);
    CHECK(app.doc().undoLabel() == "Add Spline1");
    CHECK(app.host.overlays().find("sb.sketcher.edit.preview_guides") == nullptr);  // the preview is gone

    // Another, finished with Esc after two points: a straight one (degree 1). Its start
    // snapped onto Spline1's end, so they're joined.
    clickAt(flat, {40, 0, 0});
    clickAt(flat, {60, 10, 0});
    pressEscape(flat);
    const auto& t = sketchAt(app, 0).sketch();
    REQUIRE(t.entities.size() == 2);
    CHECK(std::get<sketch::SplineShape>(t.entities[1].shape).degree == 1);
    REQUIRE(t.constraints.size() == 1);
    CHECK(t.constraints[0].kind == sketch::ConstraintKind::Coincident);
    CHECK(t.constraints[0].points[0] == sketch::PointRef{t.entities[1].id, sketch::PointRole::Pole, 0});
    CHECK(t.constraints[0].points[1] == sketch::PointRef{t.entities[0].id, sketch::PointRole::Pole, 3});
    CHECK(app.menu("sb.sketcher.spline")->isChecked());  // still drawing splines
    pressEscape(flat);                                   // a second Esc stops
    CHECK(app.menu("sb.sketcher.select")->isChecked());
}

TEST_CASE("drawing a spline through points, and back to the first point for a loop",
          "[app][sketcher][spline]") {
    App app;
    app.click("sb.sketcher.new_xy");
    auto* flat = app.flat();
    app.click("sb.sketcher.spline_through");
    const std::vector<sketch::Point2> through{{0, 0}, {20, 15}, {40, 0}, {20, -10}};
    for (const auto& q : through) clickAt(flat, {q.x, q.y, 0});
    clickAt(flat, {0, 0, 0});  // the first one again: a loop
    const auto& s = sketchAt(app, 0).sketch();
    REQUIRE(s.entities.size() == 1);
    const auto& sp = std::get<sketch::SplineShape>(s.entities[0].shape);
    CHECK(sp.closed);
    CHECK(sp.degree == 3);
    REQUIRE(sp.poles.size() == 4);
    // It goes through every point clicked.
    const auto at = sketch::splineThroughAt(4, 3, true);
    for (std::size_t k = 0; k < 4; ++k) {
        const auto q = sketch::splinePoint(sp, at[k]);
        CHECK(q.x == Approx(through[k].x).margin(1e-6));
        CHECK(q.y == Approx(through[k].y).margin(1e-6));
    }
    CHECK(s.constraints.empty());  // nothing to join to
    // It's a closed shape, so it extrudes.
    app.click("sb.sketcher.finish");
    app.click("sb.modeling.extrude");
    settle();
    CHECK(app.doc().featureCount() == 2);
}

TEST_CASE("the Sketch panel changes a picked spline: degree, loop, weight, and control points",
          "[app][sketcher][spline]") {
    App app;
    app.click("sb.sketcher.new_xy");
    auto* flat = app.flat();
    const auto sketchId = app.doc().featureAt(0).id();
    REQUIRE(app.host.documents()
                .run(app.shell->activeDesign(), "sketch.add_spline",
                     {{"sketch", sketchId},
                      {"poles", std::vector<sketch::Point2>{{0, 0}, {0, 30}, {40, 30}, {40, 0}}}})
                .empty());
    settle();
    app.click("sb.sketcher.select");
    auto* panel = app.shell->panelWidget(QStringLiteral("sb.sketcher.panel"));
    REQUIRE(panel);
    auto* box = panel->findChild<QWidget*>(QStringLiteral("spline"));
    REQUIRE(box);
    CHECK_FALSE(box->isVisibleTo(panel));  // nothing picked
    auto spline = [&] { return std::get<sketch::SplineShape>(sketchAt(app, 0).sketch().entities[0].shape); };

    clickAt(flat, {0, 30, 0});  // control point 2
    CHECK(box->isVisibleTo(panel));
    auto* weight = panel->findChild<QDoubleSpinBox*>(QStringLiteral("spline.weight"));
    REQUIRE(weight);
    CHECK(weight->isVisibleTo(panel));
    CHECK(weight->value() == 1);
    weight->setValue(2.5);
    emit weight->editingFinished();
    settle();
    CHECK(spline().weights == std::vector<double>{1, 2.5, 1, 1});
    CHECK(app.doc().undoLabel() == "Change Spline1.pole2's weight");

    auto* degree = panel->findChild<QSpinBox*>(QStringLiteral("spline.degree"));
    REQUIRE(degree);
    CHECK(degree->value() == 3);
    degree->setValue(2);
    settle();
    CHECK(spline().degree == 2);
    degree->setValue(5);  // too high for 4 control points: says so, and the box goes back
    settle();
    CHECK(spline().degree == 2);
    CHECK(panel->findChild<QSpinBox*>(QStringLiteral("spline.degree"))->value() == 2);

    // Add one after control point 2: halfway to 3, and it's picked, ready to drag.
    panel->findChild<QPushButton*>(QStringLiteral("spline.add_pole"))->click();
    settle();
    REQUIRE(spline().poles.size() == 5);
    CHECK(spline().poles[2].x == Approx(20));
    CHECK(spline().poles[2].y == Approx(30));
    CHECK(app.shell->statusBar()->currentMessage().startsWith(
        QStringLiteral("Picked Spline1's control point 3")));
    auto* remove = panel->findChild<QPushButton*>(QStringLiteral("spline.remove_pole"));
    CHECK(remove->isEnabled());
    remove->click();
    settle();
    CHECK(spline().poles.size() == 4);
    CHECK(app.shell->statusBar()->currentMessage().startsWith(QStringLiteral("Picked Spline1.")));

    auto* closed = panel->findChild<QCheckBox*>(QStringLiteral("spline.closed"));
    REQUIRE(closed);
    CHECK(closed->isVisibleTo(panel));
    CHECK_FALSE(weight->isVisibleTo(panel));  // the whole spline is picked: no one weight
    closed->click();
    settle();
    CHECK(spline().closed);
}

TEST_CASE(
    "a spline drawn from a line's end joins it; Smooth makes the join seamless; control points get "
    "dimensions",
    "[app][sketcher][spline]") {
    App app;
    app.click("sb.sketcher.new_xy");
    auto* flat = app.flat();
    app.click("sb.sketcher.line");
    clickAt(flat, {-20, 0, 0});
    clickAt(flat, {0, 0, 0});
    pressEscape(flat);  // stop the chain of lines
    app.click("sb.sketcher.spline");
    for (auto p : {kernel::Vec3{0, 0, 0}, {10, 30, 0}, {40, 30, 0}, {40, 0, 0}}) clickAt(flat, p);
    clickAt(flat, {40, 0, 0});
    const auto& s = sketchAt(app, 0).sketch();
    REQUIRE(s.entities.size() == 2);
    REQUIRE(sketch::jointOf(s, s.entities[1].id, s.entities[0].id));  // its start snapped onto Line1's end

    // Pick the spline (by its curve) and the line, then Smooth.
    app.click("sb.sketcher.select");
    const auto& sp = std::get<sketch::SplineShape>(s.entities[1].shape);
    const auto middle = sketch::splinePoint(sp, 0.5);
    clickAt(flat, {middle.x, middle.y, 0});
    ctrlClickAt(flat, {-10, 0, 0});
    REQUIRE(app.menu("sb.sketcher.smooth"));
    CHECK(app.menu("sb.sketcher.smooth")->isEnabled());
    CHECK(app.menu("sb.sketcher.tangent")->isEnabled());
    app.click("sb.sketcher.smooth");
    settle();
    const auto& after = sketchAt(app, 0).sketch();
    REQUIRE(after.findConstraint("Smooth1"));
    CHECK(app.doc().undoLabel() == "Add Smooth1");
    // Solved: the spline leaves the line straight on, without bending yet, so its first three
    // control points are in line with it (wherever the solver moved the line to).
    const auto* report = app.host.documents().lastRebuild(app.shell->activeDesign());
    REQUIRE(report);
    const auto* r = report->result(app.doc().featureAt(0).id());
    REQUIRE(r);
    REQUIRE(r->sketch);
    REQUIRE(r->sketch->ok());
    const auto& solved = std::get<sketch::SplineShape>(r->sketch->entities[1].shape);
    const auto& line = std::get<sketch::LineShape>(r->sketch->entities[0].shape);
    const sketch::Point2 along{line.end.x - line.start.x, line.end.y - line.start.y};
    const double len = std::hypot(along.x, along.y);
    for (int k = 0; k < 3; ++k) {
        const auto& q = solved.poles[static_cast<std::size_t>(k)];
        CHECK(std::abs((q.x - line.start.x) * along.y - (q.y - line.start.y) * along.x) / len < 1e-6);
    }
    // Its label "S" is beside the join.
    const auto* labels = app.host.overlays().find("sb.sketcher.edit.labels");
    REQUIRE(labels);
    CHECK(std::ranges::find(labels->texts, std::string("S")) != labels->texts.end());

    // Two of its control points: Dimension sets how far apart they are.
    const auto p3 = solved.poles[2], p4 = solved.poles[3];
    clickAt(flat, {p3.x, p3.y, 0});
    ctrlClickAt(flat, {p4.x, p4.y, 0});
    CHECK(app.menu("sb.sketcher.dimension")->isEnabled());
    app.click("sb.sketcher.dimension");
    settle();
    const auto* d = sketchAt(app, 0).sketch().findConstraint("Distance1");
    REQUIRE(d);
    CHECK(d->points[0] == sketch::PointRef{after.entities[1].id, sketch::PointRole::Pole, 2});
    CHECK(d->value == Approx(std::hypot(p4.x - p3.x, p4.y - p3.y)));
}

TEST_CASE("Sketch > Import spline through points, and Reload from file after the file changes",
          "[app][sketcher][spline][import]") {
    App app;
    const QString file = app.dir.filePath(QStringLiteral("wave.csv"));
    auto write = [&](const char* text) {
        QFile f(file);
        REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(text);
    };
    write("x,y\n0,0\n10,18\n30,22\n40,0\n");
    QString asked;
    app.ui.answerOpenFile = [&](const QString& title, const QString&) {
        asked = title;
        return file;
    };
    CHECK_FALSE(app.menu("sb.sketcher.import_through")->isEnabled());  // only while editing a sketch
    app.click("sb.sketcher.new_xy");
    REQUIRE(app.menu("sb.sketcher.import_through")->isEnabled());
    app.click("sb.sketcher.import_through");
    CHECK(asked == QStringLiteral("Import a spline from a file of points"));
    const auto& s = sketchAt(app, 0).sketch();
    REQUIRE(s.entities.size() == 1);
    const auto& sp = std::get<sketch::SplineShape>(s.entities[0].shape);
    REQUIRE(sp.source);
    CHECK(sp.source->through);
    CHECK(app.shell->statusBar()->currentMessage().startsWith(
        QStringLiteral("Imported Spline1 from wave.csv")));
    CHECK(app.menu("sb.sketcher.select")->isChecked());

    // It's picked, so the Sketch panel says where it's from, with Reload.
    auto* panel = app.shell->panelWidget(QStringLiteral("sb.sketcher.panel"));
    REQUIRE(panel);
    auto* source = panel->findChild<QLabel*>(QStringLiteral("spline.source"));
    auto* reload = panel->findChild<QPushButton*>(QStringLiteral("spline.reload"));
    REQUIRE(source);
    REQUIRE(reload);
    CHECK(reload->isVisibleTo(panel));
    CHECK(source->text() == QStringLiteral("From wave.csv"));

    write("0,0\n10,30\n20,35\n30,30\n40,0\n");  // changed in a spreadsheet
    reload->click();
    settle();
    const auto& after = std::get<sketch::SplineShape>(sketchAt(app, 0).sketch().entities[0].shape);
    CHECK(after.poles.size() == 5);
    CHECK(app.doc().undoLabel() == "Reload Spline1 from wave.csv");
    const auto top = sketch::splinePoint(after, sketch::splineThroughAt(5, 3, false)[2]);
    CHECK(top.y == Approx(35).margin(1e-6));

    // A file that's gone: says so, and nothing changes.
    QFile::remove(file);
    reload = panel->findChild<QPushButton*>(QStringLiteral("spline.reload"));
    reload->click();
    settle();
    CHECK(std::get<sketch::SplineShape>(sketchAt(app, 0).sketch().entities[0].shape).poles.size() == 5);
    CHECK(app.doc().undoLabel() == "Reload Spline1 from wave.csv");

    // Cancelling the file window adds nothing.
    app.ui.answerOpenFile = [](const QString&, const QString&) { return QString(); };
    app.click("sb.sketcher.import_poles");
    CHECK(sketchAt(app, 0).sketch().entities.size() == 1);
}

TEST_CASE("the Rectangle tool: two clicks make four joined lines, level and upright",
          "[app][sketcher][rectangle]") {
    App app;
    app.click("sb.sketcher.new_xy");
    auto* flat = app.flat();
    app.click("sb.sketcher.rectangle");
    CHECK(app.menu("sb.sketcher.rectangle")->isChecked());
    clickAt(flat, {0, 0, 0});
    // While choosing the opposite corner, all four sides follow the mouse.
    const QPointF p = flat->toScreen({40, 20, 0});
    QMouseEvent move(QEvent::MouseMove, p, flat->mapToGlobal(p), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(flat, &move);
    settle();
    REQUIRE(app.host.overlays().find("sb.sketcher.edit.preview"));
    CHECK(app.host.overlays().find("sb.sketcher.edit.preview")->points.size() == 8);  // 4 lines
    clickAt(flat, {40, 20, 0});
    const auto& s = sketchAt(app, 0).sketch();
    REQUIRE(s.entities.size() == 4);
    CHECK(s.constraints.size() == 8);
    CHECK(app.doc().undoLabel() == "Add rectangle (Line1 to Line4)");
    CHECK(app.menu("sb.sketcher.rectangle")->isChecked());  // ready for another

    // A second one starting on the first one's corner is joined to it there.
    clickAt(flat, {40, 20, 0});
    clickAt(flat, {60, 35, 0});
    const auto& t = sketchAt(app, 0).sketch();
    REQUIRE(t.entities.size() == 8);
    REQUIRE(t.constraints.size() == 17);
    const auto& join = t.constraints.back();
    CHECK(join.kind == sketch::ConstraintKind::Coincident);
    CHECK(join.points[0] == sketch::PointRef{t.entities[4].id, sketch::PointRole::Start});
    // Undo takes the whole second rectangle away in one step.
    app.shell->undoAction()->trigger();
    settle();
    CHECK(sketchAt(app, 0).sketch().entities.size() == 4);
}

TEST_CASE("Round corner: click a rectangle's corner, then type the radius", "[app][sketcher][round]") {
    App app;
    app.click("sb.sketcher.new_xy");
    auto* flat = app.flat();
    app.click("sb.sketcher.rectangle");
    clickAt(flat, {0, 0, 0});
    clickAt(flat, {40, 20, 0});
    app.click("sb.sketcher.round_corner");
    CHECK(app.shell->statusBar()->currentMessage().contains(
        QStringLiteral("click a corner where two lines meet")));
    clickAt(flat, {40, 0, 0});  // Line1's end and Line2's start
    const auto& s = sketchAt(app, 0).sketch();
    const auto* arc = s.findEntity("Arc1");
    REQUIRE(arc);
    // A quarter of the biggest radius that fits (20 mm, the shorter side).
    CHECK(std::get<sketch::ArcShape>(arc->shape).radius == Approx(5));
    CHECK(app.doc().undoLabel() == "Round corner (Arc1)");
    CHECK(app.shell->statusBar()->currentMessage().startsWith(QStringLiteral("Rounded the corner")));
    // The cursor is in its radius in the Sketch panel: type 3 and press Enter.
    auto* panel = app.shell->panelWidget(QStringLiteral("sb.sketcher.panel"));
    REQUIRE(panel);
    auto* box = panel->findChild<QDoubleSpinBox*>(QStringLiteral("Radius1"));
    REQUIRE(box);
    CHECK(box->property("justAdded").toBool());
    box->setValue(3);
    emit box->editingFinished();
    settle();
    CHECK(sketchAt(app, 0).sketch().findConstraint("Radius1")->value == Approx(3));
    // Somewhere that isn't a corner: nothing happens.
    clickAt(flat, {20, 10, 0});
    CHECK(sketchAt(app, 0).sketch().entities.size() == 6);  // 4 lines, the arc, the corner's helper point
}

TEST_CASE("Trim: the piece under the mouse shows red; a click cuts it away", "[app][sketcher][trim]") {
    App app;
    app.click("sb.sketcher.new_xy");
    auto* flat = app.flat();
    app.click("sb.sketcher.line");
    clickAt(flat, {0, 0, 0});
    clickAt(flat, {40, 0, 0});
    pressEscape(flat);
    clickAt(flat, {30, -10, 0});
    clickAt(flat, {30, 10, 0});
    pressEscape(flat);
    app.click("sb.sketcher.trim");
    CHECK(app.shell->statusBar()->currentMessage().contains(QStringLiteral("Trim: click the piece")));
    // Over the bit of Line1 past Line2: that bit (30 to 40 mm) shows red.
    const QPointF p = flat->toScreen({36, 0, 0});
    QMouseEvent move(QEvent::MouseMove, p, flat->mapToGlobal(p), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(flat, &move);
    settle();
    const auto* red = app.host.overlays().find("sb.sketcher.edit.trim");
    REQUIRE(red);
    REQUIRE(red->points.size() == 2);
    CHECK(std::min(red->points[0].x, red->points[1].x) == Approx(30));
    CHECK(std::max(red->points[0].x, red->points[1].x) == Approx(40));
    clickAt(flat, {36, 0, 0});
    const auto& line = std::get<sketch::LineShape>(sketchAt(app, 0).sketch().findEntity("Line1")->shape);
    CHECK(line.end.x == Approx(30));
    CHECK(app.doc().undoLabel() == "Trim Line1");
    // Nothing under the mouse: nothing red, and a click does nothing.
    clickAt(flat, {20, 20, 0});
    CHECK(app.host.overlays().find("sb.sketcher.edit.trim") == nullptr);
    CHECK(sketchAt(app, 0).sketch().entities.size() == 2);
}

TEST_CASE("Symmetric: pick two points and a line, and they become mirror images",
          "[app][sketcher][symmetric]") {
    App app;
    app.click("sb.sketcher.new_xy");
    auto* flat = app.flat();
    app.click("sb.sketcher.line");
    clickAt(flat, {0, -20, 0});
    clickAt(flat, {0, 20, 0});
    pressEscape(flat);
    app.click("sb.sketcher.point");
    clickAt(flat, {-10, 3, 0});
    clickAt(flat, {12, 6, 0});
    app.click("sb.sketcher.select");
    clickAt(flat, {-10, 3, 0});
    ctrlClickAt(flat, {12, 6, 0});
    ctrlClickAt(flat, {0, -15, 0});  // the line
    REQUIRE(app.menu("sb.sketcher.symmetric"));
    CHECK(app.menu("sb.sketcher.symmetric")->isEnabled());
    app.click("sb.sketcher.symmetric");
    settle();
    REQUIRE(sketchAt(app, 0).sketch().findConstraint("Symmetric1"));
    const auto* r =
        app.host.documents().lastRebuild(app.shell->activeDesign())->result(app.doc().featureAt(0).id());
    REQUIRE(r->sketch->ok());
    const sketch::Sketch solved{r->sketch->entities, {}};
    const auto& line = std::get<sketch::LineShape>(solved.findEntity("Line1")->shape);
    const auto a = std::get<sketch::PointShape>(solved.findEntity("Point1")->shape).at;
    const auto b = std::get<sketch::PointShape>(solved.findEntity("Point2")->shape).at;
    // The line stays upright here only if the solver left it so; check against wherever it is.
    const sketch::Point2 u{line.end.x - line.start.x, line.end.y - line.start.y};
    CHECK(std::abs((b.x - a.x) * u.x + (b.y - a.y) * u.y) < 1e-6);
    const auto* labels = app.host.overlays().find("sb.sketcher.edit.labels");
    REQUIRE(labels);
    CHECK(std::ranges::find(labels->texts, std::string("Sym")) != labels->texts.end());
}

TEST_CASE("units: Document settings shows lengths in inches, nothing changes size, and undo",
          "[app][units]") {
    App app;
    app.click("sb.modeling.box");  // 20 x 20 x 20 mm
    auto* settings = app.shell->panelWidget(QStringLiteral("sb.featuretree.panel"))
                         ->findChild<QToolButton*>(QStringLiteral("sb.featuretree.settings"));
    settings->click();
    settle();
    auto* units = app.field<QComboBox>("units");
    REQUIRE(units);
    QStringList names;
    for (int i = 0; i < units->count(); ++i) names << units->itemText(i);
    CHECK(names ==
          QStringList({"Millimeters (mm)", "Centimeters (cm)", "Meters (m)", "Inches (in)", "Feet (ft)"}));
    units->setCurrentIndex(3);
    emit units->activated(3);
    settle();
    CHECK(app.doc().lengthUnit() == LengthUnit::Inch);
    CHECK(app.doc().undoLabel() == "Use inches");
    CHECK(app.field<QComboBox>("units")->currentText() == QStringLiteral("Inches (in)"));

    // The box's numbers are in inches now; it's still 20 mm.
    app.pickRows({0});
    auto* x = app.field<QDoubleSpinBox>("size.x");
    REQUIRE(x);
    CHECK(x->value() == Approx(20 / 25.4).margin(0.001));
    CHECK(x->decimals() == 3);
    CHECK(app.field<QLabel>("volume")->text() == QStringLiteral("0.49 in³"));  // 8000 mm³
    QStringList labels;
    for (auto* l : app.properties()->findChildren<QLabel*>()) labels << l->text();
    CHECK(labels.contains(QStringLiteral("Size (in)")));
    // Typing 1 makes it an inch: 25.4 mm inside.
    x->setValue(1.0);
    settle();
    CHECK(static_cast<const model::BoxFeature&>(app.doc().featureAt(0)).size().x == Approx(25.4));

    // Undo the edit, then the units: back to mm, and the form follows.
    app.shell->undoAction()->trigger();
    settle();
    app.shell->undoAction()->trigger();
    settle();
    CHECK(app.doc().lengthUnit() == LengthUnit::Millimeter);
    CHECK(app.field<QDoubleSpinBox>("size.x")->value() == Approx(20));
    CHECK(app.field<QLabel>("volume")->text() == QStringLiteral("8000.00 mm³"));
}

TEST_CASE("units: sketch dimensions are labeled and typed in the design's unit", "[app][units][sketcher]") {
    Drawn d;
    REQUIRE(d.app.host.documents()
                .run(d.app.shell->activeDesign(), "document.set_units", {{"unit", std::string("cm")}})
                .empty());
    settle();
    clickAt(d.flat, {30, 0, 0});
    d.app.click("sb.sketcher.dimension");
    CHECK(dimensionTexts(d.app) == std::vector<std::string>{"6 cm"});  // 60 mm
    auto* box = numberBox(d.app, "Length1");
    REQUIRE(box);
    CHECK(box->value() == Approx(6));
    CHECK(box->suffix() == QStringLiteral(" cm"));
    typeNumber(box, 4.5);
    CHECK(d.sketch().findConstraint("Length1")->value == Approx(45));  // mm inside
    CHECK(dimensionTexts(d.app) == std::vector<std::string>{"4.5 cm"});
}

TEST_CASE("the grid starts on, with lines and no snapping", "[app][grid]") {
    App app;
    REQUIRE(seenGrid);  // other plugins find it as sb.grid/2
    const auto g = seenGrid->settings();
    CHECK(g.visible);
    CHECK(g.style == grid::GridStyle::Lines);
    CHECK_FALSE(g.snap);
    CHECK(g.spacing == 10.0);
    CHECK(app.menu("sb.grid.show")->isChecked());
    CHECK(app.menu("sb.grid.style.lines")->isChecked());
    CHECK_FALSE(app.menu("sb.grid.style.dots")->isChecked());
    CHECK_FALSE(app.menu("sb.grid.snap")->isChecked());
    CHECK(app.menu("sb.grid.spacing.10")->isChecked());
    CHECK(app.menu("sb.grid.show")->shortcut() == QKeySequence(QStringLiteral("Ctrl+G")));
    CHECK(app.shell->findChild<QLabel*>(QStringLiteral("sb.grid.status"))->text() ==
          QStringLiteral("Grid 10 mm, lines, snap off"));
    // The viewer draws it as an overlay (no screen in the tests, so it draws flat).
    auto* view = app.flat();
    REQUIRE(view);
    const auto* grid = lattice(view);
    REQUIRE(grid);
    CHECK(grid->spacing == 10.0);
    CHECK_FALSE(grid->dots);
}

TEST_CASE("the View menu changes the grid, and SketchBillet remembers it", "[app][grid]") {
    App app;
    REQUIRE(seenGrid);
    app.menu("sb.grid.style.dots")->trigger();
    app.menu("sb.grid.snap")->trigger();
    app.menu("sb.grid.spacing.5")->trigger();
    app.menu("sb.grid.show")->trigger();  // off
    settle();
    const auto g = seenGrid->settings();
    CHECK(g.style == grid::GridStyle::Dots);
    CHECK(g.snap);
    CHECK(g.spacing == 5.0);
    CHECK_FALSE(g.visible);
    CHECK(app.menu("sb.grid.style.dots")->isChecked());
    CHECK_FALSE(app.menu("sb.grid.style.lines")->isChecked());
    CHECK(app.menu("sb.grid.spacing.5")->isChecked());
    CHECK_FALSE(app.menu("sb.grid.spacing.10")->isChecked());
    CHECK_FALSE(app.menu("sb.grid.show")->isChecked());
    CHECK(app.shell->findChild<QLabel*>(QStringLiteral("sb.grid.status"))->text() ==
          QStringLiteral("Grid off, snap on"));
    CHECK_FALSE(lattice(app.flat()));     // the viewer follows: no grid to draw
    app.menu("sb.grid.show")->trigger();  // on again
    settle();
    REQUIRE(lattice(app.flat()));
    CHECK(lattice(app.flat())->dots);
    CHECK(lattice(app.flat())->spacing == 5.0);

    // Saved with the app's settings, so the next run starts the same way.
    CHECK(app.settings.value(QStringLiteral("plugins/sb.viewoptions/sb.grid.style")).toString() ==
          QStringLiteral("dots"));
    CHECK(app.settings.value(QStringLiteral("plugins/sb.viewoptions/sb.grid.spacing")).toString() ==
          QStringLiteral("5"));
    CHECK(app.settings.value(QStringLiteral("plugins/sb.viewoptions/sb.grid.snap")).toString() ==
          QStringLiteral("true"));
}

TEST_CASE("a spacing that isn't a preset shows in the Other item", "[app][grid]") {
    App app;
    // Changed in the store, as another part of SketchBillet might: the grid follows.
    app.pluginSettings.write("plugins/sb.viewoptions/sb.grid.spacing", "12.5");
    app.host.events().publish(plugin::SettingChanged{"sb.viewoptions", "sb.grid.spacing"});
    settle();
    REQUIRE(seenGrid);
    CHECK(seenGrid->settings().spacing == 12.5);
    CHECK(app.menu("sb.grid.spacing.other")->text() == QStringLiteral("Other (12.5 mm)..."));
    CHECK_FALSE(app.menu("sb.grid.spacing.10")->isChecked());
    CHECK(app.shell->findChild<QLabel*>(QStringLiteral("sb.grid.status"))->text() ==
          QStringLiteral("Grid 12.5 mm, lines, snap off"));
}

TEST_CASE("a dense grid is drawn every few lines, so it doesn't turn grey", "[app][grid]") {
    App app;
    auto* view = app.flat();
    REQUIRE(view);
    REQUIRE(lattice(view));
    CHECK(view::FlatView::pixelsPerSpace(*lattice(view)) == 40.0);  // 10 mm at 4 px per mm
    app.pluginSettings.write("plugins/sb.viewoptions/sb.grid.spacing", "0.5");
    app.host.events().publish(plugin::SettingChanged{"sb.viewoptions", "sb.grid.spacing"});
    settle();
    REQUIRE(lattice(view));
    CHECK(view::FlatView::pixelsPerSpace(*lattice(view)) >= 8.0);  // every 5th line: 2.5 mm = 10 px
}

TEST_CASE("the viewer fills the middle; without 3D graphics it draws flat and says why", "[app][viewer]") {
    App app;
    auto* panel = app.shell->panelWidget(QStringLiteral("sb.viewer.main"));
    REQUIRE(panel);
    CHECK(panel->objectName() == QStringLiteral("sb.viewer.panel"));
    REQUIRE(app.flat());
    CHECK(app.flat()->text().contains(QStringLiteral("running without a screen")));
    CHECK(app.flat()->text().contains(QStringLiteral("Create > Box")));
    // The view bar is hidden: there are no panes to turn, split or redraw.
    CHECK_FALSE(panel->findChild<QWidget*>(QStringLiteral("sb.viewer.bar"))->isVisible());

    app.shell->action("sb.modeling.box")->trigger();
    settle();
    CHECK(app.flat()->text().contains(QStringLiteral("Finished bodies: Box1")));
}

TEST_CASE("the view bar: orbit, pan, zoom, fit, views, display, grid and panes", "[app][viewer][viewbar]") {
    App app;
    auto* panel = app.shell->panelWidget(QStringLiteral("sb.viewer.main"));
    auto* bar = panel->findChild<QWidget*>(QStringLiteral("sb.viewer.bar"));
    REQUIRE(bar);
    CHECK_FALSE(panel->findChild<QToolBar*>());  // no strip across the top any more
    // Its buttons, left to right.
    QStringList names;
    for (auto* b : bar->findChildren<QToolButton*>(Qt::FindDirectChildrenOnly)) {
        names << (b->defaultAction() ? b->defaultAction()->objectName() : b->objectName());
        CHECK_FALSE(b->toolTip().isEmpty());
        CHECK_FALSE(b->icon().isNull());
    }
    CHECK(names ==
          QStringList({"sb.viewer.drag.orbit", "sb.viewer.drag.pan", "sb.viewer.drag.zoom", "sb.viewer.fit",
                       "sb.viewer.views", "sb.viewer.display", "sb.viewer.grid", "sb.viewer.panes"}));
    // Orbit, Pan and Zoom: one at a time; Orbit at first.
    CHECK(app.menu("sb.viewer.drag.orbit")->isChecked());
    app.menu("sb.viewer.drag.pan")->trigger();
    CHECK(app.menu("sb.viewer.drag.pan")->isChecked());
    CHECK_FALSE(app.menu("sb.viewer.drag.orbit")->isChecked());
    // Views: all seven, for the active pane.
    for (const char* v : {"front", "top", "right", "iso", "back", "left", "bottom"}) {
        CHECK(app.menu((std::string("sb.viewer.view.") + v).c_str()));
    }
    CHECK(app.menu("sb.viewer.layout.fourpanes"));

    // Display: the style is remembered next time.
    CHECK(app.menu("sb.viewer.style.shadedwithedges")->isChecked());
    app.menu("sb.viewer.style.wireframe")->trigger();
    settle();
    app.shell.reset();
    app.open();
    CHECK(app.menu("sb.viewer.style.wireframe")->isChecked());
    CHECK_FALSE(app.menu("sb.viewer.style.shadedwithedges")->isChecked());

    // The Display and Grid menus list the view options, and change them.
    panel = app.shell->panelWidget(QStringLiteral("sb.viewer.main"));
    auto* display = panel->findChild<QToolButton*>(QStringLiteral("sb.viewer.display"))->menu();
    emit display->aboutToShow();
    QStringList shown;
    for (auto* a : display->actions()) shown << a->text();
    CHECK(shown.contains(QStringLiteral("Show axes")));
    CHECK_FALSE(shown.contains(QStringLiteral("Show grid")));
    auto* grid = panel->findChild<QToolButton*>(QStringLiteral("sb.viewer.grid"))->menu();
    emit grid->aboutToShow();
    QAction* showGrid = nullptr;
    for (auto* a : grid->actions()) {
        if (a->text() == QStringLiteral("Show grid")) showGrid = a;
    }
    REQUIRE(showGrid);
    CHECK(showGrid->isChecked());
    showGrid->trigger();
    settle();
    CHECK_FALSE(app.menu("sb.grid.show")->isChecked());  // the same option as View > Show grid
    emit grid->aboutToShow();                            // listed again, up to date
    for (auto* a : grid->actions()) {
        if (a->text() == QStringLiteral("Show grid")) CHECK_FALSE(a->isChecked());
    }
    // ... and opens the View options panel.
    QAction* all = nullptr;
    for (auto* a : grid->actions()) {
        if (a->objectName() == QStringLiteral("sb.viewer.alloptions")) all = a;
    }
    REQUIRE(all);
    all->trigger();
    settle();
    CHECK(app.shell->overlay(QStringLiteral("sb.viewoptions.panel"))->isVisible());
}

TEST_CASE("the flat view draws lines on top of the grid", "[app][viewer]") {
    view::FlatView flat;
    view::ViewOverlay grid;
    grid.shape = view::OverlayShape::Lattice;
    grid.color = {204, 209, 218};
    view::ViewOverlay axis;  // along the grid's x line through the origin
    axis.points = {{0, 0, 0}, {25, 0, 0}};
    axis.color = {209, 69, 59};
    axis.size = 2;
    flat.setOverlays({axis, grid});  // the grid given last, as when its plugin loads later
    flat.resize(400, 300);
    const QImage img = flat.grab().toImage();
    bool red = false;
    for (int y = 145; y <= 155; ++y) red = red || img.pixelColor(250, y) == QColor(209, 69, 59);
    CHECK(red);
}

TEST_CASE("the flat view's words can be read in dark mode", "[app][viewer]") {
    view::FlatView flat;
    QPalette dark = flat.palette();
    dark.setColor(QPalette::WindowText, Qt::white);  // as in Windows dark mode
    flat.setPalette(dark);
    flat.setText(QStringLiteral("MMMMMMMMMMMMMMMM"));
    flat.resize(400, 300);
    const QImage img = flat.grab().toImage();
    int darkPixels = 0;  // the card is light, so its words must be dark
    for (int y = 28; y < 60; ++y) {
        for (int x = 28; x < 300; ++x) {
            const QColor c = img.pixelColor(x, y);
            if (c.red() < 120 && c.green() < 120 && c.blue() < 120) ++darkPixels;
        }
    }
    CHECK(darkPixels > 50);
}

TEST_CASE("the axes are drawn on the view cube with their letters, and View can hide either", "[app][axes]") {
    App app;
    auto* view = app.flat();
    REQUIRE(view);
    CHECK(countShape(view, view::OverlayShape::Lines) == 3);   // x, y and z
    CHECK(countShape(view, view::OverlayShape::Labels) == 3);  // X, Y and Z
    for (const auto& o : view->overlays()) {
        if (o.shape != view::OverlayShape::Lattice) CHECK(o.onViewCube);
    }
    auto* axes = app.menu("sb.axes.show");
    auto* labels = app.menu("sb.axes.labels");
    REQUIRE(axes);
    REQUIRE(labels);
    CHECK(axes->isChecked());
    CHECK(labels->isChecked());

    labels->trigger();  // letters off, axes stay
    settle();
    CHECK_FALSE(labels->isChecked());
    CHECK(countShape(view, view::OverlayShape::Lines) == 3);
    CHECK(countShape(view, view::OverlayShape::Labels) == 0);
    CHECK(app.settings.value(QStringLiteral("plugins/sb.viewoptions/sb.axes.labels")).toString() ==
          QStringLiteral("false"));

    labels->trigger();
    axes->trigger();  // axes off: their letters go too
    settle();
    CHECK(countShape(view, view::OverlayShape::Lines) == 0);
    CHECK(countShape(view, view::OverlayShape::Labels) == 0);
    CHECK(labels->isChecked());  // still on, for when the axes come back
    axes->trigger();
    settle();
    CHECK(countShape(view, view::OverlayShape::Labels) == 3);

    auto* origin = app.menu("sb.axes.origin");  // View > Show axes at the origin
    REQUIRE(origin);
    CHECK_FALSE(origin->isChecked());
    origin->trigger();
    settle();
    CHECK(countShape(view, view::OverlayShape::Lines) == 6);  // the cube's and the origin's
    int atOrigin = 0;
    for (const auto& o : view->overlays()) atOrigin += o.shape == view::OverlayShape::Lines && !o.onViewCube;
    CHECK(atOrigin == 3);
}

TEST_CASE("the View options panel starts closed, opens from View, and changes options",
          "[app][viewoptions]") {
    App app;
    REQUIRE(app.shell->dockIds().contains(QStringLiteral("sb.viewoptions.panel")));
    auto* panel = app.shell->panelWidget(QStringLiteral("sb.viewoptions.panel"));
    REQUIRE(panel);
    CHECK_FALSE(panel->isVisible());   // closed until asked for
    app.click("sb.viewoptions.show");  // View > View options...
    CHECK(panel->isVisible());

    // Every view option is there, grouped: the grid's and the axes'.
    auto* labels = panel->findChild<QCheckBox*>(QStringLiteral("sb.axes.labels"));
    auto* spacing = panel->findChild<QDoubleSpinBox*>(QStringLiteral("sb.grid.spacing"));
    auto* style = panel->findChild<QComboBox*>(QStringLiteral("sb.grid.style"));
    REQUIRE(labels);
    REQUIRE(spacing);
    REQUIRE(style);
    CHECK(labels->isChecked());
    CHECK(spacing->value() == 10.0);
    CHECK(spacing->suffix() == QStringLiteral(" mm"));
    CHECK(style->currentText() == QStringLiteral("Lines"));

    // Changing it in the panel changes it everywhere: the drawing and the menu.
    labels->setChecked(false);
    spacing->setValue(5.0);
    style->setCurrentIndex(style->findData(QStringLiteral("dots")));
    settle();
    CHECK(countShape(app.flat(), view::OverlayShape::Labels) == 0);
    CHECK_FALSE(app.menu("sb.axes.labels")->isChecked());
    REQUIRE(seenGrid);
    CHECK(seenGrid->settings().spacing == 5.0);
    CHECK(app.menu("sb.grid.spacing.5")->isChecked());
    CHECK(app.menu("sb.grid.style.dots")->isChecked());

    // And the menu changes the panel.
    app.menu("sb.axes.labels")->trigger();
    settle();
    CHECK(labels->isChecked());
}

TEST_CASE("the View options panel can show and change one pane's options", "[app][viewoptions][panes]") {
    App app;
    REQUIRE(seenOptions);
    // No screen in the tests, so the viewer has no panes; add two as a viewer would.
    seenOptions->addPane({"test.p1", "Viewer 9, left pane"});
    seenOptions->addPane({"test.p2", "Viewer 9, right pane"});
    app.click("sb.viewoptions.show");
    auto* panel = app.shell->panelWidget(QStringLiteral("sb.viewoptions.panel"));
    auto* scope = panel->findChild<QComboBox*>(QStringLiteral("sb.viewoptions.scope"));
    auto* labels = panel->findChild<QCheckBox*>(QStringLiteral("sb.axes.labels"));
    auto* reset = panel->findChild<QToolButton*>(QStringLiteral("sb.axes.labels.reset"));
    REQUIRE(scope);
    REQUIRE(labels);
    REQUIRE(reset);
    CHECK(scope->count() == 3);
    CHECK(scope->itemText(0) == QStringLiteral("All panes"));
    CHECK(scope->itemText(1) == QStringLiteral("Viewer 9, left pane"));

    scope->setCurrentIndex(1);  // the left pane only
    settle();
    CHECK_FALSE(reset->isVisible());
    labels->setChecked(false);
    settle();
    CHECK(seenOptions->hasOwn("sb.axes.labels", "test.p1"));
    CHECK_FALSE(seenOptions->flag("sb.axes.labels", "test.p1"));
    CHECK(seenOptions->flag("sb.axes.labels"));  // all panes: still on
    CHECK(app.menu("sb.axes.labels")->isChecked());
    CHECK(reset->isVisible());
    CHECK(labels->font().bold());  // its own value stands out

    scope->setCurrentIndex(2);  // the right pane follows all panes
    settle();
    CHECK(labels->isChecked());
    CHECK_FALSE(reset->isVisible());

    scope->setCurrentIndex(1);
    settle();
    reset->click();  // back to the all-panes value
    settle();
    CHECK_FALSE(seenOptions->hasOwn("sb.axes.labels", "test.p1"));
    CHECK(labels->isChecked());

    // A pane that goes away for good leaves the list, and the panel shows all panes.
    seenOptions->removePane("test.p1", true);
    settle();
    CHECK(scope->count() == 2);
    CHECK(scope->currentIndex() == 0);
}

TEST_CASE("Window > New viewer opens more viewers", "[app][viewer]") {
    App app;
    auto* more = app.menu("sb.shell.new.sb.viewer.main");
    REQUIRE(more);
    CHECK(more->text() == QStringLiteral("New viewer"));
    more->trigger();
    settle();
    CHECK(app.shell->dockIds().contains(QStringLiteral("sb.viewer.main.2")));
    CHECK(app.shell->openAnotherPanel(QStringLiteral("sb.viewer.main")) ==
          QStringLiteral("sb.viewer.main.3"));
    auto* second = app.shell->panelWidget(QStringLiteral("sb.viewer.main.2"));
    REQUIRE(second);
    CHECK(second->objectName() == QStringLiteral("sb.viewer.panel"));
    // The feature tree is one of a kind.
    CHECK(app.shell->openAnotherPanel(QStringLiteral("sb.featuretree.panel")).isEmpty());
    CHECK_FALSE(app.menu("sb.shell.new.sb.featuretree.panel"));
}

TEST_CASE("the viewer shows finished bodies, and picked used-up steps see-through", "[app][viewer]") {
    App app;
    auto& docs = app.host.documents();
    const DocId doc = app.shell->activeDesign();
    REQUIRE(docs.run(doc, "feature.add_box", {{"size", kernel::Vec3{20, 20, 20}}}).empty());
    REQUIRE(docs.run(doc, "feature.add_cylinder", {{"radius", 4.0}, {"height", 30.0}}).empty());
    const auto box = app.doc().featureAt(0).id();
    const auto cyl = app.doc().featureAt(1).id();
    REQUIRE(docs.run(doc, "feature.add_boolean", {{"operation", std::string("cut")}, {"a", box}, {"b", cyl}})
                .empty());
    const auto cut = app.doc().featureAt(2).id();

    app.host.selection().clear();
    auto scene = plugins::viewerScene(docs, app.host.selection());
    REQUIRE(scene.bodies.size() == 1);
    CHECK(scene.bodies[0].feature == cut);
    CHECK_FALSE(scene.bodies[0].ghost);
    CHECK(scene.selected.empty());

    app.host.selection().set(doc, {cyl, cut});
    scene = plugins::viewerScene(docs, app.host.selection());
    REQUIRE(scene.bodies.size() == 2);
    CHECK(scene.bodies[1].feature == cyl);
    CHECK(scene.bodies[1].ghost);
    CHECK(scene.selected == std::vector{cyl, cut});
}

TEST_CASE("a body kept for reference is drawn see-through and marked in the tree, and Export skips it",
          "[app][viewer][reference]") {
    App app;
    auto& docs = app.host.documents();
    const DocId doc = app.shell->activeDesign();
    REQUIRE(docs.run(doc, "feature.add_box", {{"size", kernel::Vec3{20, 20, 20}}}).empty());
    REQUIRE(docs.run(doc, "feature.add_cylinder",
                     {{"radius", 4.0}, {"height", 30.0}, {"base", kernel::Vec3{40, 0, 0}}})
                .empty());
    const auto box = app.doc().featureAt(0).id();
    const auto cyl = app.doc().featureAt(1).id();
    settle();

    // Model > Use for reference, on the picked cylinder.
    app.pickRows({1});
    app.click("sb.modeling.use_for_reference");
    CHECK(app.doc().find(cyl)->reference());
    app.host.selection().clear();
    auto scene = plugins::viewerScene(docs, app.host.selection());
    REQUIRE(scene.bodies.size() == 2);
    CHECK(scene.bodies[0].feature == box);
    CHECK_FALSE(scene.bodies[0].reference);
    CHECK(scene.bodies[1].feature == cyl);
    CHECK(scene.bodies[1].reference);
    CHECK_FALSE(scene.bodies[1].ghost);  // its faces can still be picked
    CHECK(app.tree()->topLevelItem(0)->text(2) == QStringLiteral("ok"));
    CHECK(app.tree()->topLevelItem(1)->text(2) == QStringLiteral("reference"));

    // Export writes the one body: the cylinder isn't one.
    const QString stl = app.dir.filePath(QStringLiteral("box.stl"));
    REQUIRE(app.shell->exportDesign(stl.toStdWString()).empty());

    // Make a body puts it back.
    app.pickRows({1});
    app.click("sb.modeling.make_body");
    CHECK_FALSE(app.doc().find(cyl)->reference());
    CHECK(app.tree()->topLevelItem(1)->text(2) == QStringLiteral("ok"));
}

TEST_CASE("Make Parts from Bodies opens a new assembly with a part for each body",
          "[app][parts_from_bodies]") {
    App app;
    auto& docs = app.host.documents();
    const DocId toy = app.shell->activeDesign();
    auto* action = app.shell->action("sb.modeling.parts_from_bodies");
    REQUIRE(action);
    REQUIRE(
        docs.run(toy, "feature.add_box", {{"size", kernel::Vec3{80, 40, 10}}, {"name", std::string("Body")}})
            .empty());
    settle();
    CHECK_FALSE(action->isEnabled());  // one body: nothing to split
    REQUIRE(docs.run(toy, "feature.add_cylinder",
                     {{"radius", 12.0},
                      {"height", 6.0},
                      {"base", kernel::Vec3{10, 0, 12}},
                      {"axis", kernel::Vec3{0, -1, 0}},
                      {"name", std::string("Wheel")}})
                .empty());
    const auto wheel = app.doc().featureAt(1).id();
    REQUIRE(
        docs.run(toy, "feature.add_move", {{"body", wheel}, {"copy", true}, {"by", kernel::Vec3{60, 0, 0}}})
            .empty());
    settle();
    REQUIRE(action->isEnabled());

    action->trigger();
    settle();
    const DocId car = app.shell->activeDesign();
    REQUIRE(car != toy);
    const auto& assembly = *docs.find(car);
    CHECK(assembly.name() == "Untitled assembly");
    REQUIRE(assembly.kind() == model::DocKind::Assembly);
    CHECK(assembly.parts().size() == 2);
    REQUIRE(assembly.components().size() == 3);
    CHECK(assembly.components()[0].name == "Body 1");
    CHECK(assembly.components()[2].name == "Wheel 2");
    CHECK(assembly.components()[2].placement.origin.x == Approx(60));
    CHECK(designTabs(app)->count() == 2);
    CHECK(designTabs(app)
              ->tabText(designTabs(app)->currentIndex())
              .startsWith(QStringLiteral("Untitled assembly")));
    CHECK(docs.find(toy)->featureCount() == 3);  // the part isn't changed
    CHECK_FALSE(action->isEnabled());            // an assembly has no bodies of its own
    // Undo in the new assembly leaves it empty.
    REQUIRE(docs.undo(car));
    CHECK(docs.find(car)->components().empty());

    // With bodies picked, just those.
    docs.setActive(toy);
    settle();
    app.host.selection().set(toy, {wheel});
    action->trigger();
    settle();
    const auto& wheels = *docs.find(app.shell->activeDesign());
    REQUIRE(wheels.parts().size() == 1);
    CHECK(wheels.parts().front()->name() == "Wheel");
    CHECK(wheels.components().size() == 1);  // its copy wasn't picked
}

TEST_CASE("Properties shows a body's material, mass and cost, and picks a material", "[app][material]") {
    App app;
    app.click("sb.modeling.box");  // a 20 mm cube: 8 cm^3
    auto* material = app.field<QComboBox>("material");
    REQUIRE(material);
    CHECK(material->currentText() == QStringLiteral("Default: PLA"));
    CHECK(app.field<QLabel>("volume")->text() == QStringLiteral("8000.00 mm³"));
    CHECK(app.field<QLabel>("mass")->text() == QStringLiteral("9.92 g (weighs 0.097 N)"));
    CHECK(app.field<QLabel>("cost")->text() == QStringLiteral("about $0.20"));
    CHECK(app.field<QLabel>("materialinfo")->text().startsWith(QStringLiteral("PLA: density 1.24 g/cm³")));

    // Pick aluminum, as a student would from the list.
    const int at = material->findText(QStringLiteral("Aluminum 6061"));
    REQUIRE(at > 0);
    material->setCurrentIndex(at);
    emit material->activated(at);
    settle();
    const auto id = app.doc().featureAt(0).id();
    CHECK(app.doc().materialOf(id).key == "aluminum_6061");
    CHECK(app.field<QComboBox>("material")->currentText() == QStringLiteral("Aluminum 6061"));
    CHECK(app.field<QLabel>("mass")->text() == QStringLiteral("21.60 g (weighs 0.212 N)"));
    CHECK(app.shell->undoAction()->text() == QStringLiteral("Undo Make Box1 Aluminum 6061"));

    // The viewer draws it in aluminum's color.
    const auto scene = plugins::viewerScene(app.host.documents(), app.host.selection());
    REQUIRE(scene.bodies.size() == 1);
    CHECK(scene.bodies[0].color == view::Rgb{196, 200, 206});

    app.shell->undoAction()->trigger();
    settle();
    CHECK(app.field<QComboBox>("material")->currentText() == QStringLiteral("Default: PLA"));
}

TEST_CASE("a cut shows which body its material comes from", "[app][material]") {
    App app;
    auto& docs = app.host.documents();
    const DocId doc = app.shell->activeDesign();
    REQUIRE(
        docs.run(doc, "feature.add_box", {{"size", kernel::Vec3{20, 20, 20}}, {"name", std::string("Plate")}})
            .empty());
    REQUIRE(docs.run(doc, "feature.add_cylinder", {{"radius", 4.0}, {"height", 30.0}}).empty());
    const auto plate = app.doc().featureAt(0).id();
    const auto cyl = app.doc().featureAt(1).id();
    REQUIRE(docs.run(doc, "feature.set_material", {{"feature", plate}, {"material", std::string("oak")}})
                .empty());
    REQUIRE(
        docs.run(doc, "feature.add_boolean", {{"operation", std::string("cut")}, {"a", plate}, {"b", cyl}})
            .empty());
    app.host.selection().set(doc, {app.doc().featureAt(2).id()});
    settle();
    CHECK(app.field<QComboBox>("material")->currentText() == QStringLiteral("Same as Plate: Oak (red)"));
}

TEST_CASE("a plugin's check-mark item in a View submenu changes its setting", "[app][settings]") {
    App app;
    auto* a = app.shell->action("test.units.inches");
    REQUIRE(a);
    CHECK(a->isCheckable());
    CHECK_FALSE(a->isChecked());
    CHECK(a->isEnabled());
    // It's in the View tab's Units panel ("View/Units").
    auto* units = app.shell->findChild<QMenu*>(QStringLiteral("sb.ribbon.view.units.menu"));
    REQUIRE(units);
    CHECK(units->actions().contains(a));

    a->trigger();
    settle();
    CHECK(a->isChecked());
    CHECK(a->text() == QStringLiteral("Inches (on)"));
    CHECK(app.settings.value(QStringLiteral("plugins/test.units/inches")).toString() ==
          QStringLiteral("true"));

    // A change made somewhere else (another panel, a script) shows as soon as
    // SketchBillet hears about it.
    app.pluginSettings.write("plugins/test.units/inches", "false");
    app.host.events().publish(plugin::SettingChanged{"test.units", "inches"});
    CHECK_FALSE(a->isChecked());
    CHECK(a->text() == QStringLiteral("Inches"));
}

TEST_CASE("a plugin's status-bar item shows, and its setting lasts between runs", "[app][settings]") {
    App app;
    auto* label = app.shell->statusBar()->findChild<QLabel*>(QStringLiteral("test.units.status"));
    REQUIRE(label);
    CHECK(label->text() == QStringLiteral("mm"));
    app.click("test.units.inches");
    app.open();  // a new window, as on the next run
    label = app.shell->statusBar()->findChild<QLabel*>(QStringLiteral("test.units.status"));
    REQUIRE(label);
    CHECK(label->text() == QStringLiteral("in"));
    CHECK(app.shell->action("test.units.inches")->isChecked());
}

TEST_CASE("a plugin item is enabled by its own rule, and updates on ActionsChanged", "[app][settings]") {
    tapeReady = false;
    App app;
    auto* a = app.shell->action("test.units.measure");
    REQUIRE(a);
    CHECK_FALSE(a->isEnabled());
    CHECK_FALSE(app.shell->button("test.units.measure")->isEnabled());
    tapeReady = true;
    app.host.events().publish(plugin::ActionsChanged{});
    CHECK(a->isEnabled());
    CHECK(app.shell->button("test.units.measure")->isEnabled());  // the button follows it
    tapeReady = false;
    app.host.events().publish(plugin::ActionsChanged{});
    CHECK_FALSE(a->isEnabled());
    // A rule that throws just leaves the item grey.
    CHECK_FALSE(app.shell->action("test.units.broken_rule")->isEnabled());
}

TEST_CASE("a plugin action that fails says so, without closing SketchBillet", "[app][settings]") {
    App app;
    app.click("test.units.oops");
    auto* problems = app.shell->findChild<QLabel*>(QStringLiteral("sb.shell.problems"));
    REQUIRE(problems);
    CHECK(problems->text().contains(QStringLiteral("Oops stopped with an error")));
}

TEST_CASE("Fillet: click it, pick edges, click it again; Chamfer the same", "[app][fillet]") {
    App app;
    const auto doc = app.shell->activeDesign();
    auto& docs = app.host.documents();
    REQUIRE(docs.run(doc, "feature.add_box", {{"size", kernel::Vec3{40, 20, 10}}}).empty());
    REQUIRE(docs.run(doc, "feature.add_box",
                     {{"corner", kernel::Vec3{60, 0, 0}}, {"size", kernel::Vec3{10, 10, 10}}})
                .empty());
    settle();
    const auto box = app.doc().featureAt(0).id(), other = app.doc().featureAt(1).id();
    auto& sel = app.host.selection();

    // Nothing picked: the first click starts picking edges, and says what to do.
    app.click("sb.modeling.fillet");
    CHECK(sel.pickMode() == plugin::PickMode::Edges);
    CHECK(app.menu("sb.modeling.pick_edges")->isChecked());
    CHECK(app.shell->statusBar()->currentMessage().contains(QStringLiteral("Click the edges for Fillet")));
    CHECK(app.doc().featureCount() == 2);

    // Pick two of the box's edges (as clicking them in the viewer does), then Fillet.
    // (Each rebuild replaces the last one's results, so they're looked up each time.)
    const auto edgeAt = [&](kernel::Vec3 p) {
        const auto* r = docs.lastRebuild(doc)->result(box);
        REQUIRE(r->names);
        for (std::size_t i = 0; i < r->names->elements.edges.size(); ++i) {
            const auto& c = r->names->elements.edges[i].center;
            if (std::abs(c.x - p.x) < 1e-9 && std::abs(c.y - p.y) < 1e-9 && std::abs(c.z - p.z) < 1e-9)
                return plugin::PickedElement{
                    box, model::referTo(*r->names, kernel::TopoKind::Edge, static_cast<int>(i))};
        }
        FAIL("no edge there");
        return plugin::PickedElement{};
    };
    sel.setElements(doc, {edgeAt({20, 0, 10}), edgeAt({20, 20, 10})});
    settle();
    CHECK(sel.elements().size() == 2);
    CHECK(app.properties()->findChild<QLabel*>(QStringLiteral("sb.properties.title"))->text() ==
          QStringLiteral("2 edges of Box1 picked"));
    app.click("sb.modeling.fillet");
    REQUIRE(app.doc().featureCount() == 3);
    const auto& fillet = static_cast<const model::FilletFeature&>(app.doc().featureAt(2));
    CHECK(fillet.name() == "Fillet1");
    CHECK(fillet.body() == box);
    CHECK(fillet.edges().size() == 2);
    CHECK(fillet.size() == 1.0);
    // The new step is picked, so Properties shows its radius; picking is back to bodies.
    CHECK(sel.features() == std::vector{fillet.id()});
    CHECK(sel.pickMode() == plugin::PickMode::Bodies);
    REQUIRE(app.field<QDoubleSpinBox>("radius"));
    CHECK(app.field<QDoubleSpinBox>("radius")->value() == 1.0);
    CHECK(app.field<QLabel>("edges")->text() == QStringLiteral("2"));
    CHECK(docs.lastRebuild(doc)->result(fillet.id())->status == model::FeatureStatus::Ok);

    // Edges on two different bodies can't be rounded in one step.
    app.menu("sb.modeling.pick_edges")->trigger();
    settle();
    REQUIRE(sel.pickMode() == plugin::PickMode::Edges);
    const auto otherEdge = [&] {
        return plugin::PickedElement{
            other, model::referTo(*docs.lastRebuild(doc)->result(other)->names, kernel::TopoKind::Edge, 0)};
    };
    sel.setElements(doc, {edgeAt({20, 0, 10}), otherEdge()});
    settle();
    CHECK_FALSE(app.shell->action("sb.modeling.fillet")->isEnabled());
    CHECK_FALSE(app.shell->action("sb.modeling.chamfer")->isEnabled());

    // Picking bodies again forgets the edges.
    app.menu("sb.modeling.pick_edges")->trigger();
    settle();
    CHECK(sel.pickMode() == plugin::PickMode::Bodies);
    CHECK(sel.elements().empty());

    // Chamfer the other box's edge.
    app.menu("sb.modeling.pick_edges")->trigger();
    sel.setElements(doc, {otherEdge()});
    settle();
    app.click("sb.modeling.chamfer");
    REQUIRE(app.doc().featureCount() == 4);
    CHECK(app.doc().featureAt(3).type() == model::FeatureType::Chamfer);
    REQUIRE(app.field<QDoubleSpinBox>("distance"));
    CHECK(docs.lastRebuild(doc)->result(app.doc().featureAt(3).id())->status == model::FeatureStatus::Ok);
}

TEST_CASE("Shell: click it, pick faces, click it again; Properties changes the thickness", "[app][shell]") {
    App app;
    const auto doc = app.shell->activeDesign();
    auto& docs = app.host.documents();
    REQUIRE(docs.run(doc, "feature.add_box", {{"size", kernel::Vec3{40, 30, 20}}}).empty());
    settle();
    const auto box = app.doc().featureAt(0).id();
    auto& sel = app.host.selection();

    // Nothing picked: the first click starts picking faces, and says what to do.
    app.click("sb.modeling.shell");
    CHECK(sel.pickMode() == plugin::PickMode::Faces);
    CHECK(app.shell->statusBar()->currentMessage().contains(QStringLiteral("Click the faces for Shell")));
    CHECK(app.doc().featureCount() == 1);

    // Pick the top (as clicking it in the viewer does), then Shell.
    const auto* r = docs.lastRebuild(doc)->result(box);
    REQUIRE(r->names);
    int top = -1;
    for (std::size_t i = 0; i < r->names->elements.faces.size(); ++i)
        if (r->names->elements.faces[i].direction.z > 0.999) top = static_cast<int>(i);
    REQUIRE(top >= 0);
    sel.setElements(doc,
                    {plugin::PickedElement{box, model::referTo(*r->names, kernel::TopoKind::Face, top)}});
    settle();
    app.click("sb.modeling.shell");
    REQUIRE(app.doc().featureCount() == 2);
    const auto& shell = static_cast<const model::ShellFeature&>(app.doc().featureAt(1));
    CHECK(shell.name() == "Shell1");
    CHECK(shell.body() == box);
    CHECK(shell.faces().size() == 1);
    CHECK(shell.thickness() == 2.0);
    CHECK(sel.features() == std::vector{shell.id()});
    CHECK(sel.pickMode() == plugin::PickMode::Bodies);
    CHECK(docs.lastRebuild(doc)->result(shell.id())->status == model::FeatureStatus::Ok);

    // Properties: its body, how many faces are open, and the thickness to change.
    CHECK(app.field<QLabel>("body")->text() == QStringLiteral("Box1"));
    CHECK(app.field<QLabel>("faces")->text() == QStringLiteral("1"));
    auto* thickness = app.field<QDoubleSpinBox>("thickness");
    REQUIRE(thickness);
    CHECK(thickness->value() == 2.0);
    thickness->setValue(4.0);
    emit thickness->editingFinished();
    settle();
    CHECK(static_cast<const model::ShellFeature&>(app.doc().featureAt(1)).thickness() == 4.0);
    CHECK(app.shell->button("sb.modeling.shell") != nullptr);
}

TEST_CASE("Properties: an Extrude's taper slopes its sides", "[app][taper]") {
    App app;
    const auto doc = app.shell->activeDesign();
    auto& docs = app.host.documents();
    REQUIRE(docs.run(doc, "feature.add_sketch", {{"plane", std::string("xy")}}).empty());
    const auto sketch = app.doc().featureAt(0).id();
    REQUIRE(docs.run(doc, "sketch.add_rectangle",
                     {{"sketch", sketch}, {"from", sketch::Point2{-10, -10}}, {"to", sketch::Point2{10, 10}}})
                .empty());
    REQUIRE(docs.run(doc, "feature.add_extrude", {{"sketch", sketch}, {"distance", 10.0}}).empty());
    settle();
    const auto id = app.doc().featureAt(1).id();
    app.pickRows({1});
    const auto volume = [&] { return docs.kernel()->massProps(*docs.lastRebuild(doc)->shapeOf(id)).volume; };
    CHECK(volume() == Approx(4000));
    auto* taper = app.field<QDoubleSpinBox>("taper");
    REQUIRE(taper);
    CHECK(taper->value() == Approx(0));
    taper->setValue(5);
    settle();
    CHECK(static_cast<const model::ExtrudeFeature&>(app.doc().featureAt(1)).taper() ==
          Approx(5 * std::numbers::pi / 180));
    // A frustum: 20 mm square at the bottom, 20 - 20 tan 5 degrees at the top.
    const double top = 20 - 20 * std::tan(5 * std::numbers::pi / 180);
    CHECK(volume() == Approx(10.0 / 3 * (400 + top * top + 20 * top)).epsilon(1e-9));
}

TEST_CASE("Thread: pick a rod's round face, click it; Properties shows the size and changes the fit",
          "[app][thread]") {
    App app;
    const auto doc = app.shell->activeDesign();
    auto& docs = app.host.documents();
    REQUIRE(docs.run(doc, "feature.add_cylinder", {{"radius", 3.0}, {"height", 6.0}}).empty());
    settle();
    const auto rod = app.doc().featureAt(0).id();
    const auto* r = docs.lastRebuild(doc)->result(rod);
    REQUIRE(r->names);
    std::vector<plugin::PickedElement> side;
    for (std::size_t i = 0; i < r->names->elements.faces.size(); ++i)
        if (r->names->elements.faces[i].geom == kernel::GeomKind::Cylinder)
            side.push_back({rod, model::referTo(*r->names, kernel::TopoKind::Face, static_cast<int>(i))});
    REQUIRE(side.size() == 1);
    app.host.selection().setElements(doc, side);
    settle();
    app.click("sb.modeling.thread");
    REQUIRE(app.doc().featureCount() == 2);
    const auto id = app.doc().featureAt(1).id();
    CHECK(app.doc().featureAt(1).name() == "Thread1");
    const auto volume = [&] { return docs.kernel()->massProps(*docs.lastRebuild(doc)->shapeOf(id)).volume; };
    const double fitted = volume();
    CHECK(fitted < std::numbers::pi * 2.8 * 2.8 * 6);  // turned down by the fit, and grooved

    CHECK(app.field<QLabel>("body")->text() == QStringLiteral("Cylinder1"));
    CHECK(app.field<QComboBox>("size")->currentText() == QStringLiteral("M6 (1 mm a turn)"));
    CHECK(app.field<QComboBox>("hand")->currentIndex() == 0);
    auto* fit = app.field<QDoubleSpinBox>("fit");
    REQUIRE(fit);
    CHECK(fit->value() == Approx(0.2));
    fit->setValue(0);
    settle();
    CHECK(static_cast<const model::ThreadFeature&>(app.doc().featureAt(1)).fit() == 0);
    const double iso = volume();
    CHECK(iso > fitted);
    // Square: a groove half the pitch wide and deep, 0.25 pitch^2 across, less than
    // ISO's trapezoid (about 0.30): more is left.
    auto* shape = app.field<QComboBox>("profile");
    REQUIRE(shape);
    CHECK(shape->currentText() == QStringLiteral("ISO (like a store-bought screw)"));
    const int square = shape->findData(static_cast<int>(kernel::ThreadProfile::Square));
    shape->setCurrentIndex(square);
    emit shape->activated(square);
    settle();
    CHECK(static_cast<const model::ThreadFeature&>(app.doc().featureAt(1)).profile() ==
          kernel::ThreadProfile::Square);
    CHECK(volume() > iso);
}

TEST_CASE("Draft: pick a box's sides, click it; Properties changes the angle and pull", "[app][draft]") {
    App app;
    const auto doc = app.shell->activeDesign();
    auto& docs = app.host.documents();
    REQUIRE(docs.run(doc, "feature.add_box", {{"size", kernel::Vec3{40, 40, 20}}}).empty());
    settle();
    const auto box = app.doc().featureAt(0).id();
    auto& sel = app.host.selection();

    // Nothing picked: the first click starts picking faces.
    app.click("sb.modeling.draft");
    CHECK(sel.pickMode() == plugin::PickMode::Faces);
    CHECK(app.doc().featureCount() == 1);

    // Pick the four sides (as clicking them in the viewer does), then Draft.
    const auto* r = docs.lastRebuild(doc)->result(box);
    REQUIRE(r->names);
    std::vector<plugin::PickedElement> sides;
    for (std::size_t i = 0; i < r->names->elements.faces.size(); ++i)
        if (std::abs(r->names->elements.faces[i].direction.z) < 1e-9)
            sides.push_back({box, model::referTo(*r->names, kernel::TopoKind::Face, static_cast<int>(i))});
    REQUIRE(sides.size() == 4);
    sel.setElements(doc, sides);
    settle();
    app.click("sb.modeling.draft");
    REQUIRE(app.doc().featureCount() == 2);
    const auto id = app.doc().featureAt(1).id();
    const auto& draft = static_cast<const model::DraftFeature&>(app.doc().featureAt(1));
    CHECK(draft.name() == "Draft1");
    CHECK(draft.faces().size() == 4);
    const auto volume = [&] { return docs.kernel()->massProps(*docs.lastRebuild(doc)->shapeOf(id)).volume; };
    const auto frustum = [](double degrees) {
        const double top = 40 - 40 * std::tan(degrees * std::numbers::pi / 180);
        return 20.0 / 3 * (1600 + top * top + 40 * top);
    };
    CHECK(volume() == Approx(frustum(3)).epsilon(1e-9));

    // Properties: its body, how many faces, the angle in degrees, the pull and the neutral face.
    CHECK(app.field<QLabel>("body")->text() == QStringLiteral("Box1"));
    CHECK(app.field<QLabel>("faces")->text() == QStringLiteral("4"));
    CHECK(app.field<QLabel>("neutral")->text() == QStringLiteral("The one facing most against the pull"));
    auto* angle = app.field<QDoubleSpinBox>("angle");
    REQUIRE(angle);
    CHECK(angle->value() == Approx(3));
    angle->setValue(1.5);
    settle();
    CHECK(volume() == Approx(frustum(1.5)).epsilon(1e-9));
    auto* pull = app.field<QComboBox>("pull");
    REQUIRE(pull);
    CHECK(pull->currentText() == QStringLiteral("Away from the neutral face, or up"));
    // Pulled down instead: the faces keep their place at the top, which now faces
    // most against the pull, and the bottom gets smaller: the same volume.
    const int downAt = pull->findData(static_cast<int>(model::DraftPull::NegZ));
    pull->setCurrentIndex(downAt);
    emit pull->activated(downAt);
    settle();
    CHECK(static_cast<const model::DraftFeature&>(app.doc().featureAt(1)).pull() == model::DraftPull::NegZ);
    CHECK(volume() == Approx(frustum(1.5)).epsilon(1e-9));
    CHECK(docs.kernel()->bounds(*docs.lastRebuild(doc)->shapeOf(id)).max.z == Approx(20));
}

TEST_CASE("Properties: a number's box takes a formula, shows it while typing, and a number replaces it",
          "[app][properties][formula]") {
    App app;
    const auto doc = app.shell->activeDesign();
    auto& docs = app.host.documents();
    REQUIRE(docs.run(doc, "parameter.set", {{"name", std::string("wall")}, {"value", std::string("3 mm")}})
                .empty());
    REQUIRE(docs.run(doc, "parameter.set", {{"name", std::string("lean")}, {"value", std::string("30 deg")}})
                .empty());
    REQUIRE(docs.run(doc, "feature.add_box", {{"size", kernel::Vec3{40, 30, 20}}}).empty());
    settle();
    const auto box = app.doc().featureAt(0).id();
    app.host.selection().set(doc, {box});
    settle();
    auto field = [&](const char* name) {
        return dynamic_cast<ui::FormulaBox*>(app.field<QDoubleSpinBox>(name));
    };
    auto step = [&]() -> const model::Feature& { return app.doc().featureAt(0); };
    REQUIRE(field("size.z"));
    CHECK(field("size.z")->takesFormulas());
    CHECK(field("size.z")->formula().isEmpty());

    // A formula: the height is 4 walls, and follows the parameter.
    field("size.z")->type(QStringLiteral("wall * 4"));
    settle();
    CHECK(step().formula("size_z") == "wall * 4");
    CHECK(*step().number("size_z") == Approx(12));
    CHECK(field("size.z")->value() == Approx(12));
    CHECK(field("size.z")->formula() == QStringLiteral("wall * 4"));
    CHECK(field("size.x")->formula().isEmpty());  // the others keep theirs
    REQUIRE(docs.run(doc, "parameter.set", {{"name", std::string("wall")}, {"value", std::string("5 mm")}})
                .empty());
    settle();
    CHECK(field("size.z")->value() == Approx(20));

    // Clicking in shows the formula, without the "z" and the unit; clicking out puts the number back.
    // (A change would empty Redo, so Redo still being there shows nothing was changed.)
    app.shell->undoAction()->trigger();  // wall back to 3 mm
    settle();
    REQUIRE(app.doc().canRedo());
    QFocusEvent in(QEvent::FocusIn, Qt::MouseFocusReason), out(QEvent::FocusOut, Qt::MouseFocusReason);
    QApplication::sendEvent(field("size.z"), &in);
    CHECK(field("size.z")->text() == QStringLiteral("wall * 4"));
    QApplication::sendEvent(field("size.z"), &out);
    settle();
    CHECK(field("size.z")->text() == QStringLiteral("z 12.00"));
    field("size.z")->type(field("size.z")->formula());  // Enter on the box as it is
    settle();
    CHECK(step().formula("size_z") == "wall * 4");
    CHECK(app.doc().canRedo());

    // The formula is one undo step.
    app.shell->undoAction()->trigger();
    settle();
    CHECK(step().formula("size_z").empty());
    CHECK(field("size.z")->value() == Approx(20));
    CHECK(field("size.z")->formula().isEmpty());
    app.shell->redoAction()->trigger();
    settle();
    CHECK(field("size.z")->formula() == QStringLiteral("wall * 4"));

    // A number typed over a formula replaces it.
    field("size.z")->type(QStringLiteral("15"));
    settle();
    CHECK(step().formula("size_z").empty());
    CHECK(*step().number("size_z") == Approx(15));
    CHECK(field("size.z")->formula().isEmpty());

    // A length in another unit is just a number.
    field("size.x")->type(QStringLiteral("2 in"));
    settle();
    CHECK(step().formula("size_x").empty());
    CHECK(*step().number("size_x") == Approx(50.8));

    // The wrong kind of value says why, and changes nothing.
    field("size.y")->type(QStringLiteral("wall * wall"));
    settle();
    REQUIRE_FALSE(app.shell->lastProblems().empty());
    CHECK(app.shell->lastProblems()[0].message.find("area") != std::string::npos);
    CHECK(*step().number("size_y") == Approx(30));
    CHECK(field("size.y")->formula().isEmpty());

    // Typed key by key: the box keeps its "y" and unit for a number, and drops them at
    // the first letter of a formula, so what's typed is the whole formula.
    auto keys = [&](ui::FormulaBox* w, const QString& text) {
        for (const QChar c : text) {
            QKeyEvent press(QEvent::KeyPress, 0, Qt::NoModifier, QString(c));
            QApplication::sendEvent(w, &press);
        }
    };
    auto enter = [&](ui::FormulaBox* w) {
        QKeyEvent press(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(w, &press);
        settle();
    };
    field("size.y")->selectAll();
    keys(field("size.y"), QStringLiteral("4"));
    CHECK(field("size.y")->text() == QStringLiteral("y 4"));
    field("size.y")->selectAll();
    keys(field("size.y"), QStringLiteral("wall + 2 mm"));
    CHECK(field("size.y")->text() == QStringLiteral("wall + 2 mm"));
    enter(field("size.y"));
    CHECK(step().formula("size_y") == "wall + 2 mm");
    CHECK(*step().number("size_y") == Approx(5));
    CHECK(field("size.y")->formula() == QStringLiteral("wall + 2 mm"));

    // An angle takes one too: a Move's turn.
    REQUIRE(docs.run(doc, "feature.add_move", {{"body", box}, {"turn", 10.0}}).empty());
    settle();
    app.host.selection().set(doc, {app.doc().featureAt(1).id()});
    settle();
    REQUIRE(field("turn"));
    field("turn")->type(QStringLiteral("lean * 2"));
    settle();
    CHECK(app.doc().featureAt(1).formula("angle") == "lean * 2");
    CHECK(field("turn")->value() == Approx(60));
    CHECK(field("turn")->formula() == QStringLiteral("lean * 2"));
}

TEST_CASE("Change edges: pick a fillet's edges again on its body, then Done or Cancel", "[app][fillet]") {
    App app;
    const auto doc = app.shell->activeDesign();
    auto& docs = app.host.documents();
    auto& sel = app.host.selection();
    REQUIRE(docs.run(doc, "feature.add_box", {{"size", kernel::Vec3{40, 20, 10}}}).empty());
    settle();
    const auto box = app.doc().featureAt(0).id();
    const auto edgeAt = [&](kernel::Vec3 p) {
        const auto* r = docs.lastRebuild(doc)->result(box);
        REQUIRE(r->names);
        for (std::size_t i = 0; i < r->names->elements.edges.size(); ++i) {
            const auto& c = r->names->elements.edges[i].center;
            if (std::abs(c.x - p.x) < 1e-9 && std::abs(c.y - p.y) < 1e-9 && std::abs(c.z - p.z) < 1e-9)
                return model::referTo(*r->names, kernel::TopoKind::Edge, static_cast<int>(i));
        }
        FAIL("no edge there");
        return model::GeometryRef{};
    };
    REQUIRE(docs.run(doc, "feature.add_fillet",
                     {{"body", box}, {"edges", std::vector{edgeAt({20, 0, 10})}}, {"radius", 1.0}})
                .empty());
    settle();
    const auto fillet = app.doc().featureAt(1).id();
    const auto edgesOf = [&] {
        return static_cast<const model::FilletFeature&>(*app.doc().find(fillet)).edges();
    };
    auto* change = app.shell->action("sb.properties.change_edges");
    REQUIRE(change);
    CHECK_FALSE(change->isEnabled());  // nothing picked

    // Pick Fillet1: Properties has a Change edges button next to its edges.
    sel.set(doc, {fillet});
    settle();
    CHECK(change->isEnabled());
    auto* button = app.properties()->findChild<QPushButton*>(QStringLiteral("changeedges"));
    REQUIRE(button);
    button->click();
    settle();

    // Picking edges, on the box alone, as it was before the fillet.
    CHECK(sel.pickMode() == plugin::PickMode::Edges);
    CHECK(sel.pickOnly() == box);
    const auto scene = plugins::viewerScene(docs, sel);
    REQUIRE(scene.bodies.size() == 1);
    CHECK(scene.bodies[0].feature == box);
    CHECK(app.shell->statusBar()->currentMessage().contains(QStringLiteral("Click the edges for Fillet1")));
    const auto title = [&] {
        return app.properties()->findChild<QLabel*>(QStringLiteral("sb.properties.title"))->text();
    };
    CHECK(title() == QStringLiteral("Changing the edges of Fillet1"));
    auto* done = app.properties()->findChild<QPushButton*>(QStringLiteral("edgesdone"));
    REQUIRE(done);
    CHECK(done->isVisible());
    CHECK_FALSE(done->isEnabled());  // no edges picked yet

    // Two edges, then Done: the fillet rounds both, in one undo step.
    sel.setElements(doc, {plugin::PickedElement{box, edgeAt({20, 0, 10})},
                          plugin::PickedElement{box, edgeAt({20, 20, 10})}});
    settle();
    CHECK(done->isEnabled());
    CHECK(app.properties()->findChild<QLabel*>(QStringLiteral("sb.properties.status"))->text() ==
          QStringLiteral("2 edges picked."));
    done->click();
    settle();
    CHECK(edgesOf().size() == 2);
    CHECK(sel.pickMode() == plugin::PickMode::Bodies);
    CHECK(sel.pickOnly().isNil());
    CHECK(sel.features() == std::vector{fillet});
    CHECK_FALSE(done->isVisible());
    CHECK(app.field<QLabel>("edges")->text() == QStringLiteral("2"));
    CHECK(docs.lastRebuild(doc)->result(fillet)->status == model::FeatureStatus::Ok);
    CHECK(app.shell->undoAction()->text() == QStringLiteral("Undo Pick edges of Fillet1"));
    app.shell->undoAction()->trigger();
    settle();
    CHECK(edgesOf().size() == 1);

    // Modify > Change edges does the same; Cancel changes nothing.
    sel.set(doc, {fillet});
    settle();
    change->trigger();
    settle();
    REQUIRE(sel.pickOnly() == box);
    sel.setElements(doc, {plugin::PickedElement{box, edgeAt({20, 20, 10})}});
    settle();
    app.properties()->findChild<QPushButton*>(QStringLiteral("edgescancel"))->click();
    settle();
    CHECK(edgesOf().size() == 1);
    CHECK(sel.pickMode() == plugin::PickMode::Bodies);
    CHECK(sel.features() == std::vector{fillet});

    // Leaving edge picking another way (Edit > Pick edges) stops changing too.
    change->trigger();
    settle();
    app.menu("sb.modeling.pick_edges")->trigger();
    settle();
    CHECK(sel.pickMode() == plugin::PickMode::Bodies);
    CHECK(sel.pickOnly().isNil());
    CHECK(title() != QStringLiteral("Changing the edges of Fillet1"));
}

TEST_CASE("New sketch shows the three planes to click, or takes a flat face", "[app][sketch][planes]") {
    App app;
    auto* flat = app.flat();
    REQUIRE(flat);
    auto* viewer = seenViewer;  // the App loads gridClient, which keeps it
    REQUIRE(viewer);
    auto& sel = app.host.selection();
    // Where to click a plane in the flat view, seen from above: the middle of XY's
    // square, or on XZ's line (standing up, it's seen edge on).
    const QPointF origin = flat->toScreen({0, 0, 0});
    auto clickScreen = [&](QPointF p) {
        for (auto type : {QEvent::MouseMove, QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            const auto button = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
            const auto held = type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton;
            QMouseEvent e(type, p, flat->mapToGlobal(p), button, held, Qt::NoModifier);
            QApplication::sendEvent(flat, &e);
        }
        settle();
    };
    auto newSketch = [&] {
        app.click("sb.sketcher.new");
        settle();
    };

    newSketch();
    CHECK(app.doc().featureCount() == 0);  // nothing yet: pick a plane first
    REQUIRE(viewer->choices().size() == 3);
    CHECK(viewer->choices()[0].label == "XY (ground)");
    CHECK(viewer->choices()[1].label == "XZ (front)");
    CHECK(viewer->choices()[2].label == "YZ (side)");
    CHECK(flat->choices().size() == 3);
    CHECK(app.shell->action("sb.sketcher.new")->isChecked());  // lit while choosing
    CHECK(sel.pickMode() == plugin::PickMode::Faces);          // a flat face works too
    CHECK(app.shell->statusBar()->currentMessage().contains(QStringLiteral("Click a plane to sketch on")));

    // XY: the sketch goes on the ground, and drawing starts.
    clickScreen(origin + QPointF(90, -90));
    REQUIRE(app.doc().featureCount() == 1);
    CHECK(static_cast<const model::SketchFeature&>(app.doc().featureAt(0)).plane() == model::SketchPlane::XY);
    CHECK(viewer->choices().empty());
    CHECK(flat->choices().empty());
    CHECK(sel.pickMode() == plugin::PickMode::Bodies);
    CHECK_FALSE(app.shell->action("sb.sketcher.new")->isChecked());
    CHECK(app.shell->action("sb.sketcher.finish")->isEnabled());  // editing it
    app.click("sb.sketcher.finish");

    // XZ, standing up: seen from above it's a line, and clicking on it works.
    newSketch();
    clickScreen(origin + QPointF(90, 0));
    REQUIRE(app.doc().featureCount() == 2);
    CHECK(static_cast<const model::SketchFeature&>(app.doc().featureAt(1)).plane() == model::SketchPlane::XZ);
    app.click("sb.sketcher.finish");

    // Whoever hears a click may change the choices straight away (New sketch takes
    // them away): the id it hears must still be the one clicked. (On Windows, the
    // XZ click above once started an XY sketch, from an id that was gone.)
    {
        view::FlatView probe;
        probe.resize(400, 400);
        probe.setChoices({{"xz", "", {0, 0, 0}, {1, 0, 0}, {0, 0, 1}, 16, 170, true, {}}});
        std::string heard;
        QObject::connect(&probe, &view::FlatView::choiceClicked, [&](const std::string& id) {
            probe.setChoices({{"other", "", {0, 0, 0}, {1, 0, 0}, {0, 1, 0}, 16, 170, true, {}}});
            heard = id;
        });
        const QPointF at = probe.toScreen({0, 0, 0}) + QPointF(90, 0);
        for (auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            QMouseEvent e(type, at, probe.mapToGlobal(at), Qt::LeftButton,
                          type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(&probe, &e);
        }
        CHECK(heard == "xz");
    }

    // Clicking away from every plane picks as usual, and the planes stay.
    newSketch();
    clickScreen(origin + QPointF(-120, 120));
    CHECK(app.doc().featureCount() == 2);
    CHECK(viewer->choices().size() == 3);
    // Escape stops, with nothing added.
    QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent(flat, &esc);
    settle();
    CHECK(viewer->choices().empty());
    CHECK(sel.pickMode() == plugin::PickMode::Bodies);
    CHECK(app.shell->statusBar()->currentMessage() == QStringLiteral("No new sketch."));
    CHECK(app.doc().featureCount() == 2);
    // Clicking New sketch again stops too.
    newSketch();
    newSketch();
    CHECK(viewer->choices().empty());

    // A flat face of a body, clicked while the planes show, gets the sketch.
    const auto doc = app.shell->activeDesign();
    auto& docs = app.host.documents();
    REQUIRE(docs.run(doc, "feature.add_box", {{"size", kernel::Vec3{40, 20, 10}}}).empty());
    settle();
    const auto box = app.doc().featureAt(2).id();
    const auto top = [&] {
        const auto& names = *docs.lastRebuild(doc)->result(box)->names;
        for (std::size_t i = 0; i < names.faces.size(); ++i) {
            const auto& f = names.elements.faces[i];
            if (f.geom == kernel::GeomKind::Plane && f.direction.z == 1)
                return plugin::PickedElement{box, model::referTo(names, kernel::TopoKind::Face, int(i))};
        }
        FAIL("no top face");
        return plugin::PickedElement{};
    }();
    newSketch();
    sel.setElements(doc, {top});  // as clicking the box's top does
    settle();
    REQUIRE(app.doc().featureCount() == 4);
    const auto& onTop = static_cast<const model::SketchFeature&>(app.doc().featureAt(3));
    REQUIRE(onTop.face());
    CHECK(onTop.face()->body == box);
    CHECK(viewer->choices().empty());
    app.click("sb.sketcher.finish");

    // With a flat face picked first, New sketch goes straight on it, as before.
    sel.setPickMode(plugin::PickMode::Faces);
    sel.setElements(doc, {top});
    settle();
    newSketch();
    REQUIRE(app.doc().featureCount() == 5);
    CHECK(viewer->choices().empty());
}

TEST_CASE("New sketch on a face: click it, pick a face, click it again; Move to a face",
          "[app][sketch][face]") {
    App app;
    const auto doc = app.shell->activeDesign();
    auto& docs = app.host.documents();
    REQUIRE(docs.run(doc, "feature.add_box", {{"size", kernel::Vec3{40, 20, 10}}}).empty());
    REQUIRE(docs.run(doc, "feature.add_cylinder",
                     {{"base", kernel::Vec3{60, 0, 0}}, {"radius", 5.0}, {"height", 10.0}})
                .empty());
    settle();
    const auto box = app.doc().featureAt(0).id(), pin = app.doc().featureAt(1).id();
    auto& sel = app.host.selection();
    // A face of a body, by which way it faces (or the curved one), as clicking it picks it.
    const auto faceOf = [&](const FeatureId& body, std::optional<kernel::Vec3> facing) {
        const auto& names = *docs.lastRebuild(doc)->result(body)->names;
        for (std::size_t i = 0; i < names.faces.size(); ++i) {
            const auto& f = names.elements.faces[i];
            const bool want = facing ? f.geom == kernel::GeomKind::Plane && f.direction.x == facing->x &&
                                           f.direction.y == facing->y && f.direction.z == facing->z
                                     : f.geom == kernel::GeomKind::Cylinder;
            if (want)
                return plugin::PickedElement{body, model::referTo(names, kernel::TopoKind::Face, int(i))};
        }
        FAIL("no such face");
        return plugin::PickedElement{};
    };

    // Nothing picked: the first click starts picking faces.
    app.menu("sb.sketcher.new_face")->trigger();
    settle();
    CHECK(sel.pickMode() == plugin::PickMode::Faces);
    CHECK(app.shell->statusBar()->currentMessage().contains(QStringLiteral("Click a flat face")));
    CHECK(app.doc().featureCount() == 2);

    // A curved face can't hold a sketch: Properties says so, and nothing is added.
    sel.setElements(doc, {faceOf(pin, std::nullopt)});
    settle();
    CHECK(app.properties()
              ->findChild<QLabel*>(QStringLiteral("sb.properties.status"))
              ->text()
              .contains(QStringLiteral("curved")));
    CHECK_FALSE(app.shell->action("sb.modeling.fillet")->isEnabled() ==
                false);  // Fillet would pick edges instead
    app.menu("sb.sketcher.new_face")->trigger();
    settle();
    CHECK(app.doc().featureCount() == 2);

    // The box's top: the sketch goes on it, and drawing starts.
    sel.setElements(doc, {faceOf(box, kernel::Vec3{0, 0, 1})});
    settle();
    CHECK(app.properties()->findChild<QLabel*>(QStringLiteral("sb.properties.title"))->text() ==
          QStringLiteral("Face picked: top of Box1"));
    app.menu("sb.sketcher.new_face")->trigger();
    settle();
    REQUIRE(app.doc().featureCount() == 3);
    const auto& sketch = static_cast<const model::SketchFeature&>(app.doc().featureAt(2));
    REQUIRE(sketch.face());
    CHECK(sketch.face()->body == box);
    CHECK(sel.pickMode() == plugin::PickMode::Bodies);
    CHECK(app.shell->action("sb.sketcher.finish")->isEnabled());  // drawing in it
    CHECK(docs.lastRebuild(doc)->result(sketch.id())->plane->origin.z == 10);
    app.menu("sb.sketcher.finish")->trigger();
    settle();

    // Move it to the box's front: pick the sketch, click, pick the face, click again.
    sel.set(doc, {sketch.id()});
    settle();
    app.menu("sb.sketcher.move_to_face")->trigger();
    settle();
    CHECK(sel.pickMode() == plugin::PickMode::Faces);
    CHECK(app.shell->statusBar()->currentMessage().contains(QStringLiteral("for Sketch1")));
    sel.setElements(doc, {faceOf(box, kernel::Vec3{0, -1, 0})});
    settle();
    REQUIRE(app.shell->action("sb.sketcher.move_to_face")->isEnabled());
    app.menu("sb.sketcher.move_to_face")->trigger();
    settle();
    const auto& moved = static_cast<const model::SketchFeature&>(app.doc().featureAt(2));
    REQUIRE(moved.face());
    CHECK(moved.plane() == model::SketchPlane::XY);                     // its base plane stays as it was made
    CHECK(docs.lastRebuild(doc)->result(moved.id())->plane->y.z == 1);  // now standing, on the front
    CHECK(sel.features() == std::vector{moved.id()});

    // The toolbar's New sketch draws on a picked flat face too.
    app.menu("sb.modeling.pick_edges")->trigger();  // any picking mode, then back to faces
    sel.setPickMode(plugin::PickMode::Faces);
    sel.setElements(doc, {faceOf(box, kernel::Vec3{1, 0, 0})});
    settle();
    app.click("sb.sketcher.new_xy");
    REQUIRE(app.doc().featureCount() == 4);
    CHECK(static_cast<const model::SketchFeature&>(app.doc().featureAt(3)).face().has_value());
    app.menu("sb.sketcher.finish")->trigger();
    settle();

    // Picked faces aren't edges: Fillet then starts picking edges instead.
    sel.setPickMode(plugin::PickMode::Faces);
    sel.setElements(doc, {faceOf(box, kernel::Vec3{0, 0, 1})});
    settle();
    app.click("sb.modeling.fillet");
    CHECK(sel.pickMode() == plugin::PickMode::Edges);
    CHECK(sel.elements().empty());
    CHECK(app.doc().featureCount() == 4);
}

TEST_CASE("Extrude's Operation and Body in Properties: join, then cut into the block", "[app][extrude]") {
    App app;
    const auto doc = app.shell->activeDesign();
    auto& docs = app.host.documents();
    REQUIRE(docs.run(doc, "feature.add_box", {{"size", kernel::Vec3{40, 20, 10}}}).empty());
    settle();
    const auto box = app.doc().featureAt(0).id();
    const auto& names = *docs.lastRebuild(doc)->result(box)->names;
    int top = -1;
    for (std::size_t i = 0; i < names.faces.size(); ++i) {
        if (names.elements.faces[i].direction.z > 0.999) top = static_cast<int>(i);
    }
    REQUIRE(docs.run(doc, "feature.add_sketch",
                     {{"body", box}, {"face", model::referTo(names, kernel::TopoKind::Face, top)}})
                .empty());
    const auto sketch = app.doc().featureAt(1).id();
    REQUIRE(docs.run(doc, "sketch.add_rectangle",
                     {{"sketch", sketch}, {"from", sketch::Point2{10, 5}}, {"to", sketch::Point2{30, 15}}})
                .empty());
    // Extrude the picked sketch from the toolbar: it joins the block it's drawn on.
    app.host.selection().set(doc, {sketch});
    settle();
    app.click("sb.modeling.extrude");
    REQUIRE(app.doc().featureCount() == 3);
    const auto extrude = app.doc().featureAt(2).id();
    auto step = [&] { return static_cast<const model::ExtrudeFeature&>(*app.doc().find(extrude)); };
    CHECK(step().operation() == model::ExtrudeOp::Join);
    auto* op = app.field<QComboBox>("operation");
    auto* body = app.field<QComboBox>("body");
    REQUIRE(op);
    REQUIRE(body);
    CHECK(op->currentText() == QStringLiteral("Join (add to a body)"));
    CHECK(body->currentText() == QStringLiteral("Box1"));
    CHECK(body->isEnabled());
    CHECK(docs.lastRebuild(doc)->bodies() == std::vector{extrude});

    // Cut: it goes into the block (Side flips), and takes 20 x 10 x 10 out of it.
    op->setCurrentIndex(op->findData(static_cast<int>(model::ExtrudeOp::Cut)));
    emit op->activated(op->currentIndex());
    settle();
    CHECK(step().operation() == model::ExtrudeOp::Cut);
    CHECK(step().side() == model::ExtrudeSide::Flip);
    CHECK(app.doc().undoLabel() == "Edit Extrude1");
    const auto* r = docs.lastRebuild(doc)->result(extrude);
    REQUIRE(r->status == model::FeatureStatus::Ok);
    CHECK(app.kernel->massProps(r->shape).volume == Catch::Approx(8000 - 2000));

    // A new body: the block is a body again, and Body can't be picked.
    op->setCurrentIndex(op->findData(static_cast<int>(model::ExtrudeOp::NewBody)));
    emit op->activated(op->currentIndex());
    settle();
    CHECK(step().operation() == model::ExtrudeOp::NewBody);
    CHECK_FALSE(app.field<QComboBox>("body")->isEnabled());
    CHECK(docs.lastRebuild(doc)->bodies() == std::vector{box, extrude});
}

namespace {

// Types into one of the view's number boxes, as a student would.
void typeIn(QLineEdit* box, const QString& text) {
    REQUIRE(box);
    box->setText(text);
    emit box->textEdited(text);
    settle();
}

void pressKey(QWidget* w, int key) {
    QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier);
    QApplication::sendEvent(w, &press);
    settle();
}

const sketch::Constraint* firstOf(const sketch::Sketch& s, sketch::ConstraintKind kind) {
    for (const auto& c : s.constraints) {
        if (c.kind == kind) return &c;
    }
    return nullptr;
}

}  // namespace

TEST_CASE("type a rectangle's width and height while drawing it, Tab between them",
          "[app][sketcher][sizes]") {
    App app;
    app.menu("sb.sketcher.auto")->trigger();  // off: no H or V snapping to think about
    app.click("sb.sketcher.new_xy");
    app.click("sb.sketcher.rectangle");
    auto* flat = app.flat();
    REQUIRE(flat);
    CHECK_FALSE(flat->input("width"));  // nothing until the first corner

    clickAt(flat, {0, 0, 0});
    hoverAt(flat, {30, 20, 0});
    auto* width = flat->input("width");
    auto* height = flat->input("height");
    REQUIRE(width);
    REQUIRE(height);
    CHECK(width->text() == QStringLiteral("30.00 mm"));  // the size now, from the mouse
    CHECK(height->text() == QStringLiteral("20.00 mm"));
    CHECK(width->hasFocus());  // ready to type
    // Its sizes are drawn as dimension lines while it follows the mouse.
    REQUIRE(app.host.overlays().find("sb.sketcher.edit.size.1"));
    CHECK(app.host.overlays().find("sb.sketcher.edit.size.1")->shape == plugin::OverlayShape::Dimension);

    // Typing the width locks it; the mouse still sets the height.
    typeIn(width, QStringLiteral("70"));
    hoverAt(flat, {30, 30, 0});
    CHECK(width->text() == QStringLiteral("70"));  // what was typed stays
    CHECK(height->text() == QStringLiteral("30.00 mm"));
    const auto* preview = app.host.overlays().find("sb.sketcher.edit.preview");
    REQUIRE(preview);
    CHECK(std::ranges::any_of(preview->points,
                              [](const kernel::Vec3& p) { return std::abs(p.x - 70) < 1e-9; }));

    // Tab to the height, type it, Enter: the rectangle, with both sizes as dimensions, in one undo step.
    pressKey(width, Qt::Key_Tab);
    CHECK(height->hasFocus());
    typeIn(height, QStringLiteral("4 cm"));
    emit height->returnPressed();
    settle();
    const auto& s = sketchAt(app, 0).sketch();
    REQUIRE(s.entities.size() == 4);
    const auto* w = firstOf(s, sketch::ConstraintKind::HorizontalDistance);
    const auto* h = firstOf(s, sketch::ConstraintKind::VerticalDistance);
    REQUIRE(w);
    REQUIRE(h);
    CHECK(w->value == Approx(70));
    CHECK(h->value == Approx(40));
    CHECK(app.doc().undoLabel().rfind("Add rectangle", 0) == 0);
    const auto& top = std::get<sketch::LineShape>(s.entities[1].shape);
    CHECK(top.end.x == Approx(70));
    CHECK(top.end.y == Approx(40));
    CHECK_FALSE(flat->input("width"));  // the boxes go with the shape
    CHECK_FALSE(app.host.overlays().find("sb.sketcher.edit.size.1"));

    // The mouse says which way: down and to the left.
    clickAt(flat, {-10, -10, 0});
    hoverAt(flat, {-20, -20, 0});
    typeIn(flat->input("width"), QStringLiteral("30"));
    emit flat->input("width")->returnPressed();
    settle();
    const auto& s2 = sketchAt(app, 0).sketch();
    REQUIRE(s2.entities.size() == 8);
    const auto& corner = std::get<sketch::LineShape>(s2.entities[5].shape).end;  // the opposite corner
    CHECK(corner.x == Approx(-40));
    CHECK(corner.y == Approx(-20));
    std::vector<double> widths;
    for (const auto& c : s2.constraints)
        if (c.kind == sketch::ConstraintKind::HorizontalDistance) widths.push_back(c.value);
    CHECK(widths == std::vector<double>{70, -30});  // to the left of its first corner

    // Escape in a box stops the shape, as in the view.
    clickAt(flat, {100, 100, 0});
    hoverAt(flat, {120, 110, 0});
    REQUIRE(flat->input("width"));
    pressKey(flat->input("width"), Qt::Key_Escape);
    CHECK_FALSE(flat->input("width"));
    CHECK(sketchAt(app, 0).sketch().entities.size() == 8);
}

TEST_CASE("type a line's length and angle, and a circle's diameter, while drawing",
          "[app][sketcher][sizes]") {
    App app;
    app.menu("sb.sketcher.auto")->trigger();  // off: no H or V snapping to think about
    app.click("sb.sketcher.new_xy");
    app.click("sb.sketcher.line");
    auto* flat = app.flat();
    clickAt(flat, {0, 0, 0});
    hoverAt(flat, {10, 10, 0});
    REQUIRE(flat->input("length"));
    REQUIRE(flat->input("angle"));
    CHECK(flat->input("angle")->text() == QStringLiteral("45.0°"));
    typeIn(flat->input("length"), QStringLiteral("50"));
    pressKey(flat->input("length"), Qt::Key_Tab);
    CHECK(flat->input("angle")->hasFocus());
    typeIn(flat->input("angle"), QStringLiteral("30"));  // degrees
    emit flat->input("angle")->returnPressed();
    settle();
    const auto& s = sketchAt(app, 0).sketch();
    REQUIRE(s.entities.size() == 1);
    const auto& line = std::get<sketch::LineShape>(s.entities[0].shape);
    CHECK(line.end.x == Approx(50 * std::sqrt(3.0) / 2));
    CHECK(line.end.y == Approx(25));
    REQUIRE(firstOf(s, sketch::ConstraintKind::Length));
    CHECK(firstOf(s, sketch::ConstraintKind::Length)->value == Approx(50));
    // Lines keep going from the end, with fresh boxes.
    hoverAt(flat, {80, 50, 0});
    REQUIRE(flat->input("length"));
    CHECK(flat->input("length")->text() != QStringLiteral("50"));
    CHECK(flat->input("length")->hasFocus());
    pressKey(flat->input("length"), Qt::Key_Escape);

    // A circle: its diameter.
    app.click("sb.sketcher.circle");
    clickAt(flat, {100, 0, 0});
    hoverAt(flat, {110, 0, 0});
    REQUIRE(flat->input("diameter"));
    CHECK(flat->input("diameter")->text() == QStringLiteral("Ø20.00 mm"));
    typeIn(flat->input("diameter"), QStringLiteral("16"));
    emit flat->input("diameter")->returnPressed();
    settle();
    const auto& s2 = sketchAt(app, 0).sketch();
    const auto* circle = std::get_if<sketch::CircleShape>(&s2.entities.back().shape);
    REQUIRE(circle);
    CHECK(circle->radius == Approx(8));
    REQUIRE(firstOf(s2, sketch::ConstraintKind::Diameter));
    CHECK(firstOf(s2, sketch::ConstraintKind::Diameter)->value == Approx(16));

    // Something that isn't a size is ignored: the mouse sets it.
    clickAt(flat, {200, 0, 0});
    hoverAt(flat, {230, 0, 0});
    typeIn(flat->input("diameter"), QStringLiteral("big"));
    clickAt(flat, {230, 0, 0});
    const auto* last = std::get_if<sketch::CircleShape>(&sketchAt(app, 0).sketch().entities.back().shape);
    REQUIRE(last);
    CHECK(last->radius == Approx(30));
}

TEST_CASE(
    "Explode shows an assembly pulled apart: Add step slides the picked components, Properties changes "
    "the step, and the tree lists the views",
    "[app][assembly][explode]") {
    App app;
    model::Document car(model::DocKind::Part, "Car");
    REQUIRE(car.execute(std::make_unique<model::MakeAssemblyCommand>()).empty());
    auto part = [](const char* name) {
        auto p = std::make_unique<model::Document>(model::DocKind::Part, name);
        REQUIRE(p->execute(std::make_unique<model::AddFeatureCommand>(std::make_unique<model::BoxFeature>(
                               "Box1", kernel::Vec3{}, kernel::Vec3{10, 10, 4})))
                    .empty());
        return p;
    };
    REQUIRE(car.execute(std::make_unique<model::InsertPartCommand>(part("Body"), 1)).empty());
    REQUIRE(car.execute(std::make_unique<model::InsertPartCommand>(part("Lid"), 1)).empty());
    const auto path = app.dir.filePath(QStringLiteral("car.sb")).toStdWString();
    REQUIRE(io::writeFile(car, path).empty());
    REQUIRE(app.shell->openDesign(path).empty());
    settle();
    const auto& doc = app.doc();
    const auto body = doc.components()[0].id;
    const auto lid = doc.components()[1].id;
    auto& sel = app.host.selection();
    // Where the view draws a component.
    auto drawnAt = [&](const model::ComponentId& c) {
        for (const auto& b : plugins::viewerScene(app.host.documents(), sel).bodies)
            if (b.component == c) return b.placement.origin;
        FAIL("not drawn");
        return kernel::Vec3{};
    };

    auto* explode = app.shell->action("sb.modeling.explode");
    auto* addStep = app.shell->action("sb.modeling.explode_step");
    REQUIRE(explode);
    REQUIRE(addStep);
    CHECK(explode->isEnabled());
    CHECK_FALSE(addStep->isEnabled());  // pick components first

    // Explode with no view yet: it makes Exploded 1, and shows it, with nothing
    // pulled apart yet. Properties says what to do.
    explode->trigger();
    settle();
    REQUIRE(doc.explodedViews().size() == 1);
    CHECK(explode->isChecked());
    CHECK(sel.explodedView() == doc.explodedViews()[0].id);
    CHECK(app.field<QLineEdit>("viewname")->text() == QStringLiteral("Exploded 1"));
    CHECK_FALSE(app.field<QComboBox>("viewstep")->isEnabled());

    // Pick the lid, and Add step: it slides 20 mm up, drawn there with a thin
    // line back; the lid itself doesn't move.
    sel.setComponents(app.shell->activeDesign(), {lid});
    settle();
    CHECK(addStep->isEnabled());
    CHECK(sel.explodedView() == doc.explodedViews()[0].id);  // still shown
    addStep->trigger();
    settle();
    REQUIRE(doc.explodedViews()[0].steps.size() == 1);
    CHECK(doc.undoLabel() == "Change Exploded 1");
    CHECK(drawnAt(lid).z == 20);
    CHECK(drawnAt(body).z == 0);
    CHECK(doc.findComponent(lid)->placement.origin.z == 0);
    const auto* lines = app.host.overlays().find("sb.modeling.explode.lines");
    REQUIRE(lines);
    CHECK(lines->visible);
    REQUIRE(lines->points.size() == 2);
    CHECK(lines->points[0].z == 2);   // the middle of the lid's box, where it is
    CHECK(lines->points[1].z == 22);  // and where it's drawn
    CHECK(sel.components().empty());  // Properties shows the view, at the new step
    CHECK(app.field<QComboBox>("viewstep")->currentText() == QStringLiteral("1: Lid 1"));
    CHECK(app.field<QComboBox>("viewdirection")->currentText() == QStringLiteral("Up (+z)"));

    // Properties: to the front, 35 mm.
    auto* way = app.field<QComboBox>("viewdirection");
    way->setCurrentIndex(2);
    emit way->activated(2);
    settle();
    auto* distance = app.field<QDoubleSpinBox>("viewdistance");
    distance->setValue(35);
    settle();
    CHECK(doc.explodedViews()[0].steps[0].direction.y == -1);
    CHECK(doc.explodedViews()[0].steps[0].distance == 35);
    CHECK(drawnAt(lid).y == -35);
    CHECK(drawnAt(lid).z == 0);

    // The tree lists it; Explode again puts it back together.
    auto* tree = app.tree();
    REQUIRE(tree->topLevelItemCount() == 3);
    auto* views = tree->topLevelItem(1);
    CHECK(views->text(0) == QStringLiteral("Exploded views"));
    REQUIRE(views->childCount() == 1);
    CHECK(views->child(0)->text(0) == QStringLiteral("Exploded 1"));
    CHECK(views->child(0)->text(1) == QStringLiteral("1 step"));
    explode->trigger();
    settle();
    CHECK_FALSE(explode->isChecked());
    CHECK(sel.explodedView().isNil());
    CHECK(drawnAt(lid).y == 0);
    CHECK_FALSE(app.host.overlays().find("sb.modeling.explode.lines")->visible);
    // Clicking its row in the tree shows it again.
    tree->setCurrentItem(views->child(0));
    settle();
    CHECK(sel.explodedView() == doc.explodedViews()[0].id);
    CHECK(drawnAt(lid).y == -35);

    // Delete step, in Properties; deleting the view stops showing it.
    app.field<QPushButton>("viewdeletestep")->click();
    settle();
    CHECK(doc.explodedViews()[0].steps.empty());
    CHECK(drawnAt(lid).y == 0);
    REQUIRE(app.host.documents()
                .run(app.shell->activeDesign(), "explode.delete", {{"view", std::string("Exploded 1")}})
                .empty());
    settle();
    CHECK(sel.explodedView().isNil());
    CHECK_FALSE(explode->isChecked());
}
