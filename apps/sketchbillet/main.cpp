// sketchbillet: the SketchBillet desktop app.
//
//   sketchbillet [file.sb]                 open a design (or start with an empty one)
//   sketchbillet --open file.sb            the same
//   sketchbillet --select Step1,Step2        pick steps (in an assembly, components) after opening
//                                      (for screenshots)
//   sketchbillet --trigger id1,id2           click menu items and buttons by object name, e.g.
//                                      sb.viewer.layout.fourpanes (for screenshots)
//   sketchbillet --tab Wheel                 then pick a tab by its name, like a drawing sheet's
//                                      (for screenshots)
//   sketchbillet --edges Extrude1:9,12       then pick edges of a body, numbered as
//                                      `sketchbillet_cli open --edges` lists them (for screenshots)
//   sketchbillet --faces Extrude1:6          ... or a face, as `open --faces` lists them
//                                      (after --trigger sb.measure.measure, they're measured)
//   sketchbillet --demo script.json          play a script of clicks and typing, for the
//                                      tutorial videos (Demo.h); --demo-log log.jsonl
//                                      writes its captions' times, --demo-speed 0 plays fast
//   sketchbillet --settings file.ini         keep layouts in this file instead of the user's settings
//   sketchbillet --screenshot out.png        save a picture of the window and quit
//   sketchbillet --smoke-test                build the window, check it, and quit (CI)
//
// Designs rebuild in the background (the window stays live), except with
// --screenshot, --smoke-test and --time-frames, which want the finished shapes.
//
//   sketchbillet --time-frames 120           turn the 3D view once around the design in 120
//                                      frames, say how fast it drew them, and quit
//                                      (FrameTimer.h; tools/load/frames.py): 0 timed,
//                                      1 no 3D view to time
//   sketchbillet --check-updates             check for a newer version, say what was found, and
//                                      quit: 0 checked, 2 couldn't reach GitHub, 3 can't make
//                                      secure connections (CI checks the installers can)
//   sketchbillet --update-server URL         ask this server instead of GitHub's API (tests)
//   sketchbillet --crash-folder DIR          keep crash reports here instead of the user's app data
//   sketchbillet --crash-for-test HOW        crash on purpose (segfault, abort or exception), to
//                                      test crash reports (CI)
//   sketchbillet --crash-report              print the newest crash report as it would be sent,
//                                      and its link, and quit: 0 if there is one, 1 if not
//
// --screenshot and --smoke-test work without a screen: QT_QPA_PLATFORM=offscreen
// (the viewer then shows its flat view). For a screenshot of the 3D view on Linux
// without a screen, run it under xvfb-run with QT_QPA_PLATFORM=xcb.

#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QMessageBox>
#include <QPixmap>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QStandardPaths>
#include <QStringList>
#include <QTabBar>
#include <QTimer>
#include <QUrl>

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>

#include "AppLogo.h"
#include "AppSettings.h"
#include "AppUi.h"
#include "CrashReport.h"
#include "Demo.h"
#include "FrameTimer.h"
#include "Icons.h"
#include "Shell.h"
#include "Updates.h"
#include "sb/core/Version.h"
#include "sb/kernel_occt/OcctKernel.h"
#include "sb/model/Drawing.h"
#include "sb/plugin/PluginHost.h"
#include "sb/plugins/Axes.h"
#include "sb/plugins/Drawings.h"
#include "sb/plugins/FeatureTree.h"
#include "sb/plugins/Grid.h"
#include "sb/plugins/Measure.h"
#include "sb/plugins/Modeling.h"
#include "sb/plugins/MoveHandles.h"
#include "sb/plugins/Parameters.h"
#include "sb/plugins/Properties.h"
#include "sb/plugins/Sketcher.h"
#include "sb/plugins/Timeline.h"
#include "sb/plugins/ViewOptions.h"
#include "sb/plugins/Viewer.h"
#include "sb/sketch_planegcs/PlaneGcsSolver.h"
#include "sb/view/Graphics.h"

namespace {

QString option(const QStringList& args, const QString& name) {
    const auto i = args.indexOf(name);
    return i > 0 && i + 1 < args.size() ? args.at(i + 1) : QString();
}

int smokeTest(sb::app::Shell& shell) {
    shell.show();
    QApplication::processEvents();
    auto fail = [](const char* what) {
        std::fprintf(stderr, "smoke test: %s\n", what);
        return 1;
    };
    const auto ids = shell.dockIds();
    for (const char* id : {"sb.featuretree.panel", "sb.properties.panel", "sb.viewer.main"}) {
        if (!ids.contains(QString::fromLatin1(id))) return fail("a built-in panel is missing");
    }
    auto* box = shell.action("sb.modeling.box");
    if (!box) return fail("Create > Box is missing");
    box->trigger();
    QApplication::processEvents();
    if (!shell.undoAction()->isEnabled()) return fail("Create > Box didn't add a step");
    const auto layout = shell.saveLayout();
    if (layout.isEmpty() || !shell.restoreLayout(layout)) return fail("the layout didn't save and restore");
    std::printf("sketchbillet smoke test: %lld panels, Create > Box works, layout saved and restored\n",
                static_cast<long long>(ids.size()));
    return 0;
}

// --check-updates: one check, as Help > Check for Updates does, printed.
int checkUpdates(sb::app::UpdateChecker& updates) {
    using Kind = sb::app::UpdateResult::Kind;
    int code = 2;
    QEventLoop loop;
    QObject::connect(
        &updates, &sb::app::UpdateChecker::finished, &loop, [&](const sb::app::UpdateResult& result, bool) {
            std::printf("%s\n", qPrintable(result.message));
            if (result.kind == Kind::Newer) std::printf("%s\n", qPrintable(result.url.toString()));
            code = result.kind == Kind::Failed ? 2 : result.kind == Kind::NoSecureConnection ? 3 : 0;
            loop.quit();
        });
    updates.check(true);
    loop.exec();
    return code;
}

// The first time SketchBillet starts (where it can check), it asks once.
bool askAboutUpdates(QWidget* parent) {
    QMessageBox box(QMessageBox::Question, QObject::tr("Check for updates?"),
                    QObject::tr("Should SketchBillet check once a day whether a newer version is out?"),
                    QMessageBox::NoButton, parent);
    box.setInformativeText(
        QObject::tr("It asks GitHub (github.com), where SketchBillet is published, which version is newest, "
                    "like opening a web page. It never sends your designs or anything about you, and it "
                    "never installs anything by itself. You can change this any time in the Help menu."));
    auto* yes = box.addButton(QObject::tr("Check Every Day"), QMessageBox::AcceptRole);
    box.addButton(QObject::tr("Don't Check"), QMessageBox::RejectRole);
    box.setDefaultButton(yes);
    box.exec();
    return box.clickedButton() == yes;
}

// File > Open Sample's designs: installed next to the app (Windows), in the app
// (macOS) or in share/sketchbillet (Linux); or, when running from the build
// folder, where the build made them. Empty if there are none.
std::filesystem::path samplesFolder() {
    const QString app = QCoreApplication::applicationDirPath();
    QStringList candidates{app + QStringLiteral("/samples"), app + QStringLiteral("/../Resources/samples"),
                           app + QStringLiteral("/../share/sketchbillet/samples")};
#ifdef SB_BUILD_SAMPLES
    candidates << QStringLiteral(SB_BUILD_SAMPLES);
#endif
    for (const auto& dir : candidates) {
        if (QFileInfo::exists(dir + QStringLiteral("/index.json")))
            return QDir(dir).absolutePath().toStdWString();
    }
    return {};
}

int screenshot(sb::app::Shell& shell, const QString& file) {
    shell.resize(1280, 800);
    shell.show();
    // Give the 3D views time to start and draw (and the view cube to settle).
    QElapsedTimer waited;
    waited.start();
    while (waited.elapsed() < 1500) QApplication::processEvents(QEventLoop::AllEvents, 50);
    if (!shell.grab().save(file)) {
        std::fprintf(stderr, "SketchBillet couldn't save the picture %s. Check the folder exists.\n",
                     qPrintable(file));
        return 1;
    }
    std::printf("wrote %s\n", qPrintable(file));
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    sb::view::prepareGraphics();  // before the QApplication: 3D views share OpenGL
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("SketchBillet"));
    QApplication::setOrganizationName(QStringLiteral("SketchBillet"));
    QApplication::setApplicationVersion(QString::fromStdString(std::string(sb::version())));
    // The icon on the window and the taskbar, and on Linux the menu entry that
    // packaging/linux/org.sketchbillet.SketchBillet.desktop installs.
    QApplication::setWindowIcon(sb::app::svgIcon(sb::icons::app::sketchbillet_svg));
    QGuiApplication::setDesktopFileName(QStringLiteral("org.sketchbillet.SketchBillet"));
    const QStringList args = QApplication::arguments();

    const QString settingsFile = option(args, QStringLiteral("--settings"));
    auto settings = settingsFile.isEmpty() ? std::make_unique<QSettings>()
                                           : std::make_unique<QSettings>(settingsFile, QSettings::IniFormat);

#ifdef SB_BUILD_COMMIT
    const QString commit = QStringLiteral(SB_BUILD_COMMIT);
#else
    const QString commit;
#endif
    // Crash reports (CrashReport.h): written on a crash, offered the next time.
    // A school can turn them off (crashes/allowed = false).
    QString crashFolder = option(args, QStringLiteral("--crash-folder"));
    if (crashFolder.isEmpty())
        crashFolder =
            QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/crashes");
    const bool crashReports = settings->value(QStringLiteral("crashes/allowed"), true).toBool();
    if (crashReports) {
        const auto channel = sb::app::UpdateChecker::builtChannel();
        sb::app::crash::install(crashFolder,
                                {QApplication::applicationVersion(),
                                 channel == sb::app::UpdateChannel::Release   ? QStringLiteral("release")
                                 : channel == sb::app::UpdateChannel::Preview ? QStringLiteral("preview")
                                                                              : QString(),
                                 commit});
    }
    if (args.contains(QStringLiteral("--crash-report"))) {
        const auto reports = sb::app::crash::pending(crashFolder);
        if (reports.empty()) {
            std::printf("No crash reports in %s\n", qPrintable(QDir::toNativeSeparators(crashFolder)));
            return 1;
        }
        std::printf("%s\n\n%s\n", qPrintable(sb::app::crash::issueBody(reports.front())),
                    sb::app::crash::issueUrl(reports.front()).toEncoded().constData());
        return 0;
    }

    sb::app::UpdateChecker updates(*settings, sb::app::UpdateChecker::builtChannel(),
                                   QApplication::applicationVersion(), commit);
    if (const auto server = option(args, QStringLiteral("--update-server")); !server.isEmpty())
        updates.setServer(QUrl(server));
    if (args.contains(QStringLiteral("--check-updates"))) return checkUpdates(updates);

    // Plugins: the built-in ones, then folders of outside plugins: "plugins" next
    // to the program, and the user's own plugin folder.
    auto kernel = sb::kernel::makeOcctKernel();
    auto solver = sb::sketch::makePlaneGcsSolver();
    // A new drawing's projection and paper, from the computer's region (en_US: third-angle, Letter).
    sb::model::setDrawingDefaults(sb::model::defaultsForCountry(QLocale::system().name().toStdString()));
    sb::app::AppUi ui;
    sb::plugin::PluginHost host(kernel.get(), solver.get());
    host.provide<sb::ui::UiRegistry>(ui);
    host.addBuiltin(sb::plugins::modelingPlugin());
    host.addBuiltin(sb::plugins::featureTreePlugin());
    host.addBuiltin(sb::plugins::propertiesPlugin());
    host.addBuiltin(sb::plugins::viewOptionsPlugin());
    host.addBuiltin(sb::plugins::axesPlugin());
    host.addBuiltin(sb::plugins::gridPlugin());
    host.addBuiltin(sb::plugins::viewerPlugin());
    host.addBuiltin(sb::plugins::sketcherPlugin());
    host.addBuiltin(sb::plugins::moveHandlesPlugin());
    host.addBuiltin(sb::plugins::parametersPlugin());
    host.addBuiltin(sb::plugins::timelinePlugin());
    host.addBuiltin(sb::plugins::measurePlugin());
    host.addBuiltin(sb::plugins::drawingsPlugin());
    host.addFolder((QCoreApplication::applicationDirPath() + QStringLiteral("/plugins")).toStdWString());
    host.addFolder(
        (QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/plugins"))
            .toStdWString());
    // Plugins' settings last between runs, with the app's own.
    sb::app::AppSettings pluginSettings(*settings);
    host.setSettings(pluginSettings);
    // How long a plugin may take to start before it gets a warning (0 turns it off).
    host.setSlowStartLimit(
        std::chrono::milliseconds(settings->value(QStringLiteral("plugins/slowStartMs"), 500).toInt()));
    host.loadAll();
    // Plugin problems and warnings go to the log, for plugin developers; the
    // Plugin manager will show them too. Students aren't interrupted.
    for (const auto& p : host.plugins()) {
        for (const auto& d : p.issues) {
            if (d.severity == sb::Severity::Info) continue;
            std::fprintf(stderr, "%s [%s]: %s\n", d.severity == sb::Severity::Error ? "error" : "warning",
                         d.code.c_str(), d.message.c_str());
        }
    }

    sb::app::Shell shell(host, ui, *settings);
    shell.setSamplesFolder(samplesFolder());

    // Designs rebuild on a thread of their own, so the window stays live while a
    // big one works out its shape (DocumentList::setBackground()). Not in a run
    // that opens, acts and quits: it wants the finished shapes straight away.
    const bool quits = args.contains(QStringLiteral("--smoke-test")) ||
                       !option(args, QStringLiteral("--time-frames")).isEmpty() ||
                       !option(args, QStringLiteral("--screenshot")).isEmpty();
    if (!quits) {
        host.documents().setBackground([](std::function<void()> work) {
            QMetaObject::invokeMethod(qApp, std::move(work), Qt::QueuedConnection);
        });
    }

    // Designs to open, each in its own tab: every .sb file named, with --open or
    // without (as when several are opened together from the file manager). No
    // other option takes a .sb file.
    for (int i = 1; i < args.size(); ++i) {
        if (args.at(i).endsWith(QStringLiteral(".sb"), Qt::CaseInsensitive))
            shell.openDesign(QDir::current().absoluteFilePath(args.at(i)).toStdWString());
    }
    if (const auto select = option(args, QStringLiteral("--select")); !select.isEmpty()) {
        shell.selectSteps(select.split(QLatin1Char(',')));
    }

    if (const auto trigger = option(args, QStringLiteral("--trigger")); !trigger.isEmpty()) {
        for (const auto& name : trigger.split(QLatin1Char(','))) {
            auto* action = shell.findChild<QAction*>(name);
            if (!action) {
                std::fprintf(stderr, "There is no menu item or button called %s.\n", qPrintable(name));
                return 1;
            }
            QApplication::processEvents();  // so menu items have caught up with --open and --select
            if (!action->isEnabled()) {
                std::fprintf(stderr, "%s is greyed out, so it can't be clicked. Pick what it needs first.\n",
                             qPrintable(name));
                return 1;
            }
            action->trigger();
            QApplication::processEvents();
        }
    }

    if (const auto tab = option(args, QStringLiteral("--tab")); !tab.isEmpty()) {
        bool found = false;
        for (auto* bar : shell.findChildren<QTabBar*>()) {
            for (int i = 0; i < bar->count() && !found; ++i)
                if (bar->tabText(i) == tab) {
                    bar->setCurrentIndex(i);
                    found = true;
                }
        }
        if (!found) {
            std::fprintf(stderr, "There is no tab called %s. Open what it's in first.\n", qPrintable(tab));
            return 1;
        }
        QApplication::processEvents();
    }

    for (const auto& [flag, kind] : {std::pair{QStringLiteral("--edges"), sb::kernel::TopoKind::Edge},
                                     std::pair{QStringLiteral("--faces"), sb::kernel::TopoKind::Face}}) {
        const auto picks = option(args, flag);
        if (picks.isEmpty()) continue;
        const auto colon = picks.lastIndexOf(QLatin1Char(':'));
        QList<int> numbers;
        bool ok = colon > 0;
        for (const auto& n : picks.mid(colon + 1).split(QLatin1Char(','))) {
            bool isNumber = false;
            numbers << n.toInt(&isNumber);
            ok = ok && isNumber;
        }
        if (!ok || !shell.selectElements(picks.left(colon), kind, numbers)) {
            std::fprintf(stderr,
                         "%s must be a body's name and its numbers, like Extrude1:9,12 (see "
                         "sketchbillet_cli open <design.sb> %s <body>).\n",
                         qPrintable(flag), qPrintable(flag));
            return 1;
        }
        QApplication::processEvents();
    }

    // After --open and --trigger, so the report has the last thing clicked.
    if (const auto how = option(args, QStringLiteral("--crash-for-test")); !how.isEmpty())
        sb::app::crash::crashForTest(how);

    if (args.contains(QStringLiteral("--smoke-test"))) return smokeTest(shell);
    if (const auto frames = option(args, QStringLiteral("--time-frames")); !frames.isEmpty()) {
        bool ok = false;
        const int count = frames.toInt(&ok);
        if (!ok || count < 1 || count > 10000) {
            std::fprintf(stderr,
                         "error: --time-frames %s isn't a whole number from 1 to 10000. It's how many frames "
                         "to draw; try --time-frames 120.\n",
                         qPrintable(frames));
            return 2;
        }
        shell.resize(1280, 800);
        shell.show();
        return sb::app::timeFrames(shell, count);
    }
    if (const auto file = option(args, QStringLiteral("--screenshot")); !file.isEmpty())
        return screenshot(shell, file);

    if (const auto demo = option(args, QStringLiteral("--demo")); !demo.isEmpty()) {
        // Plays a script of clicks and typing (Demo.h), for the tutorial videos.
        QFile file(demo);
        QJsonParseError error{};
        const auto script = file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll(), &error)
                                                           : QJsonDocument();
        if (!script.isObject()) {
            std::fprintf(stderr, "SketchBillet couldn't read the demo %s: %s\n", qPrintable(demo),
                         file.isOpen() ? qPrintable(error.errorString()) : "the file can't be opened");
            return 1;
        }
        const auto speedText = option(args, QStringLiteral("--demo-speed"));
        const double speed = speedText.isEmpty() ? 1.0 : speedText.toDouble();
        // The whole main screen, with no window frame or taskbar: what the video shows.
        shell.setGeometry(QGuiApplication::primaryScreen()->geometry());
        shell.showFullScreen();
        auto* player =
            new sb::app::DemoPlayer(shell, script.object().value(QStringLiteral("steps")).toArray(), speed,
                                    option(args, QStringLiteral("--demo-log")));
        QObject::connect(player, &sb::app::DemoPlayer::finished, &app, [player](bool ok) {
            if (!ok) std::fprintf(stderr, "The demo stopped. %s\n", qPrintable(player->problem()));
            QApplication::exit(ok ? 0 : 1);
        });
        player->start();
        const int code = QApplication::exec();
        shell.setWindowModified(false);  // a demo's design isn't asked about
        return code;
    }

    shell.show();
    QTimer::singleShot(0, &shell, [&] {
        if (crashReports) shell.offerCrashReport(crashFolder);
        if (updates.shouldAsk()) updates.setDaily(askAboutUpdates(&shell));
        shell.setUpdates(&updates);
    });
    return QApplication::exec();
}
