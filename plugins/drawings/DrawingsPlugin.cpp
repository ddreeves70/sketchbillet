// sb.drawings: the Drawing panel (a design's sheets, next to the 3D view) and
// the Drawing toolbar tab. See Drawings.h.

#include <QHBoxLayout>
#include <QPageLayout>
#include <QPainter>
#include <QPrintDialog>
#include <QPrinter>
#include <QSplitter>
#include <QTabBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <string>
#include <vector>

#include "DrawingsIcons.h"
#include "SheetPainter.h"
#include "SheetSide.h"
#include "sb/io/DrawingExport.h"
#include "sb/model/Document.h"
#include "sb/model/DrawingLayout.h"
#include "sb/plugin/Events.h"
#include "sb/plugins/Drawings.h"
#include "sb/ui/UiRegistry.h"

namespace sb::plugins {

namespace {

constexpr const char* kManifest = R"({
  "id": "sb.drawings",
  "name": "Drawings",
  "version": "0.1.0",
  "description": "The Drawing tab: a design's drawing sheets, with its views drawn as they print, next to the 3D view. Add sheets and views, drag views where they go, and export them as PDF or DXF.",
  "uses": ["sb.viewer", "sb.modeling"],
  "tier": "ui"
})";

constexpr const char* kPanelId = "sb.drawings.panel";

// The Drawing panel: the paper, and a tab for each sheet along its bottom.
class DrawingPanel : public QWidget {
public:
    explicit DrawingPanel(plugin::PluginContext& ctx) : ctx_(ctx) {
        setObjectName(QStringLiteral("sb.drawings.panelWidget"));
        canvas_ = new SheetCanvas(ctx, this);
        tabs_ = new QTabBar(this);
        tabs_->setObjectName(QStringLiteral("sb.drawings.sheets"));
        tabs_->setShape(QTabBar::RoundedSouth);
        tabs_->setDrawBase(false);
        tabs_->setExpanding(false);
        auto* add = new QToolButton(this);
        add->setObjectName(QStringLiteral("sb.drawings.add_sheet"));
        add->setText(QStringLiteral("+"));
        add->setToolTip(tr("Add a drawing sheet, with the front, top and side views."));
        add->setAutoRaise(true);
        auto* bottom = new QHBoxLayout;
        bottom->setContentsMargins(4, 0, 4, 2);
        bottom->addWidget(tabs_);
        bottom->addWidget(add);
        bottom->addStretch(1);
        // The sheet and its tabs on the right, the side column on the left.
        auto* right = new QWidget(this);
        auto* rightLayout = new QVBoxLayout(right);
        rightLayout->setContentsMargins(0, 0, 0, 0);
        rightLayout->setSpacing(0);
        canvas_->setParent(right);
        rightLayout->addWidget(canvas_, 1);
        rightLayout->addLayout(bottom);
        side_ = new SheetSide(ctx, canvas_, this);
        auto* split = new QSplitter(Qt::Horizontal, this);
        split->setObjectName(QStringLiteral("sb.drawings.split"));
        split->addWidget(side_);
        split->addWidget(right);
        split->setStretchFactor(0, 0);
        split->setStretchFactor(1, 1);
        split->setSizes({300, 1000});
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addWidget(split);
        connect(tabs_, &QTabBar::currentChanged, this, [this](int index) {
            if (syncing_ || index < 0) return;
            if (const auto id = SheetId::parse(tabs_->tabData(index).toString().toStdString())) {
                canvas_->showSheet(*id);
                side_->sync();
                ctx_.publish(plugin::ActionsChanged{});
            }
        });
        // A view picked on the sheet (or in the tree) shows in the side column.
        canvas_->onPick = [this] { side_->picked(); };
        connect(add, &QToolButton::clicked, this, [this] { addSheet(); });
        sync();
    }

    SheetCanvas* canvas() const { return canvas_; }

    // Adds a sheet to the open design (or, with drawing.add_part_sheets, one
    // for each of an assembly's parts), and shows the first one added.
    void addSheet(const std::string& command = "drawing.add_sheet") {
        auto& docs = ctx_.documents();
        const DocId file = docs.activeDesign();
        const auto* before = docs.find(file);
        const std::size_t had = before ? before->drawings().sheets.size() : 0;
        const auto problems = docs.run(file, command, {});
        if (!problems.empty()) {
            if (auto* ui = ctx_.service<ui::UiRegistry>()) ui->showProblems(problems);
            return;
        }
        if (const auto* doc = docs.find(file); doc && doc->drawings().sheets.size() > had)
            canvas_->showSheet(doc->drawings().sheets[had].id);
        sync();
    }

    // The sheet tabs as the design has them, and the canvas drawn again. Not
    // while the panel is hidden: laying out a sheet nobody sees can take seconds
    // (a big assembly's hidden lines), and showEvent() syncs.
    void sync() {
        if (!isVisible()) return;
        canvas_->redraw();
        const auto* doc = ctx_.documents().find(ctx_.documents().activeDesign());
        syncing_ = true;
        while (tabs_->count() > 0) tabs_->removeTab(0);
        if (doc) {
            for (const auto& s : doc->drawings().sheets) {
                const int at = tabs_->addTab(QString::fromStdString(s.name));
                tabs_->setTabData(at, QString::fromStdString(s.id.toString()));
                if (s.id == canvas_->sheet()) tabs_->setCurrentIndex(at);
            }
        }
        syncing_ = false;
        tabs_->setVisible(tabs_->count() > 0);
        side_->sync();
    }

protected:
    // While the sheet shows, so does the Drawing toolbar tab (unless a sketch is being edited).
    void showEvent(QShowEvent* event) override {
        QWidget::showEvent(event);
        if (ctx_.toolbarMode().empty()) ctx_.setToolbarMode(kDrawingMode);
        sync();
    }
    void hideEvent(QHideEvent* event) override {
        QWidget::hideEvent(event);
        if (ctx_.toolbarMode() == kDrawingMode) ctx_.setToolbarMode({});
    }

private:
    plugin::PluginContext& ctx_;
    SheetCanvas* canvas_ = nullptr;
    SheetSide* side_ = nullptr;
    QTabBar* tabs_ = nullptr;
    bool syncing_ = false;
};

// The panel, once the app has made it (none in sketchbillet_cli).
DrawingPanel*& panel() {
    static DrawingPanel* p = nullptr;
    return p;
}

const model::Document* openDesign(plugin::PluginContext& ctx) {
    return ctx.documents().find(ctx.documents().activeDesign());
}

// The sheet showing, or the design's first.
const model::Sheet* shownSheet(plugin::PluginContext& ctx) {
    const auto* doc = openDesign(ctx);
    if (!doc || doc->drawings().sheets.empty()) return nullptr;
    if (panel())
        if (const auto* s = doc->drawings().findSheet(panel()->canvas()->sheet())) return s;
    return &doc->drawings().sheets.front();
}

const model::DrawingView* pickedView(plugin::PluginContext& ctx) {
    const auto* sheet = shownSheet(ctx);
    return sheet && panel() ? sheet->findView(panel()->canvas()->pickedView()) : nullptr;
}

void run(plugin::PluginContext& ctx, const std::string& command, const model::Args& args) {
    auto& docs = ctx.documents();
    const auto problems = docs.run(docs.activeDesign(), command, args);
    if (!problems.empty())
        if (auto* ui = ctx.service<ui::UiRegistry>()) ui->showProblems(problems);
}

// Export > PDF (every sheet) or DXF (the one showing).
void exportDrawing(plugin::PluginContext& ctx, bool pdf) {
    auto* ui = ctx.service<ui::UiRegistry>();
    auto& docs = ctx.documents();
    const auto* doc = openDesign(ctx);
    const auto* report = doc ? docs.lastRebuild(docs.activeDesign()) : nullptr;
    auto* kernel = docs.kernel();
    const auto* shown = shownSheet(ctx);
    if (!ui || !doc || !report || !kernel || !shown) return;
    const QString name = QString::fromStdString(doc->name());
    const QString file =
        pdf ? ui->askSaveFile(QObject::tr("Export drawing"), QObject::tr("PDF, to print or send (*.pdf)"),
                              name + QStringLiteral(".pdf"))
            : ui->askSaveFile(
                  QObject::tr("Export drawing sheet"), QObject::tr("DXF, for other CAD programs (*.dxf)"),
                  name + QStringLiteral(" ") + QString::fromStdString(shown->name) + QStringLiteral(".dxf"));
    if (file.isEmpty()) return;
    const std::filesystem::path path(file.toStdWString());
    Diagnostics problems;
    if (pdf) {
        std::vector<model::DrawnSheet> sheets;
        for (const auto& s : doc->drawings().sheets)
            sheets.push_back(model::drawSheet(*doc, *report, *kernel, s));
        problems = io::writePdf(sheets, doc->name(), path);
    } else {
        problems = io::writeDxf(model::drawSheet(*doc, *report, *kernel, *shown), path);
    }
    if (!problems.empty()) {
        ui->showProblems(problems);
        return;
    }
    ui->showMessage(
        QObject::tr("Exported %1 to %2").arg(name, QString::fromStdWString(path.filename().wstring())));
}

// File > Print drawing, or Print on the Drawing tab: every sheet, a page each,
// on paper of its size, at its real size.
void printDrawing(plugin::PluginContext& ctx) {
    auto& docs = ctx.documents();
    const auto* doc = openDesign(ctx);
    const auto* report = doc ? docs.lastRebuild(docs.activeDesign()) : nullptr;
    auto* kernel = docs.kernel();
    if (!doc || !report || !kernel || doc->drawings().empty()) return;
    std::vector<model::DrawnSheet> sheets;
    for (const auto& s : doc->drawings().sheets)
        sheets.push_back(model::drawSheet(*doc, *report, *kernel, s));

    // Each page as its sheet: its size, turned its way, with no margins (the
    // sheet has its own 10 mm border).
    const auto layoutOf = [](const model::DrawnSheet& sheet) {
        const double w = sheet.size.x, h = sheet.size.y;
        return QPageLayout(QPageSize(QSizeF(std::min(w, h), std::max(w, h)), QPageSize::Millimeter, QString(),
                                     QPageSize::ExactMatch),
                           w > h ? QPageLayout::Landscape : QPageLayout::Portrait, QMarginsF(0, 0, 0, 0));
    };
    QPrinter printer(QPrinter::HighResolution);
    printer.setFullPage(true);
    printer.setDocName(QString::fromStdString(doc->name()));
    printer.setPageLayout(layoutOf(sheets.front()));
    if (!printWindow()(printer)) return;

    QPainter p;
    for (std::size_t i = 0; i < sheets.size(); ++i) {
        if (i > 0) {
            printer.setPageLayout(layoutOf(sheets[i]));
            printer.newPage();
        } else if (!p.begin(&printer)) {
            if (auto* ui = ctx.service<ui::UiRegistry>())
                ui->showProblems({{"print.failed",
                                   Severity::Error,
                                   "The drawing couldn't be printed. Check the printer is on and connected, "
                                   "or export a PDF and print that.",
                                   {}}});
            return;
        }
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF page = printer.paperRect(QPrinter::DevicePixel);
        paintSheet(p, sheets[i], {page.topLeft(), printer.resolution() / 25.4}, true);
    }
    p.end();
}

void registerDrawings(plugin::PluginContext& ctx) {
    ctx.addTab({.name = "Drawing", .always = false, .mode = kDrawingMode});
    // The student's name, class and teacher, from the last title block they typed them in.
    SheetSide::remember(ctx);
    auto* ui = ctx.service<ui::UiRegistry>();

    const auto hasSheet = [&ctx] { return shownSheet(ctx) != nullptr; };
    const auto addSheet = [&ctx, ui] {
        if (panel()) {
            if (ui) ui->showPanel(kPanelId);
            panel()->addSheet();
        } else {
            run(ctx, "drawing.add_sheet", {});
        }
    };

    ctx.addAction(
        {.id = "sb.drawings.new_sheet",
         .text = "New Sheet",
         .menu = "Drawing/Sheet",
         .toolbar = true,
         .icon = std::string(icons::drawings::sheet_svg),
         .tip = "Add a drawing sheet, with the front, top and side views, lined up, and a title block.",
         .run = addSheet});
    ctx.addAction(
        {.id = "sb.drawings.add_part_sheets",
         .text = "Add Sheets for Parts",
         .menu = "Drawing/Sheet",
         .tip = "Add a sheet for each of the assembly's parts that hasn't one: the part by itself, with its "
                "sizes, named after it.",
         .run =
             [&ctx, ui] {
                 if (panel()) {
                     if (ui) ui->showPanel(kPanelId);
                     panel()->addSheet("drawing.add_part_sheets");
                 } else {
                     run(ctx, "drawing.add_part_sheets", {});
                 }
             },
         .enabled =
             [&ctx] {
                 const auto* doc = openDesign(ctx);
                 if (!doc || doc->kind() != model::DocKind::Assembly) return false;
                 const auto& sheets = doc->drawings().sheets;
                 for (const auto* part : doc->parts())
                     if (std::none_of(sheets.begin(), sheets.end(),
                                      [&](const model::Sheet& s) { return s.part == part->id(); }))
                         return true;
                 return false;
             }});
    ctx.addAction(
        {.id = "sb.drawings.new_sheet_model",
         .text = "New drawing sheet",
         .menu = "Model/Make",
         .icon = std::string(icons::drawings::sheet_svg),
         .tip = "Add a drawing sheet of this design, with its front, top and side views, and show it.",
         .run = addSheet});

    ctx.addAction({.id = "sb.drawings.show",
                   .text = "Show drawing sheets",
                   .menu = "Model/Make",
                   .tip = "Show this design's drawing sheets, on the Drawing tab next to the 3D view.",
                   .run =
                       [ui] {
                           if (ui) ui->showPanel(kPanelId);
                       },
                   .enabled = [&ctx] { return openDesign(ctx) && !openDesign(ctx)->drawings().empty(); }});

    // Base views: one item for each side.
    for (const auto side :
         {model::ViewSide::Front, model::ViewSide::Back, model::ViewSide::Left, model::ViewSide::Right,
          model::ViewSide::Top, model::ViewSide::Bottom, model::ViewSide::Iso}) {
        ctx.addAction({.id = std::string("sb.drawings.base_view.") + model::sideName(side),
                       .text = model::sideTitle(side),
                       .menu = "Drawing/Views/Base view",
                       .tip = std::string("Add a view of the ") + model::sideName(side) +
                              ", placed by itself. Drag it where you want it.",
                       .run =
                           [&ctx, side] {
                               if (const auto* s = shownSheet(ctx))
                                   run(ctx, "drawing.add_view",
                                       {{"sheet", s->name}, {"side", std::string(model::sideName(side))}});
                           },
                       .enabled = hasSheet});
    }
    ctx.addAction(
        {.id = "sb.drawings.iso_view",
         .text = "Iso View",
         .menu = "Drawing/Views",
         .toolbar = true,
         .icon = std::string(icons::drawings::iso_view_svg),
         .tip = "Add a view from a corner (front, right and above at once), to show the part's shape.",
         .run =
             [&ctx] {
                 if (const auto* s = shownSheet(ctx))
                     run(ctx, "drawing.add_view", {{"sheet", s->name}, {"side", std::string("iso")}});
             },
         .enabled = hasSheet});
    ctx.addAction({.id = "sb.drawings.add_section",
                   .text = "Section",
                   .menu = "Drawing/Views",
                   .toolbar = true,
                   .toolbarMode = kDrawingMode,
                   .icon = std::string(icons::drawings::add_section_svg),
                   .tip = "Add a section view, to show the inside: drag across a view where you want to cut "
                          "it, then click the side to look toward. Esc stops.",
                   .run =
                       [] {
                           if (panel()) panel()->canvas()->setSectionTool(!panel()->canvas()->sectionTool());
                       },
                   .checked = [] { return panel() && panel()->canvas()->sectionTool(); },
                   .enabled =
                       [&ctx] {
                           const auto* s = shownSheet(ctx);
                           return s && std::any_of(s->views.begin(), s->views.end(),
                                                   [](const model::DrawingView& v) {
                                                       return v.side != model::ViewSide::Iso && !v.section;
                                                   });
                       }});

    // Projected views: from the picked view, one item for each side next to it.
    for (const auto side :
         {model::ViewSide::Top, model::ViewSide::Bottom, model::ViewSide::Left, model::ViewSide::Right,
          model::ViewSide::Front, model::ViewSide::Back, model::ViewSide::Iso}) {
        ctx.addAction(
            {.id = std::string("sb.drawings.projected_view.") + model::sideName(side),
             .text = model::sideTitle(side),
             .menu = "Drawing/Views/Projected view",
             .tip = std::string("Add the ") + model::sideName(side) +
                    " view, made from the view you picked: lined up with it, at its scale.",
             .run =
                 [&ctx, side] {
                     const auto* s = shownSheet(ctx);
                     const auto* v = pickedView(ctx);
                     if (s && v)
                         run(ctx, "drawing.add_projected_view",
                             {{"sheet", s->name},
                              {"from", v->name},
                              {"side", std::string(model::sideName(side))}});
                 },
             .enabled =
                 [&ctx, side] {
                     const auto* doc = openDesign(ctx);
                     const auto* v = pickedView(ctx);
                     return v && doc && doc->drawings().projection &&
                            model::projectedPlace(v->side, side, *doc->drawings().projection).has_value();
                 }});
    }

    // Delete takes off the picked size, or the picked view.
    const auto pickedSize = [&ctx]() -> std::string {
        return panel() && shownSheet(ctx) ? panel()->canvas()->pickedSize() : std::string();
    };
    ctx.addAction(
        {.id = "sb.drawings.delete_view",
         .text = "Delete",
         .menu = "Drawing/Views",
         .shortcut = "Delete",
         .toolbar = true,
         .toolbarMode = kDrawingMode,
         .icon = std::string(icons::drawings::delete_view_svg),
         .tip = "Take the picked view off the sheet, with the views made from it; or the picked size.",
         .run =
             [&ctx, pickedSize] {
                 const auto* s = shownSheet(ctx);
                 const auto* doc = openDesign(ctx);
                 if (const auto key = pickedSize(); s && doc && !key.empty()) {
                     const auto* picked = s->findPicked(key);
                     run(ctx, "drawing.remove_size",
                         {{"sheet", s->name},
                          {"size",
                           picked ? picked->name : model::sizeName(model::sheetDesign(*doc, *s), key)}});
                     return;
                 }
                 const auto* v = pickedView(ctx);
                 if (s && v) run(ctx, "drawing.delete_view", {{"sheet", s->name}, {"view", v->name}});
             },
         .enabled = [&ctx, pickedSize] { return pickedView(ctx) != nullptr || !pickedSize().empty(); }});
    ctx.addAction(
        {.id = "sb.drawings.add_size",
         .text = "Size",
         .menu = "Drawing/Sizes",
         .toolbar = true,
         .toolbarMode = kDrawingMode,
         .icon = std::string(icons::drawings::add_size_svg),
         .tip = "Add a size of your own: click one or two lines on a view, then where the size goes. "
                "Esc stops.",
         .run =
             [] {
                 if (panel()) panel()->canvas()->setSizeTool(!panel()->canvas()->sizeTool());
             },
         .checked = [] { return panel() && panel()->canvas()->sizeTool(); },
         .enabled =
             [&ctx] {
                 const auto* doc = ctx.documents().find(ctx.documents().activeDesign());
                 const auto* s = shownSheet(ctx);
                 return doc && (doc->kind() == model::DocKind::Part || (s && s->part)) && s &&
                        std::any_of(s->views.begin(), s->views.end(), [](const model::DrawingView& v) {
                            return v.side != model::ViewSide::Iso;
                        });
             }});
    ctx.addAction(
        {.id = "sb.drawings.arrange_sizes",
         .text = "Arrange Sizes",
         .menu = "Drawing/Sizes",
         .toolbar = true,
         .toolbarMode = kDrawingMode,
         .icon = std::string(icons::drawings::arrange_sizes_svg),
         .tip = "Lay the sheet's sizes out again by themselves: the ones you moved go back, and so do "
                "an assembly's balloons and parts list.",
         .run =
             [&ctx] {
                 if (const auto* s = shownSheet(ctx)) run(ctx, "drawing.arrange_sizes", {{"sheet", s->name}});
             },
         .enabled =
             [&ctx] {
                 const auto* s = shownSheet(ctx);
                 return s && std::any_of(s->sizes.begin(), s->sizes.end(),
                                         [](const model::SizeChange& c) { return c.out || c.bend; });
             }});

    ctx.addAction({.id = "sb.drawings.export_pdf",
                   .text = "Export PDF...",
                   .menu = "Drawing/Export",
                   .toolbar = true,
                   .buttonText = "PDF",
                   .icon = std::string(icons::drawings::export_drawing_svg),
                   .tip = "Save every sheet as a PDF, a page each, to print (at 100%) or send.",
                   .run = [&ctx] { exportDrawing(ctx, true); },
                   .enabled = hasSheet});
    ctx.addAction({.id = "sb.drawings.print",
                   .text = "Print...",
                   .menu = "Drawing/Export",
                   .shortcut = "Ctrl+P",
                   .toolbar = true,
                   .toolbarMode = kDrawingMode,
                   .icon = std::string(icons::drawings::print_svg),
                   .tip = "Print every sheet, a page each, at its real size.",
                   .run = [&ctx] { printDrawing(ctx); },
                   .enabled = hasSheet});
    ctx.addAction({.id = "sb.drawings.export_dxf",
                   .text = "Export DXF...",
                   .menu = "Drawing/Export",
                   .tip = "Save the sheet that's showing as a DXF, for other CAD programs.",
                   .run = [&ctx] { exportDrawing(ctx, false); },
                   .enabled = hasSheet});

    // The panel's sheet is drawn again when the design changes: once, when it's
    // rebuilt. With a kernel a rebuild always follows a change, so the change
    // itself is skipped (drawing it then would use the old rebuild, and lay the
    // sheet out twice).
    const auto changed = [] {
        if (panel()) panel()->sync();
    };
    ctx.listen<plugin::RebuildFinished>([changed](const auto&) { changed(); });
    ctx.listen<plugin::DocumentChanged>([&ctx, changed](const auto&) {
        if (!ctx.documents().kernel()) changed();
    });
    ctx.listen<plugin::ActiveDocumentChanged>([changed](const auto&) {
        if (panel()) panel()->canvas()->showSheet({});
        changed();
    });
    ctx.listen<plugin::DocumentClosed>([changed](const auto&) { changed(); });

    if (!ui) return;  // sketchbillet_cli: the actions, no panel
    ui->addPanel({.id = kPanelId,
                  .title = QObject::tr("Drawing"),
                  .area = ui::PanelArea::Center,
                  .create =
                      [&ctx] {
                          auto* p = new DrawingPanel(ctx);
                          panel() = p;
                          QObject::connect(p, &QObject::destroyed, [] { panel() = nullptr; });
                          return p;
                      },
                  .icon = std::string(icons::drawings::sheet_svg)});
}

}  // namespace

std::function<bool(QPrinter&)>& printWindow() {
    static std::function<bool(QPrinter&)> window = [](QPrinter& printer) {
        QPrintDialog dialog(&printer);
        dialog.setWindowTitle(QObject::tr("Print drawing"));
        return dialog.exec() == QDialog::Accepted;
    };
    return window;
}

plugin::BuiltinPlugin drawingsPlugin() {
    return {kManifest, &registerDrawings};
}

}  // namespace sb::plugins
