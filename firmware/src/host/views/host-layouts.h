// HostLayouts holds the layouts of the host's views, which the firmware carries as their YAML files
// unchanged. It reads them at the start through the slide reader, so a view builds its widgets from
// its file and fills the widgets the file names.
//
// Design: docs/firmware/game-files.md, Screen.
#pragma once
#include "components/file-report.h"
#include "components/slide.h"
#include <stddef.h>
#include <stdint.h>

class HostLayouts {
public:
    static constexpr uint16_t WIDGETS = 96;          // Slide::WIDGETS, the widgets of one build
    static constexpr size_t TEXT_BYTES = 2048;       // a decision: one layout's names and texts
    static constexpr uint16_t TREE_ENTRIES = 1024;   // a decision: the entries of one file
    static constexpr size_t TREE_TEXT_BYTES = 16384;

    /// Reads every layout the firmware carries.
    ///
    /// Each mistake of a file goes to @p report with the file, its line and its column. The rest
    /// of the file reads. A layout reads once, so a later call changes nothing.
    ///
    /// @return  False where a file holds a mistake.
    /// @note    Call it at the start. libyaml takes its buffers from the heap during the call.
    static bool begin(FileReport& report);

    /// Gets the layout of a view by its file's name.
    ///
    /// A layout not read yet is read now, with every mistake written to the debug output.
    ///
    /// @param name  The file's name without .yml, such as "notice-view".
    /// @return      nullptr where the firmware carries no such file.
    static SlideLayout* find(const char* name);

    /// Reads a layout from a text in place of the one the firmware carries, until the next call.
    ///
    /// @param name   The file's name without .yml, such as "notice-view".
    /// @param yaml   The file's text, which the layouts keep nothing of.
    /// @return       False where no file has @p name, where the text is no valid YAML or where it
    ///               holds a mistake. The layout holds what of the text was right.
    static bool replace(const char* name, const char* yaml, size_t bytes, FileReport& report);

    /// Gets how many layouts the firmware carries.
    static size_t count();

    /// Gets the name of a layout by its place, nullptr past the last.
    static const char* name(size_t i);

    /// Gets the text of a layout the firmware carries by its place, nullptr past the last.
    ///
    /// @param bytes  Takes the text's length.
    static const char* text(size_t i, size_t& bytes);
};
