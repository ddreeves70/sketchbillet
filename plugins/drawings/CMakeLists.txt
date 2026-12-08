# sb.drawings: the Drawing panel, a design's drawing sheets drawn as they print,
# next to the 3D view, and the Drawing toolbar tab (new sheets and views, export
# as PDF or DXF). Built only with the desktop app.
sb_add_library(sb_plugin_drawings
  SOURCES
    DrawingsPlugin.cpp
    SheetCanvas.cpp
    SheetPainter.cpp
    SheetSide.cpp
  DEPS
    sb::ui
    sb::plugin
    sb::model
    sb::io
    Qt6::PrintSupport
)
sb_embed_files(sb_plugin_drawings HEADER DrawingsIcons.h NAMESPACE sb::icons::drawings
  FILES icons/sheet.svg icons/iso_view.svg icons/delete_view.svg icons/export_drawing.svg icons/print.svg icons/arrange_sizes.svg icons/add_size.svg icons/add_section.svg)
