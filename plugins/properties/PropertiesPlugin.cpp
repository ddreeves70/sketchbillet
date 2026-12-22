#include "sb/plugins/Properties.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QEvent>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include <numbers>
#include <string>
#include <type_traits>
#include <variant>
#include <vector>

#include "PropertiesIcons.h"
#include "sb/model/AssemblyCommands.h"
#include "sb/model/Commands.h"
#include "sb/model/ConstructionPlane.h"
#include "sb/model/Document.h"
#include "sb/model/Draft.h"
#include "sb/model/Expression.h"
#include "sb/model/Formulas.h"
#include "sb/model/Holes.h"
#include "sb/model/Import.h"
#include "sb/model/Loft.h"
#include "sb/model/Material.h"
#include "sb/model/Mirror.h"
#include "sb/model/Pattern.h"
#include "sb/model/Rib.h"
#include "sb/model/Shell.h"
#include "sb/model/Sweep.h"
#include "sb/model/Thread.h"
#include "sb/plugin/Events.h"
#include "sb/ui/FormulaBox.h"
#include "sb/ui/UiRegistry.h"

namespace sb::plugins {

namespace {

constexpr const char* kManifest = R"({
  "id": "sb.properties",
  "name": "Properties",
  "version": "0.1.0",
  "description": "The panel for changing the selected step's name and numbers.",
  "requires": ["sb.modeling"],
  "tier": "ui"
})";

constexpr qint64 kMergeMs = 800;                 // edits to one number this close together are one undo step
constexpr const char* kNewMaterial = "\x01new";  // the combo item that opens the New material dialog

QString qs(const std::string& s) {
    return QString::fromStdString(s);
}

// "0.18", "12.50", "1,234.00": money with two decimals.
QString money(double v) {
    return QStringLiteral("$") + QString::number(v, 'f', 2);
}

// Grams below 1 kg, kilograms above.
QString massText(double grams) {
    return grams < 1000 ? QObject::tr("%1 g").arg(grams, 0, 'f', 2)
                        : QObject::tr("%1 kg").arg(grams / 1000, 0, 'f', 3);
}

// Asks for a material's numbers: a new one's (`editing` false), or changes to
// `m`, one of the design's own (its name stays). Returns false if cancelled.
// Object names, for tests: the window "sb.properties.materialdialog", and its
// boxes "name", "density", "color", "youngs", "poisson", "yield" and "price".
bool askMaterial(QWidget* parent, model::Material& m, bool editing) {
    QDialog dialog(parent);
    dialog.setObjectName(QStringLiteral("sb.properties.materialdialog"));
    dialog.setWindowTitle(editing ? QObject::tr("Edit %1").arg(QString::fromStdString(m.name))
                                  : QObject::tr("New material"));
    auto* form = new QFormLayout(&dialog);
    auto* name = new QLineEdit(&dialog);
    name->setObjectName(QStringLiteral("name"));
    name->setPlaceholderText(QObject::tr("For example: Blue PETG"));
    if (editing) {
        // Changing the name would make another material: New material is for that.
        name->setText(QString::fromStdString(m.name));
        name->setReadOnly(true);
        name->setToolTip(
            QObject::tr("A material keeps its name. To make one with another name, pick New "
                        "material... in the Material list."));
    }
    auto number = [&dialog](double max, int decimals, const QString& suffix) {
        auto* s = new QDoubleSpinBox(&dialog);
        s->setRange(0, max);
        s->setDecimals(decimals);
        s->setSuffix(suffix);
        s->setSpecialValueText(QObject::tr("unknown"));  // shown for 0
        return s;
    };
    auto* density = number(25, 3, QObject::tr(" g/cm³"));
    density->setObjectName(QStringLiteral("density"));
    density->setValue(editing ? m.density : 1.24);
    auto* youngs = number(1000, 2, QObject::tr(" GPa"));
    youngs->setObjectName(QStringLiteral("youngs"));
    auto* poisson = number(0.5, 3, QString());
    poisson->setObjectName(QStringLiteral("poisson"));
    auto* yield = number(5000, 0, QObject::tr(" MPa"));
    yield->setObjectName(QStringLiteral("yield"));
    auto* cost = number(100000, 2, QObject::tr(" per kg"));
    cost->setObjectName(QStringLiteral("price"));
    cost->setPrefix(QStringLiteral("$"));
    if (editing) {
        youngs->setValue(m.youngsModulus);
        poisson->setValue(m.poissonsRatio);
        yield->setValue(m.yieldStrength);
        cost->setValue(m.costPerKg);
    }
    QColor color = editing ? QColor(m.color.r, m.color.g, m.color.b) : QColor(120, 170, 220);
    auto* colorButton = new QPushButton(&dialog);
    colorButton->setObjectName(QStringLiteral("color"));
    auto showColor = [colorButton, &color] {
        colorButton->setText(color.name());
        colorButton->setStyleSheet(QStringLiteral("background: %1").arg(color.name()));
    };
    showColor();
    QObject::connect(colorButton, &QPushButton::clicked, &dialog, [&] {
        const QColor picked = QColorDialog::getColor(color, &dialog, QObject::tr("Material color"));
        if (picked.isValid()) color = picked;
        showColor();
    });
    form->addRow(QObject::tr("Name"), name);
    form->addRow(QObject::tr("Density"), density);
    form->addRow(QObject::tr("Color"), colorButton);
    form->addRow(QObject::tr("Stiffness (Young's modulus)"), youngs);
    form->addRow(QObject::tr("Poisson's ratio"), poisson);
    form->addRow(QObject::tr("Yield strength"), yield);
    form->addRow(QObject::tr("Price"), cost);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    form->addRow(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) return false;
    if (!editing) m.name = name->text().trimmed().toStdString();
    m.density = density->value();
    m.color = {static_cast<std::uint8_t>(color.red()), static_cast<std::uint8_t>(color.green()),
               static_cast<std::uint8_t>(color.blue())};
    m.youngsModulus = youngs->value();
    m.poissonsRatio = poisson->value();
    m.yieldStrength = yield->value();
    m.costPerKg = cost->value();
    return true;
}

// A copy of the step, changed, ready for EditFeatureCommand.
using Change = std::function<void(model::Feature&)>;

class Properties final : public QWidget {
public:
    Properties(plugin::PluginContext& ctx, ui::UiRegistry& ui) : ctx_(ctx), ui_(ui) {
        setObjectName(QStringLiteral("sb.properties.widget"));
        setMinimumWidth(340);
        auto* outer = new QVBoxLayout(this);
        title_ = new QLabel(this);
        title_->setObjectName(QStringLiteral("sb.properties.title"));
        title_->setWordWrap(true);
        QFont bold = title_->font();
        bold.setBold(true);
        title_->setFont(bold);
        outer->addWidget(title_);
        form_ = new QWidget(this);
        outer->addWidget(form_);
        // While picking a Fillet's or Chamfer's edges again: Done and Cancel.
        changing_ = new QWidget(this);
        changing_->setObjectName(QStringLiteral("sb.properties.changing"));
        auto* buttons = new QHBoxLayout(changing_);
        buttons->setContentsMargins(0, 0, 0, 0);
        done_ = new QPushButton(tr("Done"), changing_);
        done_->setObjectName(QStringLiteral("edgesdone"));
        auto* cancel = new QPushButton(tr("Cancel"), changing_);
        cancel->setObjectName(QStringLiteral("edgescancel"));
        buttons->addWidget(done_);
        buttons->addWidget(cancel);
        buttons->addStretch(1);
        connect(done_, &QPushButton::clicked, this, [this] { finishChanging(true); });
        connect(cancel, &QPushButton::clicked, this, [this] { finishChanging(false); });
        changing_->hide();
        outer->addWidget(changing_);
        status_ = new QLabel(this);
        status_->setObjectName(QStringLiteral("sb.properties.status"));
        status_->setWordWrap(true);
        status_->setStyleSheet(QStringLiteral("color: #c42b1c"));
        outer->addWidget(status_);
        outer->addStretch(1);

        using namespace plugin;
        subs_.push_back(ctx_.events().subscribe<SelectionChanged>([this](const auto&) { schedule(); }));
        subs_.push_back(ctx_.events().subscribe<ActiveDocumentChanged>([this](const auto&) { schedule(); }));
        subs_.push_back(ctx_.events().subscribe<DocumentChanged>([this](const auto&) { schedule(); }));
        subs_.push_back(ctx_.events().subscribe<RebuildFinished>([this](const auto&) { schedule(); }));
        subs_.push_back(ctx_.events().subscribe<ExplodedViewShown>([this](const auto&) { schedule(); }));
        subs_.push_back(ctx_.events().subscribe<PickModeChanged>([this](const auto& e) {
            // Leaving edge picking some other way stops changing edges.
            if (e.mode != plugin::PickMode::Edges) changingStep_ = FeatureId{};
            schedule();
        }));
        refresh();
    }

    // Starts picking a Fillet's or Chamfer's edges again: the view shows only its
    // body (as it was before the step) and picks edges, until Done or Cancel.
    void startChanging(const FeatureId& step) {
        const auto* design = ctx_.documents().find(ctx_.selection().doc());
        const auto* e = design ? dynamic_cast<const model::EdgeFeature*>(design->find(step)) : nullptr;
        if (!e) return;
        changingDoc_ = ctx_.selection().doc();
        auto& sel = ctx_.selection();
        sel.setPickMode(plugin::PickMode::Edges);  // clears the selection's edges, if any
        changingStep_ = step;
        sel.setPickOnly(e->body());
        ui_.showMessage(tr("Click the edges for %1, then click Done in Properties. Ctrl-click picks more.")
                            .arg(QString::fromStdString(e->name())));
        schedule();
    }

    void finishChanging(bool keep) {
        const FeatureId step = changingStep_;
        const DocId doc = changingDoc_;
        if (step.isNil()) return;
        std::vector<model::GeometryRef> edges;
        for (const auto& p : ctx_.selection().elements()) edges.push_back(p.ref);
        changingStep_ = FeatureId{};
        ctx_.selection().setPickMode(plugin::PickMode::Bodies);
        if (keep && !edges.empty()) {
            const auto problems =
                ctx_.documents().run(doc, "feature.set_edges", {{"feature", step}, {"edges", edges}});
            if (!problems.empty()) ui_.showProblems(problems);
        }
        ctx_.selection().set(doc, {step});
    }

public:
    // Modify > Change edges: for the picked Fillet or Chamfer.
    bool canChange() const {
        const auto* f = selected();
        return f && (f->type() == model::FeatureType::Fillet || f->type() == model::FeatureType::Chamfer);
    }
    void changePicked() {
        if (const auto* f = selected(); f && canChange()) startChanging(f->id());
    }

private:
    const model::Feature* selected() const {
        const auto& sel = ctx_.selection();
        if (sel.features().size() != 1) return nullptr;
        const auto* design = ctx_.documents().find(sel.doc());
        return design ? design->find(sel.features()[0]) : nullptr;
    }

    void schedule() {
        if (pending_) return;
        pending_ = true;
        QMetaObject::invokeMethod(this, [this] { refresh(); }, Qt::QueuedConnection);
    }

    // Shows the selected step. Rebuilds the form only when a different step is
    // picked, so the box being typed in keeps its focus.
    void refresh() {
        pending_ = false;
        const auto* f = selected();
        const auto count = ctx_.selection().features().size();
        if (ctx_.selection().designPicked()) {
            showDesign();
            return;
        }
        if (ctx_.selection().pickMode() == plugin::PickMode::Joint) {
            showJointPicking();
            return;
        }
        if (const auto& picked = ctx_.selection().components(); !picked.empty()) {
            shownJoint_ = {};
            showComponent(picked);
            return;
        }
        shownComponent_ = {};
        if (const auto& picked = ctx_.selection().joints(); !picked.empty()) {
            showJoint(picked);
            return;
        }
        shownJoint_ = {};
        // Nothing picked, with the assembly shown exploded: its view and steps.
        if (count == 0 && ctx_.selection().elements().empty() && changingStep_.isNil() &&
            ctx_.selection().explodedDoc() == ctx_.documents().active() &&
            !ctx_.selection().explodedView().isNil()) {
            showExplodedView();
            return;
        }
        shownView_ = {};
        changing_->setVisible(!changingStep_.isNil());
        if (!changingStep_.isNil()) {
            // Picking a Fillet's or Chamfer's edges again.
            shown_ = FeatureId{};
            clearForm();
            const auto* design = ctx_.documents().find(changingDoc_);
            const auto* step = design ? design->find(changingStep_) : nullptr;
            const auto n = static_cast<int>(ctx_.selection().elements().size());
            const QString name = step ? QString::fromStdString(step->name()) : QString();
            title_->setText(tr("Changing the edges of %1").arg(name));
            status_->setStyleSheet(QStringLiteral("color: #57606a"));
            status_->setText(n == 0   ? tr("Click the edges to use.")
                             : n == 1 ? tr("1 edge picked.")
                                      : tr("%1 edges picked.").arg(n));
            done_->setEnabled(n > 0);
            return;
        }
        status_->setStyleSheet(QStringLiteral("color: #c42b1c"));
        if (!f) {
            shown_ = FeatureId{};
            clearForm();
            const auto& edges = ctx_.selection().elements();
            const auto* design = ctx_.documents().find(ctx_.selection().doc());
            const auto* body = design && !edges.empty() ? design->find(edges.front().body) : nullptr;
            if (body && edges.front().ref.kind == kernel::TopoKind::Face) {
                // A face picked: say which, and what it's for.
                title_->setText(tr("Face picked: %1")
                                    .arg(QString::fromStdString(model::describeElement(
                                        *design, kernel::TopoKind::Face, edges.front().ref.name))));
                status_->setText(
                    edges.front().ref.signature.geom == kernel::GeomKind::Plane
                        ? QString()
                        : tr("This face is curved, so it can't hold a sketch. Pick a flat face."));
                return;
            }
            if (body) {
                // Edges picked: say how many, and what to do with them.
                const bool oneBody =
                    std::all_of(edges.begin(), edges.end(),
                                [&](const plugin::PickedElement& e) { return e.body == edges.front().body; });
                const auto n = static_cast<int>(edges.size());
                const QString name = QString::fromStdString(body->name());
                if (oneBody) {
                    title_->setText(n == 1 ? tr("1 edge of %1 picked").arg(name)
                                           : tr("%1 edges of %2 picked").arg(n).arg(name));
                    status_->clear();  // the status bar says what to click next
                } else {
                    title_->setText(tr("%1 edges picked").arg(n));
                    status_->setText(
                        tr("Fillet and Chamfer change one body at a time: pick edges of just one body."));
                }
                return;
            }
            const auto* active = ctx_.documents().find(ctx_.documents().active());
            const bool assembly = active && active->kind() == model::DocKind::Assembly;
            title_->setText(count > 1  ? tr("%1 steps selected").arg(count)
                            : assembly ? tr("Pick a component to see where it is.")
                                       : tr("Pick a step in the feature tree to see its numbers."));
            status_->clear();
            return;
        }
        if (f->id() != shown_ || unitNow() != unit_) {
            shown_ = f->id();
            unit_ = unitNow();  // the numbers are shown in the design's unit
            buildForm(*f);
        }
        filling_ = true;
        for (auto& u : updaters_) u(*f);
        showFormulas(*f);
        filling_ = false;
        title_->setText(QString::fromStdString(f->name()));

        QString problems;
        if (const auto* report = ctx_.documents().lastRebuild(ctx_.selection().doc())) {
            if (const auto* r = report->result(f->id())) {
                for (const auto& d : r->issues)
                    problems += QString::fromStdString(d.message) + QLatin1Char('\n');
            }
        }
        status_->setText(problems.trimmed());
    }

    // The exploded view the assembly is shown in: its name, and one of its steps
    // (which components it slides, which way, how far), to change.
    void showExplodedView() {
        shown_ = FeatureId{};
        const DocId doc = ctx_.selection().explodedDoc();
        const auto* design = ctx_.documents().find(doc);
        const auto* v = design ? design->findExplodedView(ctx_.selection().explodedView()) : nullptr;
        if (!v) return;
        title_->setText(qs(v->name));
        const auto unit = design->lengthUnit();
        // A new step (Add step): show it.
        if (v->id != shownView_ || v->steps.size() > viewSteps_)
            viewStep_ = v->steps.empty() ? 0 : v->steps.size() - 1;
        if (viewStep_ >= v->steps.size()) viewStep_ = v->steps.empty() ? 0 : v->steps.size() - 1;
        viewSteps_ = v->steps.size();
        if (v->id != shownView_ || unit != unit_) {
            unit_ = unit;
            buildViewForm();
            shownView_ = v->id;
        }
        filling_ = true;
        for (auto& u : viewUpdaters_) u(*v);
        filling_ = false;
        status_->setStyleSheet(QStringLiteral("color: #57606a"));
        status_->setText(
            v->steps.empty()
                ? tr("Pick the components to slide out, then click Add step on the Assemble tab.")
                : tr("To slide more components, pick them and click Add step."));
    }

    // Changes the shown exploded view, as one step: a quick run of changes to one
    // number merges into the step before.
    void changeView(const QString& field, const std::function<void(model::ExplodedView&)>& change) {
        if (filling_) return;
        const DocId doc = ctx_.selection().explodedDoc();
        const auto* design = ctx_.documents().find(doc);
        const auto* now = design ? design->findExplodedView(shownView_) : nullptr;
        if (!now) return;
        model::ExplodedView copy = *now;
        change(copy);
        const bool merge = field == lastField_ && lastEdit_.isValid() && lastEdit_.elapsed() < kMergeMs;
        lastField_ = field;
        lastEdit_.start();
        auto problems =
            ctx_.documents().execute(doc, std::make_unique<model::SetExplodedViewCommand>(copy, merge));
        if (!problems.empty()) {
            ui_.showProblems(problems);
            schedule();  // show it as it still is
        }
    }

    void buildViewForm() {
        clearForm();
        auto* form = new QFormLayout(form_);
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

        auto* name = new QLineEdit(form_);
        name->setObjectName(QStringLiteral("viewname"));
        form->addRow(tr("Name"), name);
        connect(name, &QLineEdit::editingFinished, this, [this, name] {
            const auto text = name->text().trimmed().toStdString();
            changeView(QStringLiteral("name"), [text](model::ExplodedView& v) { v.name = text; });
        });
        viewUpdaters_.push_back([name](const model::ExplodedView& v) {
            if (!name->hasFocus()) name->setText(qs(v.name));
        });

        // Which step to change: each with the components it slides.
        auto* step = new QComboBox(form_);
        step->setObjectName(QStringLiteral("viewstep"));
        form->addRow(tr("Step"), step);
        connect(step, &QComboBox::activated, this, [this](int i) {
            viewStep_ = static_cast<std::size_t>(std::max(i, 0));
            schedule();
        });
        auto names = [this](const model::ExplodeStep& st) {
            const auto* d = ctx_.documents().find(ctx_.selection().explodedDoc());
            QStringList out;
            for (const auto& id : st.components) {
                const auto* c = d ? d->findComponent(id) : nullptr;
                if (c) out << qs(c->name);
            }
            return out.isEmpty() ? tr("nothing") : out.join(QStringLiteral(", "));
        };
        viewUpdaters_.push_back([this, step, names](const model::ExplodedView& v) {
            step->clear();
            for (std::size_t i = 0; i < v.steps.size(); ++i)
                step->addItem(tr("%1: %2").arg(i + 1).arg(names(v.steps[i])));
            step->setEnabled(!v.steps.empty());
            if (!v.steps.empty()) step->setCurrentIndex(static_cast<int>(viewStep_));
        });

        // Which way: up, down, to the front, ..., or another way it was given.
        struct Way {
            const char* text;
            kernel::Vec3 d;
        };
        static const Way ways[] = {{"Up (+z)", {0, 0, 1}},     {"Down (-z)", {0, 0, -1}},
                                   {"Front (-y)", {0, -1, 0}}, {"Back (+y)", {0, 1, 0}},
                                   {"Right (+x)", {1, 0, 0}},  {"Left (-x)", {-1, 0, 0}}};
        auto* way = new QComboBox(form_);
        way->setObjectName(QStringLiteral("viewdirection"));
        for (const auto& w : ways) way->addItem(tr(w.text));
        way->addItem(tr("Another way"));
        form->addRow(tr("Direction"), way);
        connect(way, &QComboBox::activated, this, [this](int i) {
            if (i < 0 || i >= static_cast<int>(std::size(ways))) return;
            const auto d = ways[i].d;
            const auto at = viewStep_;
            changeView(QStringLiteral("direction"), [d, at](model::ExplodedView& v) {
                if (at < v.steps.size()) v.steps[at].direction = d;
            });
        });
        viewUpdaters_.push_back([this, way](const model::ExplodedView& v) {
            way->setEnabled(viewStep_ < v.steps.size());
            if (viewStep_ >= v.steps.size()) return;
            const auto& d = v.steps[viewStep_].direction;
            const double n = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
            int found = static_cast<int>(std::size(ways));  // another way
            for (std::size_t i = 0; i < std::size(ways) && n > 0; ++i) {
                const auto& w = ways[i].d;
                if (std::abs(d.x / n - w.x) < 1e-9 && std::abs(d.y / n - w.y) < 1e-9 &&
                    std::abs(d.z / n - w.z) < 1e-9)
                    found = static_cast<int>(i);
            }
            way->setCurrentIndex(found);
        });

        auto* distance = spin(QStringLiteral("viewdistance"), false,
                              QLatin1Char(' ') + qs(std::string(unitSymbol(unit_))));
        form->addRow(tr("Distance"), distance);
        connect(distance, &QDoubleSpinBox::valueChanged, this, [this](double shown) {
            const double mm = fromUnit(shown, unit_);
            const auto at = viewStep_;
            changeView(QStringLiteral("distance"), [mm, at](model::ExplodedView& v) {
                if (at < v.steps.size()) v.steps[at].distance = mm;
            });
        });
        viewUpdaters_.push_back([this, distance](const model::ExplodedView& v) {
            distance->setEnabled(viewStep_ < v.steps.size());
            if (viewStep_ < v.steps.size()) distance->setValue(toUnit(v.steps[viewStep_].distance, unit_));
        });

        auto* remove = new QPushButton(tr("Delete step"), form_);
        remove->setObjectName(QStringLiteral("viewdeletestep"));
        remove->setToolTip(tr("Take this step out: its components go back where the steps before put them."));
        form->addRow(QString(), remove);
        connect(remove, &QPushButton::clicked, this, [this] {
            const auto at = viewStep_;
            changeView(QStringLiteral("delete"), [at](model::ExplodedView& v) {
                if (at < v.steps.size()) v.steps.erase(v.steps.begin() + static_cast<std::ptrdiff_t>(at));
            });
            if (viewStep_ > 0) --viewStep_;  // the one before
        });
        viewUpdaters_.push_back(
            [this, remove](const model::ExplodedView& v) { remove->setEnabled(viewStep_ < v.steps.size()); });
    }

    // The joint tool: what to click next, and a way out.
    void showJointPicking() {
        shown_ = FeatureId{};
        shownComponent_ = {};
        shownJoint_ = {};
        clearForm();
        title_->setText(tr("New joint"));
        auto* form = new QVBoxLayout(form_);
        auto* step = new QLabel(form_);
        step->setObjectName(QStringLiteral("jointstep"));
        step->setWordWrap(true);
        form->addWidget(step);
        auto* cancel = new QPushButton(tr("Cancel"), form_);
        cancel->setObjectName(QStringLiteral("jointcancel"));
        connect(cancel, &QPushButton::clicked, this,
                [this] { ctx_.selection().setPickMode(plugin::PickMode::Bodies); });
        form->addWidget(cancel, 0, Qt::AlignLeft);
        const auto& picked = ctx_.selection().elements();
        const auto* design = ctx_.documents().find(ctx_.selection().doc());
        const auto* first =
            design && !picked.empty() ? design->findComponent(picked.front().component) : nullptr;
        step->setText(
            first ? tr("Now click a face, round edge or straight edge on the component that moves to "
                       "meet it. %1 stays where it is.")
                        .arg(QString::fromStdString(first->name))
                  : tr("Click a face, a round edge (a hole's rim, an axle's end) or a straight edge on "
                       "the component that stays where it is."));
        status_->setStyleSheet(QStringLiteral("color: #57606a"));
        status_->setText(
            tr("Round edges join at their centers, faces at theirs, and the two point at each "
               "other. Change the joint's kind, or flip it, after."));
    }

    // An assembly's joint: what it joins, its kind, how far it's turned or slid,
    // its limits and its other settings. Each change is a joint.set, as one step
    // (quick changes to one number merge, like a step's numbers).
    void showJoint(const std::vector<JointId>& picked) {
        shown_ = FeatureId{};
        const DocId doc = ctx_.selection().doc();
        const auto* design = ctx_.documents().find(doc);
        const auto* j = design && picked.size() == 1 ? design->findJoint(picked.front()) : nullptr;
        if (!j) {
            shownJoint_ = {};
            clearForm();
            status_->clear();
            title_->setText(tr("%1 joints picked").arg(picked.size()));
            return;
        }
        title_->setText(QString::fromStdString(j->name));
        const auto unit = design->lengthUnit();
        if (j->id != shownJoint_ || unit != unit_) {
            shownJoint_ = j->id;
            unit_ = unit;
            buildJointForm();
        }
        filling_ = true;
        for (auto& u : jointUpdaters_) u(*j);
        filling_ = false;
        QString problems;
        if (const auto* report = ctx_.documents().lastRebuild(doc)) {
            if (const auto* r = report->joint(j->id)) {
                for (const auto& d : r->issues)
                    problems += QString::fromStdString(d.message) + QLatin1Char('\n');
            }
        }
        status_->setStyleSheet(QString());
        status_->setText(problems.trimmed());
    }

    // Changes the shown joint, as one step: a quick run of changes to one number
    // merges into the step before.
    void changeJoint(const QString& field, const std::function<void(model::Joint&)>& change) {
        if (filling_) return;
        const DocId doc = ctx_.selection().doc();
        const auto* design = ctx_.documents().find(doc);
        const auto* now = design ? design->findJoint(shownJoint_) : nullptr;
        if (!now) return;
        model::Joint copy = *now;
        change(copy);
        const bool merge = field == lastField_ && lastEdit_.isValid() && lastEdit_.elapsed() < kMergeMs;
        lastField_ = field;
        lastEdit_.start();
        auto problems = ctx_.documents().execute(doc, std::make_unique<model::SetJointCommand>(copy, merge));
        if (!problems.empty()) {
            ui_.showProblems(problems);
            schedule();  // show it as it still is
        }
    }

    void buildJointForm() {
        clearForm();
        jointUpdaters_.clear();
        auto* form = new QFormLayout(form_);
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        const QString mm = QLatin1Char(' ') + qs(std::string(unitSymbol(unit_)));
        // A value in its units: degrees for a revolute joint, the design's unit for a slider.
        auto shownValue = [this](const model::Joint& j, double v) {
            return j.kind == model::JointKind::Revolute ? v * 180.0 / std::numbers::pi : toUnit(v, unit_);
        };
        auto storedValue = [this](const model::Joint& j, double v) {
            return j.kind == model::JointKind::Revolute ? v * std::numbers::pi / 180.0 : fromUnit(v, unit_);
        };
        auto valueSuffix = [mm](const model::Joint& j) {
            return j.kind == model::JointKind::Revolute ? QStringLiteral("\u00B0") : mm;
        };

        auto* name = new QLineEdit(form_);
        name->setObjectName(QStringLiteral("jointname"));
        form->addRow(tr("Name"), name);
        connect(name, &QLineEdit::editingFinished, this, [this, name] {
            const auto text = name->text().trimmed().toStdString();
            changeJoint(QStringLiteral("name"), [text](model::Joint& j) { j.name = text; });
        });
        jointUpdaters_.push_back([name](const model::Joint& j) {
            if (!name->hasFocus()) name->setText(QString::fromStdString(j.name));
        });

        auto* joins = new QLabel(form_);
        joins->setObjectName(QStringLiteral("joins"));
        joins->setWordWrap(true);
        form->addRow(tr("Joins"), joins);
        jointUpdaters_.push_back([this, joins](const model::Joint& j) {
            const auto* d = ctx_.documents().find(ctx_.selection().doc());
            const auto* a = d ? d->findComponent(j.a.component) : nullptr;
            const auto* b = d ? d->findComponent(j.b.component) : nullptr;
            joins->setText(tr("%1 on %2").arg(b ? qs(b->name) : tr("?"), a ? qs(a->name) : tr("?")));
        });

        auto* kind = new QComboBox(form_);
        kind->setObjectName(QStringLiteral("jointkind"));
        kind->addItem(tr("Rigid: fixed together"), static_cast<int>(model::JointKind::Rigid));
        kind->addItem(tr("Revolute: turns, like a hinge"), static_cast<int>(model::JointKind::Revolute));
        kind->addItem(tr("Slider: slides"), static_cast<int>(model::JointKind::Slider));
        form->addRow(tr("Kind"), kind);
        connect(kind, &QComboBox::activated, this, [this, kind](int) {
            const auto k = static_cast<model::JointKind>(kind->currentData().toInt());
            changeJoint(QStringLiteral("kind"), [k](model::Joint& j) {
                if (j.kind == k) return;
                // Another kind of motion: its value and limits meant something else.
                j.kind = k;
                j.value = j.rest = 0;
                j.lowest.reset();
                j.highest.reset();
            });
        });
        jointUpdaters_.push_back([kind](const model::Joint& j) {
            kind->setCurrentIndex(kind->findData(static_cast<int>(j.kind)));
        });

        // How far it's turned or slid, and its limits: not for a rigid joint.
        auto number = [this, form, shownValue, storedValue, valueSuffix](
                          const char* object, const QString& label,
                          std::function<double(const model::Joint&)> get,
                          std::function<void(model::Joint&, double)> set) {
            auto* s = spin(QLatin1String(object), false, QString(), false);
            s->setRange(-100000, 100000);
            form->addRow(label, s);
            connect(s, &QDoubleSpinBox::valueChanged, this, [this, object, set, storedValue](double v) {
                changeJoint(QLatin1String(object), [&](model::Joint& j) { set(j, storedValue(j, v)); });
            });
            jointUpdaters_.push_back([s, get, shownValue, valueSuffix](const model::Joint& j) {
                s->setEnabled(j.kind != model::JointKind::Rigid);
                s->setSuffix(valueSuffix(j));
                s->setValue(shownValue(j, get(j)));
            });
            return s;
        };
        number(
            "jointvalue", tr("Value"), [](const model::Joint& j) { return j.value; },
            [](model::Joint& j, double v) { j.value = v; });
        auto* limits = new QCheckBox(tr("Limits: it moves only between these"), form_);
        limits->setObjectName(QStringLiteral("jointlimits"));
        form->addRow(QString(), limits);
        connect(limits, &QCheckBox::clicked, this, [this](bool on) {
            changeJoint(QStringLiteral("limits"), [on](model::Joint& j) {
                if (!on) {
                    j.lowest.reset();
                    j.highest.reset();
                    return;
                }
                // To start with, just room for where it is now.
                j.lowest = std::min(0.0, j.value);
                j.highest = std::max(0.0, j.value);
            });
        });
        jointUpdaters_.push_back([limits](const model::Joint& j) {
            limits->setEnabled(j.kind != model::JointKind::Rigid);
            limits->setChecked(j.lowest || j.highest);
        });
        auto* lowest = number(
            "jointlowest", tr("Lowest"), [](const model::Joint& j) { return j.lowest.value_or(0); },
            [](model::Joint& j, double v) { j.lowest = v; });
        auto* highest = number(
            "jointhighest", tr("Highest"), [](const model::Joint& j) { return j.highest.value_or(0); },
            [](model::Joint& j, double v) { j.highest = v; });
        jointUpdaters_.push_back([lowest, highest](const model::Joint& j) {
            lowest->setEnabled(j.kind != model::JointKind::Rigid && j.lowest.has_value());
            highest->setEnabled(j.kind != model::JointKind::Rigid && j.highest.has_value());
        });
        number(
            "jointrest", tr("Rest"), [](const model::Joint& j) { return j.rest; },
            [](model::Joint& j, double v) { j.rest = v; });

        auto* angle = spin(QStringLiteral("jointangle"), false, QStringLiteral("\u00B0"), false);
        angle->setRange(-360, 360);
        form->addRow(tr("Turned"), angle);
        connect(angle, &QDoubleSpinBox::valueChanged, this, [this](double v) {
            changeJoint(QStringLiteral("angle"),
                        [v](model::Joint& j) { j.angle = v * std::numbers::pi / 180.0; });
        });
        auto* offset = spin(QStringLiteral("jointoffset"), false, mm);
        form->addRow(tr("Gap"), offset);
        connect(offset, &QDoubleSpinBox::valueChanged, this, [this](double v) {
            const double gap = fromUnit(v, unit_);
            changeJoint(QStringLiteral("offset"), [gap](model::Joint& j) { j.offset = gap; });
        });
        jointUpdaters_.push_back([this, angle, offset](const model::Joint& j) {
            angle->setValue(j.angle * 180.0 / std::numbers::pi);
            offset->setValue(toUnit(j.offset, unit_));
        });

        auto check = [this, form](const char* object, const QString& text, const QString& tip,
                                  std::function<bool(const model::Joint&)> get,
                                  std::function<void(model::Joint&, bool)> set) {
            auto* box = new QCheckBox(text, form_);
            box->setObjectName(QLatin1String(object));
            box->setToolTip(tip);
            form->addRow(QString(), box);
            connect(box, &QCheckBox::clicked, this, [this, object, set](bool on) {
                changeJoint(QLatin1String(object), [&](model::Joint& j) { set(j, on); });
            });
            jointUpdaters_.push_back([box, get](const model::Joint& j) { box->setChecked(get(j)); });
        };
        check(
            "jointflip", tr("Flip: turn the second side round"),
            tr("The two sides point at each other, like a peg in a hole. Flipped, they point the same way."),
            [](const model::Joint& j) { return j.flip; }, [](model::Joint& j, bool on) { j.flip = on; });
        check(
            "jointoff", tr("Off: it places nothing"), tr("Turn a joint off to try the assembly without it."),
            [](const model::Joint& j) { return j.off; }, [](model::Joint& j, bool on) { j.off = on; });
    }

    // An assembly's component: its name, its part (and that part's file, for a
    // linked part), where it's placed, and whether it's grounded.
    void showComponent(const std::vector<model::ComponentId>& picked) {
        shown_ = FeatureId{};
        status_->clear();
        const auto* design = ctx_.documents().find(ctx_.selection().doc());
        const auto* c = design && picked.size() == 1 ? design->findComponent(picked.front()) : nullptr;
        if (!c) {
            shownComponent_ = {};
            clearForm();
            title_->setText(tr("%1 components picked").arg(picked.size()));
            return;
        }
        title_->setText(QString::fromStdString(c->name));
        const auto unit = design->lengthUnit();
        if (c->id != shownComponent_ || unit != unit_) {
            shownComponent_ = c->id;
            unit_ = unit;
            clearForm();
            auto* form = new QFormLayout(form_);
            form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
            auto* name = new QLineEdit(form_);
            name->setObjectName(QStringLiteral("component"));
            form->addRow(tr("Name"), name);
            connect(name, &QLineEdit::editingFinished, this, [this, name] {
                const auto* d = ctx_.documents().find(ctx_.selection().doc());
                const auto* now = d ? d->findComponent(shownComponent_) : nullptr;
                const auto text = name->text().trimmed().toStdString();
                if (!now || text == now->name) return;
                auto problems = ctx_.documents().run(ctx_.selection().doc(), "component.rename",
                                                     {{"component", now->name}, {"name", text}});
                if (!problems.empty()) {
                    ui_.showProblems(problems);
                    name->setText(QString::fromStdString(now->name));
                }
            });
            auto label = [this, form](const char* object, const QString& row) {
                auto* l = new QLabel(form_);
                l->setObjectName(QLatin1String(object));
                l->setWordWrap(true);
                form->addRow(row, l);
                return l;
            };
            label("part", tr("Part"));
            label("file", tr("File"));
            label("place", tr("Place"));
            label("facing", tr("Facing"));
            label("moves", tr("Moves"));
            auto* grounded = new QCheckBox(tr("Grounded: fixed where it is"), form_);
            grounded->setObjectName(QStringLiteral("grounded"));
            grounded->setToolTip(tr("A grounded component stays put. A free one can be moved."));
            form->addRow(QString(), grounded);
            connect(grounded, &QCheckBox::clicked, this, [this](bool on) {
                const auto* d = ctx_.documents().find(ctx_.selection().doc());
                const auto* now = d ? d->findComponent(shownComponent_) : nullptr;
                if (!now) return;
                auto problems = ctx_.documents().run(ctx_.selection().doc(), "component.ground",
                                                     {{"component", now->name}, {"grounded", on}});
                if (!problems.empty()) ui_.showProblems(problems);
            });
        }
        // The values, each time (a rename or a move changes them).
        filling_ = true;
        if (auto* name = form_->findChild<QLineEdit*>(QStringLiteral("component")); name && !name->hasFocus())
            name->setText(QString::fromStdString(c->name));
        const auto* part = design->findPart(c->part);
        const auto* link = part ? design->partLink(part->id()) : nullptr;
        form_->findChild<QLabel*>(QStringLiteral("part"))
            ->setText(part ? QString::fromStdString(part->name()) : tr("missing"));
        QString file = tr("Inside this assembly");
        if (link) {
            const auto name = QString::fromStdString(link->path.substr(link->path.find_last_of('/') + 1));
            file = link->found ? name
                               : tr("%1 (can't be found: using the copy saved in the assembly)").arg(name);
        }
        auto* fileLabel = form_->findChild<QLabel*>(QStringLiteral("file"));
        fileLabel->setText(file);
        fileLabel->setToolTip(link ? QString::fromStdString(link->path) : QString());
        auto length = [unit](double mm) { return qs(lengthText(mm, unit)); };
        // Where it is: placed by its joints, or where it was put.
        const auto* report = ctx_.documents().lastRebuild(ctx_.selection().doc());
        const auto* placed = report ? report->placementOf(c->id) : nullptr;
        const auto& p = placed ? *placed : c->placement;
        form_->findChild<QLabel*>(QStringLiteral("place"))
            ->setText(tr("x %1, y %2, z %3").arg(length(p.origin.x), length(p.origin.y), length(p.origin.z)));
        auto direction = [](const kernel::Vec3& v) {
            auto n = [](double d) { return QString::number(std::abs(d) < 1e-12 ? 0.0 : d, 'g', 4); };
            return QStringLiteral("%1, %2, %3").arg(n(v.x), n(v.y), n(v.z));
        };
        form_->findChild<QLabel*>(QStringLiteral("facing"))
            ->setText(tr("x along %1; z along %2").arg(direction(p.xAxis), direction(p.zAxis)));
        form_->findChild<QCheckBox*>(QStringLiteral("grounded"))->setChecked(c->grounded);
        form_->findChild<QLabel*>(QStringLiteral("moves"))->setText(howItMoves(*design, report, *c));
        filling_ = false;
    }

    // How a component moves in the 3D view: by itself, along its joint, or not
    // at all, and why.
    QString howItMoves(const model::Document& design, const model::RebuildReport* report,
                       const model::Component& c) const {
        if (c.grounded) return tr("It's grounded, so it stays where it is.");
        const JointId* by = report ? report->placingJoint(c.id) : nullptr;
        const auto* j = by ? design.findJoint(*by) : nullptr;
        if (!j) return tr("Drag its arrows in the 3D view to move it.");
        const auto& other = j->a.component == c.id ? j->b.component : j->a.component;
        const auto* holder = design.findComponent(other);
        const auto jointName = QString::fromStdString(j->name);
        const auto holderName = holder ? QString::fromStdString(holder->name) : tr("another component");
        if (j->kind == model::JointKind::Rigid)
            return tr("%1 holds it to %2, so it doesn't drag by itself. To move it, move %2, or change "
                      "or delete %1.")
                .arg(jointName, holderName);
        const bool turns = j->kind == model::JointKind::Revolute;
        const auto unit = design.lengthUnit();
        auto value = [turns, unit](double v) {
            return turns ? QStringLiteral("%1\u00B0").arg(QString::number(v * 180 / std::numbers::pi, 'g', 6))
                         : QString::fromStdString(lengthText(v, unit));
        };
        QString limits;
        if (j->lowest && j->highest)
            limits = tr(", from %1 to %2").arg(value(*j->lowest), value(*j->highest));
        else if (j->lowest)
            limits = tr(", down to %1").arg(value(*j->lowest));
        else if (j->highest)
            limits = tr(", up to %1").arg(value(*j->highest));
        return turns ? tr("%1 turns it on %2: drag the purple ring in the 3D view to turn it%3.")
                           .arg(jointName, holderName, limits)
                     : tr("%1 slides it on %2: drag the purple arrow in the 3D view to slide it%3.")
                           .arg(jointName, holderName, limits);
    }

    // The design's own settings (the feature tree's Document settings row).
    void showDesign() {
        const auto* design = ctx_.documents().find(ctx_.selection().doc());
        shown_ = FeatureId{};
        clearForm();
        status_->clear();
        title_->setText(tr("Document settings"));
        if (!design) return;
        auto* form = new QFormLayout(form_);
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        auto* name = new QLabel(QString::fromStdString(design->name()), form_);
        name->setObjectName(QStringLiteral("design"));
        form->addRow(tr("Design"), name);
        const auto count = static_cast<int>(design->featureCount());
        auto* steps = new QLabel(count == 1 ? tr("1 step") : tr("%1 steps").arg(count), form_);
        steps->setObjectName(QStringLiteral("steps"));
        form->addRow(tr("Steps"), steps);
        auto* units = new QComboBox(form_);
        units->setObjectName(QStringLiteral("units"));
        for (auto u : allLengthUnits()) {
            units->addItem(tr("%1 (%2)").arg(qs(std::string(unitName(u))), qs(std::string(unitSymbol(u)))),
                           qs(std::string(unitSymbol(u))));
        }
        units->setCurrentIndex(units->findData(qs(std::string(unitSymbol(design->lengthUnit())))));
        units->setToolTip(
            tr("The unit for every length you see and type in this design. Changing it "
               "doesn't change anything's size."));
        form->addRow(tr("Lengths"), units);
        connect(units, &QComboBox::activated, this, [this, units](int index) {
            const auto symbol = units->itemData(index).toString().toStdString();
            const auto doc = ctx_.selection().doc();
            const auto* d = ctx_.documents().find(doc);
            if (!d || symbol == unitSymbol(d->lengthUnit())) return;
            auto problems = ctx_.documents().run(doc, "document.set_units", {{"unit", symbol}});
            if (!problems.empty()) ui_.showProblems(problems);
        });
        auto* angles = new QLabel(tr("Degrees"), form_);
        angles->setObjectName(QStringLiteral("angles"));
        form->addRow(tr("Angles"), angles);
    }

    bool eventFilter(QObject* watched, QEvent* event) override {
        if (watched == wrapped_ && event->type() == QEvent::Resize) {
            const int needs = wrapped_->heightForWidth(wrapped_->width());
            if (needs > 0 && needs != wrapped_->minimumHeight()) wrapped_->setMinimumHeight(needs);
        }
        return QWidget::eventFilter(watched, event);
    }

    void clearForm() {
        wrapped_ = nullptr;
        updaters_.clear();
        viewUpdaters_.clear();  // the exploded view's boxes go too
        shownView_ = {};
        delete form_->layout();
        for (auto* child : form_->findChildren<QWidget*>(Qt::FindDirectChildrenOnly)) delete child;
    }

    void buildForm(const model::Feature& f) {
        clearForm();
        auto* form = new QFormLayout(form_);
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

        auto* name = new QLineEdit(form_);
        name->setObjectName(QStringLiteral("name"));
        form->addRow(tr("Name"), name);
        connect(name, &QLineEdit::editingFinished, this, [this, name] { rename(name->text()); });
        updaters_.push_back([name](const model::Feature& g) {
            if (!name->hasFocus()) name->setText(QString::fromStdString(g.name()));
        });

        switch (f.type()) {
            case model::FeatureType::Box:
                addVec3(
                    form, QStringLiteral("corner"), tr("Corner"), false,
                    [](const model::Feature& g) { return static_cast<const model::BoxFeature&>(g).corner(); },
                    [](model::Feature& g, kernel::Vec3 v) {
                        static_cast<model::BoxFeature&>(g).setCorner(v);
                    });
                addVec3(
                    form, QStringLiteral("size"), tr("Size"), true,
                    [](const model::Feature& g) { return static_cast<const model::BoxFeature&>(g).size(); },
                    [](model::Feature& g, kernel::Vec3 v) { static_cast<model::BoxFeature&>(g).setSize(v); });
                break;
            case model::FeatureType::Cylinder:
                addNumber(
                    form, QStringLiteral("radius"), tr("Radius"),
                    [](const model::Feature& g) {
                        return static_cast<const model::CylinderFeature&>(g).radius();
                    },
                    [](model::Feature& g, double v) {
                        static_cast<model::CylinderFeature&>(g).setRadius(v);
                    });
                addNumber(
                    form, QStringLiteral("height"), tr("Height"),
                    [](const model::Feature& g) {
                        return static_cast<const model::CylinderFeature&>(g).height();
                    },
                    [](model::Feature& g, double v) {
                        static_cast<model::CylinderFeature&>(g).setHeight(v);
                    });
                addVec3(
                    form, QStringLiteral("base"), tr("Base"), false,
                    [](const model::Feature& g) {
                        return static_cast<const model::CylinderFeature&>(g).base();
                    },
                    [](model::Feature& g, kernel::Vec3 v) {
                        static_cast<model::CylinderFeature&>(g).setBase(v);
                    });
                addVec3(
                    form, QStringLiteral("axis"), tr("Axis"), false,
                    [](const model::Feature& g) {
                        return static_cast<const model::CylinderFeature&>(g).axis();
                    },
                    [](model::Feature& g, kernel::Vec3 v) {
                        static_cast<model::CylinderFeature&>(g).setAxis(v);
                    },
                    false);
                break;
            case model::FeatureType::Boolean: {
                auto* op = new QComboBox(form_);
                op->setObjectName(QStringLiteral("operation"));
                op->addItem(tr("Union: join them"), static_cast<int>(kernel::BoolOp::Union));
                op->addItem(tr("Cut: A minus B"), static_cast<int>(kernel::BoolOp::Cut));
                op->addItem(tr("Intersect: keep the overlap"), static_cast<int>(kernel::BoolOp::Intersect));
                form->addRow(tr("Operation"), op);
                connect(op, &QComboBox::currentIndexChanged, this, [this, op](int) {
                    const auto value = static_cast<kernel::BoolOp>(op->currentData().toInt());
                    edit(QStringLiteral("operation"),
                         [value](model::Feature& g) { static_cast<model::BooleanFeature&>(g).setOp(value); });
                });
                updaters_.push_back([op](const model::Feature& g) {
                    op->setCurrentIndex(
                        op->findData(static_cast<int>(static_cast<const model::BooleanFeature&>(g).op())));
                });
                auto* inputs = new QLabel(form_);
                inputs->setObjectName(QStringLiteral("inputs"));
                form->addRow(tr("Bodies"), inputs);
                updaters_.push_back([this, inputs](const model::Feature& g) {
                    const auto& b = static_cast<const model::BooleanFeature&>(g);
                    const auto* design = ctx_.documents().find(ctx_.selection().doc());
                    auto nameOf = [design](const FeatureId& id) {
                        const auto* s = design ? design->find(id) : nullptr;
                        return s ? QString::fromStdString(s->name()) : tr("(missing)");
                    };
                    inputs->setText(tr("A: %1, B: %2").arg(nameOf(b.a()), nameOf(b.b())));
                });
                break;
            }
            case model::FeatureType::Sketch: {
                auto* plane = new QLabel(form_);
                plane->setObjectName(QStringLiteral("plane"));
                form->addRow(tr("Plane"), plane);
                auto* drawn = new QLabel(form_);
                drawn->setObjectName(QStringLiteral("drawn"));
                drawn->setWordWrap(true);
                form->addRow(tr("Drawn"), drawn);
                auto* constraints = new QLabel(form_);
                constraints->setObjectName(QStringLiteral("constraints"));
                form->addRow(tr("Constraints"), constraints);
                auto* freedom = new QLabel(form_);
                freedom->setObjectName(QStringLiteral("freedom"));
                freedom->setWordWrap(true);
                freedom->setToolTip(
                    tr("How many ways the drawing can still move or change size. Add "
                       "constraints and dimensions until it's 0: fully constrained."));
                form->addRow(tr("Free to move"), freedom);
                updaters_.push_back([this, plane, drawn, constraints, freedom](const model::Feature& g) {
                    const auto& sk = static_cast<const model::SketchFeature&>(g);
                    const auto* design = ctx_.documents().find(ctx_.selection().doc());
                    if (sk.face() && design) {
                        plane->setText(tr("On the %1")
                                           .arg(QString::fromStdString(model::describeElement(
                                               *design, kernel::TopoKind::Face, sk.face()->face.name))));
                    } else {
                        switch (sk.plane()) {
                            case model::SketchPlane::XY:
                                plane->setText(tr("XY (the ground, seen from the top)"));
                                break;
                            case model::SketchPlane::XZ:
                                plane->setText(tr("XZ (standing, seen from the front)"));
                                break;
                            case model::SketchPlane::YZ:
                                plane->setText(tr("YZ (standing, seen from the right)"));
                                break;
                        }
                    }
                    int points = 0, lines = 0, circles = 0, arcs = 0, splines = 0;
                    for (const auto& e : sk.sketch().entities) {
                        points += std::holds_alternative<sketch::PointShape>(e.shape) ? 1 : 0;
                        lines += std::holds_alternative<sketch::LineShape>(e.shape) ? 1 : 0;
                        circles += std::holds_alternative<sketch::CircleShape>(e.shape) ? 1 : 0;
                        arcs += std::holds_alternative<sketch::ArcShape>(e.shape) ? 1 : 0;
                        splines += std::holds_alternative<sketch::SplineShape>(e.shape) ? 1 : 0;
                    }
                    QStringList parts;
                    if (lines) parts << tr("%n line(s)", nullptr, lines);
                    if (circles) parts << tr("%n circle(s)", nullptr, circles);
                    if (arcs) parts << tr("%n arc(s)", nullptr, arcs);
                    if (splines) parts << tr("%n spline(s)", nullptr, splines);
                    if (points) parts << tr("%n point(s)", nullptr, points);
                    drawn->setText(parts.isEmpty() ? tr("nothing yet") : parts.join(QStringLiteral(", ")));
                    constraints->setText(QString::number(sk.sketch().constraints.size()));
                    const auto* report = ctx_.documents().lastRebuild(ctx_.selection().doc());
                    const auto* r = report ? report->result(g.id()) : nullptr;
                    if (!r && ctx_.documents().rebuilding(ctx_.selection().doc())) {
                        freedom->setText(tr("working it out..."));
                    } else if (!r || !r->sketch || r->sketch->freedom < 0) {
                        freedom->setText(tr("unknown: the sketch didn't solve"));
                    } else if (r->sketch->freedom == 0) {
                        freedom->setText(tr("0: fully constrained"));
                    } else {
                        freedom->setText(QString::number(r->sketch->freedom));
                    }
                });
                break;
            }
            case model::FeatureType::Extrude:  // see addExtrude()
            case model::FeatureType::Revolve:  // see addRevolve()
            case model::FeatureType::Sweep:    // see addSweep()
            case model::FeatureType::Loft:     // see addLoft()
            case model::FeatureType::Rib:      // see addRib()
            case model::FeatureType::Hole:     // see addHole()
            case model::FeatureType::Pattern:  // see addPattern()
            case model::FeatureType::Mirror:   // see addMirror()
            case model::FeatureType::Plane:    // see addPlane()
                break;
            case model::FeatureType::Fillet:
            case model::FeatureType::Chamfer: {
                const bool fillet = f.type() == model::FeatureType::Fillet;
                auto* body = new QLabel(form_);
                body->setObjectName(QStringLiteral("body"));
                form->addRow(tr("Body"), body);
                auto* edges = new QLabel(form_);
                edges->setObjectName(QStringLiteral("edges"));
                auto* change = new QPushButton(tr("Change edges"), form_);
                change->setObjectName(QStringLiteral("changeedges"));
                change->setToolTip(
                    tr("Pick this step's edges again, on its body as it was before this step."));
                connect(change, &QPushButton::clicked, this, [this, id = f.id()] { startChanging(id); });
                auto* row = new QHBoxLayout;
                row->addWidget(edges, 1);
                row->addWidget(change);
                form->addRow(tr("Edges"), row);
                updaters_.push_back([this, body, edges](const model::Feature& g) {
                    const auto& e = static_cast<const model::EdgeFeature&>(g);
                    const auto* design = ctx_.documents().find(ctx_.selection().doc());
                    const auto* s = design ? design->find(e.body()) : nullptr;
                    body->setText(s ? QString::fromStdString(s->name()) : tr("(missing)"));
                    edges->setText(QString::number(e.edges().size()));
                });
                addNumber(
                    form, QString::fromLatin1(fillet ? "radius" : "distance"),
                    fillet ? tr("Radius") : tr("Distance"),
                    [](const model::Feature& g) { return static_cast<const model::EdgeFeature&>(g).size(); },
                    [](model::Feature& g, double v) { static_cast<model::EdgeFeature&>(g).setSize(v); });
                break;
            }
            case model::FeatureType::Import: {
                // The file it came from, and a button to read it again after it changes.
                auto* file = new QLabel(form_);
                file->setObjectName(QStringLiteral("file"));
                file->setWordWrap(true);
                form->addRow(tr("File"), file);
                auto* reload = new QPushButton(tr("Reload from file"), form_);
                reload->setObjectName(QStringLiteral("reload"));
                reload->setToolTip(
                    tr("Read the file again, after it was changed in the other program. The design keeps "
                       "its own copy until then."));
                form->addRow(QString(), reload);
                const FeatureId step = f.id();
                connect(reload, &QPushButton::clicked, this, [this, step] {
                    auto problems = ctx_.documents().run(ctx_.selection().doc(), "feature.reload_import",
                                                         {{"feature", step}});
                    if (!problems.empty()) ui_.showProblems(problems);
                });
                updaters_.push_back([file](const model::Feature& g) {
                    const auto& im = static_cast<const model::ImportFeature&>(g);
                    file->setText(QString::fromStdString(im.fileName()));
                    file->setToolTip(QString::fromStdString(im.source()));
                });
                if (static_cast<const model::ImportFeature&>(f).format() == model::ImportFormat::Stl) {
                    // STL files don't say their unit: a part made in inches comes in 25.4 times too small.
                    auto* unit = new QComboBox(form_);
                    unit->setObjectName(QStringLiteral("unit"));
                    unit->setToolTip(
                        tr("The unit the STL file's numbers are in. STL files don't say, so pick "
                           "inches if the part came in 25.4 times too small."));
                    for (const auto u : allLengthUnits())
                        unit->addItem(QString::fromStdString(std::string(unitName(u))), static_cast<int>(u));
                    form->addRow(tr("File unit"), unit);
                    connect(unit, &QComboBox::activated, this, [this, unit](int index) {
                        const auto u = static_cast<LengthUnit>(unit->itemData(index).toInt());
                        edit(QStringLiteral("unit"),
                             [u](model::Feature& g) { static_cast<model::ImportFeature&>(g).setUnit(u); });
                    });
                    updaters_.push_back([unit](const model::Feature& g) {
                        const auto u = static_cast<const model::ImportFeature&>(g).unit();
                        unit->setCurrentIndex(unit->findData(static_cast<int>(u)));
                    });
                }
                break;
            }
            case model::FeatureType::Shell: {
                auto* body = new QLabel(form_);
                body->setObjectName(QStringLiteral("body"));
                form->addRow(tr("Body"), body);
                auto* open = new QLabel(form_);
                open->setObjectName(QStringLiteral("faces"));
                open->setToolTip(
                    tr("How many faces are left open. To change them, delete this step and add "
                       "it again with the faces picked."));
                form->addRow(tr("Open faces"), open);
                updaters_.push_back([this, body, open](const model::Feature& g) {
                    const auto& sh = static_cast<const model::ShellFeature&>(g);
                    const auto* design = ctx_.documents().find(ctx_.selection().doc());
                    const auto* s = design ? design->find(sh.body()) : nullptr;
                    body->setText(s ? QString::fromStdString(s->name()) : tr("(missing)"));
                    open->setText(QString::number(sh.faces().size()));
                });
                addNumber(
                    form, QStringLiteral("thickness"), tr("Thickness"),
                    [](const model::Feature& g) {
                        return static_cast<const model::ShellFeature&>(g).thickness();
                    },
                    [](model::Feature& g, double v) {
                        static_cast<model::ShellFeature&>(g).setThickness(v);
                    });
                break;
            }
            case model::FeatureType::Draft: {
                using Draft = model::DraftFeature;
                auto* body = new QLabel(form_);
                body->setObjectName(QStringLiteral("body"));
                form->addRow(tr("Body"), body);
                auto* tilted = new QLabel(form_);
                tilted->setObjectName(QStringLiteral("faces"));
                tilted->setToolTip(
                    tr("How many faces it tilts. To change them, delete this step and add it again with the "
                       "faces picked."));
                form->addRow(tr("Faces"), tilted);
                updaters_.push_back([this, body, tilted](const model::Feature& g) {
                    const auto& d = static_cast<const Draft&>(g);
                    const auto* design = ctx_.documents().find(ctx_.selection().doc());
                    const auto* s = design ? design->find(d.body()) : nullptr;
                    body->setText(s ? QString::fromStdString(s->name()) : tr("(missing)"));
                    tilted->setText(QString::number(d.faces().size()));
                });
                // Angle: degrees for the student, radians inside.
                auto* angle = new ui::FormulaBox(form_);
                angle->setObjectName(QStringLiteral("angle"));
                angle->setDecimals(2);
                angle->setRange(0.5, 45.0);
                angle->setSingleStep(0.5);
                angle->setSuffix(QStringLiteral("°"));
                angle->setKeyboardTracking(false);
                form->addRow(tr("Angle"), angle);
                connect(angle, &QDoubleSpinBox::valueChanged, this, [this](double degrees) {
                    edit(QStringLiteral("angle"), [degrees](model::Feature& g) {
                        static_cast<Draft&>(g).setAngle(degrees * std::numbers::pi / 180.0);
                    });
                });
                updaters_.push_back([this, angle](const model::Feature& g) {
                    angle->setValue(static_cast<const Draft&>(g).angle() * 180.0 / std::numbers::pi);
                    const auto tip = formulaTip(g, QStringLiteral("angle"));
                    angle->setToolTip(
                        tip.isEmpty() ? tr("How far each face tilts, in degrees: 1 to 3 is usual.") : tip);
                });
                auto* pull = new QComboBox(form_);
                pull->setObjectName(QStringLiteral("pull"));
                const std::pair<QString, model::DraftPull> pulls[] = {
                    {tr("Away from the neutral face, or up"), model::DraftPull::Auto},
                    {tr("Up (+z)"), model::DraftPull::Z},
                    {tr("Down (-z)"), model::DraftPull::NegZ},
                    {tr("+x"), model::DraftPull::X},
                    {tr("-x"), model::DraftPull::NegX},
                    {tr("+y"), model::DraftPull::Y},
                    {tr("-y"), model::DraftPull::NegY}};
                for (const auto& [text, value] : pulls) pull->addItem(text, static_cast<int>(value));
                pull->setToolTip(
                    tr("Which way the part comes out of its mold. The faces lean so it slides out "
                       "that way."));
                form->addRow(tr("Pull"), pull);
                connect(pull, &QComboBox::activated, this, [this, pull](int index) {
                    const auto value = static_cast<model::DraftPull>(pull->itemData(index).toInt());
                    edit(QStringLiteral("pull"),
                         [value](model::Feature& g) { static_cast<Draft&>(g).setPull(value); });
                });
                updaters_.push_back([pull](const model::Feature& g) {
                    pull->setCurrentIndex(
                        pull->findData(static_cast<int>(static_cast<const Draft&>(g).pull())));
                });
                auto* neutral = new QLabel(form_);
                neutral->setObjectName(QStringLiteral("neutral"));
                neutral->setWordWrap(true);
                neutral->setToolTip(
                    tr("The face the tilted faces keep their place at, like a tray's bottom."));
                form->addRow(tr("Neutral face"), neutral);
                updaters_.push_back([this, neutral](const model::Feature& g) {
                    const auto& d = static_cast<const Draft&>(g);
                    const auto* design = ctx_.documents().find(ctx_.selection().doc());
                    if (!d.neutral() || !design) {
                        neutral->setText(tr("The one facing most against the pull"));
                        return;
                    }
                    neutral->setText(QString::fromStdString(
                        model::describeElement(*design, kernel::TopoKind::Face, d.neutral()->name)));
                });
                break;
            }
            case model::FeatureType::Thread: {
                using Thread = model::ThreadFeature;
                auto* body = new QLabel(form_);
                body->setObjectName(QStringLiteral("body"));
                form->addRow(tr("Body"), body);
                updaters_.push_back([this, body](const model::Feature& g) {
                    const auto* d = design();
                    const auto* s = d ? d->find(static_cast<const Thread&>(g).body()) : nullptr;
                    body->setText(s ? QString::fromStdString(s->name()) : tr("(missing)"));
                });
                auto* size = new QComboBox(form_);
                size->setObjectName(QStringLiteral("size"));
                for (const auto& screw : model::screwSizes()) {
                    size->addItem(QStringLiteral("%1 (%2 mm a turn)")
                                      .arg(QString::fromStdString(screw.name))
                                      .arg(screw.pitch),
                                  QString::fromStdString(screw.name));
                }
                size->addItem(tr("Its own diameter and pitch"), QString());
                size->setToolTip(
                    tr("A screw size, with its usual pitch, or a diameter and pitch of its own, "
                       "like a jar's."));
                form->addRow(tr("Size"), size);
                connect(size, &QComboBox::activated, this, [this, size](int index) {
                    const auto screw = size->itemData(index).toString().toStdString();
                    if (screw.empty()) {
                        edit(QStringLiteral("size"), [](model::Feature& g) {
                            auto& t = static_cast<Thread&>(g);
                            t.setCustom(t.diameter(), t.pitch());
                        });
                    } else {
                        edit(QStringLiteral("size"),
                             [screw](model::Feature& g) { static_cast<Thread&>(g).setSize(screw); });
                    }
                });
                updaters_.push_back([size](const model::Feature& g) {
                    size->setCurrentIndex(
                        size->findData(QString::fromStdString(static_cast<const Thread&>(g).size())));
                });
                addNumber(
                    form, QStringLiteral("diameter"), tr("Diameter"),
                    [](const model::Feature& g) { return static_cast<const Thread&>(g).diameter(); },
                    [](model::Feature& g, double v) {
                        auto& t = static_cast<Thread&>(g);
                        t.setCustom(v, t.pitch());
                    });
                addNumber(
                    form, QStringLiteral("pitch"), tr("Pitch"),
                    [](const model::Feature& g) { return static_cast<const Thread&>(g).pitch(); },
                    [](model::Feature& g, double v) {
                        auto& t = static_cast<Thread&>(g);
                        t.setCustom(t.diameter(), v);
                    });
                addNumber(
                    form, QStringLiteral("length"), tr("Length"),
                    [](const model::Feature& g) { return static_cast<const Thread&>(g).length(); },
                    [](model::Feature& g, double v) { static_cast<Thread&>(g).setLength(v); }, false);
                addNumber(
                    form, QStringLiteral("fit"), tr("Fit"),
                    [](const model::Feature& g) { return static_cast<const Thread&>(g).fit(); },
                    [](model::Feature& g, double v) { static_cast<Thread&>(g).setFit(v); }, false);
                auto* hand = new QComboBox(form_);
                hand->setObjectName(QStringLiteral("hand"));
                hand->addItem(tr("Right (like most screws)"), false);
                hand->addItem(tr("Left"), true);
                form->addRow(tr("Hand"), hand);
                connect(hand, &QComboBox::activated, this, [this, hand](int index) {
                    const bool left = hand->itemData(index).toBool();
                    edit(QStringLiteral("hand"),
                         [left](model::Feature& g) { static_cast<Thread&>(g).setLeftHanded(left); });
                });
                updaters_.push_back([hand](const model::Feature& g) {
                    hand->setCurrentIndex(static_cast<const Thread&>(g).leftHanded() ? 1 : 0);
                });
                auto* shape = new QComboBox(form_);
                shape->setObjectName(QStringLiteral("profile"));
                shape->addItem(tr("ISO (like a store-bought screw)"),
                               static_cast<int>(kernel::ThreadProfile::Iso));
                shape->addItem(tr("Square"), static_cast<int>(kernel::ThreadProfile::Square));
                shape->addItem(tr("Round"), static_cast<int>(kernel::ThreadProfile::Round));
                shape->setToolTip(
                    tr("The thread's shape. Square and round are half the pitch deep: they print "
                       "well at a big pitch, like a jar's lid."));
                form->addRow(tr("Shape"), shape);
                connect(shape, &QComboBox::activated, this, [this, shape](int index) {
                    const auto value = static_cast<kernel::ThreadProfile>(shape->itemData(index).toInt());
                    edit(QStringLiteral("profile"),
                         [value](model::Feature& g) { static_cast<Thread&>(g).setProfile(value); });
                });
                updaters_.push_back([shape](const model::Feature& g) {
                    shape->setCurrentIndex(
                        shape->findData(static_cast<int>(static_cast<const Thread&>(g).profile())));
                });
                break;
            }
            case model::FeatureType::Move: {
                auto* body = new QLabel(form_);
                body->setObjectName(QStringLiteral("body"));
                form->addRow(tr("Body"), body);
                updaters_.push_back([this, body](const model::Feature& g) {
                    const auto* design = ctx_.documents().find(ctx_.selection().doc());
                    const auto* s =
                        design ? design->find(static_cast<const model::MoveFeature&>(g).body()) : nullptr;
                    body->setText(s ? QString::fromStdString(s->name()) : tr("(missing)"));
                });
                auto motion = [](const model::Feature& g) {
                    return static_cast<const model::MoveFeature&>(g).motion();
                };
                auto setMotion = [](model::Feature& g, auto change) {
                    auto& m = static_cast<model::MoveFeature&>(g);
                    auto value = m.motion();
                    change(value);
                    m.setMotion(value);
                };
                addVec3(
                    form, QStringLiteral("offset"), tr("Move"), false,
                    [motion](const model::Feature& g) { return motion(g).offset; },
                    [setMotion](model::Feature& g, kernel::Vec3 v) {
                        setMotion(g, [v](kernel::Motion& m) { m.offset = v; });
                    });
                // Turn: degrees for the student, radians inside.
                auto* turn = new ui::FormulaBox(form_);
                turn->setObjectName(QStringLiteral("turn"));
                turn->setDecimals(2);
                turn->setRange(-360.0, 360.0);
                turn->setSuffix(QStringLiteral("°"));
                turn->setKeyboardTracking(false);
                turn->setToolTip(
                    tr("How far to turn the body before moving it, in degrees. Positive turns "
                       "counterclockwise, looking down the axis."));
                form->addRow(tr("Turn"), turn);
                connect(turn, &QDoubleSpinBox::valueChanged, this, [this, setMotion](double degrees) {
                    edit(QStringLiteral("turn"), [setMotion, degrees](model::Feature& g) {
                        setMotion(g, [degrees](kernel::Motion& m) {
                            m.angle = degrees * std::numbers::pi / 180.0;
                        });
                    });
                });
                updaters_.push_back([turn, motion](const model::Feature& g) {
                    turn->setValue(motion(g).angle * 180.0 / std::numbers::pi);
                });
                addVec3(
                    form, QStringLiteral("axis"), tr("Axis"), false,
                    [motion](const model::Feature& g) { return motion(g).axis; },
                    [setMotion](model::Feature& g, kernel::Vec3 v) {
                        setMotion(g, [v](kernel::Motion& m) { m.axis = v; });
                    },
                    false);
                addVec3(
                    form, QStringLiteral("center"), tr("Center"), false,
                    [motion](const model::Feature& g) { return motion(g).center; },
                    [setMotion](model::Feature& g, kernel::Vec3 v) {
                        setMotion(g, [v](kernel::Motion& m) { m.center = v; });
                    });
                // A linked copy keeps the body where it is and adds a moved copy.
                auto* copy = new QCheckBox(tr("Keep the original (linked copy)"), form_);
                copy->setObjectName(QStringLiteral("copy"));
                copy->setToolTip(
                    tr("Keep the body where it is, and make a moved copy of it. Change the original, and "
                       "the copy changes too."));
                form->addRow(tr("Copy"), copy);
                connect(copy, &QCheckBox::clicked, this, [this](bool on) {
                    edit(QStringLiteral("copy"),
                         [on](model::Feature& g) { static_cast<model::MoveFeature&>(g).setCopy(on); });
                });
                updaters_.push_back([copy](const model::Feature& g) {
                    copy->setChecked(static_cast<const model::MoveFeature&>(g).copy());
                });
                break;
            }
        }
        if (f.type() == model::FeatureType::Extrude) addExtrude(form);
        if (f.type() == model::FeatureType::Revolve) addRevolve(form);
        if (f.type() == model::FeatureType::Sweep) addSweep(form);
        if (f.type() == model::FeatureType::Loft) addLoft(form);
        if (f.type() == model::FeatureType::Rib) addRib(form);
        if (f.type() == model::FeatureType::Hole) addHole(form, static_cast<const model::HoleFeature&>(f));
        if (f.type() == model::FeatureType::Pattern) addPattern(form);
        if (f.type() == model::FeatureType::Mirror) addMirror(form);
        if (f.type() == model::FeatureType::Plane) addPlane(form);
        // Sketches and planes aren't bodies: no material, volume or mass.
        if (f.type() != model::FeatureType::Sketch && f.type() != model::FeatureType::Plane)
            addMaterial(form);
    }

    const model::Document* design() const { return ctx_.documents().find(ctx_.selection().doc()); }

    // An Extrude: which sketch, how far, and which way.
    void addExtrude(QFormLayout* form) {
        addSketchName<model::ExtrudeFeature>(form);
        addNumber(
            form, QStringLiteral("distance"), tr("Distance"),
            [](const model::Feature& g) { return static_cast<const model::ExtrudeFeature&>(g).distance(); },
            [](model::Feature& g, double v) { static_cast<model::ExtrudeFeature&>(g).setDistance(v); });
        addSide<model::ExtrudeFeature>(form,
                                       {tr("One side (out of the sketch's front)"),
                                        tr("Flipped (the other way)"), tr("Both sides (half each way)")},
                                       tr("Which way the shape goes from its sketch."));
        // Taper: degrees for the student, radians inside.
        auto* taper = new ui::FormulaBox(form_);
        taper->setObjectName(QStringLiteral("taper"));
        taper->setDecimals(2);
        taper->setRange(-44.99, 44.99);
        taper->setSingleStep(1);
        taper->setSuffix(QStringLiteral("°"));
        taper->setKeyboardTracking(false);
        form->addRow(tr("Taper"), taper);
        connect(taper, &QDoubleSpinBox::valueChanged, this, [this](double degrees) {
            edit(QStringLiteral("taper"), [degrees](model::Feature& g) {
                static_cast<model::ExtrudeFeature&>(g).setTaper(degrees * std::numbers::pi / 180.0);
            });
        });
        updaters_.push_back([this, taper](const model::Feature& g) {
            taper->setValue(static_cast<const model::ExtrudeFeature&>(g).taper() * 180.0 / std::numbers::pi);
            const auto tip = formulaTip(g, QStringLiteral("taper"));
            taper->setToolTip(tip.isEmpty() ? tr("How much the sides slope, in degrees: more than 0 makes it "
                                                 "narrower as it goes, less than 0 wider, 0 straight.")
                                            : tip);
        });
        addOperation<model::ExtrudeFeature>(form, tr("(a pocket, a hole)"));
    }

    void addSweep(QFormLayout* form) {
        addSketchName<model::SweepFeature>(form);
        // The path's sketch.
        auto* path = new QLabel(form_);
        path->setObjectName(QStringLiteral("path"));
        path->setToolTip(tr("The sketch whose lines, arcs and splines the shape follows."));
        form->addRow(tr("Path"), path);
        updaters_.push_back([this, path](const model::Feature& g) {
            const auto& w = static_cast<const model::SweepFeature&>(g);
            if (w.helix()) {
                path->setText(tr("A helix"));
                return;
            }
            const auto* d = design();
            const auto* s = d ? d->find(w.path()) : nullptr;
            path->setText(s ? QString::fromStdString(s->name()) : tr("(missing)"));
        });
        if (const auto* w = dynamic_cast<const model::SweepFeature*>(selected()); w && w->helix()) {
            using Sweep = model::SweepFeature;
            // Edits the step's helix.
            const auto helix = [](std::function<void(model::SweepHelix&)> change) {
                return [change](model::Feature& g) {
                    auto& step = static_cast<Sweep&>(g);
                    auto h = *step.helix();
                    change(h);
                    step.setHelix(h);
                };
            };
            addAxis(
                form,
                tr("The line the helix coils round: the sketch's x or y axis, or a line of the sketch. The "
                   "shape "
                   "must be beside it, not across it."),
                [](const model::Feature& g) { return static_cast<const Sweep&>(g).sketch(); },
                [](const model::Feature& g) { return static_cast<const Sweep&>(g).helix()->axis; },
                [helix](model::Feature& g, model::RevolveAxis a) {
                    helix([a](model::SweepHelix& h) { h.axis = a; })(g);
                });
            addNumber(
                form, QStringLiteral("pitch"), tr("Pitch"),
                [](const model::Feature& g) { return static_cast<const Sweep&>(g).helix()->pitch; },
                [helix](model::Feature& g, double v) {
                    helix([v](model::SweepHelix& h) { h.pitch = v; })(g);
                });
            // Turns: a plain number.
            auto* turns = new ui::FormulaBox(form_);
            turns->setObjectName(QStringLiteral("turns"));
            turns->setDecimals(2);
            turns->setRange(0.01, 10000.0);
            turns->setKeyboardTracking(false);
            turns->setAccelerated(true);
            turns->setToolTip(tr("How many times the helix goes round: 2.5 is two and a half turns."));
            form->addRow(tr("Turns"), turns);
            connect(turns, &QDoubleSpinBox::valueChanged, this, [this, helix](double v) {
                edit(QStringLiteral("turns"), helix([v](model::SweepHelix& h) { h.turns = v; }));
            });
            updaters_.push_back([turns](const model::Feature& g) {
                turns->setValue(static_cast<const Sweep&>(g).helix()->turns);
            });
            auto* hand = new QComboBox(form_);
            hand->setObjectName(QStringLiteral("hand"));
            hand->addItem(tr("Right-hand (the usual)"), false);
            hand->addItem(tr("Left-hand"), true);
            hand->setToolTip(tr("Which way it coils: right-hand like most screws, or left-hand."));
            form->addRow(tr("Hand"), hand);
            connect(hand, &QComboBox::activated, this, [this, hand, helix](int index) {
                const bool left = hand->itemData(index).toBool();
                edit(QStringLiteral("hand"), helix([left](model::SweepHelix& h) { h.leftHanded = left; }));
            });
            updaters_.push_back([hand](const model::Feature& g) {
                hand->setCurrentIndex(static_cast<const Sweep&>(g).helix()->leftHanded ? 1 : 0);
            });
        }
        addOperation<model::SweepFeature>(form, tr("(a groove)"));
    }

    void addLoft(QFormLayout* form) {
        using Loft = model::LoftFeature;
        // Its sketches, in order.
        auto* sections = new QLabel(form_);
        sections->setObjectName(QStringLiteral("sections"));
        sections->setWordWrap(true);
        sections->setToolTip(
            tr("The sketches it goes through, in order. To change them, delete the loft and "
               "pick the sketches again in the order you want."));
        form->addRow(tr("Sketches"), sections);
        updaters_.push_back([this, sections](const model::Feature& g) {
            const auto* d = design();
            QStringList names;
            for (const auto& id : static_cast<const Loft&>(g).sections()) {
                const auto* s = d ? d->find(id) : nullptr;
                names << (s ? QString::fromStdString(s->name()) : tr("(missing)"));
            }
            sections->setText(names.join(QStringLiteral(", then ")));
        });
        auto* sides = new QComboBox(form_);
        sides->setObjectName(QStringLiteral("sides"));
        sides->addItem(tr("Smooth"), false);
        sides->addItem(tr("Straight"), true);
        sides->setToolTip(
            tr("Smooth sides curve through every sketch's shape. Straight sides go in a "
               "straight line from each shape to the next: easier to print and to measure."));
        form->addRow(tr("Sides"), sides);
        connect(sides, &QComboBox::activated, this, [this, sides](int index) {
            const bool straight = sides->itemData(index).toBool();
            edit(QStringLiteral("sides"),
                 [straight](model::Feature& g) { static_cast<Loft&>(g).setStraight(straight); });
        });
        updaters_.push_back([sides](const model::Feature& g) {
            sides->setCurrentIndex(static_cast<const Loft&>(g).straight() ? 1 : 0);
        });
        addOperation<Loft>(form, tr("(a tapered pocket)"));
    }

    void addRib(QFormLayout* form) {
        using Rib = model::RibFeature;
        addSketchName<Rib>(form);
        auto* body = new QComboBox(form_);
        body->setObjectName(QStringLiteral("body"));
        body->setToolTip(tr("The body the rib goes on: one made before this step."));
        form->addRow(tr("Body"), body);
        connect(body, &QComboBox::activated, this, [this, body](int index) {
            const auto id = FeatureId::parse(body->itemData(index).toString().toStdString());
            if (!id) return;
            edit(QStringLiteral("body"), [id](model::Feature& g) { static_cast<Rib&>(g).setBody(*id); });
        });
        updaters_.push_back([this, body](const model::Feature& g) {
            const auto& rib = static_cast<const Rib&>(g);
            body->clear();
            if (const auto* d = design()) {
                for (const auto& id : bodiesBefore(*d, rib.id())) {
                    body->addItem(QString::fromStdString(d->find(id)->name()),
                                  QString::fromStdString(id.toString()));
                }
            }
            body->setCurrentIndex(body->findData(QString::fromStdString(rib.body().toString())));
        });
        addNumber(
            form, QStringLiteral("thickness"), tr("Thickness"),
            [](const model::Feature& g) { return static_cast<const Rib&>(g).thickness(); },
            [](model::Feature& g, double v) { static_cast<Rib&>(g).setThickness(v); });
        addSide<Rib>(form, {tr("Out of the front"), tr("Out of the back"), tr("Centered on the sketch")},
                     tr("Where the wall is: centered on the sketch's plane, or all on one side of it."));
        auto* grow = new QComboBox(form_);
        grow->setObjectName(QStringLiteral("grow"));
        grow->addItem(tr("Toward the body"), static_cast<int>(kernel::RibGrow::Auto));
        grow->addItem(tr("Left of the line"), static_cast<int>(kernel::RibGrow::Left));
        grow->addItem(tr("Right of the line"), static_cast<int>(kernel::RibGrow::Right));
        grow->addItem(tr("Both ways"), static_cast<int>(kernel::RibGrow::Both));
        grow->setToolTip(
            tr("Which way the wall grows from the line until it meets the body. Left and right "
               "are as the line goes from where it starts, seen from the sketch's front."));
        form->addRow(tr("Grows"), grow);
        connect(grow, &QComboBox::activated, this, [this, grow](int index) {
            const auto g2 = static_cast<kernel::RibGrow>(grow->itemData(index).toInt());
            edit(QStringLiteral("grow"), [g2](model::Feature& g) { static_cast<Rib&>(g).setGrow(g2); });
        });
        updaters_.push_back([grow](const model::Feature& g) {
            grow->setCurrentIndex(grow->findData(static_cast<int>(static_cast<const Rib&>(g).grow())));
        });
    }

    // A line in a step's sketch, to turn or coil round: the sketch's x or y axis,
    // or one of its lines.
    void addAxis(QFormLayout* form, const QString& tip,
                 std::function<FeatureId(const model::Feature&)> sketchOf,
                 std::function<model::RevolveAxis(const model::Feature&)> get,
                 std::function<void(model::Feature&, model::RevolveAxis)> set) {
        auto* axis = new QComboBox(form_);
        axis->setObjectName(QStringLiteral("axis"));
        axis->setToolTip(tip);
        form->addRow(tr("Axis"), axis);
        connect(axis, &QComboBox::activated, this, [this, axis, set](int index) {
            const QString key = axis->itemData(index).toString();
            model::RevolveAxis a;
            if (key == QLatin1String("x")) {
                a.kind = model::RevolveAxis::Kind::X;
            } else if (key != QLatin1String("y")) {
                const auto line = EntityId::parse(key.toStdString());
                if (!line) return;
                a = {model::RevolveAxis::Kind::Line, *line};
            }
            edit(QStringLiteral("axis"), [a, set](model::Feature& g) { set(g, a); });
        });
        updaters_.push_back([this, axis, sketchOf, get](const model::Feature& g) {
            axis->clear();
            axis->addItem(tr("Sketch's y axis"), QStringLiteral("y"));
            axis->addItem(tr("Sketch's x axis"), QStringLiteral("x"));
            const auto* d = design();
            if (const auto* sk =
                    d ? dynamic_cast<const model::SketchFeature*>(d->find(sketchOf(g))) : nullptr) {
                for (const auto& e : sk->sketch().entities) {
                    if (!std::holds_alternative<sketch::LineShape>(e.shape)) continue;
                    axis->addItem(e.construction ? tr("%1 (helper line)").arg(qs(e.name)) : qs(e.name),
                                  qs(e.id.toString()));
                }
            }
            const auto now = get(g);
            const QString want = now.kind == model::RevolveAxis::Kind::X   ? QStringLiteral("x")
                                 : now.kind == model::RevolveAxis::Kind::Y ? QStringLiteral("y")
                                                                           : qs(now.line.toString());
            if (axis->findData(want) < 0) axis->addItem(tr("(deleted line)"), want);
            axis->setCurrentIndex(axis->findData(want));
        });
    }

    void addRevolve(QFormLayout* form) {
        addSketchName<model::RevolveFeature>(form);
        addAxis(
            form,
            tr("The line the shape turns about: the sketch's x or y axis, or a line of the sketch. The shape "
               "may touch it but not cross it."),
            [](const model::Feature& g) { return static_cast<const model::RevolveFeature&>(g).sketch(); },
            [](const model::Feature& g) { return static_cast<const model::RevolveFeature&>(g).axis(); },
            [](model::Feature& g, model::RevolveAxis a) {
                static_cast<model::RevolveFeature&>(g).setAxis(a);
            });
        // Angle: degrees for the student, radians inside.
        auto* angle = new ui::FormulaBox(form_);
        angle->setObjectName(QStringLiteral("angle"));
        angle->setDecimals(2);
        angle->setRange(0.01, 360.0);
        angle->setSuffix(QStringLiteral("°"));
        angle->setKeyboardTracking(false);
        angle->setAccelerated(true);
        form->addRow(tr("Angle"), angle);
        connect(angle, &QDoubleSpinBox::valueChanged, this, [this](double degrees) {
            edit(QStringLiteral("angle"), [degrees](model::Feature& g) {
                static_cast<model::RevolveFeature&>(g).setAngle(degrees * std::numbers::pi / 180.0);
            });
        });
        updaters_.push_back([this, angle](const model::Feature& g) {
            angle->setValue(static_cast<const model::RevolveFeature&>(g).angle() * 180.0 / std::numbers::pi);
            const auto tip = formulaTip(g, QStringLiteral("angle"));
            angle->setToolTip(tip.isEmpty() ? tr("How far to turn, in degrees: 360 for all the way round.")
                                            : tip);
        });
        addSide<model::RevolveFeature>(
            form, {tr("One way"), tr("Flipped (the other way)"), tr("Both ways (half each way)")},
            tr("Which way the shape turns from its sketch, for less than a full turn."));
        addOperation<model::RevolveFeature>(form, tr("(a groove)"));
    }

    void addHole(QFormLayout* form, const model::HoleFeature& first) {
        using model::HoleFeature;
        auto hole = [](const model::Feature& g) -> const HoleFeature& {
            return static_cast<const HoleFeature&>(g);
        };
        auto* body = new QLabel(form_);
        body->setObjectName(QStringLiteral("body"));
        form->addRow(tr("Body"), body);
        auto* where = new QLabel(form_);
        where->setObjectName(QStringLiteral("placement"));
        where->setWordWrap(true);
        form->addRow(tr("Where"), where);
        updaters_.push_back([this, body, where, hole](const model::Feature& g) {
            const auto& h = hole(g);
            const auto* d = design();
            const auto* b = d ? d->find(h.body()) : nullptr;
            body->setText(b ? qs(b->name()) : tr("(missing)"));
            if (h.placement().kind == model::HolePlacement::Kind::FromEdges) {
                where->setText(tr("In from two edges"));
                return;
            }
            const auto* sk =
                d ? dynamic_cast<const model::SketchFeature*>(d->find(h.placement().sketch)) : nullptr;
            int points = 0;
            if (sk) {
                for (const auto& e : sk->sketch().entities)
                    points += std::holds_alternative<sketch::PointShape>(e.shape) && !e.construction;
            }
            where->setText(sk ? tr("At the points of %1 (%n holes)", "", points).arg(qs(sk->name()))
                              : tr("(missing sketch)"));
        });
        if (first.placement().kind == model::HolePlacement::Kind::FromEdges) {
            addNumber(
                form, QStringLiteral("distance_a"), tr("From edge 1"),
                [hole](const model::Feature& g) { return hole(g).placement().distanceA; },
                [](model::Feature& g, double v) { static_cast<HoleFeature&>(g).setNumber("distance_a", v); });
            addNumber(
                form, QStringLiteral("distance_b"), tr("From edge 2"),
                [hole](const model::Feature& g) { return hole(g).placement().distanceB; },
                [](model::Feature& g, double v) { static_cast<HoleFeature&>(g).setNumber("distance_b", v); });
        }

        // Kind, and the screw it's sized for.
        auto* kind = new QComboBox(form_);
        kind->setObjectName(QStringLiteral("kind"));
        kind->addItem(tr("Simple"), static_cast<int>(model::HoleKind::Simple));
        kind->addItem(tr("Counterbore (screw head below the face)"),
                      static_cast<int>(model::HoleKind::Counterbore));
        kind->addItem(tr("Countersink (flat head, flush)"), static_cast<int>(model::HoleKind::Countersink));
        form->addRow(tr("Kind"), kind);
        connect(kind, &QComboBox::activated, this, [this, kind](int index) {
            const auto k = static_cast<model::HoleKind>(kind->itemData(index).toInt());
            edit(QStringLiteral("kind"), [k](model::Feature& g) { static_cast<HoleFeature&>(g).setKind(k); });
        });
        auto* size = new QComboBox(form_);
        size->setObjectName(QStringLiteral("size"));
        size->addItem(tr("Its own size"), QString());
        for (const auto& s : model::screwSizes()) size->addItem(qs(s.name), qs(s.name));
        size->setToolTip(tr("A metric screw: sets the hole, counterbore and countersink to fit it."));
        form->addRow(tr("Screw"), size);
        auto* fit = new QComboBox(form_);
        fit->setObjectName(QStringLiteral("fit"));
        fit->addItem(tr("Clearance (the screw slides through)"), static_cast<int>(model::HoleFit::Clearance));
        fit->addItem(tr("Tap (the screw's thread grips)"), static_cast<int>(model::HoleFit::Tap));
        form->addRow(tr("Fit"), fit);
        auto resize = [this, size, fit] {
            const auto name = size->currentData().toString().toStdString();
            const auto f = static_cast<model::HoleFit>(fit->currentData().toInt());
            if (name.empty()) return;
            edit(QStringLiteral("size"),
                 [name, f](model::Feature& g) { static_cast<HoleFeature&>(g).setSize(name, f); });
        };
        connect(size, &QComboBox::activated, this, resize);
        connect(fit, &QComboBox::activated, this, resize);

        addNumber(
            form, QStringLiteral("diameter"), tr("Diameter"),
            [hole](const model::Feature& g) { return hole(g).diameter(); },
            [](model::Feature& g, double v) { static_cast<HoleFeature&>(g).setDiameter(v); });
        auto* through = new QCheckBox(tr("All the way through"), form_);
        through->setObjectName(QStringLiteral("through"));
        form->addRow(tr("Depth"), through);
        connect(through, &QCheckBox::clicked, this, [this](bool on) {
            edit(QStringLiteral("through"), [on](model::Feature& g) {
                auto& h = static_cast<HoleFeature&>(g);
                h.setDepth(on, h.depth());
            });
        });
        addNumber(
            form, QStringLiteral("depth"), QString(),
            [hole](const model::Feature& g) { return hole(g).depth(); },
            [](model::Feature& g, double v) {
                auto& h = static_cast<HoleFeature&>(g);
                h.setDepth(false, v);
            });
        addNumber(
            form, QStringLiteral("counterbore_diameter"), tr("Counterbore"),
            [hole](const model::Feature& g) { return hole(g).counterboreDiameter(); },
            [](model::Feature& g, double v) {
                auto& h = static_cast<HoleFeature&>(g);
                h.setCounterbore(v, h.counterboreDepth());
            });
        addNumber(
            form, QStringLiteral("counterbore_depth"), tr("Counterbore depth"),
            [hole](const model::Feature& g) { return hole(g).counterboreDepth(); },
            [](model::Feature& g, double v) {
                auto& h = static_cast<HoleFeature&>(g);
                h.setCounterbore(h.counterboreDiameter(), v);
            });
        addNumber(
            form, QStringLiteral("countersink_diameter"), tr("Countersink"),
            [hole](const model::Feature& g) { return hole(g).countersinkDiameter(); },
            [](model::Feature& g, double v) {
                auto& h = static_cast<HoleFeature&>(g);
                h.setCountersink(v, h.countersinkAngle());
            });
        auto* angle = new ui::FormulaBox(form_);
        angle->setObjectName(QStringLiteral("countersink_angle"));
        angle->setDecimals(1);
        angle->setRange(1.0, 179.0);
        angle->setSuffix(QStringLiteral("°"));
        angle->setKeyboardTracking(false);
        angle->setToolTip(
            tr("How wide the countersink's cone is, across: 90 degrees for metric flat head screws."));
        form->addRow(tr("Countersink angle"), angle);
        connect(angle, &QDoubleSpinBox::valueChanged, this, [this](double degrees) {
            edit(QStringLiteral("countersink_angle"), [degrees](model::Feature& g) {
                auto& h = static_cast<HoleFeature&>(g);
                h.setCountersink(h.countersinkDiameter(), degrees * std::numbers::pi / 180.0);
            });
        });
        auto* flip = new QCheckBox(tr("Drill the other way"), form_);
        flip->setObjectName(QStringLiteral("flip"));
        form->addRow(tr("Flip"), flip);
        connect(flip, &QCheckBox::clicked, this, [this](bool on) {
            edit(QStringLiteral("flip"),
                 [on](model::Feature& g) { static_cast<HoleFeature&>(g).setFlipped(on); });
        });

        // Show what fits this hole: the depth when it isn't through, and the top's sizes.
        updaters_.push_back(
            [this, form, hole, kind, size, fit, through, angle, flip](const model::Feature& g) {
                const auto& h = hole(g);
                kind->setCurrentIndex(kind->findData(static_cast<int>(h.kind())));
                size->setCurrentIndex(std::max(0, size->findData(qs(h.size()))));
                fit->setCurrentIndex(fit->findData(static_cast<int>(h.fit())));
                fit->setEnabled(!h.size().empty());
                through->setChecked(h.through());
                angle->setValue(h.countersinkAngle() * 180.0 / std::numbers::pi);
                flip->setChecked(h.flipped());
                auto show = [&](const char* key, bool on) {
                    if (auto* w = form_->findChild<QWidget*>(QLatin1String(key))) form->setRowVisible(w, on);
                };
                show("depth", !h.through());
                const bool cb = h.kind() == model::HoleKind::Counterbore,
                           cs = h.kind() == model::HoleKind::Countersink;
                show("counterbore_diameter", cb);
                show("counterbore_depth", cb);
                show("countersink_diameter", cs);
                show("countersink_angle", cs);
            });
    }

    void addPattern(QFormLayout* form) {
        using model::PatternFeature;
        using model::PatternLayout;
        auto pattern = [](const model::Feature& g) -> const PatternFeature& {
            return static_cast<const PatternFeature&>(g);
        };
        // Changes the layout of the step being edited.
        auto relayout = [this](const QString& field, std::function<void(PatternLayout&)> change) {
            edit(field, [change](model::Feature& g) {
                auto& p = static_cast<PatternFeature&>(g);
                auto l = p.layout();
                change(l);
                p.setLayout(l);
            });
        };
        auto* what = new QLabel(form_);
        what->setObjectName(QStringLiteral("repeats"));
        what->setWordWrap(true);
        form->addRow(tr("Repeats"), what);
        updaters_.push_back([this, what, pattern](const model::Feature& g) {
            const auto& p = pattern(g);
            what->setText(repeatsText(p.steps(), p.body(), tr("Copies of %1")));
        });

        auto* kind = new QComboBox(form_);
        kind->setObjectName(QStringLiteral("kind"));
        kind->addItem(tr("Row (or grid)"), static_cast<int>(PatternLayout::Kind::Linear));
        kind->addItem(tr("Circle"), static_cast<int>(PatternLayout::Kind::Circular));
        form->addRow(tr("Kind"), kind);
        connect(kind, &QComboBox::activated, this, [relayout, kind](int index) {
            const auto k = static_cast<PatternLayout::Kind>(kind->itemData(index).toInt());
            relayout(QStringLiteral("kind"), [k](PatternLayout& l) {
                if (l.kind != k && k == PatternLayout::Kind::Circular && l.count < 2) l.count = 6;
                l.kind = k;
            });
        });
        auto addCount = [this, form, relayout](const char* key, const QString& label, const QString& tip,
                                               int PatternLayout::*member) {
            auto* box = new QSpinBox(form_);
            box->setObjectName(QLatin1String(key));
            box->setRange(1, 200);
            box->setKeyboardTracking(false);
            box->setToolTip(tip);
            form->addRow(label, box);
            connect(box, &QSpinBox::valueChanged, this, [relayout, member, key](int n) {
                relayout(QLatin1String(key), [member, n](PatternLayout& l) { l.*member = n; });
            });
            updaters_.push_back([box, member](const model::Feature& g) {
                box->setValue(static_cast<const PatternFeature&>(g).layout().*member);
            });
        };
        addCount("count", tr("How many"),
                 tr("How many in the row, or round the circle, the first one included."),
                 &PatternLayout::count);
        addVec3(
            form, QStringLiteral("direction"), tr("Direction"), false,
            [pattern](const model::Feature& g) { return pattern(g).layout().direction; },
            [](model::Feature& g, kernel::Vec3 v) {
                auto& p = static_cast<PatternFeature&>(g);
                auto l = p.layout();
                l.direction = v;
                p.setLayout(l);
            },
            false);
        addNumber(
            form, QStringLiteral("spacing"), tr("Spacing"),
            [pattern](const model::Feature& g) { return pattern(g).layout().spacing; },
            [](model::Feature& g, double v) { static_cast<PatternFeature&>(g).setNumber("spacing", v); });
        addCount("count2", tr("Rows"), tr("How many rows, for a grid: 1 for one row."),
                 &PatternLayout::count2);
        addVec3(
            form, QStringLiteral("direction2"), tr("Rows go"), false,
            [pattern](const model::Feature& g) { return pattern(g).layout().direction2; },
            [](model::Feature& g, kernel::Vec3 v) {
                auto& p = static_cast<PatternFeature&>(g);
                auto l = p.layout();
                l.direction2 = v;
                p.setLayout(l);
            },
            false);
        addNumber(
            form, QStringLiteral("spacing2"), tr("Row spacing"),
            [pattern](const model::Feature& g) { return pattern(g).layout().spacing2; },
            [](model::Feature& g, double v) { static_cast<PatternFeature&>(g).setNumber("spacing2", v); });
        addVec3(
            form, QStringLiteral("axis"), tr("Axis"), false,
            [pattern](const model::Feature& g) { return pattern(g).layout().axis; },
            [](model::Feature& g, kernel::Vec3 v) {
                auto& p = static_cast<PatternFeature&>(g);
                auto l = p.layout();
                l.axis = v;
                p.setLayout(l);
            },
            false);
        addVec3(
            form, QStringLiteral("center"), tr("Axis through"), false,
            [pattern](const model::Feature& g) { return pattern(g).layout().center; },
            [](model::Feature& g, kernel::Vec3 v) {
                auto& p = static_cast<PatternFeature&>(g);
                auto l = p.layout();
                l.center = v;
                p.setLayout(l);
            });
        auto* angle = new ui::FormulaBox(form_);
        angle->setObjectName(QStringLiteral("angle"));
        angle->setDecimals(1);
        angle->setRange(0.1, 360.0);
        angle->setSuffix(QStringLiteral("°"));
        angle->setKeyboardTracking(false);
        angle->setToolTip(tr("The angle they spread over: 360 for evenly all the way round."));
        form->addRow(tr("Angle"), angle);
        connect(angle, &QDoubleSpinBox::valueChanged, this, [relayout](double degrees) {
            relayout(QStringLiteral("angle"),
                     [degrees](PatternLayout& l) { l.angle = degrees * std::numbers::pi / 180.0; });
        });

        // Show the rows that fit a row or a circle.
        updaters_.push_back([this, form, pattern, kind, angle](const model::Feature& g) {
            const auto& l = pattern(g).layout();
            kind->setCurrentIndex(kind->findData(static_cast<int>(l.kind)));
            angle->setValue(l.angle * 180.0 / std::numbers::pi);
            const bool row = l.kind == PatternLayout::Kind::Linear;
            auto show = [&](const char* key, bool on) {
                // A box of its own, or the first of an x, y, z row's boxes.
                auto* w = form_->findChild<QWidget*>(QLatin1String(key));
                if (!w) {
                    if (auto* x = form_->findChild<QWidget*>(QLatin1String(key) + QStringLiteral(".x")))
                        w = x->parentWidget();
                }
                if (w) form->setRowVisible(w, on);
            };
            for (const char* key : {"direction", "spacing", "count2", "direction2", "spacing2"})
                show(key, row);
            show("direction2", row && l.count2 > 1);
            show("spacing2", row && l.count2 > 1);
            for (const char* key : {"axis", "center", "angle"}) show(key, !row);
        });
    }

    void addMirror(QFormLayout* form) {
        using model::MirrorFeature;
        using model::MirrorPlane;
        auto mirror = [](const model::Feature& g) -> const MirrorFeature& {
            return static_cast<const MirrorFeature&>(g);
        };
        auto* what = new QLabel(form_);
        what->setObjectName(QStringLiteral("mirrors"));
        what->setWordWrap(true);
        form->addRow(tr("Mirrors"), what);
        updaters_.push_back([this, what, mirror](const model::Feature& g) {
            const auto& m = mirror(g);
            what->setText(repeatsText(m.steps(), m.body(), tr("The whole of %1")));
        });
        auto* plane = new QComboBox(form_);
        plane->setObjectName(QStringLiteral("plane"));
        plane->addItem(tr("YZ (left and right swap)"), static_cast<int>(MirrorPlane::Kind::YZ));
        plane->addItem(tr("XZ (front and back swap)"), static_cast<int>(MirrorPlane::Kind::XZ));
        plane->addItem(tr("XY (top and bottom swap)"), static_cast<int>(MirrorPlane::Kind::XY));
        plane->setToolTip(tr("The plane it mirrors across, through 0 unless it's moved by Offset."));
        form->addRow(tr("Plane"), plane);
        connect(plane, &QComboBox::activated, this, [this, plane](int index) {
            const auto k = static_cast<MirrorPlane::Kind>(plane->itemData(index).toInt());
            edit(QStringLiteral("plane"), [k](model::Feature& g) {
                auto& m = static_cast<MirrorFeature&>(g);
                auto p = m.plane();
                p.kind = k;
                m.setPlane(p);
            });
        });
        addNumber(
            form, QStringLiteral("offset"), tr("Offset"),
            [mirror](const model::Feature& g) { return mirror(g).plane().offset; },
            [](model::Feature& g, double v) { static_cast<MirrorFeature&>(g).setNumber("offset", v); },
            false);
        updaters_.push_back([this, form, mirror, plane](const model::Feature& g) {
            const auto& p = mirror(g).plane();
            // A face, from the command line, shows as one more choice.
            const int faceAt = plane->findData(static_cast<int>(MirrorPlane::Kind::Face));
            if (p.kind == MirrorPlane::Kind::Face && faceAt < 0) {
                plane->addItem(tr("A face of the body"), static_cast<int>(MirrorPlane::Kind::Face));
            }
            plane->setCurrentIndex(plane->findData(static_cast<int>(p.kind)));
            if (auto* w = form_->findChild<QWidget*>(QStringLiteral("offset")))
                form->setRowVisible(w, p.kind != MirrorPlane::Kind::Face);
        });
    }

    void addPlane(QFormLayout* form) {
        using model::PlaneFeature;
        using model::PlaneFrom;
        using model::PlaneHinge;
        auto plane = [](const model::Feature& g) -> const PlaneFeature& {
            return static_cast<const PlaneFeature&>(g);
        };
        // Where it starts: a base plane can be changed here; a face or another plane is shown.
        auto* from = new QComboBox(form_);
        from->setObjectName(QStringLiteral("from"));
        from->setToolTip(tr("What the plane starts from, before it's turned and moved."));
        form->addRow(tr("Starts from"), from);
        connect(from, &QComboBox::activated, this, [this, from](int index) {
            const QString key = from->itemData(index).toString();
            if (key != QLatin1String("xy") && key != QLatin1String("xz") && key != QLatin1String("yz"))
                return;
            const auto base = key == QLatin1String("xz")   ? model::SketchPlane::XZ
                              : key == QLatin1String("yz") ? model::SketchPlane::YZ
                                                           : model::SketchPlane::XY;
            edit(QStringLiteral("from"), [base](model::Feature& g) {
                auto& p = static_cast<PlaneFeature&>(g);
                PlaneFrom f;
                f.base = base;
                p.setFrom(f);
                if (p.hinge().kind == PlaneHinge::Kind::Edge) p.setHinge({});  // an edge needs a face
            });
        });
        addNumber(
            form, QStringLiteral("offset"), tr("Offset"),
            [plane](const model::Feature& g) { return plane(g).offset(); },
            [](model::Feature& g, double v) { static_cast<PlaneFeature&>(g).setOffset(v); }, false);
        auto* angle = new ui::FormulaBox(form_);
        angle->setObjectName(QStringLiteral("angle"));
        angle->setDecimals(1);
        angle->setRange(-360.0, 360.0);
        angle->setSuffix(QStringLiteral("°"));
        angle->setKeyboardTracking(false);
        angle->setToolTip(tr("How far it's tilted about its hinge. Below 0 tilts it the other way."));
        form->addRow(tr("Angle"), angle);
        connect(angle, &QDoubleSpinBox::valueChanged, this, [this](double degrees) {
            edit(QStringLiteral("angle"), [degrees](model::Feature& g) {
                static_cast<PlaneFeature&>(g).setAngle(degrees * std::numbers::pi / 180.0);
            });
        });
        auto* hinge = new QComboBox(form_);
        hinge->setObjectName(QStringLiteral("hinge"));
        hinge->addItem(tr("Its x direction"), static_cast<int>(PlaneHinge::Kind::X));
        hinge->addItem(tr("Its y direction"), static_cast<int>(PlaneHinge::Kind::Y));
        hinge->setToolTip(tr("The line it tilts about, through the starting plane's 0, 0."));
        form->addRow(tr("Tilts about"), hinge);
        connect(hinge, &QComboBox::activated, this, [this, hinge](int index) {
            const auto k = static_cast<PlaneHinge::Kind>(hinge->itemData(index).toInt());
            if (k == PlaneHinge::Kind::Edge) return;
            edit(QStringLiteral("hinge"),
                 [k](model::Feature& g) { static_cast<PlaneFeature&>(g).setHinge(PlaneHinge{k, {}}); });
        });
        updaters_.push_back([this, plane, from, angle, hinge](const model::Feature& g) {
            const auto& p = plane(g);
            from->clear();
            from->addItem(tr("XY (the ground)"), QStringLiteral("xy"));
            from->addItem(tr("XZ (facing the front)"), QStringLiteral("xz"));
            from->addItem(tr("YZ (facing the right)"), QStringLiteral("yz"));
            const auto* d = design();
            auto nameOf = [d](const FeatureId& id) {
                const auto* f = d ? d->find(id) : nullptr;
                return f ? qs(f->name()) : QObject::tr("(missing)");
            };
            const auto& f = p.from();
            if (f.kind == PlaneFrom::Kind::Face) {
                from->addItem(tr("A face of %1").arg(nameOf(f.face.body)), QStringLiteral("face"));
                from->setCurrentIndex(3);
            } else if (f.kind == PlaneFrom::Kind::Plane) {
                from->addItem(nameOf(f.plane), QStringLiteral("plane"));
                from->setCurrentIndex(3);
            } else {
                from->setCurrentIndex(f.base == model::SketchPlane::XZ   ? 1
                                      : f.base == model::SketchPlane::YZ ? 2
                                                                         : 0);
            }
            angle->setValue(p.angle() * 180.0 / std::numbers::pi);
            const int edgeAt = hinge->findData(static_cast<int>(PlaneHinge::Kind::Edge));
            if (p.hinge().kind == PlaneHinge::Kind::Edge && edgeAt < 0) {
                hinge->addItem(tr("An edge of the face"), static_cast<int>(PlaneHinge::Kind::Edge));
            }
            hinge->setCurrentIndex(hinge->findData(static_cast<int>(p.hinge().kind)));
        });
    }

    // What a Pattern or Mirror repeats, in words: its steps (and the body, when
    // it's a later one), or `whole` with the body's name.
    QString repeatsText(const std::vector<FeatureId>& steps, const FeatureId& body,
                        const QString& whole) const {
        const auto* d = design();
        auto nameOf = [d](const FeatureId& id) {
            const auto* f = d ? d->find(id) : nullptr;
            return f ? qs(f->name()) : QObject::tr("(missing)");
        };
        if (steps.empty()) return whole.arg(nameOf(body));
        QStringList names;
        for (const auto& s : steps) names << nameOf(s);
        const bool own = std::find(steps.begin(), steps.end(), body) != steps.end();
        return own ? names.join(QStringLiteral(", "))
                   : tr("%1, on %2").arg(names.join(QStringLiteral(", ")), nameOf(body));
    }

    // A sketch step's sketch, by name.
    template <class Step>
    void addSketchName(QFormLayout* form) {
        auto* sketch = new QLabel(form_);
        sketch->setObjectName(QStringLiteral("sketch"));
        form->addRow(tr("Sketch"), sketch);
        updaters_.push_back([this, sketch](const model::Feature& g) {
            const auto* d = design();
            const auto* s = d ? d->find(static_cast<const Step&>(g).sketch()) : nullptr;
            sketch->setText(s ? QString::fromStdString(s->name()) : tr("(missing)"));
        });
    }

    // Which way an Extrude or Revolve goes: one, flipped or both.
    template <class Step>
    void addSide(QFormLayout* form, const std::array<QString, 3>& labels, const QString& tip) {
        auto* side = new QComboBox(form_);
        side->setObjectName(QStringLiteral("side"));
        side->addItem(labels[0], static_cast<int>(model::ExtrudeSide::One));
        side->addItem(labels[1], static_cast<int>(model::ExtrudeSide::Flip));
        side->addItem(labels[2], static_cast<int>(model::ExtrudeSide::Both));
        side->setToolTip(tip);
        form->addRow(tr("Side"), side);
        connect(side, &QComboBox::activated, this, [this, side](int index) {
            const auto s = static_cast<model::ExtrudeSide>(side->itemData(index).toInt());
            edit(QStringLiteral("side"), [s](model::Feature& g) { static_cast<Step&>(g).setSide(s); });
        });
        updaters_.push_back([side](const model::Feature& g) {
            const int want = static_cast<int>(static_cast<const Step&>(g).side());
            side->setCurrentIndex(side->findData(want));
        });
    }

    // What an Extrude or Revolve does with its solid, and to which body.
    template <class Step>
    void addOperation(QFormLayout* form, const QString& cutExample) {
        auto* op = new QComboBox(form_);
        op->setObjectName(QStringLiteral("operation"));
        op->addItem(tr("New body"), static_cast<int>(model::ExtrudeOp::NewBody));
        op->addItem(tr("Join (add to a body)"), static_cast<int>(model::ExtrudeOp::Join));
        op->addItem(tr("Cut (take out of a body)"), static_cast<int>(model::ExtrudeOp::Cut));
        op->setToolTip(
            tr("Make a body of its own, add the shape to a body (a peg, a tab), or cut it out of one "
               "%1.")
                .arg(cutExample));
        form->addRow(tr("Operation"), op);
        auto* body = new QComboBox(form_);
        body->setObjectName(QStringLiteral("body"));
        body->setToolTip(tr("The body it joins onto or cuts from: one made before this step."));
        form->addRow(tr("Body"), body);
        connect(op, &QComboBox::activated, this, [this, op](int index) {
            const auto want = static_cast<model::ExtrudeOp>(op->itemData(index).toInt());
            const auto* d = design();
            edit(QStringLiteral("operation"), [want, d](model::Feature& g) {
                auto& e = static_cast<Step&>(g);
                // Keep its body; or the body its sketch is on; or the last body before it.
                FeatureId target = e.body();
                const auto* sk = d ? dynamic_cast<const model::SketchFeature*>(d->find(e.sketch())) : nullptr;
                if (target.isNil() && sk && sk->face()) target = sk->face()->body;
                if (target.isNil() && d) {
                    for (const auto& id : bodiesBefore(*d, e.id())) target = id;
                }
                // An extruded cut from a face goes into the body.
                if constexpr (std::is_same_v<Step, model::ExtrudeFeature>) {
                    if (want == model::ExtrudeOp::Cut && sk && sk->face() &&
                        e.side() == model::ExtrudeSide::One) {
                        e.setSide(model::ExtrudeSide::Flip);
                    }
                }
                e.setOperation(want, target);
            });
        });
        connect(body, &QComboBox::activated, this, [this, body](int index) {
            const auto id = FeatureId::parse(body->itemData(index).toString().toStdString());
            if (!id) return;
            edit(QStringLiteral("body"), [id](model::Feature& g) {
                auto& e = static_cast<Step&>(g);
                e.setOperation(e.operation(), *id);
            });
        });
        updaters_.push_back([this, op, body](const model::Feature& g) {
            const auto& e = static_cast<const Step&>(g);
            op->setCurrentIndex(op->findData(static_cast<int>(e.operation())));
            body->clear();
            const auto* d = design();
            if (d) {
                for (const auto& id : bodiesBefore(*d, e.id())) {
                    body->addItem(QString::fromStdString(d->find(id)->name()),
                                  QString::fromStdString(id.toString()));
                }
            }
            body->setCurrentIndex(body->findData(QString::fromStdString(e.body().toString())));
            body->setEnabled(e.operation() != model::ExtrudeOp::NewBody);
        });
    }

    // The steps before `step` that make a body (any step but a sketch or a plane), in order.
    static std::vector<FeatureId> bodiesBefore(const model::Document& d, const FeatureId& step) {
        std::vector<FeatureId> out;
        for (std::size_t i = 0; i < d.featureCount(); ++i) {
            const auto& f = d.featureAt(i);
            if (f.id() == step) break;
            if (f.type() != model::FeatureType::Sketch && f.type() != model::FeatureType::Plane)
                out.push_back(f.id());
        }
        return out;
    }

    // The material, and what it makes of the body: mass, weight and cost.
    void addMaterial(QFormLayout* form) {
        auto* line = new QFrame(form_);
        line->setFrameShape(QFrame::HLine);
        line->setFrameShadow(QFrame::Sunken);
        form->addRow(line);

        auto* material = new QComboBox(form_);
        material->setObjectName(QStringLiteral("material"));
        material->setToolTip(
            tr("What this step's body is made of. It sets the mass, weight, cost and color."));
        auto* edit = new QPushButton(tr("Edit..."), form_);
        edit->setObjectName(QStringLiteral("editmaterial"));
        auto* row = new QHBoxLayout;
        row->setContentsMargins(0, 0, 0, 0);
        row->addWidget(material, 1);
        row->addWidget(edit);
        form->addRow(tr("Material"), row);
        connect(edit, &QPushButton::clicked, this, [this] { editMaterial(); });
        auto* info = new QLabel(form_);
        info->setObjectName(QStringLiteral("materialinfo"));
        info->setWordWrap(true);
        info->setStyleSheet(QStringLiteral("color: #57606a"));
        // A form lays out wrapped text at the height of its size hint, which
        // cuts off lines when it's narrower than that (floating over the view,
        // say): keep it as tall as its lines need at the width it has.
        info->installEventFilter(this);
        wrapped_ = info;
        form->addRow(QString(), info);
        // The body's color: its material's, until the student picks one of its own.
        auto* color = new QPushButton(form_);
        color->setObjectName(QStringLiteral("bodycolor"));
        auto* reset = new QPushButton(tr("Use material color"), form_);
        reset->setObjectName(QStringLiteral("bodycolorreset"));
        reset->setToolTip(tr("Draw this body in its material's color again."));
        auto* colorRow = new QHBoxLayout;
        colorRow->setContentsMargins(0, 0, 0, 0);
        colorRow->addWidget(color, 1);
        colorRow->addWidget(reset);
        form->addRow(tr("Color"), colorRow);
        connect(color, &QPushButton::clicked, this, [this] { pickColor(); });
        connect(reset, &QPushButton::clicked, this, [this] { setColor(QString()); });
        auto* volume = new QLabel(form_);
        volume->setObjectName(QStringLiteral("volume"));
        form->addRow(tr("Volume"), volume);
        auto* mass = new QLabel(form_);
        mass->setObjectName(QStringLiteral("mass"));
        form->addRow(tr("Mass"), mass);
        auto* cost = new QLabel(form_);
        cost->setObjectName(QStringLiteral("cost"));
        form->addRow(tr("Material cost"), cost);

        connect(material, &QComboBox::activated, this, [this, material](int index) {
            const auto key = material->itemData(index).toString().toStdString();
            if (key == kNewMaterial) {
                newMaterial();
            } else {
                setMaterial(key);
            }
        });

        updaters_.push_back([this, material, edit, info, color, reset, volume, mass,
                             cost](const model::Feature& g) {
            const auto* doc = design();
            if (!doc) return;
            // The first item: what the body gets when nothing is picked for it.
            QString inherited = tr("Default: %1").arg(qs(model::defaultMaterial().name));
            if (const auto inputs = g.dependencies(); !inputs.empty()) {
                const auto& a = inputs.front();  // a Boolean's A, a Move's body
                if (const auto* first = doc->find(a)) {
                    inherited = tr("Same as %1: %2").arg(qs(first->name()), qs(doc->materialOf(a).name));
                }
            }
            const QSignalBlocker block(material);
            material->clear();
            material->addItem(inherited, QString());
            material->insertSeparator(material->count());
            for (const auto& m : model::builtinMaterials()) material->addItem(qs(m.name), qs(m.key));
            if (!doc->customMaterials().empty()) {
                material->insertSeparator(material->count());
                for (const auto& m : doc->customMaterials()) material->addItem(qs(m.name), qs(m.key));
            }
            material->insertSeparator(material->count());
            material->addItem(tr("New material..."), QString::fromLatin1(kNewMaterial));
            const int at = material->findData(
                doc->findMaterial(g.material()) ? qs(doc->findMaterial(g.material())->key) : QString());
            material->setCurrentIndex(at < 0 ? 0 : at);

            const auto& m = doc->materialOf(g.id());
            const auto shown = doc->colorOf(g.id());
            const QColor c(shown.r, shown.g, shown.b);
            // Dark text on a light color, light text on a dark one.
            const QString ink = c.lightness() > 140 ? QStringLiteral("#1f2328") : QStringLiteral("#ffffff");
            color->setStyleSheet(QStringLiteral("background: %1; color: %2").arg(c.name(), ink));
            color->setText(g.color() ? c.name() : tr("%1 (by default)").arg(c.name()));
            color->setToolTip(
                tr("The color this body is drawn in. Click to pick another; it changes only "
                   "how the body looks, not its material."));
            reset->setEnabled(g.color().has_value());
            // Only the design's own materials can be changed; SketchBillet's stay as they are.
            edit->setEnabled(!m.builtin);
            edit->setToolTip(m.builtin ? tr("%1 is one of SketchBillet's own materials, so it can't be "
                                            "changed. To use other numbers or another color, pick New "
                                            "material... in the list.")
                                             .arg(qs(m.name))
                                       : tr("Change %1's color, density or price. Every body made of "
                                            "%1 changes too.")
                                             .arg(qs(m.name)));
            auto known = [](double v, const QString& text) { return v > 0 ? text : tr("unknown"); };
            info->setText(
                tr("%1: density %2 g/cm³, stiffness %3, Poisson's ratio %4, yield strength %5, price %6")
                    .arg(qs(m.name), QString::number(m.density, 'g', 4),
                         known(m.youngsModulus, tr("%1 GPa").arg(m.youngsModulus)),
                         known(m.poissonsRatio, QString::number(m.poissonsRatio)),
                         known(m.yieldStrength, tr("%1 MPa").arg(m.yieldStrength)),
                         known(m.costPerKg, tr("%1 per kg").arg(money(m.costPerKg)))));

            const auto* report = ctx_.documents().lastRebuild(ctx_.selection().doc());
            const auto* shape = report ? report->shapeOf(g.id()) : nullptr;
            const auto* kernel = ctx_.documents().kernel();
            if (!shape || !kernel) {
                // Not built yet, while the design rebuilds in the background: it will be.
                const QString none = ctx_.documents().rebuilding(ctx_.selection().doc())
                                         ? tr("working it out...")
                                         : tr("none: this step didn't build");
                volume->setText(none);
                mass->setText(none);
                cost->setText(none);
                return;
            }
            const auto b = model::bodyMass(*kernel, *shape, m);
            // "3748.67 mm³": the design's unit, cubed.
            QString vol = qs(volumeText(b.volume, unit_));
            vol.replace(QStringLiteral("^3"), QStringLiteral("³"));
            volume->setText(vol);
            mass->setText(tr("%1 (weighs %2 N)").arg(massText(b.grams)).arg(b.newtons, 0, 'f', 3));
            cost->setText(m.costPerKg <= 0 ? tr("unknown: the material has no price")
                          : b.cost < 0.005 ? tr("less than $0.01")
                                           : tr("about %1").arg(money(b.cost)));
        });
    }

    void setMaterial(const std::string& key) {
        if (filling_) return;
        const auto* f = selected();
        if (!f || key == f->material()) return;
        auto problems = ctx_.documents().run(ctx_.selection().doc(), "feature.set_material",
                                             {{"feature", f->id()}, {"material", key}});
        if (!problems.empty()) ui_.showProblems(problems);
        schedule();
    }

    // Asks for the picked body's color, starting from the one it's drawn in now.
    void pickColor() {
        const auto* f = selected();
        const auto* doc = design();
        if (!f || !doc) return;
        const auto now = doc->colorOf(f->id());
        const QColor picked =
            QColorDialog::getColor(QColor(now.r, now.g, now.b), this, tr("Color of %1").arg(qs(f->name())));
        if (picked.isValid()) setColor(picked.name());
    }

    // Gives the picked body its own color ("#rrggbb"), or none (empty): its material's again.
    void setColor(const QString& color) {
        const auto* f = selected();
        if (!f) return;
        if (color.isEmpty() ? !f->color() : f->color() && qs(model::colorText(*f->color())) == color) return;
        auto problems = ctx_.documents().run(ctx_.selection().doc(), "feature.set_color",
                                             {{"feature", f->id()}, {"color", color.toStdString()}});
        if (!problems.empty()) ui_.showProblems(problems);
        schedule();
    }

    // Changes the picked body's material (one of the design's own), for every body made of it.
    void editMaterial() {
        const auto* f = selected();
        const auto* doc = design();
        if (!f || !doc) return;
        model::Material m = doc->materialOf(f->id());
        if (m.builtin) return;
        const model::Material was = m;
        if (!askMaterial(this, m, true) || m == was) return;
        auto problems = ctx_.documents().execute(ctx_.selection().doc(),
                                                 std::make_unique<model::DefineMaterialCommand>(m));
        if (!problems.empty()) ui_.showProblems(problems);
        schedule();
    }

    void newMaterial() {
        model::Material m;
        if (!askMaterial(this, m, false)) {
            schedule();  // put the combo back
            return;
        }
        auto problems = ctx_.documents().execute(ctx_.selection().doc(),
                                                 std::make_unique<model::DefineMaterialCommand>(m));
        if (!problems.empty()) {
            ui_.showProblems(problems);
            schedule();
            return;
        }
        setMaterial(m.name);
    }

    // The unit the shown design's lengths are in (its Document settings).
    model::ComponentId shownComponent_;  // the component the form shows, if one
    JointId shownJoint_;                 // or the joint
    std::vector<std::function<void(const model::Joint&)>> jointUpdaters_;  // fill the joint's form
    ExplodedViewId shownView_;                                             // or the exploded view
    std::size_t viewStep_ = 0;                                             // and which of its steps
    std::size_t viewSteps_ = 0;  // how many it had, to show a new one
    std::vector<std::function<void(const model::ExplodedView&)>> viewUpdaters_;  // fill the view's form

    LengthUnit unitNow() const {
        const auto* d = design();
        return d ? d->lengthUnit() : LengthUnit::Millimeter;
    }

    // A box for a length in the design's unit (or, with `length` false, for a
    // plain number, like an axis direction).
    ui::FormulaBox* spin(const QString& name, bool positive, const QString& suffix, bool length = true) {
        auto* s = new ui::FormulaBox(form_);
        s->setObjectName(name);
        const double most = length ? toUnit(10000.0, unit_) : 10000.0;  // 10 m
        s->setDecimals(length ? unitDecimals(unit_) : 2);
        s->setRange(positive ? std::pow(10.0, -s->decimals()) : -most, most);
        s->setSuffix(suffix);
        s->setKeyboardTracking(false);  // edit when Enter is pressed or focus leaves, not per key
        s->setAccelerated(true);
        return s;
    }

    // A length in the design's unit. `positive`: more than 0; otherwise 0 and
    // less are fine too (like how far a plane is moved).
    void addNumber(QFormLayout* form, const QString& key, const QString& label,
                   std::function<double(const model::Feature&)> get,
                   std::function<void(model::Feature&, double)> set, bool positive = true) {
        auto* s = spin(key, positive, QLatin1Char(' ') + qs(std::string(unitSymbol(unit_))));
        form->addRow(label, s);
        connect(s, &QDoubleSpinBox::valueChanged, this, [this, key, set](double v) {
            const double mm = fromUnit(v, unit_);
            edit(key, [set, mm](model::Feature& g) { set(g, mm); });
        });
        updaters_.push_back([this, s, get, key](const model::Feature& g) {
            s->setValue(toUnit(get(g), unit_));
            s->setToolTip(formulaTip(g, key));
        });
    }

    // The key of the step's number a box shows, like "size_x" for the box "size.x".
    static std::string numberKey(const QObject& box) {
        QString name = box.objectName();
        if (name == QStringLiteral("turn")) return "angle";  // a Move's angle
        return name.replace(QLatin1Char('.'), QLatin1Char('_')).toStdString();
    }

    // Lets every box that shows one of the step's numbers take a formula, and
    // marks the ones that have one.
    void showFormulas(const model::Feature& f) {
        const auto numbers = f.numbers();
        for (auto* spinBox : form_->findChildren<QDoubleSpinBox*>()) {
            auto* box = dynamic_cast<ui::FormulaBox*>(spinBox);
            if (!box) continue;
            const std::string key = numberKey(*box);
            const bool number = std::any_of(numbers.begin(), numbers.end(),
                                            [&](const model::StepNumber& n) { return n.key == key; });
            if (!number) {
                box->setFormulaHandler(nullptr);
                box->setFormula(QString());
                continue;
            }
            box->setFormula(qs(f.formula(key)));
            if (!box->takesFormulas())
                box->setFormulaHandler([this, key](const QString& text) { typedFormula(key, text); });
        }
    }

    // A formula typed into a number's box. One with no parameters in it, like
    // "1 in" or "25 mm", is just a number in another unit; any other becomes the
    // number's formula.
    void typedFormula(const std::string& key, const QString& text) {
        const auto* f = selected();
        const auto* d = design();
        if (!f || !d) return;
        const std::string formula = text.toStdString();
        model::Args args{{"feature", f->id()}, {"setting", key}};
        std::optional<double> typed;
        if (model::Expression::parse(formula).isConstant()) {
            for (const auto& n : f->numbers()) {
                if (n.key != key) continue;
                const auto r = model::evalNumber(n.dim, n.positive, formula, d->parameters().evaluate(),
                                                 key + " in " + f->name());
                // feature.set_value takes angles in degrees.
                if (r.ok())
                    typed =
                        n.dim == model::kAngle ? r.value->value * 180.0 / std::numbers::pi : r.value->value;
            }
        }
        if (typed) {
            args["value"] = *typed;
        } else {
            args["formula"] = formula;
        }
        lastField_.clear();  // not part of a run of arrow-key changes
        const auto problems = ctx_.documents().run(ctx_.selection().doc(), "feature.set_value", args);
        if (!problems.empty()) ui_.showProblems(problems);
        schedule();
    }

    // Says where a number comes from, if it's worked out from a formula.
    // @param key The box's name, like "distance" or "size.x" (the number's key is "size_x").
    QString formulaTip(const model::Feature& g, QString key) const {
        const auto text = g.formula(key.replace(QLatin1Char('.'), QLatin1Char('_')).toStdString());
        if (text.empty()) return {};
        return tr("Worked out from %1. Type a new formula to change it, or a number to use that instead.")
            .arg(qs(text));
    }

    void addVec3(QFormLayout* form, const QString& key, const QString& label, bool positive,
                 std::function<kernel::Vec3(const model::Feature&)> get,
                 std::function<void(model::Feature&, kernel::Vec3)> set, bool length = true) {
        auto* row = new QWidget(form_);
        auto* h = new QHBoxLayout(row);
        h->setContentsMargins(0, 0, 0, 0);
        h->setSpacing(4);
        QDoubleSpinBox* xyz[3];
        const char* axes[3] = {"x", "y", "z"};
        for (int i = 0; i < 3; ++i) {
            // Compact: "x 20.00", no arrows (type, or scroll the mouse wheel); the
            // unit is in the row's label.
            xyz[i] = spin(key + QLatin1Char('.') + QLatin1String(axes[i]), positive, QString(), length);
            xyz[i]->setPrefix(QLatin1String(axes[i]) + QLatin1Char(' '));
            xyz[i]->setButtonSymbols(QAbstractSpinBox::NoButtons);
            xyz[i]->setMinimumWidth(72);
            h->addWidget(xyz[i]);
        }
        form->addRow(length ? tr("%1 (%2)").arg(label, qs(std::string(unitSymbol(unit_)))) : label, row);
        for (int i = 0; i < 3; ++i) {
            connect(xyz[i], &QDoubleSpinBox::valueChanged, this,
                    [this, key, i, get, set, length](double shown) {
                        const QString part = key + QLatin1Char('.') + QString::number(i);
                        const double v = length ? fromUnit(shown, unit_) : shown;
                        edit(part, [i, v, get, set](model::Feature& g) {
                            kernel::Vec3 p = get(g);
                            (i == 0 ? p.x : i == 1 ? p.y : p.z) = v;
                            set(g, p);
                        });
                    });
        }
        updaters_.push_back([this, xyz, get, length](const model::Feature& g) {
            const auto p = get(g);
            auto shown = [&](double v) { return length ? toUnit(v, unit_) : v; };
            xyz[0]->setValue(shown(p.x));
            xyz[1]->setValue(shown(p.y));
            xyz[2]->setValue(shown(p.z));
            for (auto* box : xyz) box->setToolTip(formulaTip(g, box->objectName()));
        });
    }

    // Edits the shown step through a command. Quick repeated changes to the same
    // number (holding an arrow key) become one undo step.
    void edit(const QString& field, const Change& change) {
        if (filling_) return;
        const auto* f = selected();
        if (!f) return;
        auto copy = f->clone();
        change(*copy);
        const bool merge = field == lastField_ && lastEdit_.isValid() && lastEdit_.elapsed() < kMergeMs;
        lastField_ = field;
        lastEdit_.start();
        auto problems = ctx_.documents().execute(
            ctx_.selection().doc(), std::make_unique<model::EditFeatureCommand>(std::move(copy), merge));
        if (!problems.empty()) {
            ui_.showProblems(problems);
            schedule();  // show the value that is really in the design
        }
    }

    void rename(const QString& text) {
        if (filling_) return;
        const auto* f = selected();
        const auto name = text.trimmed().toStdString();
        if (!f || name == f->name()) return;
        auto problems = ctx_.documents().run(ctx_.selection().doc(), "feature.rename",
                                             {{"feature", f->id()}, {"name", name}});
        if (!problems.empty()) {
            ui_.showProblems(problems);
            schedule();
        }
    }

    QLabel* wrapped_ = nullptr;  // the material's description, kept as tall as its lines
    plugin::PluginContext& ctx_;
    ui::UiRegistry& ui_;
    QLabel* title_ = nullptr;
    QWidget* changing_ = nullptr;
    QPushButton* done_ = nullptr;
    FeatureId changingStep_{};
    DocId changingDoc_{};
    QWidget* form_ = nullptr;
    QLabel* status_ = nullptr;
    FeatureId shown_;
    LengthUnit unit_ = LengthUnit::Millimeter;  // the unit the form was built for
    std::vector<std::function<void(const model::Feature&)>> updaters_;
    bool filling_ = false;
    bool pending_ = false;
    QString lastField_;
    QElapsedTimer lastEdit_;
    std::vector<plugin::Subscription> subs_;
};

// Holds the panel and scrolls it when there isn't room for all its rows (a short
// window), instead of squeezing them on top of each other. It asks for as much
// height as the rows need, so a panel floating over the view still grows to fit.
class Scroller final : public QScrollArea {
public:
    explicit Scroller(QWidget* inside) {
        setObjectName(QStringLiteral("sb.properties.scroll"));
        setFrameShape(QFrame::NoFrame);
        setWidgetResizable(true);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setWidget(inside);
        // The panel's own background, not the scroll area's.
        viewport()->setAutoFillBackground(false);
        inside->setAutoFillBackground(false);
    }
    QSize sizeHint() const override { return widget() ? widget()->sizeHint() : QScrollArea::sizeHint(); }
    QSize minimumSizeHint() const override {
        // As wide as the panel must be; as short as one row, since it scrolls.
        const QSize inside = widget() ? widget()->minimumSizeHint() : QSize();
        return {std::max(inside.width(), widget() ? widget()->minimumWidth() : 0) +
                    verticalScrollBar()->sizeHint().width(),
                fontMetrics().height() * 3};
    }
    bool hasHeightForWidth() const override { return widget() && widget()->hasHeightForWidth(); }
    int heightForWidth(int width) const override {
        return widget() ? widget()->heightForWidth(width) : QScrollArea::heightForWidth(width);
    }
};

void registerProperties(plugin::PluginContext& ctx) {
    auto* ui = ctx.service<ui::UiRegistry>();
    if (!ui) {
        ctx.log("No desktop app here, so the Properties panel isn't shown.");
        return;
    }
    // The panel, once made, for Modify > Change edges.
    auto panel = std::make_shared<QPointer<Properties>>();
    ui::PanelSpec spec{"sb.properties.panel", QObject::tr("Properties"), ui::PanelArea::Right,
                       [&ctx, ui, panel] {
                           auto* p = new Properties(ctx, *ui);
                           *panel = p;
                           return new Scroller(p);
                       }};
    spec.floatsOverView = true;  // at the view's top right
    spec.icon = std::string(icons::properties::properties_svg);
    ui->addPanel(std::move(spec));
    ctx.addAction(plugin::ActionSpec{.id = "sb.properties.change_edges",
                                     .text = "Change edges",
                                     .menu = "Model/Modify",
                                     .tip = "Pick the edges of the picked Fillet or Chamfer again, for when "
                                            "an earlier change took them away.",
                                     .run =
                                         [panel] {
                                             if (*panel) (*panel)->changePicked();
                                         },
                                     .enabled = [panel] { return *panel && (*panel)->canChange(); }});
}

}  // namespace

plugin::BuiltinPlugin propertiesPlugin() {
    return {kManifest, &registerProperties};
}

}  // namespace sb::plugins
