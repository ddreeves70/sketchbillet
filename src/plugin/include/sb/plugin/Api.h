#pragma once

/// @file
/// The plugin API version and the macros an outside plugin uses to export itself.

namespace sb::plugin {

class PluginContext;

/// Version of the plugin API in this build of SketchBillet.
///
/// A plugin's `plugin.json` gives the `apiVersion` it was written for, and an
/// outside C++ plugin also reports the version it was compiled against. Both
/// must equal this number, or SketchBillet refuses to load the plugin with a message.
/// The number goes up whenever a change could break an existing plugin.
/// Version 2 added actions, the shared selection and services. Version 3 added
/// panels the student can open more than once (PanelSpec::allowMultiple).
/// Version 4 lets plugins share things: services offered by plugins, onStart(),
/// publish(), and "uses" in plugin.json. Version 5 added settings(), actions
/// that run plugin code with a check mark, submenus, and status-bar items.
/// Version 6 added overlays() and moved the grid out of sb_plugin into the
/// sb.grid plugin (its sb.grid/1 service). Version 7 added tiers ("tier" and
/// "tiers" in plugin.json, and in PluginManifest). Version 8 added Labels
/// overlays (words drawn in the viewers). Version 9 added panels that start
/// closed (PanelSpec::startHidden) and UiRegistry::showPanel(). Version 10
/// added overlays for one pane (Overlay::pane, PluginOverlays::forPane()).
/// Version 11 added command arguments that take several steps
/// (model::ArgType::FeatureList) and actions that use every selected step
/// (ActionSpec::fromSelectionList). Version 12 added folders: command
/// arguments that name a folder (model::ArgType::FolderRef). Version 13 added
/// sketches: Sketch steps (model::SketchFeature), points on a sketch's plane as
/// command arguments (model::ArgType::Vec2), the solved sketch in a rebuild
/// result (model::FeatureResult::sketch), and the sketch solver given to
/// PluginHost and DocumentList. Version 14 added menu items that are enabled
/// only when the plugin says so (ActionSpec::enabled) and the ActionsChanged event,
/// toolbar modes (ActionSpec::toolbarMode, PluginContext::setToolbarMode(),
/// ToolbarModeChanged), and shorter words and pictures for toolbar buttons
/// (ActionSpec::buttonText, ActionSpec::icon). Version 15 gave plugins the
/// sketch solver (DocumentList::solver()), dragging (sketch::ISketchSolver::drag())
/// and the parts of a solved sketch that can still move (sketch::SolveResult::
/// freePoints, freeEntities). Version 16 added toolbar buttons that show only
/// while their item can be used (ActionSpec::buttonWhenEnabled). Version 17 added
/// Extrude steps (model::ExtrudeFeature), steps that use sketches
/// (model::Feature::sketchInputs(), model::ResultLookup::resultOf(), the sketch's
/// plane in model::FeatureResult::plane), and faces and extrude in the kernel
/// (kernel::IKernel::makeFace(), kernel::IKernel::extrude()). Version 18 added
/// picking a design's settings (Selection::pickDesign(), SelectionChanged::design),
/// panels that float over the 3D view (ui::PanelSpec::floatsOverView), closing a
/// panel (ui::UiRegistry::hidePanel()) and SVG
/// icons for plugins' own widgets (ui::UiRegistry::icon()). Version 19 added the
/// unit a design shows lengths in (model::Document::lengthUnit(), sb::LengthUnit
/// in sb/core/Units.h, model::SetUnitsCommand and the document.set_units command).
/// Version 20 added splines: sketch::SplineShape in a sketch's shapes, its control
/// points (sketch::PointRole::Pole and PointRef::index, sketch::pointsOf(),
/// pointKey(), splinePoint()), kernel::Spline2 edges for faces, lists of points as
/// command arguments (model::ArgType::Vec2List) and the sketch.add_spline command.
/// Version 21 added overlays drawn on the view cube (Overlay::onViewCube,
/// kViewCubeHalfSize). Version 22 added splines through points
/// (sketch::splinePolesThrough(), splineThroughAt(), and sketch.add_spline's
/// `through`) and the commands that change a spline: sketch.set_spline,
/// sketch.set_weight, sketch.add_pole and sketch.remove_pole. Version 23 added
/// constraints on splines (sketch::ConstraintKind::PointOnSpline and Smooth, and
/// Tangent where a spline's end is joined to a curve) and their helpers
/// (sketch::isEnd(), jointOf(), curveEnd(), curvatureVector(), nearestOnSpline()).
/// Version 24 added splines from a file of points (sketch::readPoints(),
/// SplineShape::source, and the sketch.import_spline and sketch.reload_spline
/// commands) and asking the student for a file (ui::UiRegistry::askOpenFile()).
/// Version 25 added rectangles (model::addRectangle() and sketch.add_rectangle).
/// Version 26 added rounding corners (model::roundCorner(), largestCornerRadius()
/// and sketch.round_corner). Version 27 added trimming (model::trim(),
/// trimmedPiece() and sketch.trim). Version 28 added the Symmetric constraint
/// (sketch::ConstraintKind::Symmetric). Version 29 added parameters
/// (model::Expression, model::ParameterTable, Document::parameters(), and the
/// parameter.set, parameter.rename and parameter.delete commands). Version 30
/// added dimensions worked out from formulas (sketch::Constraint::expression,
/// sb/model/Formulas.h, and formula= on sketch.constrain and sketch.set_value).
/// Version 31 added steps' numbers by name, with formulas (Feature::numbers(),
/// number(), setNumber(), formulas(), SetNumberCommand and feature.set_value).
/// Version 32 added handles to drag in the viewers (sb.viewer/3:
/// viewer::Handle, IHandleUser, IViewer::setHandles()) and sliding bodies
/// (model::SlideBodyCommand, feature.slide).
/// Version 33 renamed everything to SketchBillet's: namespace sb, headers
/// sb/..., libraries sb_... and plugin ids sb.... Rebuild outside plugins
/// against it.
/// Version 34 added faces and edges: kernel::IKernel::elements(), shape history
/// in kernel::OpResult::history, IKernel::fillet() and chamfer(); names for every
/// face, edge and vertex (model::ShapeNames in model::FeatureResult::names,
/// model::GeometryRef, model::resolve(), sb/model/Naming.h); Fillet and Chamfer
/// steps (model::FilletFeature, ChamferFeature, model::EdgeFeature); edges as
/// command arguments (model::ArgType::GeometryList); and the feature.add_fillet,
/// feature.add_chamfer and feature.set_edges commands. A step now builds with
/// model::Feature::build(), which also names its result (execute() still gives
/// the shape alone).
/// Version 35 added picking edges: plugin::PickMode, plugin::PickedElement,
/// Selection::elements(), setElements(), pickMode() and setPickMode(),
/// SelectionChanged::elements and the PickModeChanged event; actions filled from
/// picked edges (ActionSpec::fromEdges, fromEdgesBody); and edges picked in a
/// view (view::SceneContent::pickEdges and picked, view::ViewWidget::edgesPicked).
/// Version 36 added sketching on a face: model::SketchFeature::face() and
/// setFace() (model::SketchFace), model::faceAxes(), model::nearestPlane(),
/// Feature::referenceInputs(), PlaneAxes versions of model::toDesign() and
/// toSketch(), and the feature.set_sketch_face command, with faces as command
/// arguments (model::ArgType::Face). model::FeatureResult::plane is now where the
/// plane sits (model::PlaneAxes), not which base plane, and sketcher::sketchLines()
/// takes one too. Faces can be picked: plugin::PickMode::Faces,
/// view::SceneContent::pickFaces, view::ScenePick::kind and
/// view::ViewWidget::facesPicked.
/// Version 37 added Extrude that joins or cuts: model::ExtrudeOp,
/// ExtrudeFeature::operation(), body() and setOperation(); and
/// model::ProblemCommand, for a command factory to report a plain problem.
/// Version 38 added picking on one body only: plugin::Selection::pickOnly() and
/// setPickOnly().
/// Version 39 added Revolve: kernel::IKernel::revolve(), model::RevolveFeature,
/// model::RevolveAxis, FeatureType::Revolve and the feature.add_revolve command.
/// Version 40 added holes: sb/model/Holes.h (model::HoleFeature,
/// model::HolePlacement, model::HoleKind, model::HoleFit, model::ScrewSize,
/// model::screwSizes()), FeatureType::Hole and the feature.add_hole command.
/// Version 41 added patterns: sb/model/Pattern.h (model::PatternFeature,
/// model::PatternLayout, model::patternMotions()), FeatureType::Pattern, the
/// feature.add_pattern command, and model::StepTool (FeatureResult::tools and
/// Built::tools: what a join, cut or hole step added or took away).
/// Version 42 added Mirror: kernel::IKernel::mirror(), sb/model/Mirror.h
/// (model::MirrorFeature, model::MirrorPlane), FeatureType::Mirror and the
/// feature.add_mirror command.
/// Version 43 added construction planes: sb/model/ConstructionPlane.h
/// (model::PlaneFeature, model::PlaneFrom, model::PlaneHinge),
/// FeatureType::Plane, SketchFeature::onPlane() and setOnPlane(), the
/// feature.add_plane command and feature.add_sketch's on= setting.
/// Version 44 added Shell: kernel::IKernel::shell(), kernel::OriginKind::Inside,
/// sb/model/Shell.h (model::ShellFeature), FeatureType::Shell, the
/// feature.add_shell command, model::ArgType::FaceList, and
/// plugin::ActionSpec::fromFaces and fromFacesBody.
/// Version 45 added ui::FormulaBox (sb/ui/FormulaBox.h): a number box for panels
/// that also takes a formula.
/// Version 46 added the timeline: model::Document::markerIndex(), rolledBack(),
/// afterMarker() and marker(); model::FeatureStatus::RolledBack; the
/// timeline.rollback and timeline.move commands (model::RollbackCommand,
/// model::MoveFeatureCommand); and model::Feature::replaceInputs(). A Feature
/// subclass with inputs now overrides the protected model::Feature::remap()
/// instead of remapInputs(), which is no longer virtual.
/// Version 47 added incremental rebuilds: model::Document::regenerate() takes the
/// previous rebuild, model::Document::revision(), and
/// model::RebuildReport::reused().
/// Version 48 added linked copies: model::MoveFeature::copy() and setCopy(), and
/// feature.add_move's copy= setting.
/// Version 49 added unlinking a linked copy: model::UnlinkCopyCommand and the
/// feature.unlink command.
/// Version 50 added measuring: kernel::IKernel::distance() (with kernel::ElementOf
/// and kernel::Closest), which a kernel must now provide, and sb/model/Measure.h.
/// Version 51 added the Measure tool's picking: plugin::PickMode::Measure (faces,
/// edges and points, two at a time), and plugin::Overlay::overBodies.
/// Version 52 added importing: kernel::IKernel::importStep(), which a kernel must
/// now provide; sb/model/Import.h (model::ImportFeature, model::readImportFile());
/// FeatureType::Import; and the feature.import and feature.reload_import commands.
/// Version 53 added STL and 3MF import: kernel::IKernel::solidFromMesh(), which a
/// kernel must now provide; sb/kernel/MeshFiles.h (kernel::readStl(), kernel::read3mf());
/// ImportFormat::Stl and ThreeMf; ImportFeature::unit() and setUnit(); and
/// feature.import's unit= setting.
/// Version 54 added model::Document::latestBody(), and the feature.used_twice warning.
/// Version 55 replaced the menus with a toolbar of tabs and panels: ActionSpec::menu
/// names a tab and a panel ("Model/Create"), TabSpec and PluginContext::addTab()
/// say when a tab shows, and ActionSpec::primary marks a tab's main button.
/// ActionSpec::buttonWhenEnabled is gone: buttons that can't be used are greyed out.
/// Version 56 added squares to click in the viewers (sb.viewer/4: viewer::Choice,
/// viewer::IChoiceUser, IViewer::offerChoices() and clearChoices()), which New
/// sketch uses to show the three planes.
/// Version 57 added dimensions drawn as on a drawing (plugin::OverlayShape::Dimension
/// and plugin::OverlayDimension) and boxes to type numbers in the viewers
/// (sb.viewer/5: viewer::NumberBox, viewer::INumberUser, IViewer::askNumbers() and
/// clearNumbers()), which the sketcher uses to change a dimension that's clicked.
/// Version 58 added ui::PanelSpec::icon: a panel with a picture gets a button in the
/// Panels group of the View tab.
/// Version 59 added previews of a moved body in the viewers (sb.viewer/6:
/// viewer::BodyPreview, IViewer::previewMove(), clearPreview() and preview()),
/// which the move handles use while a body is dragged.
/// Version 60 added picking an assembly's components (Selection::components(),
/// Selection::setComponents() and SelectionChanged::components).
/// Version 61 added actions that take the picked component or its part
/// (ActionSpec::fromComponent, fromComponentPart) and a file the student picks
/// (fromFile, fileTypes, saveFile, suggestedFile).
/// Version 62 added previews of a moved component of an assembly (sb.viewer/7:
/// IViewer::previewComponent(), viewer::BodyPreview::component).
/// Version 63 added editing an assembly's inside part in the assembly
/// (DocumentList::editPart(), finishEditing(), editedPart(), editedComponent(),
/// assemblyOf() and activeDesign(); active() gives the part being edited) and
/// actions that open a design file (ActionSpec::openFile).
/// Version 64 added picking an assembly's joints (Selection::joints(),
/// Selection::setJoints() and SelectionChanged::joints).
/// Version 65 added picking faces, edges and points on an assembly's components
/// (PickMode::Joint, PickedElement::component).
/// Version 66 added ring handles, dragged round to turn something (sb.viewer/8:
/// viewer::HandleKind::Ring), and previews of several components moved together
/// (IViewer::previewComponents(), viewer::BodyPreview::components), which the move
/// handles use to drag a component along its joint.
/// Version 67 added filled triangles to overlays (OverlayShape::Triangles), which
/// Check for Overlaps uses to show where parts overlap, in red, and a kernel to
/// make shapes with (DocumentList::kernel(), not const).
/// Version 68 added press fits to assemblies (model::PressFit,
/// Document::pressFits(), AddPressFitCommand, DeletePressFitCommand).
/// Version 69 measures between an assembly's components (model::MeasurePick::component,
/// and model::measure() takes a kernel to move their bodies, not const).
/// Version 70 added exploded views to assemblies (model::ExplodedView,
/// Document::explodedViews(), its commands, and model::explodePath()).
/// Version 71 shows an assembly in an exploded view in the app
/// (Selection::showExploded(), explodedView(), ExplodedViewShown).
/// Version 72 writes an assembly as STEP: kernel::IKernel::exportStepAssembly(),
/// which a kernel must now provide, and sb/kernel/StepAssembly.h.
/// Version 73 asks the student for a file to save to
/// (ui::UiRegistry::askSaveFile(), which the desktop app must now provide).
/// Version 74 added bodies kept for reference (model::Feature::reference(),
/// which changes Feature's layout, and RebuildReport::referenceBodies()).
/// Version 75 added Make Parts from Bodies (sb/model/PartsFromBodies.h:
/// model::partsFromBodies(), finishedBodySteps() and MakePartsFromBodiesCommand).
/// Version 76 draws views for drawings: kernel::IKernel::project(), which a kernel
/// must now provide, and sb/kernel/Projection.h.
/// Version 77 added a design's drawings (sb/model/Drawing.h and DrawingCommands.h:
/// Document::drawings(), which changes Document's layout, SetDrawingsCommand and
/// the drawing.* commands).
/// Version 78 draws sheets: IKernel::project() takes several shapes seen
/// together (a kernel must now override that one), kernel::ViewLine::shape, and
/// model::drawSheet() in sb/model/DrawingLayout.h.
/// Version 79 draws a sheet's frame (DrawnSheet::frame and texts: the border, the
/// title block, the projection symbol) and one view alone (model::drawView()),
/// and writes drawings out (sb/io/DrawingExport.h: PDF and DXF).
/// Version 80 puts sizes on drawings: DrawnView::sizes and centerLines
/// (DrawnSize, SheetArrow, SizeKind), Pen::Size and Pen::Center,
/// SheetText::angle, and model::textWidth(). Version 81 keeps the student's
/// changes to them: SizeChange and Sheet::sizes, names and centerMarks,
/// DrawnSize::name, model::sizeName() and sizeKey(), and SheetCanvas's
/// pickedSize(), pickSize(), sizeAt() and openStep(). Version 82 adds the
/// sizes the student picks: PickedSize, PickedKind, SizePick, Sheet::picked
/// and DrawingSizeId, SizeKind::Aligned and Angle, and DrawnSize::gone.
/// Version 83 adds DrawnSheet::bodies, and `out` and `bend` on drawing.add_size.
/// Version 84 adds section views: SectionCut, DrawingView::section, Pen::Cut
/// and Pen::Hatch, and DrawnView::hatch, cutLines and cutArrows. Version 85
/// adds DrawnView::origin. Version 86 adds PartCut and Drawings::partCuts.
/// Version 87 adds DrawingView::exploded, Sheet::partsList and Sheet::balloons,
/// DrawnBalloon, DrawnPartsList, DrawnView::balloons and DrawnSheet::partsList.
/// Version 88 adds BalloonMove, Sheet::balloonMoves and Sheet::partsListAt,
/// DrawnBalloon::moved and DrawnPartsList::moved.
/// Version 89 adds Sheet::part, partSheet() and sheetDesign(), and drawSheet()
/// draws a sheet for one of an assembly's parts.
/// Version 90 adds the Sweep step (SweepFeature, FeatureType::Sweep), IKernel::sweep(),
/// kernel::SweepPath, OriginKind::Path and sketch::findPath().
/// Version 91 adds sweeps along a helix (kernel::Helix, IKernel::sweepHelix(),
/// model::SweepHelix and SweepFeature's helix()) and ActionSpec::fromSelectionAtLeast.
/// Version 92 adds the Loft step (LoftFeature, FeatureType::Loft), IKernel::loft(),
/// kernel::LoftSection and OriginKind::Section.
/// Version 93 adds the Rib step (RibFeature, FeatureType::Rib), IKernel::rib() and
/// kernel::RibGrow.
/// Version 94 adds the Draft step (DraftFeature, DraftPull, FeatureType::Draft) and
/// IKernel::draft().
/// Version 95 adds Extrude's taper (ExtrudeFeature::taper() and setTaper()).
/// Version 96 adds the Thread step (ThreadFeature, FeatureType::Thread),
/// IKernel::thread(), kernel::ThreadSpec, and ScrewSize's diameter and pitch.
/// Version 97 adds thread shapes (kernel::ThreadProfile, ThreadSpec::profile and
/// ThreadFeature's profile()).
/// Version 98 adds threads on drawings (DrawnView::threads).
/// Version 99 adds how long each step took to rebuild (FeatureResult::seconds).
/// Version 100 adds joining many shapes at once (IKernel::unite).
/// Version 101 adds rebuilding in the background (DocumentList::setBackground(),
/// rebuilding(), waitForRebuilds(); Document::regenerate()'s stop and
/// RebuildReport::stopped()).
inline constexpr int kPluginApiVersion = 101;

/// The function every plugin provides. SketchBillet calls it once, at start, to let the
/// plugin add its commands and start listening to events.
/// @param ctx The plugin's door into SketchBillet. It stays valid until SketchBillet closes.
using RegisterFn = void (*)(PluginContext& ctx);

}  // namespace sb::plugin

/// Marks a function as visible from outside a plugin's shared library.
#if defined(_WIN32)
#define SB_PLUGIN_EXPORT __declspec(dllexport)
#else
#define SB_PLUGIN_EXPORT __attribute__((visibility("default")))
#endif

/// Turns a function into the entry point of an outside C++ plugin.
///
/// Put this once in the plugin's code, after the function. It exports the two
/// functions SketchBillet looks for in the shared library: `sb_plugin_api_version`, so
/// SketchBillet can check the plugin was built for this API, and `sb_plugin_register`,
/// which calls @p fn.
///
/// @code
/// void registerHello(sb::plugin::PluginContext& ctx) { ... }
/// SB_PLUGIN_ENTRY(registerHello)
/// @endcode
/// @param fn A function `void fn(sb::plugin::PluginContext&)`.
#define SB_PLUGIN_ENTRY(fn)                                                                 \
    extern "C" SB_PLUGIN_EXPORT int sb_plugin_api_version() {                               \
        return ::sb::plugin::kPluginApiVersion;                                             \
    }                                                                                       \
    extern "C" SB_PLUGIN_EXPORT void sb_plugin_register(::sb::plugin::PluginContext& ctx) { \
        fn(ctx);                                                                            \
    }
