// HostLayouts holds the layouts of the host's views and the slides of the built-in games, which the
// firmware carries as their YAML files unchanged. It reads them at the start through the slide
// reader, so a view or a game builds its widgets from its file and fills the widgets the file
// names. A file of the same name on the card takes the place of the one the
// firmware carries, so a layout changes without a new firmware.
//
// Design: docs/firmware/game-files.md, Screen.
#pragma once
#include "components/file-report.h"
#include "components/file-system.h"
#include "components/slide.h"
#include <initializer_list>
#include <stddef.h>
#include <stdint.h>

class HostLayouts {
public:
    static constexpr uint16_t WIDGETS = 96;          // Slide::WIDGETS, the widgets of one build
    static constexpr size_t TEXT_BYTES = 2048;       // a decision: one layout's names and texts
    static constexpr uint8_t TRANSITIONS = 8;        // a decision: one layout's transitions
    static constexpr uint16_t TREE_ENTRIES = 1024;   // a decision: the entries of one file
    static constexpr size_t TREE_TEXT_BYTES = 16384;
    static constexpr size_t CARD_FILE_BYTES = 16384;   // a decision: the largest file on the card

    /// Reads every layout, from the card where it holds the layout's file.
    ///
    /// A view's layout reads from /views/<name>.yml on the card, such as /views/notice-view.yml.
    /// A game's slide reads from /games/<id>/slides/<name>.yml, such as
    /// /games/free-play/slides/play.yml. Each reads from the file the firmware carries where the
    /// card holds no such file. A file on the card with a mistake, one larger than
    /// CARD_FILE_BYTES and one the card cannot read leave the layout the firmware carries, with a
    /// warning in the log. Each mistake of a file goes to
    /// @p report with the file's path, its line and its column. A later call reads every layout
    /// again.
    ///
    /// @param files  The file system the card's files come from.
    /// @return       False where a file holds a mistake, on the card or in the firmware.
    /// @note         Call it at the start, from a task other than the storage task, since it
    ///               waits for the card. libyaml takes its buffers from the heap during the call.
    static bool begin(const FileSystem& files, FileReport& report);

    /// Gets the layout of a view by its file's name.
    ///
    /// Before begin() the layouts the firmware carries are read now, with every mistake written
    /// to the debug output.
    ///
    /// @param name  The file's name without .yml, such as "notice-view". A game's slide joins the
    ///              game's id and the file's name, such as "free-play/play".
    /// @return      nullptr where the firmware carries no such file.
    static SlideLayout* find(const char* name);

    /// Gets the layout of a view by its file's name, where it holds every widget a view fills.
    ///
    /// @param name     The file's name without .yml, such as "notice-view".
    /// @param widgets  The names of the widgets the view fills or binds.
    /// @return         nullptr where the firmware carries no such file or where the layout lacks
    ///                 one of @p widgets, with a line in the debug output.
    static SlideLayout* findWith(const char* name, std::initializer_list<const char*> widgets);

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
