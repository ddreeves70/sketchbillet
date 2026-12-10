// The Drawing panel's side column: the design's sheets with their views, and a
// form for the picked one (a sheet: its paper, scale, projection and title block;
// a view: its name, scale and lines). Every change runs a drawing.* command.

#include "SheetSide.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

#include "sb/model/Document.h"
#include "sb/model/DrawingLayout.h"
#include "sb/ui/UiRegistry.h"

namespace sb::plugins {

namespace {

QString qs(const std::string& s) {
    return QString::fromStdString(s);
}

const model::Document* openDesign(plugin::PluginContext& ctx) {
    return ctx.documents().find(ctx.documents().activeDesign());
}

QString paperTitle(model::PaperSize p) {
    switch (p) {
        case model::PaperSize::Letter:
            return QObject::tr("Letter");
        case model::PaperSize::A4:
            return QStringLiteral("A4");
        case model::PaperSize::Tabloid:
            return QObject::tr("Tabloid");
        case model::PaperSize::A3:
            return QStringLiteral("A3");
    }
    return {};
}

// The title block lines the plugin remembers, by their command argument.
constexpr const char* kRemembered[] = {"drawn_by", "class", "teacher"};

}  // namespace

SheetSide::SheetSide(plugin::PluginContext& ctx, SheetCanvas* canvas, QWidget* parent)
    : QWidget(parent), ctx_(ctx), canvas_(canvas) {
    setObjectName(QStringLiteral("sb.drawings.side"));
    tree_ = new QTreeWidget(this);
    tree_->setObjectName(QStringLiteral("sb.drawings.side.tree"));
    tree_->setHeaderHidden(true);
    tree_->setColumnCount(2);
    tree_->header()->setStretchLastSection(false);
    tree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tree_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    tree_->setRootIsDecorated(true);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->addWidget(tree_, 2);
    // The form scrolls when it's taller than the room for it, rather than squeezing its fields.
    auto* scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("sb.drawings.side.scroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* holder = new QWidget(scroll);
    formHost_ = new QVBoxLayout(holder);
    formHost_->setContentsMargins(0, 0, 0, 0);
    formHost_->addStretch(1);
    scroll->setWidget(holder);
    layout->addWidget(scroll, 3);
    setMinimumWidth(290);

    // Picking in the tree picks on the sheet.
    connect(tree_, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* item) {
        if (syncing_ || !item) return;
        const QString key = item->data(0, Qt::UserRole).toString();
        const auto sheet = SheetId::parse(item->data(0, Qt::UserRole + 1).toString().toStdString());
        if (sheet && !(*sheet == canvas_->sheet())) canvas_->showSheet(*sheet);
        fromTree_ = true;
        if (key.startsWith(QStringLiteral("view:"))) {
            if (const auto view = DrawingViewId::parse(key.mid(5).toStdString())) canvas_->pickView(*view);
        } else {
            canvas_->pickView({});
        }
        fromTree_ = false;
        buildForm();
        ctx_.publish(plugin::ActionsChanged{});
    });
    sync();
}

void SheetSide::sync() {
    syncing_ = true;
    buildTree();
    syncing_ = false;
    buildForm();
}

void SheetSide::picked() {
    if (fromTree_) return;  // the tree's own pick: it shows the form when done
    sync();
}

void SheetSide::buildTree() {
    tree_->clear();
    const auto* doc = openDesign(ctx_);
    if (!doc) return;
    for (const auto& s : doc->drawings().sheets) {
        auto* sheetItem =
            new QTreeWidgetItem(tree_, {qs(s.name), QString::fromLatin1(model::paperName(s.paper))});
        sheetItem->setData(0, Qt::UserRole, QStringLiteral("sheet:") + qs(s.id.toString()));
        sheetItem->setData(0, Qt::UserRole + 1, qs(s.id.toString()));
        sheetItem->setExpanded(true);
        for (const auto& v : s.views) {
            // Its side, if its name doesn't say it already ("Back 2" does; "Plan" doesn't).
            const bool named = qs(v.name).startsWith(QString::fromLatin1(model::sideTitle(v.side)));
            auto* viewItem = new QTreeWidgetItem(
                sheetItem, {qs(v.name), named ? QString() : QString::fromLatin1(model::sideName(v.side))});
            viewItem->setData(0, Qt::UserRole, QStringLiteral("view:") + qs(v.id.toString()));
            viewItem->setData(0, Qt::UserRole + 1, qs(s.id.toString()));
            if (s.id == canvas_->sheet() && v.id == canvas_->pickedView()) tree_->setCurrentItem(viewItem);
        }
        if (s.id == canvas_->sheet() && canvas_->pickedView() == DrawingViewId{})
            tree_->setCurrentItem(sheetItem);
    }
    if (auto* current = tree_->currentItem()) tree_->scrollToItem(current);
}

void SheetSide::run(const std::string& command, const model::Args& args) {
    auto& docs = ctx_.documents();
    const auto problems = docs.run(docs.activeDesign(), command, args);
    if (!problems.empty())
        if (auto* ui = ctx_.service<ui::UiRegistry>()) ui->showProblems(problems);
}

void SheetSide::remember(plugin::PluginContext& ctx) {
    auto defaults = model::drawingDefaults();
    auto& settings = ctx.settings();
    defaults.drawnBy = settings.text("drawnBy", defaults.drawnBy);
    defaults.className = settings.text("className", defaults.className);
    defaults.teacher = settings.text("teacher", defaults.teacher);
    model::setDrawingDefaults(defaults);
}

void SheetSide::buildForm() {
    // The old form goes quietly: its fields may be what changed the design.
    QWidget* focused = focusWidget();
    const QString refocus =
        focused && form_ && form_->isAncestorOf(focused) ? focused->objectName() : QString();
    if (form_) {
        for (auto* w : form_->findChildren<QWidget*>()) w->blockSignals(true);
        form_->hide();
        form_->deleteLater();
    }
    form_ = new QWidget(this);
    form_->setObjectName(QStringLiteral("sb.drawings.side.form"));
    formHost_->insertWidget(0, form_);  // above the stretch
    auto* layout = new QFormLayout(form_);
    layout->setContentsMargins(0, 6, 0, 0);
    layout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    const auto* doc = openDesign(ctx_);
    const auto* sheet = doc ? doc->drawings().findSheet(canvas_->sheet()) : nullptr;
    if (!doc || !sheet) {
        auto* none =
            new QLabel(tr("No drawing sheets yet. Click + below the sheet, or New Sheet on the Drawing "
                          "tab."),
                       form_);
        none->setWordWrap(true);
        layout->addRow(none);
        return;
    }
    const auto* drawn = canvas_->drawn();
    const std::string sheetName = sheet->name;
    const auto field = [&](QWidget* w, const char* name) {
        w->setObjectName(QStringLiteral("sb.drawings.field.") + QString::fromLatin1(name));
        return w;
    };
    // A line of text that runs a command when the student is done typing in it.
    const auto lineEdit = [&](const char* name, const std::string& value, const QString& placeholder,
                              std::function<void(const std::string&)> done) {
        auto* edit = static_cast<QLineEdit*>(field(new QLineEdit(qs(value), form_), name));
        edit->setPlaceholderText(placeholder);
        connect(edit, &QLineEdit::editingFinished, form_, [edit, value, done] {
            const std::string now = edit->text().trimmed().toStdString();
            if (now != value) done(now);
        });
        return edit;
    };
    const auto scaleBox = [&](const char* name, const QString& own,
                              const std::optional<model::DrawingScale>& set, const char* noneWord,
                              std::function<void(const std::string&)> pick) {
        auto* box = static_cast<QComboBox*>(field(new QComboBox(form_), name));
        box->addItem(own, QString::fromLatin1(noneWord));
        for (const auto& s : model::scales()) box->addItem(qs(model::scaleText(s)), qs(model::scaleText(s)));
        if (set) {
            const int at = box->findData(qs(model::scaleText(*set)));
            if (at < 0) box->addItem(qs(model::scaleText(*set)), qs(model::scaleText(*set)));
            box->setCurrentIndex(box->findData(qs(model::scaleText(*set))));
        }
        connect(box, &QComboBox::activated, form_,
                [box, pick](int i) { pick(box->itemData(i).toString().toStdString()); });
        return box;
    };

    const auto* view = sheet->findView(canvas_->pickedView());
    if (!view) {
        // The sheet.
        auto* heading = new QLabel(QStringLiteral("<b>%1</b>").arg(qs(sheetName).toHtmlEscaped()), form_);
        layout->addRow(heading);
        layout->addRow(tr("Name"), lineEdit("name", sheetName, {}, [this, sheetName](const std::string& now) {
                           run("drawing.set_sheet", {{"sheet", sheetName}, {"name", now}});
                       }));
        // A sheet for one of an assembly's parts: which.
        if (sheet->part) {
            const auto* part = doc->findPart(*sheet->part);
            auto* draws = field(new QLabel(part ? tr("The part %1, by itself").arg(qs(part->name()))
                                                : tr("A part that's gone: delete this sheet"),
                                           form_),
                                "draws");
            draws->setToolTip(
                tr("Change the part in its own file; here you can move, remove and pick its "
                   "sizes."));
            layout->addRow(tr("Draws"), draws);
        }
        auto* paper = static_cast<QComboBox*>(field(new QComboBox(form_), "paper"));
        for (const auto p : {model::PaperSize::Letter, model::PaperSize::A4, model::PaperSize::Tabloid,
                             model::PaperSize::A3}) {
            const auto size = model::paperSize(p);
            paper->addItem(tr("%1, %2 x %3 mm").arg(paperTitle(p)).arg(size.x).arg(size.y),
                           QString::fromLatin1(model::paperName(p)));
            if (p == sheet->paper) paper->setCurrentIndex(paper->count() - 1);
        }
        connect(paper, &QComboBox::activated, form_, [this, paper, sheetName](int i) {
            run("drawing.set_sheet",
                {{"sheet", sheetName}, {"paper", paper->itemData(i).toString().toStdString()}});
        });
        layout->addRow(tr("Paper"), paper);
        auto* portrait =
            static_cast<QCheckBox*>(field(new QCheckBox(tr("Taller than wide"), form_), "portrait"));
        portrait->setChecked(sheet->portrait);
        connect(portrait, &QCheckBox::toggled, form_, [this, sheetName](bool on) {
            run("drawing.set_sheet", {{"sheet", sheetName}, {"portrait", on}});
        });
        layout->addRow(tr("Portrait"), portrait);
        const QString picked = drawn && drawn->scalePicked
                                   ? tr("By itself (now %1)").arg(qs(model::scaleText(drawn->scale)))
                                   : tr("By itself");
        layout->addRow(
            tr("Scale"),
            scaleBox("scale", picked, sheet->scale, "auto", [this, sheetName](const std::string& s) {
                run("drawing.set_scale", {{"sheet", sheetName}, {"scale", s}});
            }));
        auto* projection = static_cast<QComboBox*>(field(new QComboBox(form_), "projection"));
        projection->addItem(tr("Third angle (US)"), QStringLiteral("third"));
        projection->addItem(tr("First angle (Europe)"), QStringLiteral("first"));
        projection->setToolTip(tr("Third angle puts the top view above the front; first angle, below it."));
        projection->setCurrentIndex(doc->drawings().projection == model::Projection::FirstAngle ? 1 : 0);
        connect(projection, &QComboBox::activated, form_, [this, projection](int i) {
            run("drawing.set_projection", {{"projection", projection->itemData(i).toString().toStdString()}});
        });
        layout->addRow(tr("Projection"), projection);

        // Its sizes: parameter names, center marks, and the ones the student removed.
        auto* names = static_cast<QCheckBox*>(field(new QCheckBox(tr("Parameter names"), form_), "names"));
        names->setChecked(sheet->names);
        names->setToolTip(tr("Show a parameter's name on a size that comes from it, like width = 80.00."));
        connect(names, &QCheckBox::toggled, form_, [this, sheetName](bool on) {
            run("drawing.set_sheet", {{"sheet", sheetName}, {"names", on}});
        });
        layout->addRow(tr("Sizes"), names);
        auto* marks =
            static_cast<QCheckBox*>(field(new QCheckBox(tr("Crosses and lines on holes"), form_), "marks"));
        marks->setChecked(sheet->centerMarks);
        connect(marks, &QCheckBox::toggled, form_, [this, sheetName](bool on) {
            run("drawing.set_sheet", {{"sheet", sheetName}, {"center_marks", on}});
        });
        layout->addRow(tr("Center marks"), marks);
        // An assembly's parts list and balloons.
        if (doc->kind() == model::DocKind::Assembly && !sheet->part) {
            auto* list = static_cast<QCheckBox*>(
                field(new QCheckBox(tr("A table of the parts"), form_), "parts_list"));
            list->setChecked(sheet->partsList);
            list->setToolTip(
                tr("A table above the title block: each part's item number, name, count, "
                   "material and mass."));
            connect(list, &QCheckBox::toggled, form_, [this, sheetName](bool on) {
                run("drawing.set_sheet", {{"sheet", sheetName}, {"parts_list", on}});
            });
            layout->addRow(tr("Parts list"), list);
            auto* balloons =
                static_cast<QCheckBox*>(field(new QCheckBox(tr("Numbers on the parts"), form_), "balloons"));
            balloons->setChecked(sheet->balloons);
            balloons->setToolTip(
                tr("Circles round one view, each with a part's item number from the parts list."));
            connect(balloons, &QCheckBox::toggled, form_, [this, sheetName](bool on) {
                run("drawing.set_sheet", {{"sheet", sheetName}, {"balloons", on}});
            });
            layout->addRow(tr("Balloons"), balloons);
        }
        const auto removed = std::count_if(sheet->sizes.begin(), sheet->sizes.end(),
                                           [](const model::SizeChange& c) { return c.removed; });
        if (removed > 0) {
            auto* back =
                static_cast<QPushButton*>(field(new QPushButton(tr("Bring them back"), form_), "restore"));
            back->setToolTip(tr("Put back the sizes you removed, and lay every size out again."));
            connect(back, &QPushButton::clicked, form_, [this, sheetName] {
                run("drawing.arrange_sizes", {{"sheet", sheetName}, {"removed", true}});
            });
            layout->addRow(removed == 1 ? tr("1 size removed") : tr("%1 sizes removed").arg(removed), back);
        }

        // The title block: an empty line shows what it's filled in with.
        auto* title = new QGroupBox(tr("Title block"), form_);
        auto* rows = new QFormLayout(title);
        const auto shown = drawn ? drawn->title : model::TitleBlock{};
        const auto& t = sheet->title;
        struct Line {
            const char* key;
            QString label;
            const std::string& value;
            const std::string& filled;
        };
        const Line lines[] = {{"title", tr("Title"), t.title, shown.title},
                              {"material", tr("Material"), t.material, shown.material},
                              {"drawn_by", tr("Drawn by"), t.drawnBy, shown.drawnBy},
                              {"class", tr("Class"), t.className, shown.className},
                              {"teacher", tr("Teacher"), t.teacher, shown.teacher},
                              {"date", tr("Date"), t.date, shown.date}};
        for (const auto& line : lines) {
            const std::string key = line.key;
            rows->addRow(line.label, lineEdit(line.key, line.value, qs(line.filled),
                                              [this, sheetName, key](const std::string& now) {
                                                  run("drawing.set_title",
                                                      {{"sheet", sheetName}, {key, now}});
                                                  // Your name, class and teacher go on your next sheets too.
                                                  for (const char* r : kRemembered) {
                                                      if (key != r) continue;
                                                      const char* setting = key == "drawn_by" ? "drawnBy"
                                                                            : key == "class"  ? "className"
                                                                                              : "teacher";
                                                      ctx_.settings().set(setting, now);
                                                      remember(ctx_);
                                                  }
                                              }));
        }
        layout->addRow(title);
    } else {
        // A view.
        const std::string viewName = view->name;
        const auto* base = view->from.isNil() ? nullptr : sheet->findView(view->from);
        auto* heading = new QLabel(QStringLiteral("<b>%1</b>").arg(qs(viewName).toHtmlEscaped()), form_);
        layout->addRow(heading);
        layout->addRow(tr("Name"),
                       lineEdit("name", viewName, {}, [this, sheetName, viewName](const std::string& now) {
                           run("drawing.set_view", {{"sheet", sheetName}, {"view", viewName}, {"name", now}});
                       }));
        layout->addRow(
            tr("Looks at"),
            field(new QLabel(tr("the %1").arg(QString::fromLatin1(model::sideName(view->side))), form_),
                  "side"));
        const model::DrawnView* shownView = nullptr;
        if (drawn)
            for (const auto& v : drawn->views)
                if (v.id == view->id) shownView = &v;
        const QString atScale = shownView ? qs(model::scaleText(shownView->scale)) : QString();
        if (base) {
            layout->addRow(tr("Made from"), field(new QLabel(qs(base->name), form_), "from"));
            // A section: where it's cut, and its letter.
            if (view->section) {
                const char* axis =
                    view->side == model::ViewSide::Top || view->side == model::ViewSide::Bottom   ? "z"
                    : view->side == model::ViewSide::Front || view->side == model::ViewSide::Back ? "y"
                                                                                                  : "x";
                const std::string cutAt = view->section->at
                                              ? QString::number(*view->section->at, 'f', 2).toStdString()
                                              : std::string();
                auto* cut = lineEdit(
                    "cut_at", cutAt, tr("the middle"), [this, sheetName, viewName](const std::string& now) {
                        run("drawing.set_view", {{"sheet", sheetName},
                                                 {"view", viewName},
                                                 {"cut_at", now.empty() ? std::string("middle") : now}});
                    });
                cut->setToolTip(
                    tr("Where it's cut, in mm along %1 (up from the model's 0, 0, 0 for z). Leave it "
                       "empty to cut through the middle.")
                        .arg(QString::fromLatin1(axis)));
                layout->addRow(tr("Cut at (%1, mm)").arg(QString::fromLatin1(axis)), cut);
                layout->addRow(tr("Letter"),
                               lineEdit("label", view->section->label, {},
                                        [this, sheetName, viewName](const std::string& now) {
                                            run("drawing.set_view",
                                                {{"sheet", sheetName}, {"view", viewName}, {"label", now}});
                                        }));
                // An assembly's parts: cut by their shape (a pin isn't), always, or never.
                if (doc->kind() == model::DocKind::Assembly && !sheet->part) {
                    auto* parts = new QLabel(tr("Cut these parts:"), form_);
                    parts->setToolTip(
                        tr("By its shape: a long round part (a pin, an axle, a round screw) "
                           "isn't cut along its middle, as drawings show them; the others are."));
                    layout->addRow(parts);
                    for (const auto* part : doc->parts()) {
                        const std::string name = "part_cut." + part->name();
                        auto* box = static_cast<QComboBox*>(field(new QComboBox(form_), name.c_str()));
                        box->addItem(tr("By its shape"), QStringLiteral("auto"));
                        box->addItem(tr("Always"), QStringLiteral("always"));
                        box->addItem(tr("Never"), QStringLiteral("never"));
                        if (const auto* said = doc->drawings().findPartCut(part->id()))
                            box->setCurrentIndex(said->cut ? 1 : 2);
                        const std::string partName = part->name();
                        connect(box, &QComboBox::activated, form_, [this, box, partName](int i) {
                            run("drawing.set_part_cut",
                                {{"part", partName}, {"cut", box->itemData(i).toString().toStdString()}});
                        });
                        layout->addRow(qs(part->name()), box);
                    }
                }
            }
            layout->addRow(tr("Scale"),
                           field(new QLabel(tr("%1's (%2)").arg(qs(base->name), atScale), form_), "scale"));
        } else {
            const QString sheets =
                drawn ? tr("The sheet's (%1)").arg(qs(model::scaleText(drawn->scale))) : tr("The sheet's");
            layout->addRow(tr("Scale"),
                           scaleBox("scale", sheets, view->scale, "sheet",
                                    [this, sheetName, viewName](const std::string& s) {
                                        run("drawing.set_scale",
                                            {{"sheet", sheetName}, {"view", viewName}, {"scale", s}});
                                    }));
        }
        // An assembly's view can show it pulled apart, as one of its exploded views.
        if (doc->kind() == model::DocKind::Assembly && !sheet->part && !doc->explodedViews().empty() &&
            !view->section) {
            auto* box = static_cast<QComboBox*>(field(new QComboBox(form_), "exploded"));
            box->addItem(tr("No, put together"), QStringLiteral("none"));
            for (const auto& e : doc->explodedViews()) {
                box->addItem(qs(e.name), qs(e.name));
                if (view->exploded == e.id) box->setCurrentIndex(box->count() - 1);
            }
            box->setToolTip(tr("Show the parts pulled apart, as an exploded view shows them."));
            connect(box, &QComboBox::activated, form_, [this, box, sheetName, viewName](int i) {
                run("drawing.set_view", {{"sheet", sheetName},
                                         {"view", viewName},
                                         {"exploded", box->itemData(i).toString().toStdString()}});
            });
            layout->addRow(tr("Pulled apart"), box);
        }
        auto* hidden =
            static_cast<QCheckBox*>(field(new QCheckBox(tr("Dashed, behind things"), form_), "hidden"));
        hidden->setChecked(view->hidden);
        connect(hidden, &QCheckBox::toggled, form_, [this, sheetName, viewName](bool on) {
            run("drawing.set_view", {{"sheet", sheetName}, {"view", viewName}, {"hidden", on}});
        });
        layout->addRow(tr("Hidden lines"), hidden);
        auto* smooth =
            static_cast<QCheckBox*>(field(new QCheckBox(tr("Where faces meet smoothly"), form_), "smooth"));
        smooth->setChecked(view->smooth);
        connect(smooth, &QCheckBox::toggled, form_, [this, sheetName, viewName](bool on) {
            run("drawing.set_view", {{"sheet", sheetName}, {"view", viewName}, {"smooth", on}});
        });
        layout->addRow(tr("Smooth edges"), smooth);
        auto* place =
            static_cast<QPushButton*>(field(new QPushButton(tr("Place by itself"), form_), "place"));
        place->setEnabled(view->at.has_value());
        place->setToolTip(tr("Put the view back where it goes by itself, next to the view it's made from."));
        connect(place, &QPushButton::clicked, form_, [this, sheetName, viewName] {
            run("drawing.move_view", {{"sheet", sheetName}, {"view", viewName}});
        });
        layout->addRow(view->at ? tr("Moved by hand") : tr("Placed by itself"), place);
    }
    if (!refocus.isEmpty())
        if (auto* again = form_->findChild<QWidget*>(refocus)) again->setFocus();
}

}  // namespace sb::plugins
