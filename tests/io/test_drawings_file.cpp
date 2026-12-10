// Drawings in a design's file (schema 3): drawings.json, saved and opened again
// the same, the schema that keeps an older SketchBillet from losing them, and
// what a damaged one says.

#include <catch2/catch_test_macros.hpp>

#include <zip.h>

#include <filesystem>
#include <map>
#include <memory>
#include <string>

#include "sb/core/Version.h"
#include "sb/io/SketchBilletFile.h"
#include "sb/model/AssemblyCommands.h"
#include "sb/model/CommandRegistry.h"
#include "sb/model/Commands.h"
#include "sb/model/Document.h"
#include "sb/model/DrawingCommands.h"

using namespace sb;

namespace {

std::map<std::string, std::string> readZip(const io::Bytes& bytes) {
    std::map<std::string, std::string> out;
    zip_error_t err;
    zip_error_init(&err);
    zip_source_t* src = zip_source_buffer_create(bytes.data(), bytes.size(), 0, &err);
    zip_t* za = zip_open_from_source(src, ZIP_RDONLY, &err);
    if (!za) {
        zip_source_free(src);
        return out;
    }
    for (zip_int64_t i = 0; i < zip_get_num_entries(za, 0); ++i) {
        zip_stat_t st;
        zip_stat_index(za, static_cast<zip_uint64_t>(i), 0, &st);
        std::string text(static_cast<std::size_t>(st.size), '\0');
        zip_file_t* f = zip_fopen_index(za, static_cast<zip_uint64_t>(i), 0);
        zip_fread(f, text.data(), st.size);
        zip_fclose(f);
        out[st.name] = text;
    }
    zip_close(za);
    return out;
}

io::Bytes makeZip(const std::map<std::string, std::string>& entries) {
    zip_error_t err;
    zip_error_init(&err);
    zip_source_t* src = zip_source_buffer_create(nullptr, 0, 0, &err);
    zip_t* za = zip_open_from_source(src, ZIP_TRUNCATE, &err);
    zip_source_keep(src);
    for (const auto& [name, text] : entries) {
        zip_file_add(za, name.c_str(), zip_source_buffer(za, text.data(), text.size(), 0), ZIP_FL_OVERWRITE);
    }
    zip_close(za);
    zip_source_open(src);
    zip_source_seek(src, 0, SEEK_END);
    const auto size = zip_source_tell(src);
    zip_source_seek(src, 0, SEEK_SET);
    io::Bytes out(static_cast<std::size_t>(size));
    zip_source_read(src, out.data(), out.size());
    zip_source_close(src);
    zip_source_free(src);
    return out;
}

void run(model::Document& doc, const std::string& name, const model::Args& args = {}) {
    auto made = model::CommandRegistry::builtin().create(name, args, doc);
    REQUIRE(made.ok());
    REQUIRE(doc.execute(std::move(made.command)).empty());
}

// A box with two sheets: every field of a sheet and a view set to something.
std::unique_ptr<model::Document> drawnPart() {
    auto doc = std::make_unique<model::Document>(model::DocKind::Part, "Bracket");
    REQUIRE(doc->execute(std::make_unique<model::AddFeatureCommand>(std::make_unique<model::BoxFeature>(
                             "Box1", kernel::Vec3{}, kernel::Vec3{40, 20, 10})))
                .empty());
    run(*doc, "drawing.add_sheet",
        {{"projection", std::string("third")},
         {"paper", std::string("letter")},
         {"date", std::string("2026-11-30")}});
    run(*doc, "drawing.add_sheet",
        {{"name", std::string("Details")},
         {"paper", std::string("a3")},
         {"portrait", true},
         {"scale", std::string("1:2")},
         {"date", std::string("2026-12-01")}});
    run(*doc, "drawing.set_title",
        {{"sheet", std::string("Details")},
         {"title", std::string("Shelf bracket")},
         {"material", std::string("Oak")},
         {"drawn_by", std::string("Ana")},
         {"class", std::string("Eng 1")},
         {"teacher", std::string("Mr. Lee")}});
    run(*doc, "drawing.add_view",
        {{"sheet", std::string("Details")},
         {"side", std::string("iso")},
         {"at", sketch::Point2{150.5, 300.25}},
         {"scale", std::string("2:1")}});
    run(*doc, "drawing.set_view",
        {{"sheet", std::string("Details")},
         {"view", std::string("Iso")},
         {"hidden", false},
         {"smooth", true}});
    run(*doc, "drawing.move_view", {{"view", std::string("Front")}, {"at", sketch::Point2{90, 70}}});
    // Sizes the student removed and moved, and the sheet's size settings.
    run(*doc, "drawing.remove_size", {{"size", std::string("Box1.size_z")}});
    run(*doc, "drawing.move_size", {{"size", std::string("Box1.size_x")}, {"out", -22.5}});
    run(*doc, "drawing.move_size",
        {{"sheet", std::string("Details")},
         {"size", std::string("overall.x")},
         {"bend", sketch::Point2{12.5, -4}}});
    run(*doc, "drawing.set_sheet",
        {{"sheet", std::string("Details")}, {"names", true}, {"center_marks", false}});
    // A size the student picked, on two edges by name, moved.
    model::GeometryRef left{kernel::TopoKind::Edge, "left|top", {}},
        front{kernel::TopoKind::Edge, "front|top", {}};
    left.signature = {kernel::GeomKind::Line, {0, 10, 10}, {0, 1, 0}, 20, 0};
    front.signature = {kernel::GeomKind::Line, {20, 0, 10}, {1, 0, 0}, 40, 0};
    run(*doc, "drawing.add_size",
        {{"view", std::string("Top")},
         {"kind", std::string("angle")},
         {"body", doc->featureAt(0).id()},
         {"edges", std::vector<model::GeometryRef>{front, left}},
         {"name", std::string("Corner")}});
    run(*doc, "drawing.move_size", {{"size", std::string("Corner")}, {"bend", sketch::Point2{-10, -5}}});
    // Two sections: one cut at a place, one through the middle.
    run(*doc, "drawing.add_section",
        {{"from", std::string("Front")}, {"side", std::string("top")}, {"cut_at", std::string("4.5")}});
    run(*doc, "drawing.add_section",
        {{"from", std::string("Front")}, {"side", std::string("right")}, {"label", std::string("C")}});
    return doc;
}

}  // namespace

TEST_CASE("a design's drawings are saved in drawings.json, as schema 3, and open the same", "[io][drawing]") {
    const auto doc = drawnPart();
    io::Bytes bytes;
    REQUIRE(io::writeBytes(*doc, bytes).empty());
    const auto entries = readZip(bytes);
    REQUIRE(entries.count("drawings.json"));
    CHECK(entries.at("manifest.json").find(R"("schema": 3)") != std::string::npos);
    CHECK(entries.at("manifest.json").find(R"("drawings.json")") != std::string::npos);
    const auto& json = entries.at("drawings.json");
    CHECK(json.find(R"("removed": true)") != std::string::npos);
    CHECK(json.find(R"("out": -22.5)") != std::string::npos);
    CHECK(json.find(R"("names": true)") != std::string::npos);
    CHECK(json.find(R"("centerMarks": false)") != std::string::npos);
    CHECK(json.find(R"("kind": "angle")") != std::string::npos);
    CHECK(json.find(R"("section": {)") != std::string::npos);
    CHECK(json.find(R"("at": 4.5,)") != std::string::npos);
    CHECK(json.find(R"("label": "C")") != std::string::npos);
    CHECK(json.find(R"("name": "Corner")") != std::string::npos);
    REQUIRE(doc->drawings().sheets[0].picked.size() == 1);
    CHECK(doc->drawings().sheets[0].picked[0].picks.size() == 2);

    auto opened = io::readBytes(bytes, "Bracket.sb");
    REQUIRE(opened.ok());
    CHECK(opened.document->drawings() == doc->drawings());
    CHECK_FALSE(opened.document->canUndo());  // opening isn't a step to undo

    // Saved again, it's the same bytes.
    io::Bytes again;
    REQUIRE(io::writeBytes(*opened.document, again).empty());
    CHECK(again == bytes);
}

TEST_CASE("a design without drawings is saved as before", "[io][drawing]") {
    auto doc = drawnPart();
    while (!doc->drawings().empty()) doc->undo();
    io::Bytes bytes;
    REQUIRE(io::writeBytes(*doc, bytes).empty());
    const auto entries = readZip(bytes);
    CHECK_FALSE(entries.count("drawings.json"));
    CHECK(entries.at("manifest.json").find(R"("schema": 1)") != std::string::npos);
}

TEST_CASE("an assembly whose part has drawings is schema 3 all through", "[io][drawing]") {
    auto doc = std::make_unique<model::Document>(model::DocKind::Part, "Shelf");
    REQUIRE(doc->execute(std::make_unique<model::MakeAssemblyCommand>()).empty());
    REQUIRE(doc->execute(std::make_unique<model::InsertPartCommand>(drawnPart(), 1)).empty());
    io::Bytes bytes;
    REQUIRE(io::writeBytes(*doc, bytes).empty());
    const auto entries = readZip(bytes);
    // The assembly has no drawings of its own, but an older SketchBillet must not
    // open it and lose its part's.
    CHECK(entries.at("manifest.json").find(R"("schema": 3)") != std::string::npos);
    CHECK_FALSE(entries.count("drawings.json"));
    const auto* part = doc->parts().front();
    const std::string where = "parts/" + part->id().toString() + "/";
    REQUIRE(entries.count(where + "drawings.json"));
    CHECK(entries.at(where + "manifest.json").find(R"("schema": 3)") != std::string::npos);

    auto opened = io::readBytes(bytes, "Shelf.sb");
    REQUIRE(opened.ok());
    CHECK(opened.document->parts().front()->drawings() == part->drawings());
}

TEST_CASE("an assembly's parts its sections never cut are saved", "[io][drawing]") {
    auto doc = std::make_unique<model::Document>(model::DocKind::Part, "Shelf");
    REQUIRE(doc->execute(std::make_unique<model::MakeAssemblyCommand>()).empty());
    REQUIRE(doc->execute(std::make_unique<model::InsertPartCommand>(drawnPart(), 1)).empty());
    run(*doc, "drawing.add_sheet", {{"projection", std::string("third")}});
    run(*doc, "drawing.set_part_cut", {{"part", std::string("Bracket")}, {"cut", std::string("never")}});
    io::Bytes bytes;
    REQUIRE(io::writeBytes(*doc, bytes).empty());
    const auto json = readZip(bytes).at("drawings.json");
    CHECK(json.find(R"("partCuts")") != std::string::npos);
    CHECK(json.find(R"("cut": false)") != std::string::npos);
    auto opened = io::readBytes(bytes, "Shelf.sb");
    REQUIRE(opened.ok());
    REQUIRE(opened.document->drawings().partCuts.size() == 1);
    CHECK(opened.document->drawings() == doc->drawings());
}

TEST_CASE("an assembly's sheet keeps its exploded views and its switches", "[io][drawing]") {
    auto doc = std::make_unique<model::Document>(model::DocKind::Part, "Shelf");
    REQUIRE(doc->execute(std::make_unique<model::MakeAssemblyCommand>()).empty());
    REQUIRE(doc->execute(std::make_unique<model::InsertPartCommand>(drawnPart(), 2)).empty());
    run(*doc, "explode.add", {{"name", std::string("Apart")}});
    run(*doc, "drawing.add_sheet", {{"projection", std::string("third")}});
    run(*doc, "drawing.set_view", {{"view", std::string("Front")}, {"exploded", std::string("Apart")}});
    io::Bytes bytes;
    REQUIRE(io::writeBytes(*doc, bytes).empty());
    auto json = readZip(bytes).at("drawings.json");
    CHECK(json.find(R"("exploded")") != std::string::npos);
    // Both switches on, as they start: not written.
    CHECK(json.find(R"("partsList")") == std::string::npos);
    CHECK(json.find(R"("balloons")") == std::string::npos);
    auto opened = io::readBytes(bytes, "Shelf.sb");
    REQUIRE(opened.ok());
    CHECK(opened.document->drawings() == doc->drawings());

    run(*doc, "drawing.set_sheet", {{"parts_list", false}, {"balloons", false}});
    REQUIRE(io::writeBytes(*doc, bytes).empty());
    json = readZip(bytes).at("drawings.json");
    CHECK(json.find(R"("partsList": false)") != std::string::npos);
    CHECK(json.find(R"("balloons": false)") != std::string::npos);
    opened = io::readBytes(bytes, "Shelf.sb");
    REQUIRE(opened.ok());
    CHECK_FALSE(opened.document->drawings().sheets[0].partsList);
    CHECK_FALSE(opened.document->drawings().sheets[0].balloons);
    CHECK(opened.document->drawings() == doc->drawings());

    // Where the student dragged the balloons and the table.
    CHECK(json.find(R"("balloonMoves")") == std::string::npos);
    CHECK(json.find(R"("partsListAt")") == std::string::npos);
    run(*doc, "drawing.move_balloon", {{"part", std::string("Bracket")}, {"at", sketch::Point2{-30.5, 20}}});
    run(*doc, "drawing.move_parts_list", {{"at", sketch::Point2{15, 160.25}}});
    REQUIRE(io::writeBytes(*doc, bytes).empty());
    json = readZip(bytes).at("drawings.json");
    CHECK(json.find(R"("partsListAt": [)") != std::string::npos);
    opened = io::readBytes(bytes, "Shelf.sb");
    REQUIRE(opened.ok());
    const auto& sheet = opened.document->drawings().sheets[0];
    REQUIRE(sheet.balloonMoves.size() == 1);
    CHECK(sheet.balloonMoves[0].at.x == -30.5);
    REQUIRE(sheet.partsListAt);
    CHECK(sheet.partsListAt->y == 160.25);
    CHECK(opened.document->drawings() == doc->drawings());

    // A sheet for one of its parts.
    run(*doc, "drawing.add_part_sheets", {});
    REQUIRE(io::writeBytes(*doc, bytes).empty());
    json = readZip(bytes).at("drawings.json");
    CHECK(json.find(R"("part")") != std::string::npos);
    opened = io::readBytes(bytes, "Shelf.sb");
    REQUIRE(opened.ok());
    REQUIRE(opened.document->drawings().sheets.size() == 2);
    CHECK(opened.document->drawings().sheets[1].part == doc->drawings().sheets[1].part);
    CHECK_FALSE(opened.document->drawings().sheets[0].part);
    CHECK(opened.document->drawings() == doc->drawings());
}

TEST_CASE("damaged drawings say what's wrong", "[io][drawing]") {
    const auto doc = drawnPart();
    io::Bytes bytes;
    REQUIRE(io::writeBytes(*doc, bytes).empty());
    const auto good = readZip(bytes);
    const auto open = [&](const std::string& drawings) {
        auto entries = good;
        entries["drawings.json"] = drawings;
        return io::readBytes(makeZip(entries), "Bracket.sb");
    };
    for (
        const char* broken :
        {R"({"projection": "sideways", "sheets": []})", R"({"projection": "third"})",
         R"({"projection": "third", "sheets": [{"name": "Sheet 1"}]})", "not json",
         R"({"projection": "third", "sheets": [{"id": "00000000-0000-4000-8000-000000000001", "name": "Sheet 1",
              "paper": "letter", "views": [{"id": "00000000-0000-4000-8000-000000000002", "name": "Top",
              "side": "top", "from": "00000000-0000-4000-8000-000000000009"}]}]})",
         R"({"projection": "third", "sheets": [{"id": "00000000-0000-4000-8000-000000000001", "name": "Sheet 1",
              "paper": "letter", "views": [], "sizes": [{"removed": true}]}]})",
         R"({"projection": "third", "sheets": [{"id": "00000000-0000-4000-8000-000000000001", "name": "Sheet 1",
              "paper": "letter", "views": [], "sizes": [{"key": "overall/x", "out": "far"}]}]})",
         R"({"projection": "third", "sheets": [{"id": "00000000-0000-4000-8000-000000000001", "name": "Sheet 1",
              "paper": "letter", "views": [], "sizes": [{"key": "overall/x", "bend": [1]}]}]})",
         // Part cuts that aren't a list, and one without whether it's cut.
         R"({"projection": "third", "sheets": [], "partCuts": {"part": "x"}})",
         R"({"projection": "third", "sheets": [], "partCuts": [{"part": "00000000-0000-4000-8000-000000000009"}]})",
         // A section without its letter, with a cut that isn't a number, and on a base view.
         R"({"projection": "third", "sheets": [{"id": "00000000-0000-4000-8000-000000000001", "name": "Sheet 1",
              "paper": "letter", "views": [{"id": "00000000-0000-4000-8000-000000000002", "name": "Front",
              "side": "front"}, {"id": "00000000-0000-4000-8000-000000000005", "name": "Section A-A",
              "side": "top", "from": "00000000-0000-4000-8000-000000000002", "section": {"at": 5}}]}]})",
         R"({"projection": "third", "sheets": [{"id": "00000000-0000-4000-8000-000000000001", "name": "Sheet 1",
              "paper": "letter", "views": [{"id": "00000000-0000-4000-8000-000000000002", "name": "Front",
              "side": "front"}, {"id": "00000000-0000-4000-8000-000000000005", "name": "Section A-A",
              "side": "top", "from": "00000000-0000-4000-8000-000000000002",
              "section": {"at": "five", "label": "A"}}]}]})",
         R"({"projection": "third", "sheets": [{"id": "00000000-0000-4000-8000-000000000001", "name": "Sheet 1",
              "paper": "letter", "views": [{"id": "00000000-0000-4000-8000-000000000002", "name": "Front",
              "side": "front", "section": {"label": "A"}}]}]})",
         // A picked size without its kind, with an edge that can't be read, and on a view that isn't there.
         R"({"projection": "third", "sheets": [{"id": "00000000-0000-4000-8000-000000000001", "name": "Sheet 1",
              "paper": "letter", "views": [], "picked": [{"id": "00000000-0000-4000-8000-000000000003",
              "name": "Size1", "view": "00000000-0000-4000-8000-000000000002", "picks": []}]}]})",
         R"({"projection": "third", "sheets": [{"id": "00000000-0000-4000-8000-000000000001", "name": "Sheet 1",
              "paper": "letter", "views": [{"id": "00000000-0000-4000-8000-000000000002", "name": "Top",
              "side": "top"}], "picked": [{"id": "00000000-0000-4000-8000-000000000003", "name": "Size1",
              "view": "00000000-0000-4000-8000-000000000002", "kind": "radius",
              "picks": [{"body": "00000000-0000-4000-8000-000000000004", "edge": 7}]}]}]})",
         R"({"projection": "third", "sheets": [{"id": "00000000-0000-4000-8000-000000000001", "name": "Sheet 1",
              "paper": "letter", "views": [], "picked": [{"id": "00000000-0000-4000-8000-000000000003",
              "name": "Size1", "view": "00000000-0000-4000-8000-000000000002", "kind": "radius",
              "picks": [{"body": "00000000-0000-4000-8000-000000000004",
              "edge": {"kind": "edge", "name": "x"}}]}]}]})",
         // A view of an exploded view that can't be read.
         R"({"projection": "third", "sheets": [{"id": "00000000-0000-4000-8000-000000000001", "name": "Sheet 1",
              "paper": "letter", "views": [{"id": "00000000-0000-4000-8000-000000000002", "name": "Front",
              "side": "front", "exploded": "apart"}]}]})",
         // A moved balloon without where it is.
         R"({"projection": "third", "sheets": [{"id": "00000000-0000-4000-8000-000000000001", "name": "Sheet 1",
              "paper": "letter", "views": [], "balloonMoves": [{"part": "00000000-0000-4000-8000-000000000003"}]}]})",
         // Moved balloons that aren't a list.
         R"({"projection": "third", "sheets": [{"id": "00000000-0000-4000-8000-000000000001", "name": "Sheet 1",
              "paper": "letter", "views": [], "balloonMoves": 3}]})",
         // A parts list place that isn't two numbers.
         R"({"projection": "third", "sheets": [{"id": "00000000-0000-4000-8000-000000000001", "name": "Sheet 1",
              "paper": "letter", "views": [], "partsListAt": [1]}]})",
         // A sheet for a part that can't be read.
         R"({"projection": "third", "sheets": [{"id": "00000000-0000-4000-8000-000000000001", "name": "Sheet 1",
              "paper": "letter", "views": [], "part": 7}]})"}) {
        INFO(broken);
        auto r = open(broken);
        REQUIRE_FALSE(r.ok());
        CHECK(r.issues.front().code == "file.damaged");
    }
}

TEST_CASE("a schema 3 file saved by this version still opens", "[io][drawing]") {
    auto r = io::openFile(std::filesystem::path(SB_TEST_FILES_DIR) / "schema3-bracket-drawing.sb");
    REQUIRE(r.ok());
    const auto& d = r.document->drawings();
    REQUIRE(d.sheets.size() == 1);
    CHECK(d.projection == model::Projection::ThirdAngle);
    CHECK(d.sheets[0].views.size() == 4);
    CHECK(d.sheets[0].title.drawnBy == "Ana");
}
