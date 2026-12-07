// SlideFiles holds the layouts of the host's views and the slides of the built-in games, which the
// firmware carries as their YAML files unchanged. It reads them at the start through the slide
// reader, so a view or a game builds its widgets from its file and fills the widgets the file
// names. A file of the same name on the card takes the place of the one the firmware carries, so a
// layout changes without a new firmware. A view's layout always holds every widget the view needs,
// so the view fills them without a check. The layouts share one room for their widgets, from which
// each takes as many as its file holds.
//
// Design: docs/firmware/game-files.md, Screen.
#pragma once
#include "components/file-report.h"
#include "components/file-system.h"
#include "components/slide-reader.h"
#include "components/slide.h"
#include "components/yaml-tree.h"
#include <stddef.h>
#include <stdint.h>

/// A layout's file, which the firmware carries unchanged.
struct SlideFile {
    const char* name;   // such as "notice-view", or "free-play/play" for a game's slide
    const char* path;   // the file on the card that takes its place
    const char* text;
    size_t bytes;
    bool slide;   // a game's slide, which takes a slide's widgets and keys alone
};

/// What a caller does while a layout waits for the card.
class CardWait {
public:
    /// Runs again and again while a layout's file is read from the card, until the read ends.
    ///
    /// @note  It lets the storage task run, such as by waiting a tick, since the read goes on
    ///        there.
    virtual void waiting() = 0;

protected:
    ~CardWait() = default;
};

class SlideFiles {
public:
    static constexpr uint16_t WIDGETS = 96;          // a decision: one layout's widgets
    static constexpr uint16_t ALL_WIDGETS = 512;     // a decision: the widgets of every layout
    static constexpr size_t TEXT_BYTES = 2048;       // a decision: one layout's names and texts
    static constexpr uint8_t TRANSITIONS = 12;       // a decision: one layout's transitions
    static constexpr uint16_t TREE_ENTRIES = 1024;   // a decision: the entries of one file
    static constexpr size_t TREE_TEXT_BYTES = 16384;
    static constexpr size_t CARD_FILE_BYTES = 16384;   // a decision: the largest file on the card

    /// Gets what a layout's view needs of its file, nullptr for a layout no view takes.
    using ContractOf = const SlideReader::Contract* (*)(const char* name);

    /// The rooms the layouts are read into, one of each per file where it says so.
    ///
    /// The layouts need RAM1, since their constructors have to run at the start. Every other room
    /// may lie in the PSRAM.
    struct Rooms {
        SlideLayout* layouts;                    // one per file
        uint16_t* starts;                        // one per file
        char (*texts)[TEXT_BYTES];               // one per file
        SlideTransition (*moves)[TRANSITIONS];   // one per file
        SlideWidget* widgets;                    // ALL_WIDGETS
        YamlTree::Entry* entries;                // TREE_ENTRIES
        char* treeText;                          // TREE_TEXT_BYTES
        char* cardText;                          // CARD_FILE_BYTES
    };

    /// Takes the files and the rooms, and reads nothing yet.
    ///
    /// @param files       The files the firmware carries, which stay in place.
    /// @param count       How many files @p files holds.
    /// @param rooms       The rooms, which stay in place and which no other object uses.
    /// @param contractOf  What each file's view needs of it.
    SlideFiles(const SlideFile* files, size_t count, const Rooms& rooms, ContractOf contractOf);

    SlideFiles(const SlideFiles&) = delete;
    SlideFiles& operator=(const SlideFiles&) = delete;

    /// Reads every layout, from the card where it holds the layout's file.
    ///
    /// A view's layout reads from its path on the card, such as /views/notice-view.yml. A game's
    /// slide reads from /games/<id>/slides/<name>.yml, such as /games/free-play/slides/play.yml.
    /// Each reads from the file the firmware carries where the card holds no such file. A file on
    /// the card with a mistake, one larger than CARD_FILE_BYTES and one the card cannot read leave
    /// the layout the firmware carries, with a warning in the log. A view's file that lacks a
    /// widget the view needs, that leaves an action of the view without a widget or that names an
    /// action the view lacks holds a mistake. Each mistake of a file goes to @p report with the
    /// file's path, its line and its column. A later call reads every layout again.
    ///
    /// @param files  The file system the card's files come from.
    /// @param wait   Runs while a file waits for the card. Without it, each read waits as
    ///               FileRequest::wait() does.
    /// @return       False where a file holds a mistake, on the card or in the firmware.
    /// @note         Call it at the start, from a task other than the storage task, since it
    ///               waits for the card. libyaml takes its buffers from the heap during the call.
    bool begin(const FileSystem& files, FileReport& report, CardWait* wait = nullptr);

    /// Gets the layout of a view by its file's name.
    ///
    /// Before begin() the layouts the firmware carries are read now, with every mistake written
    /// to the debug output.
    ///
    /// @param name  The file's name without .yml, such as "notice-view". A game's slide joins the
    ///              game's id and the file's name, such as "free-play/play".
    /// @return      nullptr where the firmware carries no such file.
    const SlideLayout* find(const char* name);

    /// Reads a layout from a text in place of the one the firmware carries, until the next call.
    ///
    /// @param name   The file's name without .yml, such as "notice-view".
    /// @param yaml   The file's text, which the layouts keep nothing of.
    /// @return       False where no file has @p name, where the text is no valid YAML or where it
    ///               holds a mistake, which begin() names. The layout holds what of the text was
    ///               right, and the file the firmware carries where the text lacks a widget the
    ///               view needs.
    bool replace(const char* name, const char* yaml, size_t bytes, FileReport& report);

    /// Gets how many layouts the firmware carries.
    size_t count() const { return fileCount; }

    /// Gets the name of a layout by its place, nullptr past the last.
    const char* name(size_t i) const;

    /// Gets the text of a layout the firmware carries by its place, nullptr past the last.
    ///
    /// @param bytes  Takes the text's length.
    const char* text(size_t i, size_t& bytes) const;

private:
    /// What the card held for a layout.
    enum class CardLayout : uint8_t { MISSING, READ, REJECTED };

    size_t placeOf(const char* name) const;
    uint16_t pack(size_t skip);
    bool read(size_t i, const char* file, const char* yaml, size_t bytes, FileReport& report);
    bool readCarried(size_t i, FileReport& report);
    CardLayout readCard(size_t i, const FileSystem& files, FileReport& report, CardWait* wait,
                        size_t& bytes);
    void loadCarried();

    const SlideFile* files;
    size_t fileCount;
    Rooms rooms;
    ContractOf contractOf;
    YamlTree tree;
    bool loaded = false;   // the layouts hold a read file each
};
