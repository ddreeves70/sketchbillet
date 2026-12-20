// Tests for the Drawing panel (sb.drawings): a design's sheets next to the 3D
// view, the sheet tabs and +, dragging views, the Drawing toolbar's views and
// exports, and File > Export as PDF or DXF.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPageLayout>
#include <QPrinter>
#include <QPushButton>
#include <QSettings>
#include <QTabBar>
#include <QTemporaryDir>
#include <QToolButton>
#include <QTreeWidget>

#include <cmath>
#include <fstream>
#include <memory>
#include <string>

#include "AppSettings.h"
#include "AppUi.h"
#include "Shell.h"
#include "sb/kernel_occt/OcctKernel.h"
#include "sb/model/AssemblyCommands.h"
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

void run(App& app, const char* command, const model::Args& args) {
    REQUIRE(app.host.documents().run(app.file(), command, args).empty());
    settle();
}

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

TEST_CASE("a hidden sheet isn't laid out, and a showing one is laid out once a change", "[app][drawing]") {
    // Laying out a big assembly's sheet takes seconds; doing it while nobody looks
    // (and two or three times a change) made opening a 200-part design take 23 s.
    App app;
    app.ui.showPanel("sb.drawings.panel");
    settle();
    app.trigger("sb.drawings.new_sheet");
    app.ui.showPanel("sb.viewer.main");
    settle();
    REQUIRE_FALSE(app.panel()->isVisible());
    const int before = app.canvas()->layouts();
    // Changes while the sheet is hidden: it isn't laid out at all.
    for (double width : {70.0, 80.0}) {
        REQUIRE(app.host.documents()
                    .run(app.file(), "feature.set_value",
                         {{"feature", app.doc().featureAt(0).id()},
                          {"setting", std::string("size_x")},
                          {"value", width}})
                    .empty());
        settle();
    }
    CHECK(app.canvas()->layouts() == before);
    // Shown: laid out once, with the last change.
    app.ui.showPanel("sb.drawings.panel");
    settle();
    CHECK(app.canvas()->layouts() == before + 1);
    REQUIRE(app.canvas()->drawn());
    CHECK(app.canvas()->drawn()->size.x > 0);
    // A change while it shows: laid out once more, not twice.
    REQUIRE(app.host.documents()
                .run(app.file(), "feature.set_value",
                     {{"feature", app.doc().featureAt(0).id()},
                      {"setting", std::string("size_x")},
                      {"value", 90.0}})
                .empty());
    settle();
    CHECK(app.canvas()->layouts() == before + 2);
    CHECK(static_cast<const model::BoxFeature&>(app.doc().featureAt(0)).size().x == 90);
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

namespace {

// A field of the side column's form: the one showing (an old form waits to be
// deleted, with its signals off).
template <typename W>
W* field(App& app, const char* name) {
    for (auto* w :
         app.panel()->findChildren<W*>(QStringLiteral("sb.drawings.field.") + QString::fromLatin1(name)))
        if (!w->signalsBlocked() && w->isVisibleTo(app.panel())) return w;
    return nullptr;
}

}  // namespace

TEST_CASE("the side column lists sheets and views, and changes them", "[app][drawing]") {
    App app;
    app.trigger("sb.drawings.new_sheet_model");
    auto* tree = app.panel()->findChild<QTreeWidget*>(QStringLiteral("sb.drawings.side.tree"));
    REQUIRE(tree);
    REQUIRE(tree->topLevelItemCount() == 1);
    auto* sheetItem = tree->topLevelItem(0);
    CHECK(sheetItem->text(0) == "Sheet 1");
    REQUIRE(sheetItem->childCount() == 3);
    CHECK(sheetItem->child(1)->text(0) == "Top");

    // The sheet's form: its paper, scale and projection.
    auto* paper = field<QComboBox>(app, "paper");
    REQUIRE(paper);
    emit paper->activated(paper->findData(QStringLiteral("a3")));
    settle();
    CHECK(app.doc().drawings().sheets[0].paper == model::PaperSize::A3);
    auto* scale = field<QComboBox>(app, "scale");
    REQUIRE(scale);
    emit scale->activated(scale->findData(QStringLiteral("1:2")));
    settle();
    CHECK(app.doc().drawings().sheets[0].scale == model::DrawingScale{1, 2});
    auto* projection = field<QComboBox>(app, "projection");
    emit projection->activated(projection->findData(QStringLiteral("first")));
    settle();
    CHECK(app.doc().drawings().projection == model::Projection::FirstAngle);

    // An empty title block line shows what it's filled in with.
    auto* title = field<QLineEdit>(app, "title");
    REQUIRE(title);
    CHECK(title->text().isEmpty());
    CHECK(title->placeholderText() == "Untitled");

    // Picking a view in the tree picks it on the sheet, and shows its form.
    tree = app.panel()->findChild<QTreeWidget*>(QStringLiteral("sb.drawings.side.tree"));
    tree->setCurrentItem(tree->topLevelItem(0)->child(1));
    settle();
    const auto top = app.doc().drawings().sheets[0].findView(std::string_view("Top"))->id;
    CHECK(app.canvas()->pickedView() == top);
    auto* name = field<QLineEdit>(app, "name");
    REQUIRE(name);
    CHECK(name->text() == "Top");
    name->setText(QStringLiteral("Plan"));
    emit name->editingFinished();
    settle();
    CHECK(app.doc().drawings().sheets[0].findView(std::string_view("Plan")));
    // Still picked, with its new name, after the change.
    CHECK(app.canvas()->pickedView() == top);
    CHECK(field<QLineEdit>(app, "name")->text() == "Plan");
    auto* hidden = field<QCheckBox>(app, "hidden");
    REQUIRE(hidden);
    hidden->setChecked(false);
    settle();
    CHECK_FALSE(app.doc().drawings().sheets[0].findView(std::string_view("Plan"))->hidden);
    // A projected view has its base view's scale: no choice of its own.
    CHECK_FALSE(field<QComboBox>(app, "scale"));

    // Moved by hand, it can go back to where it goes by itself.
    CHECK_FALSE(field<QPushButton>(app, "place")->isEnabled());
    app.host.documents().run(app.file(), "drawing.move_view",
                             {{"view", std::string("Plan")}, {"at", sketch::Point2{150, 160}}});
    settle();
    auto* place = field<QPushButton>(app, "place");
    REQUIRE(place->isEnabled());
    place->click();
    settle();
    CHECK_FALSE(app.doc().drawings().sheets[0].findView(std::string_view("Plan"))->at);

    // Clicking a view on the sheet picks it in the tree too.
    const auto front = app.doc().drawings().sheets[0].findView(std::string_view("Front"))->id;
    app.canvas()->pickView(front);
    settle();
    tree = app.panel()->findChild<QTreeWidget*>(QStringLiteral("sb.drawings.side.tree"));
    REQUIRE(tree->currentItem());
    CHECK(tree->currentItem()->text(0) == "Front");
}

TEST_CASE("your name, class and teacher go on your next sheets too", "[app][drawing]") {
    App app;
    app.trigger("sb.drawings.new_sheet_model");
    for (const auto& [key, value] :
         {std::pair{"drawn_by", "Ana Ruiz"}, {"class", "Engineering 1"}, {"teacher", "Mr. Lee"}}) {
        auto* edit = field<QLineEdit>(app, key);
        REQUIRE(edit);
        edit->setText(QString::fromUtf8(value));
        emit edit->editingFinished();
        settle();
    }
    CHECK(app.doc().drawings().sheets[0].title.drawnBy == "Ana Ruiz");
    app.trigger("sb.drawings.new_sheet");
    const auto& next = app.doc().drawings().sheets.at(1).title;
    CHECK(next.drawnBy == "Ana Ruiz");
    CHECK(next.className == "Engineering 1");
    CHECK(next.teacher == "Mr. Lee");
    // Kept in the settings, for the next time SketchBillet starts.
    CHECK(app.settings.value(QStringLiteral("plugins/sb.drawings/drawnBy")).toString() == "Ana Ruiz");
}

TEST_CASE("Print prints every sheet, a page each, at its real size", "[app][drawing]") {
    App app;
    app.trigger("sb.drawings.new_sheet_model");
    app.trigger("sb.drawings.new_sheet");
    run(app, "drawing.set_sheet",
        {{"sheet", std::string("Sheet 2")}, {"paper", std::string("a4")}, {"portrait", true}});
    const QString out = app.dir.filePath(QStringLiteral("printed.pdf"));
    auto saved = plugins::printWindow();
    int asked = 0;
    plugins::printWindow() = [&](QPrinter& printer) {
        ++asked;
        // The printer starts on the first sheet's paper: Letter, landscape.
        CHECK(std::abs(printer.pageLayout().fullRect(QPageLayout::Millimeter).width() - 279.4) < 0.1);
        printer.setOutputFormat(QPrinter::PdfFormat);
        printer.setOutputFileName(out);
        return true;
    };
    // From File > Print drawing, which runs the Drawing tab's Print.
    auto* print = app.shell->findChild<QAction*>(QStringLiteral("sb.shell.print_drawing"));
    REQUIRE(print);
    print->trigger();
    settle();
    plugins::printWindow() = saved;
    CHECK(asked == 1);
    std::ifstream in(out.toStdString(), std::ios::binary);
    const std::string pdf((std::istreambuf_iterator<char>(in)), {});
    REQUIRE(pdf.rfind("%PDF", 0) == 0);
    // Two pages: Letter landscape (792 x 612 points), A4 portrait (595 x 842).
    std::size_t pages = 0;
    for (auto at = pdf.find("/Type /Page\n"); at != std::string::npos; at = pdf.find("/Type /Page\n", at + 1))
        ++pages;
    CHECK(pages == 2);
    // (Qt writes them with six decimals.)
    CHECK(pdf.find("/MediaBox [0 0 792.000000 612.000000]") != std::string::npos);
    CHECK(pdf.find("/MediaBox [0 0 595.000000 842.000000]") != std::string::npos);
}

TEST_CASE("the sheet shows the part's sizes, and they move with their view", "[app][drawing]") {
    App app;
    app.trigger("sb.drawings.new_sheet_model");
    auto* c = app.canvas();
    // The plate's 60 mm width, under the front.
    const auto front = app.drawnView("Front");
    REQUIRE(front.sizes.size() == 1);
    CHECK(front.sizes[0].text.text == "60.00");

    // Its dimension line is drawn: dark where it is, and the paper white above it.
    const auto darkAt = [&](const kernel::Point2& p) {
        const QImage shot = c->grab().toImage();
        const QPoint at = c->toScreen(p).toPoint() * shot.devicePixelRatio();
        int dark = 0;  // round it, as the line may fall between two pixels
        for (int dx = -1; dx <= 1; ++dx)
            for (int dy = -1; dy <= 1; ++dy) dark += qGray(shot.pixel(at + QPoint(dx, dy))) < 128;
        return dark > 0;
    };
    const auto& dimension = std::get<kernel::Line2>(front.sizes[0].lines[2].curve);
    const kernel::Point2 onLine{dimension.start.x + 15, dimension.start.y};
    CHECK(darkAt(onLine));
    CHECK_FALSE(darkAt({onLine.x, onLine.y + 6}));

    // Moving the view moves its sizes too: still 10 mm under its lines.
    CHECK(std::abs(dimension.start.y - (front.at.y - front.size.y / 2 - 10)) < 1e-6);
    app.drag(c->toScreen(front.at), {0, -40});
    const auto& moved = app.drawnView("Front");
    CHECK(moved.at.y > front.at.y);
    const auto& line = std::get<kernel::Line2>(moved.sizes[0].lines[2].curve);
    CHECK(std::abs(line.start.y - (moved.at.y - moved.size.y / 2 - 10)) < 1e-6);
}

TEST_CASE("a size is picked, dragged, deleted and brought back, and opens its step", "[app][drawing]") {
    App app;
    app.trigger("sb.drawings.new_sheet_model");
    auto* c = app.canvas();
    const auto front = app.drawnView("Front");
    REQUIRE(front.sizes.size() == 1);
    const auto key = front.sizes[0].key;
    // The middle of its number, a little above its baseline.
    const auto textAt = [&](const model::DrawnSize& s) {
        return c->toScreen({s.text.at.x, s.text.at.y + s.text.height / 2});
    };

    // Clicking its number picks it, not the view.
    app.drag(textAt(front.sizes[0]), {0, 0});
    CHECK(c->pickedSize() == key);
    CHECK(c->pickedView() == DrawingViewId{});
    CHECK(c->sizeAt(textAt(front.sizes[0])) != nullptr);

    // Dragging it down moves its dimension line further below the front.
    app.drag(textAt(front.sizes[0]), {0, 40});
    CHECK(app.doc().undoLabel() == "Move Box1.size_x");
    const auto* change = app.doc().drawings().sheets[0].findSize(key);
    REQUIRE(change);
    REQUIRE(change->out);
    CHECK(std::abs(*change->out - (-10 - 40 / c->zoom())) < 1e-6);

    // Arrange Sizes puts it back.
    app.trigger("sb.drawings.arrange_sizes");
    CHECK(app.doc().drawings().sheets[0].sizes.empty());
    CHECK_FALSE(app.shell->action("sb.drawings.arrange_sizes")->isEnabled());

    // Delete takes the picked size off; the side column brings it back.
    const auto again = app.drawnView("Front");
    app.drag(textAt(again.sizes[0]), {0, 0});
    REQUIRE(c->pickedSize() == key);
    app.trigger("sb.drawings.delete_view");
    CHECK(app.drawnView("Front").sizes.empty());
    CHECK(app.doc().drawings().sheets.size() == 1);
    CHECK(app.doc().drawings().sheets[0].views.size() == 3);  // no view deleted
    auto* restore = field<QPushButton>(app, "restore");
    REQUIRE(restore);
    restore->click();
    settle();
    CHECK(app.drawnView("Front").sizes.size() == 1);

    // Parameter names and center marks, from the side column.
    auto* names = field<QCheckBox>(app, "names");
    REQUIRE(names);
    names->setChecked(true);
    settle();
    CHECK(app.doc().drawings().sheets[0].names);
    auto* marks = field<QCheckBox>(app, "marks");
    REQUIRE(marks);
    marks->setChecked(false);
    settle();
    CHECK_FALSE(app.doc().drawings().sheets[0].centerMarks);

    // Double-clicking it picks Box1, its step.
    const auto now = app.drawnView("Front");
    const QPointF at = textAt(now.sizes[0]);
    QMouseEvent click(QEvent::MouseButtonDblClick, at, c->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton,
                      Qt::NoModifier);
    QApplication::sendEvent(c, &click);
    settle();
    CHECK(app.host.selection().features() == std::vector<FeatureId>{app.doc().featureAt(0).id()});
}

TEST_CASE("a picked angle and slanted size can be picked and dragged on the sheet", "[app][drawing]") {
    App app;
    app.trigger("sb.drawings.new_sheet_model");
    // The plate's top edges along its front and its left side, by name.
    const auto box = app.doc().featureAt(0).id();
    const auto* report = app.host.documents().lastRebuild(app.file());
    REQUIRE(report);
    const auto& names = *report->result(box)->names;
    const auto edgeAt = [&](double x, double y, double z) {
        for (std::size_t i = 0; i < names.elements.edges.size(); ++i) {
            const auto& c = names.elements.edges[i].center;
            if (std::abs(c.x - x) < 1e-9 && std::abs(c.y - y) < 1e-9 && std::abs(c.z - z) < 1e-9)
                return model::referTo(names, kernel::TopoKind::Edge, static_cast<int>(i));
        }
        FAIL("no edge there");
        return model::GeometryRef{};
    };
    const auto front = edgeAt(30, 0, 4), left = edgeAt(0, 15, 4);
    run(app, "drawing.add_size",
        {{"view", std::string("Top")},
         {"kind", std::string("angle")},
         {"body", box},
         {"edges", std::vector<model::GeometryRef>{front, left}}});
    run(app, "drawing.add_size",
        {{"view", std::string("Top")},
         {"kind", std::string("aligned")},
         {"body", box},
         {"edges", std::vector<model::GeometryRef>{front}}});
    auto* c = app.canvas();
    const auto find = [&](const char* name) {
        for (const auto& s : app.drawnView("Top").sizes)
            if (s.name == name) return s;
        FAIL("no size " << name);
        return model::DrawnSize{};
    };
    const auto angle = find("Size1");
    CHECK(angle.text.text == "90\xC2\xB0");

    // Clicking on its arc picks it.
    const auto& arc = std::get<kernel::Arc2>(angle.lines.back().curve);
    const double m = (arc.startAngle + arc.endAngle) / 2;
    const QPointF onArc =
        c->toScreen({arc.center.x + arc.radius * std::cos(m), arc.center.y + arc.radius * std::sin(m)});
    app.drag(onArc, {0, 0});
    CHECK(c->pickedSize() == angle.key);

    // Dragging it out makes its arc bigger.
    app.drag(onArc, {20, -20});
    CHECK(app.doc().undoLabel() == "Move Size1");
    const auto* change = app.doc().drawings().sheets[0].findSize(angle.key);
    REQUIRE(change);
    REQUIRE(change->bend);
    const auto bigger = std::get<kernel::Arc2>(find("Size1").lines.back().curve);
    CHECK(bigger.radius > arc.radius + 1);

    // The slanted one (here, along the front edge) moves too, and Delete deletes it.
    const auto aligned = find("Size2");
    CHECK(aligned.value == 60);
    const QPointF text = c->toScreen({aligned.text.at.x, aligned.text.at.y + aligned.text.height / 2});
    app.drag(text, {0, 30});
    CHECK(app.doc().undoLabel() == "Move Size2");
    app.drag(c->toScreen({find("Size2").text.at.x, find("Size2").text.at.y + 1.75}), {0, 0});
    REQUIRE(c->pickedSize() == aligned.key);
    app.trigger("sb.drawings.delete_view");
    CHECK(app.doc().drawings().sheets[0].picked.size() == 1);
}

TEST_CASE("the Size tool says what a size will measure from its lines and where it goes", "[app][drawing]") {
    using model::PickedKind;
    const auto line = [](double x0, double y0, double x1, double y1) {
        return plugins::EdgePick{{}, 0, 1, kernel::Line2{{x0, y0}, {x1, y1}}};
    };
    const auto circle = [](double x, double y) {
        return plugins::EdgePick{{}, 0, 2, kernel::Circle2{{x, y}, 3}};
    };
    const auto arc = plugins::EdgePick{{}, 0, 3, kernel::Arc2{{0, 0}, 3, 0, 1}};
    CHECK(plugins::sizeKind({}, {0, 0}) == std::nullopt);
    CHECK(plugins::sizeKind({circle(0, 0)}, {50, 50}) == PickedKind::Diameter);
    CHECK(plugins::sizeKind({arc}, {50, 50}) == PickedKind::Radius);
    // One slanted line, from 0, 0 to 40, 30: above it, a width; beside it, a height; off its corner, along
    // it.
    CHECK(plugins::sizeKind({line(0, 0, 40, 30)}, {20, 50}) == PickedKind::Horizontal);
    CHECK(plugins::sizeKind({line(0, 0, 40, 30)}, {60, 15}) == PickedKind::Vertical);
    CHECK(plugins::sizeKind({line(0, 0, 40, 30)}, {-10, 40}) == PickedKind::Aligned);
    // A line across the paper only has a width, wherever its number goes.
    CHECK(plugins::sizeKind({line(0, 10, 40, 10)}, {60, 15}) == PickedKind::Horizontal);
    // Two lines up the paper: how far apart across it; two across it: how far up.
    CHECK(plugins::sizeKind({line(0, 0, 0, 10), line(30, 0, 30, 10)}, {15, 50}) == PickedKind::Horizontal);
    CHECK(plugins::sizeKind({line(0, 0, 10, 0), line(0, 30, 10, 30)}, {50, 15}) == PickedKind::Vertical);
    // Two lines that meet at an angle.
    CHECK(plugins::sizeKind({line(0, 0, 10, 0), line(0, 0, 10, 10)}, {50, 15}) == PickedKind::Angle);
    // Two holes: between their centers.
    CHECK(plugins::sizeKind({circle(0, 0), circle(40, 15)}, {20, 30}) == PickedKind::Horizontal);
    CHECK(plugins::sizeKind({circle(0, 0), circle(40, 15)}, {-10, 7}) == PickedKind::Vertical);
    CHECK(plugins::sizeKind({circle(0, 0), circle(40, 15)}, {-10, 30}) == PickedKind::Aligned);
    CHECK(plugins::sizeKind({circle(0, 0), circle(40, 0)}, {-10, 30}) == PickedKind::Horizontal);
}

TEST_CASE("the Size tool adds a size from lines clicked on a view", "[app][drawing]") {
    App app;
    app.trigger("sb.drawings.new_sheet_model");
    auto* tool = app.shell->action("sb.drawings.add_size");
    REQUIRE(tool);
    CHECK_FALSE(tool->isChecked());
    app.trigger("sb.drawings.add_size");
    CHECK(tool->isChecked());
    auto* c = app.canvas();
    REQUIRE(c->sizeTool());

    auto click = [&](QPointF at) {
        QMouseEvent press(QEvent::MouseButtonPress, at, c->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton,
                          Qt::NoModifier);
        QApplication::sendEvent(c, &press);
        QMouseEvent release(QEvent::MouseButtonRelease, at, c->mapToGlobal(at), Qt::LeftButton, Qt::NoButton,
                            Qt::NoModifier);
        QApplication::sendEvent(c, &release);
        settle();
    };
    // The front view's left and right sides: lines up the paper, as far apart as the plate is wide.
    const auto front = app.drawnView("Front");
    const kernel::Line2* left = nullptr;
    const kernel::Line2* right = nullptr;
    for (const auto& l : front.visible)
        if (const auto* s = std::get_if<kernel::Line2>(&l.curve);
            s && std::abs(s->start.x - s->end.x) < 1e-9) {
            if (!left || s->start.x < left->start.x) left = s;
            if (!right || s->start.x > right->start.x) right = s;
        }
    REQUIRE(left);
    REQUIRE(right);
    const auto middle = [](const kernel::Line2& l) {
        return kernel::Point2{(l.start.x + l.end.x) / 2, (l.start.y + l.end.y) / 2};
    };
    click(c->toScreen(middle(*left)));
    REQUIRE(c->sizePicks().size() == 1);
    click(c->toScreen(middle(*right)));
    REQUIRE(c->sizePicks().size() == 2);
    // Below the view: where its dimension line goes, 12 mm under it.
    click(c->toScreen({front.at.x, front.at.y - front.size.y / 2 - 12}));
    CHECK(c->sizePicks().empty());
    CHECK(c->sizeTool());  // still on, for another
    const auto& sheet = app.doc().drawings().sheets[0];
    REQUIRE(sheet.picked.size() == 1);
    CHECK(sheet.picked[0].kind == model::PickedKind::Horizontal);
    CHECK(sheet.picked[0].picks.size() == 2);
    CHECK(app.doc().undoLabel() == "Add Size1 to Front");
    const auto* change = sheet.findSize(sheet.picked[0].key());
    REQUIRE(change);
    REQUIRE(change->out);
    CHECK(std::abs(*change->out + 12) < 1e-6);
    bool drawnThere = false;
    for (const auto& s : app.drawnView("Front").sizes)
        if (s.name == "Size1") drawnThere = std::abs(s.value - 60) < 1e-9 && !s.gone;
    CHECK(drawnThere);

    // One line, then a click on a line of another view starts again there.
    click(c->toScreen(middle(*left)));
    const auto top = app.drawnView("Top");
    const auto* topLine = std::get_if<kernel::Line2>(&top.visible.front().curve);
    REQUIRE(topLine);
    click(c->toScreen(middle(*topLine)));
    REQUIRE(c->sizePicks().size() == 1);
    CHECK(c->sizePicks()[0].view == top.id);

    // An Iso view's lines can't be picked: its lengths aren't true size.
    run(app, "drawing.add_view", {{"side", std::string("iso")}});
    const auto iso = app.drawnView("Iso");
    for (const auto& l : iso.visible)
        if (const auto* s = std::get_if<kernel::Line2>(&l.curve); s && l.edge >= 0) {
            click(c->toScreen(middle(*s)));
            break;
        }
    REQUIRE(c->sizePicks().size() == 1);
    CHECK(c->sizePicks()[0].view == top.id);

    // Esc lets go of the lines, then turns the tool off.
    QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent(c, &esc);
    CHECK(c->sizePicks().empty());
    CHECK(c->sizeTool());
    QApplication::sendEvent(c, &esc);
    settle();
    CHECK_FALSE(c->sizeTool());
    CHECK_FALSE(tool->isChecked());

    // One undo takes the size back (after the Iso view's).
    app.host.documents().undo(app.file());
    CHECK(app.doc().undoLabel() == "Add Size1 to Front");
    app.host.documents().undo(app.file());
    settle();
    CHECK(app.doc().drawings().sheets[0].picked.empty());
}

TEST_CASE("a section view is drawn hatched, and its lines can't be picked for a size", "[app][drawing]") {
    App app;
    app.trigger("sb.drawings.new_sheet_model");
    run(app, "drawing.add_section", {{"from", std::string("Front")}, {"side", std::string("top")}});
    const auto cut = app.drawnView("Section A-A");
    CHECK_FALSE(cut.hatch.empty());
    CHECK(app.drawnView("Front").cutLines.size() == 5);
    app.trigger("sb.drawings.add_size");
    auto* c = app.canvas();
    REQUIRE(c->sizeTool());
    for (const auto& l : cut.visible)
        if (const auto* s = std::get_if<kernel::Line2>(&l.curve))
            CHECK_FALSE(c->lineAt(c->toScreen({(s->start.x + s->end.x) / 2, (s->start.y + s->end.y) / 2})));
    c->grab();  // it paints
}

TEST_CASE("a cutting line snaps to a hole's center near it", "[app][drawing]") {
    model::DrawnView v;
    kernel::ViewLine hole, arc;
    hole.curve = kernel::Circle2{{40, 30}, 3};
    arc.curve = kernel::Arc2{{70, 52}, 5, 0, 1};
    v.visible.push_back(hole);
    v.hidden.push_back(arc);
    bool snapped = false;
    CHECK(plugins::snapCut(v, true, 31.5, snapped) == 30);
    CHECK(snapped);
    CHECK(plugins::snapCut(v, false, 69, snapped) == 70);  // the arc's center, hidden
    CHECK(snapped);
    CHECK(plugins::snapCut(v, true, 35, snapped) == 35);  // more than 2 mm from both
    CHECK_FALSE(snapped);
}

TEST_CASE("the Section tool adds a section from a line dragged across a view", "[app][drawing]") {
    App app;
    app.trigger("sb.drawings.new_sheet_model");
    auto* tool = app.shell->action("sb.drawings.add_section");
    REQUIRE(tool);
    app.trigger("sb.drawings.add_section");
    CHECK(tool->isChecked());
    auto* c = app.canvas();
    REQUIRE(c->sectionTool());

    // Across the front view (60 x 4 mm), through its middle: a line across the paper, 2 mm up the part.
    const auto front = app.drawnView("Front");
    const QPointF middle = c->toScreen(front.at);
    app.drag(middle - QPointF(40, 0), {60, 0});
    REQUIRE(c->cutDraft());
    CHECK(c->cutDraft()->drawn);
    CHECK(c->cutDraft()->across);
    CHECK(std::abs(c->cutDraft()->at - front.at.y) < 1e-9);
    // Clicking above it looks up the part (from the bottom).
    app.drag(middle - QPointF(0, 30), {0, 0});
    CHECK_FALSE(c->sectionTool());
    CHECK_FALSE(tool->isChecked());
    const auto& views = app.doc().drawings().sheets[0].views;
    const auto& made = views.back();
    REQUIRE(made.section);
    CHECK(made.name == "Section A-A");
    CHECK(made.side == model::ViewSide::Bottom);
    CHECK(made.from == views[0].id);
    REQUIRE(made.section->at);
    CHECK(std::abs(*made.section->at - 2) < 1e-9);
    CHECK(app.doc().undoLabel() == "Add Section A-A to Sheet 1");
    CHECK(c->pickedView() == made.id);
    CHECK_FALSE(app.drawnView("Section A-A").hatch.empty());

    // Its side column moves the cut, and changes its letter.
    auto* cut = field<QLineEdit>(app, "cut_at");
    REQUIRE(cut);
    CHECK(cut->text() == "2.00");
    cut->setText("1");
    emit cut->editingFinished();
    settle();
    CHECK(app.doc().drawings().sheets[0].views.back().section->at == 1.0);
    cut = field<QLineEdit>(app, "cut_at");
    REQUIRE(cut);
    cut->setText("");
    emit cut->editingFinished();
    settle();
    CHECK_FALSE(app.doc().drawings().sheets[0].views.back().section->at.has_value());
    auto* letter = field<QLineEdit>(app, "label");
    REQUIRE(letter);
    letter->setText("B");
    emit letter->editingFinished();
    settle();
    CHECK(app.doc().drawings().sheets[0].views.back().name == "Section B-B");

    // Up the front view, through its middle (30 mm from its left), looking right (from the left).
    app.trigger("sb.drawings.add_section");
    const QPointF now = c->toScreen(app.drawnView("Front").at);  // the views moved to make room
    app.drag(now + QPointF(0, -10), {0, 20});
    REQUIRE(c->cutDraft());
    CHECK_FALSE(c->cutDraft()->across);
    app.drag(now + QPointF(40, 0), {0, 0});
    const auto& second = app.doc().drawings().sheets[0].views.back();
    REQUIRE(second.section);
    CHECK(second.side == model::ViewSide::Left);
    CHECK(second.section->label == "A");
    REQUIRE(second.section->at);
    CHECK(std::abs(*second.section->at - 30) < 1e-9);

    // Esc lets go of a line, then turns the tool off; a section can't be cut across.
    app.trigger("sb.drawings.add_section");
    const QPointF moved = c->toScreen(app.drawnView("Front").at);  // the views moved to make room
    app.drag(moved - QPointF(40, 0), {60, 0});
    REQUIRE(c->cutDraft());
    QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent(c, &esc);
    CHECK_FALSE(c->cutDraft());
    CHECK(c->sectionTool());
    app.drag(c->toScreen(app.drawnView("Section A-A").at), {30, 0});
    CHECK_FALSE(c->cutDraft());
    QApplication::sendEvent(c, &esc);
    CHECK_FALSE(c->sectionTool());
    // The Size tool and the Section tool aren't on at once.
    app.trigger("sb.drawings.add_section");
    app.trigger("sb.drawings.add_size");
    CHECK(c->sizeTool());
    CHECK_FALSE(c->sectionTool());
}

TEST_CASE("a section of an assembly says which parts it cuts, in its side column", "[app][drawing]") {
    App app;
    // An assembly of a plate and a pin, made the active design.
    auto assembly = std::make_unique<model::Document>(model::DocKind::Part, "Pinned");
    REQUIRE(assembly->execute(std::make_unique<model::MakeAssemblyCommand>()).empty());
    for (const auto& [name, size] : {std::pair<std::string, kernel::Vec3>{"Plate", {40, 20, 4}},
                                     std::pair<std::string, kernel::Vec3>{"Pin", {4, 4, 30}}}) {
        auto part = std::make_unique<model::Document>(model::DocKind::Part, name);
        REQUIRE(part->execute(std::make_unique<model::AddFeatureCommand>(
                                  std::make_unique<model::BoxFeature>("Box1", kernel::Vec3{}, size)))
                    .empty());
        REQUIRE(assembly->execute(std::make_unique<model::InsertPartCommand>(std::move(part), 1)).empty());
    }
    const DocId id = app.host.documents().add(std::move(assembly));
    REQUIRE(app.host.documents().setActive(id));
    settle();
    app.trigger("sb.drawings.new_sheet_model");
    run(app, "drawing.add_section", {{"from", std::string("Front")}, {"side", std::string("top")}});
    app.canvas()->pickView(app.doc().drawings().sheets[0].views.back().id);
    settle();
    // A choice for each part: by its shape, always, never.
    auto* pin = field<QComboBox>(app, "part_cut.Pin");
    REQUIRE(pin);
    CHECK(pin->currentData().toString() == "auto");
    REQUIRE(field<QComboBox>(app, "part_cut.Plate"));
    pin->setCurrentIndex(2);
    emit pin->activated(2);
    settle();
    REQUIRE(app.doc().drawings().partCuts.size() == 1);
    CHECK_FALSE(app.doc().drawings().partCuts[0].cut);
    CHECK(app.doc().undoLabel() == "Never cut Pin in sections");
    pin = field<QComboBox>(app, "part_cut.Pin");
    REQUIRE(pin);
    CHECK(pin->currentData().toString() == "never");
}

TEST_CASE("an assembly's sheet is painted with its balloons and parts list", "[app][drawing]") {
    App app;
    auto assembly = std::make_unique<model::Document>(model::DocKind::Part, "Pinned");
    REQUIRE(assembly->execute(std::make_unique<model::MakeAssemblyCommand>()).empty());
    for (const auto& [name, size] : {std::pair<std::string, kernel::Vec3>{"Plate", {40, 20, 4}},
                                     std::pair<std::string, kernel::Vec3>{"Pin", {4, 4, 30}}}) {
        auto part = std::make_unique<model::Document>(model::DocKind::Part, name);
        REQUIRE(part->execute(std::make_unique<model::AddFeatureCommand>(
                                  std::make_unique<model::BoxFeature>("Box1", kernel::Vec3{}, size)))
                    .empty());
        REQUIRE(assembly->execute(std::make_unique<model::InsertPartCommand>(std::move(part), 1)).empty());
    }
    const DocId id = app.host.documents().add(std::move(assembly));
    REQUIRE(app.host.documents().setActive(id));
    settle();
    app.trigger("sb.drawings.new_sheet_model");
    CHECK(app.drawnView("Iso").balloons.size() == 2);
    app.canvas()->grab();  // it paints
    // The sheet's switches, in its side column.
    auto* balloons = field<QCheckBox>(app, "balloons");
    REQUIRE(balloons);
    CHECK(balloons->isChecked());
    REQUIRE(field<QCheckBox>(app, "parts_list"));
    balloons->setChecked(false);
    settle();
    CHECK_FALSE(app.doc().drawings().sheets[0].balloons);
    CHECK(app.drawnView("Iso").balloons.empty());
    app.canvas()->grab();
    // A view can show an exploded view.
    run(app, "explode.add", {{"name", std::string("Apart")}});
    app.canvas()->pickView(app.doc().drawings().sheets[0].views[0].id);
    settle();
    auto* exploded = field<QComboBox>(app, "exploded");
    REQUIRE(exploded);
    CHECK(exploded->count() == 2);
    exploded->setCurrentIndex(1);
    emit exploded->activated(1);
    settle();
    CHECK(app.doc().drawings().sheets[0].views[0].exploded == app.doc().explodedViews()[0].id);

    // Dragging a balloon (on Front, pulled apart): it stays where it's dropped, from its view's middle.
    run(app, "drawing.set_sheet", {{"balloons", true}});
    auto* c = app.canvas();
    const auto first = app.drawnView("Front").balloons.at(0);
    const QPointF from = c->toScreen(first.at);
    REQUIRE(c->balloonAt(from));
    app.drag(from, {-40, 30});
    const auto& moves = app.doc().drawings().sheets[0].balloonMoves;
    REQUIRE(moves.size() == 1);
    const auto to = c->toSheet(from + QPointF(-40, 30));
    const auto front = app.drawnView("Front");
    CHECK(moves[0].at.x == Catch::Approx(to.x - front.at.x).margin(1e-6));
    CHECK(moves[0].at.y == Catch::Approx(to.y - front.at.y).margin(1e-6));
    CHECK(front.balloons.at(0).moved);
    // Double-clicking it puts it back.
    const auto sendDouble = [&](QPointF at) {
        QMouseEvent e(QEvent::MouseButtonDblClick, at, c->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton,
                      Qt::NoModifier);
        QApplication::sendEvent(c, &e);
        settle();
    };
    sendDouble(c->toScreen(front.balloons.at(0).at));
    CHECK(app.doc().drawings().sheets[0].balloonMoves.empty());

    // Dragging the parts list table.
    run(app, "drawing.set_sheet", {{"parts_list", true}});
    const auto* drawn = c->drawn();
    REQUIRE(drawn);
    REQUIRE(drawn->partsList);
    const auto box = drawn->partsList->box;
    const QPointF in = c->toScreen({(box.min.x + box.max.x) / 2, (box.min.y + box.max.y) / 2});
    REQUIRE(c->onPartsList(in));
    app.drag(in, {-200, -100});
    const auto& at = app.doc().drawings().sheets[0].partsListAt;
    REQUIRE(at);
    const auto shift = c->toSheet(in + QPointF(-200, -100));
    const auto start = c->toSheet(in);
    CHECK(at->x == Catch::Approx(box.min.x + shift.x - start.x).margin(1e-6));
    CHECK(c->drawn()->partsList->moved);
    sendDouble(c->toScreen({c->drawn()->partsList->box.min.x + 5, c->drawn()->partsList->box.min.y + 3}));
    CHECK_FALSE(app.doc().drawings().sheets[0].partsListAt);
}

TEST_CASE("Add Sheets for Parts adds a sheet for each of an assembly's parts", "[app][drawing]") {
    App app;
    // Only for an assembly.
    CHECK_FALSE(app.shell->action("sb.drawings.add_part_sheets")->isEnabled());
    auto assembly = std::make_unique<model::Document>(model::DocKind::Part, "Pinned");
    REQUIRE(assembly->execute(std::make_unique<model::MakeAssemblyCommand>()).empty());
    for (const auto& [name, size] : {std::pair<std::string, kernel::Vec3>{"Plate", {40, 20, 4}},
                                     std::pair<std::string, kernel::Vec3>{"Pin", {4, 4, 30}}}) {
        auto part = std::make_unique<model::Document>(model::DocKind::Part, name);
        REQUIRE(part->execute(std::make_unique<model::AddFeatureCommand>(
                                  std::make_unique<model::BoxFeature>("Box1", kernel::Vec3{}, size)))
                    .empty());
        REQUIRE(assembly->execute(std::make_unique<model::InsertPartCommand>(std::move(part), 1)).empty());
    }
    const DocId id = app.host.documents().add(std::move(assembly));
    REQUIRE(app.host.documents().setActive(id));
    settle();
    app.trigger("sb.drawings.add_part_sheets");
    REQUIRE(app.tabs()->count() == 2);
    CHECK(app.tabs()->tabText(0) == "Plate");
    CHECK(app.tabs()->tabText(1) == "Pin");
    // The first one added is shown: the plate, by itself.
    REQUIRE(app.canvas()->drawn());
    CHECK(app.canvas()->drawn()->title.title == "Plate");
    auto* draws = field<QLabel>(app, "draws");
    REQUIRE(draws);
    CHECK(draws->text() == "The part Plate, by itself");
    CHECK(app.drawnView("Front").size.x / app.canvas()->drawn()->scale.factor() == Catch::Approx(40));
    app.canvas()->grab();
    // Sizes can be picked on it; and every part has a sheet now.
    CHECK(app.shell->action("sb.drawings.add_size")->isEnabled());
    CHECK_FALSE(app.shell->action("sb.drawings.add_part_sheets")->isEnabled());
    // One undo takes both away.
    REQUIRE(app.host.documents().undo(id));
    settle();
    CHECK(app.doc().drawings().sheets.empty());
}
