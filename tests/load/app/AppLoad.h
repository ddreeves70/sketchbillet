// The desktop app with big designs open (docs/design/load-tests.md, part 4):
// the whole app, with every built-in plugin, and a watch on how long its window
// goes without handling events.

#pragma once

#include <QElapsedTimer>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>

#include <filesystem>
#include <functional>
#include <memory>
#include <string>

#include "AppSettings.h"
#include "AppUi.h"
#include "LoadRun.h"
#include "Shell.h"
#include "sb/plugin/PluginHost.h"

class QTreeWidget;

namespace sb::load {

// The app as a student runs it: every built-in plugin, its panels docked, and
// designs rebuilding in the background.
struct App {
    QTemporaryDir dir;
    QSettings settings{dir.filePath(QStringLiteral("settings.ini")), QSettings::IniFormat};
    std::unique_ptr<kernel::IKernel> kernel;
    std::unique_ptr<sketch::ISketchSolver> solver;
    app::AppSettings pluginSettings{settings};
    app::AppUi ui;
    std::unique_ptr<plugin::PluginHost> host;
    std::unique_ptr<app::Shell> shell;

    App();
    ~App();
    const model::Document& doc() const;
    const model::RebuildReport* rebuild() const;
    QTreeWidget* tree() const;
    QWidget* properties() const;
};

// Times something done in the window: how long until it shows what was done
// (`done` says when), and the longest the window went without handling events
// meanwhile. A timer that should fire every 10 ms watches; the longest gap
// between its ticks is the longest freeze.
class FreezeWatch {
public:
    FreezeWatch();
    struct Times {
        double seconds = 0;  // until `done`
        double freeze = 0;   // the longest gap (s)
    };
    Times run(const std::function<void()>& work, const std::function<bool()>& done);

private:
    void tick();
    QElapsedTimer clock_;
    QTimer timer_;
    qint64 last_ = 0;
    qint64 worst_ = 0;
};

// Runs and records `name` and `name_freeze` for size n.
void timeIt(Results& results, FreezeWatch& watch, const std::string& name, int n,
            const std::function<void()>& work, const std::function<bool()>& done);

// Lets the window finish what it was doing.
void settle();

}  // namespace sb::load
