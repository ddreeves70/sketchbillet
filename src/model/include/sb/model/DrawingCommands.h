#pragma once

/// @file
/// Changing a design's drawings: new sheets, and the command every drawing.*
/// command is made of.

#include <optional>
#include <string>

#include "sb/core/Diagnostic.h"
#include "sb/model/Command.h"
#include "sb/model/Drawing.h"

namespace sb::model {

class Document;

/// Makes a new sheet with three views, as Insert > Drawing Sheet does: the front,
/// the top, and the side to the right of the front (the right side in
/// third-angle, the left side in first-angle), placed by themselves, at a scale
/// picked by itself. An assembly's sheet also gets an iso view without hidden
/// lines, for its balloons, showing its first exploded view if it has one.
/// @param doc The design.
/// @param projection The projection the views are laid out by.
/// @param paper The paper size.
/// @param date The date for the title block, like 2026-11-30.
/// @return The sheet, with new ids, named the next free "Sheet N", its title
///         block's names from drawingDefaults().
Sheet newSheet(const Document& doc, Projection projection, PaperSize paper, std::string date);

/// Makes a new sheet in an assembly for one of its parts: the part's own new
/// sheet (newSheet()), drawing only that part, named after it.
/// @param assembly The assembly the sheet goes in.
/// @param part One of its parts (Document::parts()).
/// @param projection Where the views go round the front.
/// @param paper Its paper size.
/// @param date The date for the title block, like 2026-11-30.
/// @return The sheet, with new ids and Sheet::part set, named like "Wheel", or
///         "Wheel 2" if the assembly has a sheet called that.
Sheet partSheet(const Document& assembly, const Document& part, Projection projection, PaperSize paper,
                std::string date);

/// Checks a design's drawings could be in it: names of their own, scales and
/// sizes that make sense, each projected view made from a view on its sheet
/// before it, of a side next to that one, and each picked size on a view of its
/// sheet, with as many edges as its kind measures.
/// @param drawings The drawings.
/// @return The first problem, or none.
std::optional<Diagnostic> checkDrawings(const Drawings& drawings);

/// Changes a design's drawings: every drawing.* command is one of these, with the
/// drawings as they're to be.
class SetDrawingsCommand final : public Command {
public:
    /// Prepares the change.
    /// @param drawings The drawings after it. Sheets and views with nil ids get new ones.
    /// @param label What Edit > Undo says, like "Add Sheet 1".
    /// @param continuesPrevious True if it carries on the last change (dragging a
    ///        view), so they're undone as one.
    SetDrawingsCommand(Drawings drawings, std::string label, bool continuesPrevious = false);

    std::string label() const override { return label_; }
    Diagnostics apply(DocumentEditor& editor) override;
    void revert(DocumentEditor& editor) override;
    bool mergeWith(const Command& next) override;

    /// Gives the drawings as they went in, after apply(): with their new ids.
    /// @return They.
    const Drawings& drawings() const { return drawings_; }

private:
    Drawings drawings_;
    Drawings old_;
    std::string label_;
    bool continues_;
};

}  // namespace sb::model
