// SlideFiles holds the layouts of the host's views, the slides of the built-in games and the
// templates of the games' controls, which the firmware carries as their YAML files unchanged. It
// reads them at the start through the slide reader, so a view or a game builds its widgets from
// its file and fills the widgets the file names. A file of the same name on the card takes the
// place of the one the firmware carries, so a layout changes without a new firmware. A game's
// template takes the place of the firmware's template of the same name in that game's slides, and a
// game's slide reads a template the firmware does not carry from the game's folder on the card. The
// slides of a game the firmware does not carry come from the card, for one game at a time. A
// view's layout always holds every widget the view needs, so the view fills them without a check.
// The layouts share one room for their widgets, from which each takes as many as its file holds.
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
    // Such as "notice-view", "free-play/play" for a game's slide, "templates/players" for a
    // template and "free-play/templates/players" for a game's template.
    const char* name;
    const char* path;   // the file on the card that takes its place
    const char* text;
    size_t bytes;
    SlideReader::Format format;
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
    static constexpr uint8_t CARD_TEMPLATES = 8;   // a decision: the games' templates on the card
    static constexpr uint8_t CARD_SLIDES = 8;      // a decision: the slides of one game on the card
    /// The layouts the card adds to the files the firmware carries.
    static constexpr uint8_t CARD_LAYOUTS = CARD_TEMPLATES + CARD_SLIDES;

    /// Gets what a layout's view needs of its file, nullptr for a layout no view takes.
    using ContractOf = const SlideReader::Contract* (*)(const char* name);

    /// The rooms the layouts are read into, one of each per layout where it says so.
    ///
    /// The layouts are the files the firmware carries, CARD_TEMPLATES further templates that the
    /// games' folders on the card hold and CARD_SLIDES slides of a game on the card. The layouts
    /// need RAM1, since their constructors have to run at the start. Every other room may lie in
    /// the PSRAM.
    struct Rooms {
        SlideLayout* layouts;                    // one per layout
        uint16_t* starts;                        // one per layout
        char (*texts)[TEXT_BYTES];               // one per layout
        SlideTransition (*moves)[TRANSITIONS];   // one per layout
        SlideWidget* widgets;                    // ALL_WIDGETS
        YamlTree::Entry* entries;                // TREE_ENTRIES
        char* treeText;                          // TREE_TEXT_BYTES
        char* cardText;                          // CARD_FILE_BYTES
    };

    /// Takes the files and the rooms, and reads nothing yet.
    ///
    /// @param files       The files the firmware carries, which stay in place.
    /// @param count       How many files @p files holds.
    /// @param rooms       The rooms, which stay in place and which no other object uses. Its rooms
    ///                    of one per layout hold @p count + CARD_LAYOUTS each.
    /// @param contractOf  What each file's view needs of it.
    SlideFiles(const SlideFile* files, size_t count, const Rooms& rooms, ContractOf contractOf);

    SlideFiles(const SlideFiles&) = delete;
    SlideFiles& operator=(const SlideFiles&) = delete;

    /// Reads every layout, from the card where it holds the layout's file.
    ///
    /// A view's layout reads from its path on the card, such as /views/notice-view.yml. A game's
    /// slide reads from /games/<id>/slides/<name>.yml, such as /games/free-play/slides/play.yml.
    /// A template reads from /templates/<name>.yml, and a game's from
    /// /games/<id>/templates/<name>.yml. A game's slide takes a control's template from the game's
    /// templates first and from the firmware's after, so the templates come before the slides in
    /// the files. A game's slide reads a template its game does not carry from
    /// /games/<id>/templates/<name>.yml, ahead of the firmware's, up to CARD_TEMPLATES of them.
    /// Each layout reads from the file the firmware carries where the card holds no such file. A
    /// file on the card with a mistake, one larger than CARD_FILE_BYTES and one the card cannot
    /// read leave the layout the firmware carries, with a warning in the log. A view's file that
    /// lacks a widget the view needs, that leaves an action of the view without a widget or that
    /// names an action the view lacks holds a mistake. A template on the card with a mistake leaves
    /// the firmware's template. Each mistake of a file goes to @p report with the file's path, its
    /// line and its column. A later call reads every layout again. The card is asked once for each
    /// directory above the files, and a file below a directory the card lacks is not asked for.
    ///
    /// @param files  The file system the card's files come from.
    /// @param wait   Runs while a file waits for the card. Without it, each read waits as
    ///               FileRequest::wait() does.
    /// @return       False where a file holds a mistake, on the card or in the firmware.
    /// @note         Call it at the start, from a task other than the storage task, since it
    ///               waits for the card. libyaml takes its buffers from the heap during the call.
    bool begin(const FileSystem& files, FileReport& report, CardWait* wait = nullptr);

    /// Reads the slides of a game the firmware does not carry from the card, in place of the
    /// slides and the templates of the game read before.
    ///
    /// Each slide reads from /games/<id>/slides/<name>.yml and takes its templates as a slide the
    /// firmware carries does, those of the game's folder on the card included. A slide the card
    /// lacks stays unread, so find() gives none for it. A slide past CARD_SLIDES, a file larger
    /// than CARD_FILE_BYTES and a file with a mistake go to @p report with the file inside the
    /// game's folder, such as slides/jackpot.yml.
    ///
    /// @param id     The game's folder, such as "star-hunt".
    /// @param names  The slides' file names without .yml, such as "jackpot". A name may stand
    ///               twice.
    /// @param wait   Runs while a file waits for the card. Without it, each read waits as
    ///               FileRequest::wait() does.
    /// @return       False where a slide holds a mistake or finds no room.
    /// @note         The main loop calls it while no game of the card runs, since it waits for the
    ///               card. libyaml takes its buffers from the heap during the call.
    bool readGame(const FileSystem& files, const char* id, const char* const* names, uint8_t count,
                  FileReport& report, CardWait* wait = nullptr);

    /// Gets the layout of a view by its file's name.
    ///
    /// Before begin() the layouts the firmware carries are read now, with every mistake written
    /// to the debug output.
    ///
    /// @param name  The file's name without .yml, such as "notice-view". A game's slide joins the
    ///              game's id and the file's name, such as "free-play/play".
    /// @return      nullptr where the firmware carries no such file and readGame() read none.
    const SlideLayout* find(const char* name);

    /// Reads a layout from a text in place of the one the firmware carries, until the next call.
    ///
    /// @param name   The file's name without .yml, such as "notice-view".
    /// @param yaml   The file's text, which the layouts keep nothing of.
    /// @return       False where no file has @p name, where the text is no valid YAML or where it
    ///               holds a mistake, which begin() names. The layout holds what of the text was
    ///               right, and the file the firmware carries where the text lacks a widget the
    ///               view needs. A template read anew reads every game's slide the firmware
    ///               carries anew, since a slide holds copies of its templates' widgets. A slide
    ///               finds the templates begin() read from the card, and reads none.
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

    static constexpr size_t NAME_BYTES = 64;   // a decision: a layout's path on the card

    class Lookup;

    /// The directories of the card that begin() has asked for, each with whether the card holds
    /// it.
    struct CardDirectories {
        static constexpr uint8_t MOST = 16;   // a decision: more than the layouts' folders
        char paths[MOST][NAME_BYTES];
        bool held[MOST];
        uint8_t count = 0;
    };

    size_t layoutCount() const { return fileCount + CARD_LAYOUTS; }
    size_t slideSlot(uint8_t s) const { return fileCount + CARD_TEMPLATES + s; }
    size_t cardSlideOf(const char* name) const;
    void clearGame();
    const char* nameOf(size_t i) const;
    SlideReader::Format formatOf(size_t i) const;
    size_t placeOf(const char* name) const;
    size_t slotOf(const char* name) const;
    uint16_t pack(size_t skip);
    bool read(size_t i, const char* file, const char* yaml, size_t bytes, FileReport& report,
              size_t held = 0);
    bool readInto(size_t i, const char* file, const char* yaml, size_t bytes, FileReport& report,
                  Lookup& lookup);
    bool readCarried(size_t i, FileReport& report);
    bool heldOnCard(const char* path);
    bool fetch(const char* path, char* to, size_t capacity, FileRequest& r);
    CardLayout readCard(size_t i, FileReport& report, size_t& bytes);
    bool readCardTemplate(const char* name, char* to, size_t capacity, FileReport& report);
    void loadCarried();

    /// Finds the templates of the layout being read: the game's first, then the firmware's.
    ///
    /// While begin() reads, it notes the templates a game's slide asks for that the game does not
    /// carry and the card has not been asked for yet.
    class Lookup : public SlideReader::Templates {
    public:
        static constexpr uint8_t WANTED = 4;   // a decision: one slide's templates on the card

        Lookup(SlideFiles& files, const char* layout) : files(files), layout(layout) {}
        const SlideLayout* find(const char* name) override;

        uint8_t wantedCount() const { return count; }
        const char* wanted(uint8_t i) const { return names[i]; }
        void forget() { count = 0; }

    private:
        void want(const char* name);

        SlideFiles& files;
        const char* layout;   // the name of the layout being read
        char names[WANTED][NAME_BYTES];
        uint8_t count = 0;
    };

    const SlideFile* files;
    size_t fileCount;
    Rooms rooms;
    ContractOf contractOf;
    YamlTree tree;
    bool loaded = false;   // the layouts hold a read file each
    // The names of the templates asked from the card, such as "a/templates/players-jackpot", in
    // the order of their layouts after the files. A template the card lacks keeps its name and
    // holds no widget.
    char cardNames[CARD_TEMPLATES][NAME_BYTES] = {};
    uint8_t cardCount = 0;
    uint8_t begunCount = 0;   // the templates begin() asked the card for, for the firmware's games
    // The slides readGame() read, such as "star-hunt/jackpot", in the order of their layouts after
    // the templates
    char slideNames[CARD_SLIDES][NAME_BYTES] = {};
    uint8_t slideCount = 0;
    bool cardFull = false;              // a template found no layout left, which the log names
    const FileSystem* card = nullptr;   // the card while begin() reads
    CardWait* cardWait = nullptr;       // the caller's wait while begin() reads
    CardDirectories* directories = nullptr;   // the card's directories while begin() reads
    // The time begin() spent parsing the files and filling the widgets, and the parses it ran,
    // which its debug line gives.
    uint32_t parseUs = 0;
    uint32_t fillUs = 0;
    uint16_t parses = 0;
};
