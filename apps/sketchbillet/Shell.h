#pragma once

#include <QByteArray>
#include <QMainWindow>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "sb/core/Diagnostic.h"
#include "sb/core/Id.h"
#include "sb/model/PrintCheck.h"
#include "sb/plugin/PluginHost.h"

class QAction;
class QLabel;
class QTimer;
class QMenu;
class QSettings;

namespace ads {
class CDockAreaWidget;
class CDockManager;
class CDockWidget;
}  // namespace ads

namespace sb::app {

class AppUi;
class Ribbon;
class UpdateChecker;
struct UpdateResult;
class ViewOverlay;

// The main window. It owns no features of its own: panels (the viewer too), menu
// items and toolbar buttons come from plugins (through AppUi and PluginHost::actions()).
// The shell adds what every program needs: File (new, open, save), Edit (undo,
// redo), Window (panels and layouts), and a tab for each open design.
class Shell : public QMainWindow {
    Q_OBJECT
public:
    // `host` must have loaded its plugins. `settings` keeps layouts and the
    // window's place between runs. The panel in the middle comes from a plugin
    // (sb.viewer), and so does the grid (sb.grid).
    Shell(plugin::PluginHost& host, AppUi& ui, QSettings& settings, QWidget* parent = nullptr);
    ~Shell() override;

    // What to do with unsaved changes before they would be lost.
    enum class Unsaved { Save, Discard, Cancel };
    // Asks the student. Tests replace it so no dialog opens.
    std::function<Unsaved(const QString& name)> askUnsaved;
    // Asks where to save. Tests replace it. Empty means cancelled.
    std::function<QString(const QString& suggested)> askSavePath;
    // Asks for a file to import (.step, .stl or .3mf). Tests replace it. Empty means cancelled.
    std::function<QString()> askImportPath;
    // Asks where to export (.stl, .3mf or .step). Tests replace it. Empty means cancelled.
    std::function<QString(const QString& suggested)> askExportPath;
    // Asks for the file a plugin's action needs (ActionSpec::fromFile): one to open,
    // or (save) a new one. Tests replace it. Empty means cancelled.
    std::function<QString(const QString& title, const QString& types, bool save, const QString& suggested)>
        askFilePath;
    // Shows the print check's findings. Tests replace it so no dialog opens.
    std::function<void(const model::PrintCheckResult& result)> showPrintCheck;

    // Designs. Several can be open at once, each in its own tab; New, Open and Open
    // Sample add one and show it. An empty "Untitled" nobody has touched yet is
    // replaced instead, so starting SketchBillet and opening a file leaves one tab.
    // Each returns what went wrong, if anything (also shown in the status bar).
    bool newDesign();
    // File > New assembly: a new design that's an assembly, to put parts in.
    bool newAssembly();
    Diagnostics openDesign(const std::filesystem::path& path);
    // Closes a design (File > Close, or its tab's x), asking first if it has
    // unsaved changes. Closing the last one leaves a new empty design. Returns
    // false if the student cancelled.
    bool closeDesign(const DocId& id);
    // Shows the next (1) or previous (-1) open design, going round at the ends
    // (Ctrl+Tab and Ctrl+Shift+Tab).
    void nextDesign(int step);
    // What a design is called on its tab and in the title bar: its file's name
    // without .sb once it's saved, or the design's own name before that.
    QString designTitle(const DocId& id) const;
    // Opens a sample design (File > Open Sample) by its key, like "l-bracket": a
    // new design that isn't saved anywhere yet, so Save asks where to keep it.
    Diagnostics openSample(const QString& key);
    // Where the sample designs are: a folder with index.json and the .sb files
    // (cmake/SbSamples.cmake). Fills File > Open Sample from it; with no folder, or
    // one that has no samples, the menu says so.
    void setSamplesFolder(const std::filesystem::path& folder);
    // Checks for newer versions with `checker` (Updates.h): adds Help > Check for
    // Updates and Help > Check for Updates Every Day, and starts a daily check if
    // one is due. With no checker, or one a school turned off, Help has neither.
    void setUpdates(UpdateChecker* checker);
    // Shows what a check found: a box when the student asked, otherwise a link in
    // the status bar if a newer version is out (and nothing if not).
    void showUpdate(const UpdateResult& result, bool byHand);
    // Shows a check's result in a box. Tests replace it so no dialog opens.
    std::function<void(const UpdateResult& result)> showUpdateBox;

    // What the student chose to do with a crash report.
    enum class CrashChoice { Report, Copy, Skip };
    // Offers the newest crash report in `folder` (CrashReport.h), if there is one:
    // Report It opens a GitHub issue with it filled in, Copy Report puts it on the
    // clipboard. Either way, and for Don't Report, the reports are then removed,
    // so it's asked once. Returns what the student chose, or nothing if there was
    // no report.
    std::optional<CrashChoice> offerCrashReport(const QString& folder);
    // Asks what to do with a report (`body` is the issue's text; `count` how many
    // crashes there were). Tests replace it so no dialog opens.
    std::function<CrashChoice(const QString& when, const QString& body, int count)> askCrashReport;
    // Opens a link in the web browser. Tests replace it.
    std::function<void(const QUrl& url)> openLink;
    Diagnostics saveDesign(const std::filesystem::path& path);
    // Adds a part from a STEP, STL or 3MF file to the active design (File > Import), as an
    // Import step, and picks it. Returns what went wrong, if anything.
    Diagnostics importPart(const std::filesystem::path& path);
    bool save();  // to its file, or asks where; false if cancelled or failed
    // Writes one body of the active design as STL or STEP, chosen by the file's
    // ending: the picked step if exactly one is picked, else the only finished body.
    Diagnostics exportDesign(const std::filesystem::path& path);
    // Checks one body of the active design for 3D printing (closed all round, no
    // wall thinner than 0.8 mm), picked the same way as for export, and shows
    // what it found with showPrintCheck.
    model::PrintCheckResult checkForPrinting();
    // The design being worked on: the part being edited in an assembly (Edit
    // part), or else the open file's design.
    DocId activeDesign() const;
    // The open file being worked on: the assembly even while one of its parts is
    // edited. Save, close and the tabs go by this one.
    DocId activeFile() const;
    // Done: stops editing a part in the assembly, and picks the component it was
    // edited from.
    void finishEditingPart();
    std::filesystem::path activePath() const;

    // Selects steps by name in the active design, or an assembly's components or
    // joints (for --select and tests).
    void selectSteps(const QStringList& names);

    // Picks edges (or faces) of one body, by their numbers (from 1) in the order
    // `sketchbillet_cli open --edges` (or --faces) lists them, as clicking them
    // would (for screenshots). While measuring (Inspect > Measure), they're what's
    // measured. Returns false, with nothing picked, if the body or a number isn't there.
    bool selectElements(const QString& body, kernel::TopoKind kind, const QList<int>& numbers);

    // True if edges (not faces) are picked.
    bool pickedEdges() const;

    // True while the active design rebuilds in the background (main.cpp turns
    // that on with DocumentList::setBackground()). After 0.3 s of it, the status
    // bar says so.
    bool rebuilding() const;
    // Whether some edges or faces (`kind`) are picked, and nothing else.
    bool pickedOnly(kernel::TopoKind kind) const;

    // Plugin actions by id, e.g. "sb.modeling.box"; nullptr if there is none.
    QAction* action(const std::string& id) const;
    // A plugin action's toolbar button; nullptr if it has none.
    QAction* button(const std::string& id) const;
    QAction* undoAction() const { return undo_; }
    QAction* redoAction() const { return redo_; }
    QAction* copyAction() const { return copy_; }
    QAction* pasteAction() const { return paste_; }
    void copySteps();   // the picked steps (and the steps they use) to the clipboard
    void pasteSteps();  // steps on the clipboard to the end of the active design

    // Panels and layouts.
    QStringList dockIds() const;
    QWidget* panelWidget(const QString& id) const;
    // A panel that can float over the view (ui::PanelSpec::floatsOverView):
    // floating there, or docked as an ordinary panel. SketchBillet remembers which.
    void setOverView(const QString& id, bool over);
    bool overView(const QString& id) const;
    QWidget* overlay(const QString& id) const;  // its floating frame (shown or not)
    // Opens another copy of a panel that allows it (Panels > New viewer, on the View tab).
    // Returns the new panel's id, e.g. "sb.viewer.main.2", or empty if it can't.
    QString openAnotherPanel(const QString& id);
    QByteArray saveLayout() const;
    bool restoreLayout(const QByteArray& layout);
    void saveNamedLayout(const QString& name);
    bool openNamedLayout(const QString& name);
    QStringList layoutNames() const;
    void resetLayout();
    // Moves floating panels that are off every screen (a monitor was unplugged)
    // back onto the main screen. Returns how many it moved.
    int bringPanelsOnScreen();

    // The last problems shown, for tests.
    const Diagnostics& lastProblems() const { return lastProblems_; }

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    std::optional<std::pair<std::string, QString>> bodyToUse(const model::RebuildReport& report,
                                                             FeatureId& which, const std::string& code,
                                                             const QString& verb,
                                                             const QString& onlyOne) const;
    void buildMenus();
    void buildPanels();
    void runAction(const plugin::ActionSpec& spec);
    void refresh();
    void refreshActions();  // plugins' check marks and changing texts
    void showProblems(const Diagnostics& problems);
    void showMessage(const QString& message);
    bool confirmCloseAll();           // asks about every design with unsaved changes; false if cancelled
    bool askToSave(const DocId& id);  // asks about one design's unsaved changes; false if cancelled
    void addDesign(std::unique_ptr<model::Document> doc, std::filesystem::path path);
    void syncDesignTabs();  // a tab for each open design, the active one picked
    void rebuildLayoutMenu();
    void showPanel(const QString& id, bool show = true);
    void showOverlay(const QString& id, bool show);  // a floating panel's frame
    void openPanel(const QString& id, bool open);    // its button on the View tab, Panels
    void syncPanelButton(const QString& id);         // that button checked while the panel's open
    void saveLayoutAs();                             // asks for a name, then saves the layout
    void placeOverlaysAfter(const QString& id);      // the floating panels under it on its side
    void keepOverlaysOut();                          // docks of panels floating over the view stay closed

    plugin::PluginHost& host_;
    AppUi& ui_;
    QSettings& settings_;
    ads::CDockManager* docks_ = nullptr;
    ads::CDockAreaWidget* centerArea_ = nullptr;
    std::map<QString, int> copies_;
    struct Overlay {
        ads::CDockWidget* dock = nullptr;
        ViewOverlay* frame = nullptr;
        QAction* show = nullptr;  // View > Panels > Feature tree, while it floats
        QAction* over = nullptr;  // View > Panels > Feature tree over the view
        bool shown = true;        // open (floating or docked), as opposed to closed
        bool startsShown = true;  // open when SketchBillet starts (not ui::PanelSpec::startHidden)
    };
    std::map<QString, Overlay> overlays_;
    std::map<QString, QAction*> panelButtons_;  // panel id -> its button on the View tab, Panels
    std::vector<QString> overlayOrder_;  // as the plugins added them: the order they stack in  // panel id ->
                                         // how many copies were opened
    QLabel* problemLabel_ = nullptr;
    QWidget* rebuildingBox_ = nullptr;   // "Rebuilding..." in the status bar
    QTimer* rebuildingTimer_ = nullptr;  // shows it once a rebuild has taken 0.3 s
    void showRebuilding();
    Ribbon* ribbon_ = nullptr;     // the toolbar: tabs of panels (Ribbon.h)
    QMenu* windowMenu_ = nullptr;  // View > Panels: show and hide panels
    QMenu* layoutMenu_ = nullptr;  // View > Layout: saved layouts
    QAction* undo_ = nullptr;
    QAction* redo_ = nullptr;
    QAction* copy_ = nullptr;
    QAction* paste_ = nullptr;
    QAction* save_ = nullptr;
    QAction* export_ = nullptr;
    struct PluginItem {
        plugin::ActionSpec spec;
        QAction* item = nullptr;    // in its panel's dropdown
        QAction* button = nullptr;  // on its panel (with its shorter words), or the tab's main button
    };
    std::vector<PluginItem> actions_;
    std::map<DocId, std::filesystem::path> paths_;
    // File > Open Sample, and the samples it lists.
    struct Sample {
        QString key, title, group, about, file;
        int order = 0;
    };
    QMenu* samplesMenu_ = nullptr;
    QMenu* helpMenu_ = nullptr;
    UpdateChecker* updates_ = nullptr;
    QLabel* updateLabel_ = nullptr;
    std::filesystem::path samplesFolder_;
    std::vector<Sample> samples_;
    QByteArray defaultLayout_;
    Diagnostics lastProblems_;
    std::vector<plugin::Subscription> subs_;
    bool refreshPending_ = false;
    bool syncingTabs_ = false;  // while syncDesignTabs() changes the tabs itself
};

}  // namespace sb::app
