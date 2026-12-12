#include "sb/plugins/FeatureTree.h"

#include <QAction>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>

#include <algorithm>
#include <map>
#include <set>
#include <vector>

#include "FeatureTreeIcons.h"
#include "sb/model/Document.h"
#include "sb/plugin/Events.h"
#include "sb/ui/UiRegistry.h"

namespace sb::plugins {

namespace {

constexpr const char* kManifest = R"({
  "id": "sb.featuretree",
  "name": "Feature tree",
  "version": "0.1.0",
  "description": "The panel that lists a design's steps.",
  "requires": ["sb.modeling"],
  "tier": "ui"
})";

// Where a folder row keeps its folder's id (a step row keeps its step's id in Qt::UserRole).
constexpr int kFolderRole = Qt::UserRole + 1;
constexpr int kComponentRole = Qt::UserRole + 2;  // an assembly's component row: its id
constexpr int kJointRole = Qt::UserRole + 3;      // an assembly's joint row: its id
constexpr int kViewRole = Qt::UserRole + 4;       // an assembly's exploded view row: its id

const char* kindName(const model::Feature& f) {
    switch (f.type()) {
        case model::FeatureType::Box:
            return "Box";
        case model::FeatureType::Cylinder:
            return "Cylinder";
        case model::FeatureType::Boolean: {
            switch (static_cast<const model::BooleanFeature&>(f).op()) {
                case kernel::BoolOp::Union:
                    return "Union";
                case kernel::BoolOp::Cut:
                    return "Cut";
                case kernel::BoolOp::Intersect:
                    return "Intersect";
            }
            break;
        }
        case model::FeatureType::Move:
            return static_cast<const model::MoveFeature&>(f).copy() ? "Linked copy" : "Move";
        case model::FeatureType::Sketch:
            return "Sketch";
        case model::FeatureType::Extrude:
            return "Extrude";
        case model::FeatureType::Revolve:
            return "Revolve";
        case model::FeatureType::Sweep:
            return "Sweep";
        case model::FeatureType::Loft:
            return "Loft";
        case model::FeatureType::Rib:
            return "Rib";
        case model::FeatureType::Draft:
            return "Draft";
        case model::FeatureType::Thread:
            return "Thread";
        case model::FeatureType::Hole:
            return "Hole";
        case model::FeatureType::Pattern:
            return "Pattern";
        case model::FeatureType::Mirror:
            return "Mirror";
        case model::FeatureType::Plane:
            return "Plane";
        case model::FeatureType::Shell:
            return "Shell";
        case model::FeatureType::Fillet:
            return "Fillet";
        case model::FeatureType::Chamfer:
            return "Chamfer";
        case model::FeatureType::Import:
            return "Import";
    }
    return "Step";
}

// The panel: the design's name, its Document settings, then one row per step,
// in build order: name, kind, status.
class FeatureTree final : public QWidget {
public:
    FeatureTree(plugin::PluginContext& ctx, ui::UiRegistry& ui) : ctx_(ctx), ui_(ui) {
        setObjectName(QStringLiteral("sb.featuretree.widget"));
        setMinimumWidth(260);
        design_ = new QLabel(this);
        design_->setObjectName(QStringLiteral("sb.featuretree.design"));
        QFont bold = design_->font();
        bold.setBold(true);
        design_->setFont(bold);
        design_->setContentsMargins(4, 2, 4, 0);
        settings_ = new QToolButton(this);
        settings_->setObjectName(QStringLiteral("sb.featuretree.settings"));
        settings_->setText(tr("Document settings"));
        settings_->setIcon(ui_.icon(icons::featuretree::settings_svg));
        settings_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        settings_->setAutoRaise(true);
        settings_->setCheckable(true);
        settings_->setToolTip(
            tr("The design's own settings, like its units. Click to see them in Properties."));
        connect(settings_, &QToolButton::clicked, this, [this] {
            ctx_.selection().pickDesign(ctx_.documents().active());
            showSelection();
        });
        tree_ = new QTreeWidget(this);
        tree_->setObjectName(QStringLiteral("sb.featuretree.tree"));
        tree_->setColumnCount(3);
        tree_->setHeaderLabels({tr("Step"), tr("Kind"), tr("Status")});
        tree_->setRootIsDecorated(false);
        tree_->setSelectionMode(QAbstractItemView::ExtendedSelection);
        tree_->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
        tree_->header()->setStretchLastSection(false);
        tree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
        tree_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
        tree_->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
        tree_->setContextMenuPolicy(Qt::CustomContextMenu);
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        layout->addWidget(design_);
        layout->addWidget(settings_, 0, Qt::AlignLeft);
        layout->addWidget(tree_);

        connect(tree_, &QTreeWidget::itemSelectionChanged, this, [this] { pickedRows(); });
        connect(tree_, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem* item, int column) {
            if (column == 0) renamed(item);
        });
        connect(tree_, &QTreeWidget::itemCollapsed, this, [this](QTreeWidgetItem* item) {
            if (!filling_ && !folderIdOf(item).isNil()) collapsed_.insert(folderIdOf(item));
        });
        connect(tree_, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem* item) {
            if (!filling_) collapsed_.erase(folderIdOf(item));
            updateGeometry();
        });
        connect(tree_, &QTreeWidget::itemCollapsed, this, [this] { updateGeometry(); });
        connect(tree_, &QWidget::customContextMenuRequested, this, [this](const QPoint& at) { menu(at); });

        using namespace plugin;
        subs_.push_back(
            ctx_.events().subscribe<ActiveDocumentChanged>([this](const auto&) { scheduleRefill(); }));
        subs_.push_back(ctx_.events().subscribe<DocumentChanged>([this](const auto&) { scheduleRefill(); }));
        subs_.push_back(ctx_.events().subscribe<RebuildFinished>([this](const auto&) { scheduleRefill(); }));
        subs_.push_back(ctx_.events().subscribe<SelectionChanged>([this](const auto&) { showSelection(); }));
        subs_.push_back(ctx_.events().subscribe<ExplodedViewShown>([this](const auto&) { showSelection(); }));
        refill();
    }

    // As tall as its rows, so floating over the view it covers no more than it
    // needs (docked, it fills its dock anyway).
    QSize sizeHint() const override {
        int rows = 0;
        for (QTreeWidgetItemIterator it(tree_); *it; ++it) {
            bool shown = true;
            for (auto* p = (*it)->parent(); p; p = p->parent()) shown = shown && p->isExpanded();
            rows += shown ? 1 : 0;
        }
        const int rowHeight = tree_->topLevelItemCount() > 0 ? tree_->sizeHintForRow(0) : 0;
        const int height = design_->sizeHint().height() + settings_->sizeHint().height() +
                           tree_->header()->sizeHint().height() +
                           std::max(rows, 1) * std::max(rowHeight, 18) + 2 * tree_->frameWidth() + 10;
        return {minimumWidth(), height};
    }

private:
    static FeatureId idOf(const QTreeWidgetItem* item) {
        return FeatureId::parse(item->data(0, Qt::UserRole).toString().toStdString()).value_or(FeatureId{});
    }

    // Rows are rebuilt on the next turn of the event loop: a change often starts
    // inside one of the tree's own signals (a rename), where deleting its rows
    // would pull them out from under Qt. Several changes in a row refill once.
    void scheduleRefill() {
        if (refillPending_) return;
        refillPending_ = true;
        QMetaObject::invokeMethod(this, [this] { refill(); }, Qt::QueuedConnection);
    }

    // Rebuilds the rows from the active design and its latest rebuild. A folder
    // is a row with its steps under it.
    void refill() {
        refillPending_ = false;
        filling_ = true;
        tree_->clear();
        const DocId doc = ctx_.documents().active();
        const auto* design = ctx_.documents().find(doc);
        const auto* report = ctx_.documents().lastRebuild(doc);
        design_->setText(design ? QString::fromStdString(design->name()) : QString());
        settings_->setEnabled(design != nullptr);
        const auto folders = design ? design->folders() : std::vector<model::Folder>{};
        tree_->setRootIsDecorated(!folders.empty());
        const bool assembly = design && design->kind() == model::DocKind::Assembly;
        tree_->setHeaderLabels({assembly ? tr("Name") : tr("Step"), tr("Kind"), tr("Status")});
        if (assembly) {
            fillAssembly(*design, report);
        } else if (design) {
            std::map<FolderId, QTreeWidgetItem*> folderRows;
            for (std::size_t i = 0; i < design->featureCount(); ++i) {
                const auto& f = design->featureAt(i);
                QTreeWidgetItem* parent = nullptr;
                if (const FolderId in = design->folderOf(f.id()); !in.isNil()) {
                    auto& row = folderRows[in];
                    if (!row) row = folderRow(*design->findFolder(in));
                    parent = row;
                }
                auto* item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(tree_);
                item->setText(0, QString::fromStdString(f.name()));
                item->setText(1, QString::fromLatin1(kindName(f)));
                item->setData(0, Qt::UserRole, QString::fromStdString(f.id().toString()));
                item->setFlags(item->flags() | Qt::ItemIsEditable);
                const auto* r = report ? report->result(f.id()) : nullptr;
                QString status = tr("ok");
                QString tip;
                if (r) {
                    switch (r->status) {
                        case model::FeatureStatus::Ok:
                            if (const auto& refs = report->referenceBodies();
                                std::find(refs.begin(), refs.end(), f.id()) != refs.end()) {
                                status = tr("reference");
                                tip =
                                    tr("Kept for reference: drawn see-through, to sketch on or design "
                                       "around. It has no mass and isn't exported.\n");
                            }
                            break;
                        case model::FeatureStatus::Failed:
                            status = tr("failed");
                            break;
                        case model::FeatureStatus::Blocked:
                            status = tr("blocked");
                            break;
                        case model::FeatureStatus::Suppressed:
                            status = tr("off");
                            break;
                        case model::FeatureStatus::RolledBack:
                            status = tr("rolled back");
                            tip = tr("After the rollback marker: not built. Roll forward to build it.\n");
                            break;
                    }
                    for (const auto& d : r->issues)
                        tip += QString::fromStdString(d.message) + QLatin1Char('\n');
                }
                setStatus(item, status);
                if (!tip.isEmpty()) {
                    for (int col = 0; col < 3; ++col) item->setToolTip(col, tip.trimmed());
                }
            }
            // A folder's status: a problem inside it, or off if all its steps are off.
            for (auto& [id, row] : folderRows) {
                QString status = tr("ok");
                int off = 0;
                for (int c = 0; c < row->childCount(); ++c) {
                    const QString s = row->child(c)->text(2);
                    if (s == tr("off")) ++off;
                    if ((s == tr("failed") || s == tr("blocked")) && status == tr("ok")) status = s;
                }
                if (status == tr("ok") && off == row->childCount()) status = tr("off");
                setStatus(row, status);
                row->setExpanded(!collapsed_.count(id));
            }
        }
        filling_ = false;
        updateGeometry();  // as tall as its rows
        showSelection();
    }

    // An assembly: its Components (each with its part, and grounded, joined or
    // free), its Joints (if it has any), then its Parts (each linked to its file,
    // or inside).
    void fillAssembly(const model::Document& design, const model::RebuildReport* report) {
        tree_->setRootIsDecorated(true);
        auto group = [this](const QString& name, const QString& tip) {
            auto* row = new QTreeWidgetItem(tree_);
            row->setText(0, name);
            row->setFlags(Qt::ItemIsEnabled);  // a heading: not picked, not renamed
            row->setToolTip(0, tip);
            QFont bold = row->font(0);
            bold.setBold(true);
            row->setFont(0, bold);
            row->setExpanded(true);
            return row;
        };
        auto* components =
            group(tr("Components"), tr("The parts put in this assembly: each is placed somewhere. "
                                       "Several can be copies of one part."));
        for (const auto& c : design.components()) {
            auto* item = new QTreeWidgetItem(components);
            const auto* part = design.findPart(c.part);
            item->setText(0, QString::fromStdString(c.name));
            item->setText(1, part ? QString::fromStdString(part->name()) : tr("missing"));
            const bool joined = report && report->placedByJoint(c.id);
            item->setText(2, c.grounded ? tr("grounded") : joined ? tr("joined") : tr("free"));
            item->setData(0, kComponentRole, QString::fromStdString(c.id.toString()));
            item->setFlags(item->flags() | Qt::ItemIsEditable);
            item->setToolTip(2, c.grounded ? tr("Fixed where it is.")
                                : joined   ? tr("A joint places it.")
                                           : tr("Free to move."));
        }
        if (!design.joints().empty()) {
            auto* joints =
                group(tr("Joints"), tr("What holds the components together, and how they still move."));
            for (const auto& j : design.joints()) {
                auto* item = new QTreeWidgetItem(joints);
                item->setText(0, QString::fromStdString(j.name));
                item->setText(1, j.kind == model::JointKind::Revolute ? tr("Revolute")
                                 : j.kind == model::JointKind::Slider ? tr("Slider")
                                                                      : tr("Rigid"));
                item->setData(0, kJointRole, QString::fromStdString(j.id.toString()));
                item->setFlags(item->flags() | Qt::ItemIsEditable);
                const auto* a = design.findComponent(j.a.component);
                const auto* b = design.findComponent(j.b.component);
                QString tip = tr("%1 on %2")
                                  .arg(b ? QString::fromStdString(b->name) : tr("?"),
                                       a ? QString::fromStdString(a->name) : tr("?"));
                const auto* r = report ? report->joint(j.id) : nullptr;
                QString status = j.off ? tr("off") : tr("ok");
                if (r && !r->issues.empty()) {
                    status = r->loop ? tr("loop") : tr("problem");
                    for (const auto& d : r->issues)
                        tip += QLatin1Char('\n') + QString::fromStdString(d.message);
                }
                setStatus(item, status);
                for (int col = 0; col < 3; ++col) item->setToolTip(col, tip);
            }
        }
        if (!design.explodedViews().empty()) {
            auto* views =
                group(tr("Exploded views"),
                      tr("The components pulled apart, to show how they go together. Click one to see "
                         "it."));
            for (const auto& v : design.explodedViews()) {
                auto* item = new QTreeWidgetItem(views);
                item->setText(0, QString::fromStdString(v.name));
                item->setText(1, v.steps.size() == 1 ? tr("1 step") : tr("%1 steps").arg(v.steps.size()));
                item->setData(0, kViewRole, QString::fromStdString(v.id.toString()));
                item->setFlags(item->flags() | Qt::ItemIsEditable);
                item->setToolTip(0,
                                 tr("Click to see the assembly pulled apart like this; click Explode on the "
                                    "Assemble tab to put it back together."));
            }
        }
        auto* parts =
            group(tr("Parts"), tr("The parts this assembly uses, each once, however many copies of it "
                                  "there are."));
        for (const auto* part : design.parts()) {
            auto* item = new QTreeWidgetItem(parts);
            item->setFlags(Qt::ItemIsEnabled);
            item->setText(0, QString::fromStdString(part->name()));
            item->setText(1, tr("Part"));
            const auto* link = design.partLink(part->id());
            // Its file's name: link paths use forward slashes on every system.
            const auto file =
                link ? QString::fromStdString(link->path.substr(link->path.find_last_of('/') + 1))
                     : QString();
            if (!link) {
                item->setText(2, tr("inside"));
                item->setToolTip(0, tr("Made in this assembly, and kept only here."));
            } else if (!link->found) {
                setStatus(item, tr("not found"));  // red: something's wrong
                item->setToolTip(0,
                                 tr("Linked to %1, which can't be found: the copy saved in the assembly is "
                                    "used.")
                                     .arg(file));
            } else {
                item->setText(2, tr("linked"));
                item->setToolTip(0, tr("Linked to %1: changing that file changes this assembly.").arg(file));
            }
        }
    }

    static ExplodedViewId viewIdOf(const QTreeWidgetItem* item) {
        return ExplodedViewId::parse(item->data(0, kViewRole).toString().toStdString())
            .value_or(ExplodedViewId{});
    }

    static JointId jointIdOf(const QTreeWidgetItem* item) {
        return JointId::parse(item->data(0, kJointRole).toString().toStdString()).value_or(JointId{});
    }

    static model::ComponentId componentIdOf(const QTreeWidgetItem* item) {
        return model::ComponentId::parse(item->data(0, kComponentRole).toString().toStdString())
            .value_or(model::ComponentId{});
    }

    QTreeWidgetItem* folderRow(const model::Folder& folder) {
        auto* row = new QTreeWidgetItem(tree_);
        row->setText(0, QString::fromStdString(folder.name));
        row->setText(1, tr("Folder"));
        row->setData(0, kFolderRole, QString::fromStdString(folder.id.toString()));
        row->setFlags(row->flags() | Qt::ItemIsEditable);
        row->setToolTip(
            0, tr("A folder of %n step(s). It keeps the tree tidy; it doesn't change what's built.", nullptr,
                  static_cast<int>(folder.steps.size())));
        return row;
    }

    void setStatus(QTreeWidgetItem* item, const QString& status) {
        item->setText(2, status);
        if (status != tr("ok")) {
            // Grey for steps that are off or rolled back: nothing's wrong with them.
            const bool quiet =
                status == tr("off") || status == tr("rolled back") || status == tr("reference");
            const QColor c =
                quiet ? palette().color(QPalette::Disabled, QPalette::Text) : QColor(196, 43, 28);
            for (int col = 0; col < 3; ++col) item->setForeground(col, c);
        }
    }

    static FolderId folderIdOf(const QTreeWidgetItem* item) {
        return FolderId::parse(item->data(0, kFolderRole).toString().toStdString()).value_or(FolderId{});
    }

    // Every row, folders' steps included.
    std::vector<QTreeWidgetItem*> rows() const {
        std::vector<QTreeWidgetItem*> out;
        for (QTreeWidgetItemIterator it(tree_); *it; ++it) out.push_back(*it);
        return out;
    }

    // The steps in a folder row.
    static std::vector<FeatureId> stepsOf(const QTreeWidgetItem* folderRow) {
        std::vector<FeatureId> out;
        for (int c = 0; c < folderRow->childCount(); ++c) out.push_back(idOf(folderRow->child(c)));
        return out;
    }

    // Shows the shared selection in the rows, without sending it back. A folder
    // row is picked when all its steps are.
    void showSelection() {
        filling_ = true;
        const auto& sel = ctx_.selection();
        const bool here = sel.doc() == ctx_.documents().active();
        pickedFolders_.clear();
        for (auto* item : rows()) {
            if (const auto component = componentIdOf(item); !component.isNil()) {
                item->setSelected(here && sel.containsComponent(component));
                continue;
            }
            if (const auto joint = jointIdOf(item); !joint.isNil()) {
                item->setSelected(here && sel.containsJoint(joint));
                continue;
            }
            if (const auto view = viewIdOf(item); !view.isNil()) {
                // The view shown, while nothing else is picked (Properties shows it).
                item->setSelected(sel.explodedDoc() == ctx_.documents().active() &&
                                  sel.explodedView() == view && sel.components().empty() &&
                                  sel.joints().empty() && sel.features().empty());
                continue;
            }
            const FolderId folder = folderIdOf(item);
            if (folder.isNil()) {
                item->setSelected(here && sel.contains(idOf(item)));
                continue;
            }
            const auto steps = stepsOf(item);
            const bool all =
                here && !steps.empty() &&
                std::all_of(steps.begin(), steps.end(), [&](const auto& id) { return sel.contains(id); });
            item->setSelected(all);
            if (all) pickedFolders_.insert(folder);
        }
        picked_ = here ? sel.features() : std::vector<FeatureId>{};
        settings_->setChecked(here && sel.designPicked());
        filling_ = false;
    }

    // The student picked rows: keep the order they were picked in. Picking a
    // folder row picks all its steps; un-picking it un-picks them.
    void pickedRows() {
        if (filling_) return;
        // An assembly's components: picked in the order they were clicked.
        const DocId doc = ctx_.documents().active();
        if (const auto* design = ctx_.documents().find(doc);
            design && design->kind() == model::DocKind::Assembly) {
            // An exploded view, when the row just clicked is one: the assembly is
            // shown in it, and Properties shows its steps.
            if (const auto* current = tree_->currentItem(); current && !viewIdOf(current).isNil()) {
                if (current->isSelected()) {
                    const auto view = viewIdOf(current);
                    ctx_.selection().clear();
                    ctx_.selection().showExploded(doc, view);
                }
                showSelection();
                return;
            }
            // Joints, when the row just clicked is one: a joint and a component
            // aren't picked together.
            if (const auto* current = tree_->currentItem(); current && !jointIdOf(current).isNil()) {
                std::vector<JointId> joints;
                for (auto* item : rows()) {
                    const auto id = jointIdOf(item);
                    if (!id.isNil() && item->isSelected()) joints.push_back(id);
                }
                if (joints.empty())
                    ctx_.selection().clear();
                else
                    ctx_.selection().setJoints(doc, joints);
                showSelection();
                return;
            }
            std::vector<model::ComponentId> now;
            for (auto* item : rows()) {
                const auto id = componentIdOf(item);
                if (!id.isNil() && item->isSelected()) now.push_back(id);
            }
            std::vector<model::ComponentId> ordered;
            for (const auto& id : ctx_.selection().components())
                if (std::find(now.begin(), now.end(), id) != now.end()) ordered.push_back(id);
            for (const auto& id : now)
                if (std::find(ordered.begin(), ordered.end(), id) == ordered.end()) ordered.push_back(id);
            if (ordered.empty())
                ctx_.selection().clear();
            else
                ctx_.selection().setComponents(doc, ordered);
            return;
        }
        std::vector<FeatureId> now;
        std::vector<FeatureId> dropped;
        for (auto* item : rows()) {
            const FolderId folder = folderIdOf(item);
            if (folder.isNil()) {
                if (item->isSelected()) now.push_back(idOf(item));
                continue;
            }
            const bool was = pickedFolders_.count(folder) > 0;
            bool anyChild = false;
            for (int c = 0; c < item->childCount(); ++c) anyChild = anyChild || item->child(c)->isSelected();
            // Newly picked, or clicked on its own (Qt un-picks the steps under it).
            if (item->isSelected() && (!was || !anyChild)) {
                for (const auto& id : stepsOf(item)) now.push_back(id);
            } else if (!item->isSelected() && was) {
                for (const auto& id : stepsOf(item)) dropped.push_back(id);
            }
        }
        auto has = [](const std::vector<FeatureId>& list, const FeatureId& id) {
            return std::find(list.begin(), list.end(), id) != list.end();
        };
        std::vector<FeatureId> ordered;
        for (const auto& id : picked_) {
            if (has(now, id) && !has(dropped, id)) ordered.push_back(id);
        }
        for (const auto& id : now) {
            if (!has(ordered, id) && !has(dropped, id)) ordered.push_back(id);
        }
        picked_ = ordered;
        ctx_.selection().set(ctx_.documents().active(), ordered);
        showSelection();  // folder rows follow their steps
    }

    void renamed(QTreeWidgetItem* item) {
        if (filling_) return;
        if (const auto view = viewIdOf(item); !view.isNil()) {
            const auto* design = ctx_.documents().find(ctx_.documents().active());
            const auto* v = design ? design->findExplodedView(view) : nullptr;
            const auto name = item->text(0).trimmed().toStdString();
            if (!v || name == v->name) return;
            auto problems = ctx_.documents().run(ctx_.documents().active(), "explode.rename",
                                                 {{"view", v->name}, {"name", name}});
            if (!problems.empty()) {
                ui_.showProblems(problems);
                scheduleRefill();  // put the old name back
            }
            return;
        }
        if (const auto joint = jointIdOf(item); !joint.isNil()) {
            const auto* design = ctx_.documents().find(ctx_.documents().active());
            const auto* j = design ? design->findJoint(joint) : nullptr;
            const auto name = item->text(0).trimmed().toStdString();
            if (!j || name == j->name) return;
            auto problems = ctx_.documents().run(ctx_.documents().active(), "joint.set",
                                                 {{"joint", j->name}, {"name", name}});
            if (!problems.empty()) {
                ui_.showProblems(problems);
                scheduleRefill();  // put the old name back
            }
            return;
        }
        if (const auto component = componentIdOf(item); !component.isNil()) {
            const auto* design = ctx_.documents().find(ctx_.documents().active());
            const auto* c = design ? design->findComponent(component) : nullptr;
            const auto name = item->text(0).trimmed().toStdString();
            if (!c || name == c->name) return;
            auto problems = ctx_.documents().run(ctx_.documents().active(), "component.rename",
                                                 {{"component", c->name}, {"name", name}});
            if (!problems.empty()) {
                ui_.showProblems(problems);
                scheduleRefill();  // put the old name back
            }
            return;
        }
        if (const FolderId folder = folderIdOf(item); !folder.isNil()) {
            const auto* design = ctx_.documents().find(ctx_.documents().active());
            const auto* f = design ? design->findFolder(folder) : nullptr;
            const auto name = item->text(0).trimmed().toStdString();
            if (!f || name == f->name) return;
            auto problems = ctx_.documents().run(ctx_.documents().active(), "folder.rename",
                                                 {{"folder", folder}, {"name", name}});
            if (!problems.empty()) {
                ui_.showProblems(problems);
                scheduleRefill();  // put the old name back
            }
            return;
        }
        const auto id = idOf(item);
        const auto* design = ctx_.documents().find(ctx_.documents().active());
        const auto* f = design ? design->find(id) : nullptr;
        const auto name = item->text(0).trimmed().toStdString();
        if (!f || name == f->name()) return;
        auto problems = ctx_.documents().run(ctx_.documents().active(), "feature.rename",
                                             {{"feature", id}, {"name", name}});
        if (!problems.empty()) {
            ui_.showProblems(problems);
            scheduleRefill();  // put the old name back
        }
    }

    void menu(const QPoint& at) {
        auto* item = tree_->itemAt(at);
        if (!item) return;
        const DocId doc = ctx_.documents().active();
        const auto* design = ctx_.documents().find(doc);
        if (!design) return;
        QMenu m(this);
        auto run = [this, doc](const char* command, model::Args args) {
            auto problems = ctx_.documents().run(doc, command, args);
            if (!problems.empty()) ui_.showProblems(problems);
        };
        auto addTurn = [&](const std::vector<FeatureId>& steps) {
            // Off if any is on; on if they're all off.
            const bool off = std::any_of(steps.begin(), steps.end(), [&](const auto& id) {
                const auto* f = design->find(id);
                return f && !f->suppressed();
            });
            const QString what = steps.size() == 1 ? QString() : tr(" %1 steps").arg(steps.size());
            m.addAction(off ? tr("Turn off%1").arg(what) : tr("Turn on%1").arg(what), this,
                        [run, steps, off] { run("feature.suppress", {{"steps", steps}, {"off", off}}); });
        };

        if (const auto component = componentIdOf(item); !component.isNil()) {
            const auto* c = design->findComponent(component);
            if (!c) return;
            const std::string name = c->name;
            if (!design->partLink(c->part)) {
                // An inside part is changed here, in the assembly.
                m.addAction(tr("Edit part"), this, [this, doc, component] {
                    ctx_.selection().clear();
                    auto problems = ctx_.documents().editPart(doc, component);
                    if (!problems.empty()) ui_.showProblems(problems);
                });
            }
            m.addAction(tr("Rename"), this, [this, item] { tree_->editItem(item, 0); });
            m.addAction(c->grounded ? tr("Let go") : tr("Ground"), this, [run, name, grounded = c->grounded] {
                run("component.ground", {{"component", name}, {"grounded", !grounded}});
            });
            m.addAction(tr("Delete component"), this,
                        [run, name] { run("component.delete", {{"component", name}}); });
            m.exec(tree_->viewport()->mapToGlobal(at));
            return;
        }
        if (const auto view = viewIdOf(item); !view.isNil()) {
            const auto* v = design->findExplodedView(view);
            if (!v) return;
            const std::string name = v->name;
            m.addAction(tr("Rename"), this, [this, item] { tree_->editItem(item, 0); });
            m.addAction(tr("Delete exploded view"), this,
                        [run, name] { run("explode.delete", {{"view", name}}); });
            m.exec(tree_->viewport()->mapToGlobal(at));
            return;
        }
        if (const auto joint = jointIdOf(item); !joint.isNil()) {
            const auto* j = design->findJoint(joint);
            if (!j) return;
            const std::string name = j->name;
            m.addAction(tr("Rename"), this, [this, item] { tree_->editItem(item, 0); });
            m.addAction(j->off ? tr("Turn on") : tr("Turn off"), this,
                        [run, name, off = j->off] { run("joint.set", {{"joint", name}, {"off", !off}}); });
            m.addAction(tr("Delete joint"), this, [run, name] { run("joint.delete", {{"joint", name}}); });
            m.exec(tree_->viewport()->mapToGlobal(at));
            return;
        }
        if (item->data(0, Qt::UserRole).toString().isEmpty() && folderIdOf(item).isNil())
            return;  // a heading
        if (const FolderId folder = folderIdOf(item); !folder.isNil()) {
            m.addAction(tr("Rename folder"), this, [this, item] { tree_->editItem(item, 0); });
            addTurn(stepsOf(item));
            m.addAction(tr("Remove folder (keep its steps)"), this,
                        [run, folder] { run("folder.delete", {{"folder", folder}}); });
            m.exec(tree_->viewport()->mapToGlobal(at));
            return;
        }

        // The picked steps if this row is one of them, otherwise just this row.
        const auto clicked = idOf(item);
        std::vector<FeatureId> steps = picked_;
        if (std::find(steps.begin(), steps.end(), clicked) == steps.end()) steps = {clicked};
        m.addAction(tr("Rename"), this, [this, item] { tree_->editItem(item, 0); });
        addTurn(steps);
        // Bodies kept for reference, or made bodies again (sketches and planes have no body).
        const bool bodies = std::all_of(steps.begin(), steps.end(), [&](const auto& id) {
            const auto* f = design->find(id);
            return f && f->type() != model::FeatureType::Sketch && f->type() != model::FeatureType::Plane;
        });
        if (bodies) {
            const bool on = std::any_of(steps.begin(), steps.end(),
                                        [&](const auto& id) { return !design->find(id)->reference(); });
            m.addAction(on ? tr("Use for reference") : tr("Make a body"), this,
                        [run, steps, on] { run("feature.reference", {{"steps", steps}, {"on", on}}); });
        }
        if (design->folderOf(clicked).isNil()) {
            m.addAction(steps.size() == 1 ? tr("New folder") : tr("New folder of %1 steps").arg(steps.size()),
                        this, [run, steps] { run("folder.add", {{"steps", steps}}); });
        }
        m.addAction(tr("Delete step"), this,
                    [run, clicked] { run("feature.delete", {{"feature", clicked}}); });
        m.exec(tree_->viewport()->mapToGlobal(at));
    }

    plugin::PluginContext& ctx_;
    ui::UiRegistry& ui_;
    QTreeWidget* tree_ = nullptr;
    QLabel* design_ = nullptr;         // the design's name, at the top
    QToolButton* settings_ = nullptr;  // Document settings
    std::vector<FeatureId> picked_;
    std::set<FolderId> pickedFolders_;  // folder rows shown picked
    std::set<FolderId> collapsed_;      // folders the student closed
    bool filling_ = false;
    bool refillPending_ = false;
    std::vector<plugin::Subscription> subs_;
};

void registerFeatureTree(plugin::PluginContext& ctx) {
    auto* ui = ctx.service<ui::UiRegistry>();
    if (!ui) {
        ctx.log("No desktop app here, so the feature tree panel isn't shown.");
        return;
    }
    ui::PanelSpec spec{"sb.featuretree.panel", QObject::tr("Feature tree"), ui::PanelArea::Left,
                       [&ctx, ui] { return new FeatureTree(ctx, *ui); }};
    spec.floatsOverView = true;  // like Fusion's browser
    spec.icon = std::string(icons::featuretree::feature_tree_svg);
    ui->addPanel(std::move(spec));
}

}  // namespace

plugin::BuiltinPlugin featureTreePlugin() {
    return {kManifest, &registerFeatureTree};
}

}  // namespace sb::plugins
