#pragma once

// The Drawing panel's side column: the design's sheets with their views, and a
// form for the picked one. Private to sb.drawings.

#include <QWidget>

#include <string>

#include "sb/model/CommandRegistry.h"
#include "sb/plugin/PluginContext.h"
#include "sb/plugins/Drawings.h"

class QTreeWidget;
class QVBoxLayout;

namespace sb::plugins {

class SheetSide : public QWidget {
public:
    SheetSide(plugin::PluginContext& ctx, SheetCanvas* canvas, QWidget* parent = nullptr);

    // The tree and the form as the design has them now.
    void sync();

    // A view was picked (or un-picked) on the sheet, or in the tree.
    void picked();

    // The student's name, class and teacher, from a title block: remembered (in
    // the plugin's settings) for the next new sheet.
    static void remember(plugin::PluginContext& ctx);

private:
    void buildTree();
    void buildForm();
    void run(const std::string& command, const model::Args& args);

    plugin::PluginContext& ctx_;
    SheetCanvas* canvas_;
    QTreeWidget* tree_ = nullptr;
    QVBoxLayout* formHost_ = nullptr;
    QWidget* form_ = nullptr;
    bool syncing_ = false;
    bool fromTree_ = false;  // picking in the tree: it already shows the pick
};

}  // namespace sb::plugins
