// The machine's settings, read from the YAML file /config.yml on the SD card, so a setting changes
// on a computer without a new firmware. A part reads its setting by its key with its default and
// its range. A missing or broken file leaves every setting at its default. Any other mistake costs
// only its entry. A value out of its range is held at the nearer end. Changed settings are written
// back into the file.
//
// The keys are generated from components/config.schema.json into components/config-keys.h. The
// file's tree comes from components/yaml-tree.h.
//
// Design: docs/firmware/components/config.md.
#pragma once
#include "components/config-keys.h"
#include "components/file-system.h"
#include "components/yaml-tree.h"
#include <mutex>
#include <optional>
#include <stddef.h>
#include <stdint.h>

class Config {
public:
    static constexpr const char* PATH = "/config.yml";   // config.md: the file
    static constexpr size_t FILE_BYTES = 8192;           // config.md: the largest file
    static constexpr uint16_t ENTRIES = 512;             // config.md: the entries the tree holds
    static constexpr double VALUE_LIMIT = 1e12;          // config.md: set() takes less in magnitude
    static constexpr const char* LOG_NAME = "config";    // the writer's name in the log

    /// Where the settings came from at begin(): the file, or the defaults for a file that was
    /// missing or empty, or for one that was rejected as broken.
    enum class Source : uint8_t { FILE, MISSING, REJECTED };

    /// Creates an empty tree, in which every setting takes its default.
    ///
    /// @param files      Gives the file on the card.
    /// @param path       The file's full path on the card.
    /// @param rules      The keys and values the file may hold.
    /// @param ruleCount  How many rules @p rules holds.
    explicit Config(FileSystem& files, const char* path = PATH,
                    const ConfigRule* rules = CONFIG_SCHEMA_RULES,
                    size_t ruleCount = sizeof CONFIG_SCHEMA_RULES / sizeof CONFIG_SCHEMA_RULES[0])
        : files(files), path(path), rules(rules), ruleCount(ruleCount),
          tree(entries, ENTRIES + 1, treeText, sizeof treeText) {}

    Config(const Config&) = delete;
    Config& operator=(const Config&) = delete;

    /// Reads the file into the tree.
    ///
    /// A file that is missing, empty, unreadable, larger than FILE_BYTES or broken leaves the tree
    /// empty, so every setting takes its default. A file counts as broken where rejects() holds
    /// for a problem of the parser. Any other mistake costs only its entry. An unknown key is
    /// skipped. A refused value takes its default. Each kind of mistake writes one line to the log.
    ///
    /// @note  It waits for the card. libyaml takes its input buffers from the heap and gives them
    ///        back before it returns. The main task calls it once at start-up, right after the
    ///        logger's begin().
    void begin();

    /// Gets where the settings came from at begin(), MISSING before it.
    Source source() const { return from; }

    /// Gets how many warnings begin() wrote into the log, 0 before it.
    uint16_t warnings() const { return warningCount; }

    /// Gets whether a problem of the parser rejects the whole file: a broken file and a name that
    /// stands twice in a section.
    static bool rejects(const YamlTree::Problem& p) { return p.broken || p.duplicate; }

    /// Gets the number under a key, held inside a range, or a default.
    ///
    /// The default comes where the key is missing, where it holds ~, null or nothing, and where
    /// it holds no number. A missing key, a value that is no number and a value outside the range
    /// each write a line to the log.
    ///
    /// @param key       The names from the file's top down, joined by dots, such as
    ///                  "servo.start_deg". A list's entries are named 0, 1 and on, as in
    ///                  "ir.channels.0.order".
    /// @param fallback  The setting's default.
    /// @param min       The least value it gets. A smaller value counts as @p min.
    /// @param max       The largest value it gets. A larger value counts as @p max.
    /// @note            Any task, never an interrupt. It waits while another task reads or writes
    ///                  the tree.
    double get(const char* key, double fallback, double min, double max) const;

    /// Gets the number under a key that has no default, held inside a range.
    ///
    /// A value that is no number and a value outside the range each write a line to the log.
    ///
    /// @param key  The key, as for the get() with a default.
    /// @param min  The least value it gets. A smaller value counts as @p min.
    /// @param max  The largest value it gets. A larger value counts as @p max.
    /// @return     No value where the key is missing, holds ~, null or nothing, or holds no number.
    /// @note       Any task, never an interrupt. It waits while another task reads or writes the
    ///             tree.
    std::optional<double> get(const char* key, double min, double max) const;

    /// Gets whether the switch under a key is on, or a default.
    ///
    /// The file writes a switch as true or false, in any case.
    /// The default comes where the key is missing, where it holds ~, null or nothing, and where it
    /// holds anything else. A missing key and a value that is no switch each write a line to the
    /// log.
    ///
    /// @param key       The key, as for the get() of a number.
    /// @param fallback  The switch's default.
    /// @note            Any task, never an interrupt. It waits while another task reads or writes
    ///                  the tree.
    bool get(const char* key, bool fallback) const;

    /// Gets how many entries the section or the list under a key holds.
    ///
    /// @param key  The key, as for get().
    /// @return     0 where the key is missing or holds a value.
    /// @note       Any task, never an interrupt. It waits as get() does.
    uint16_t count(const char* key) const;

    /// Copies the name of an entry of the section under a key, in the file's order.
    ///
    /// @param key   The key, as for get().
    /// @param i     The entry's place in the section, counted from 0.
    /// @param out   Takes the name with its end.
    /// @param room  The size of @p out.
    /// @return      False where the key holds no section, where @p i lies past its last entry
    ///              and where the name does not fit @p room.
    /// @note        Any task, never an interrupt. It waits as get() does.
    bool name(const char* key, uint16_t i, char* out, size_t room) const;

    /// Copies the text under a key as the file holds it, such as a name or a letter.
    ///
    /// A text that does not fit @p room writes a line to the log.
    ///
    /// @param key   The key, as for get().
    /// @param out   Takes the text with its end, and the empty text where it gives false.
    /// @param room  The size of @p out.
    /// @return      False where the key is missing, holds a section, a list, ~, null or
    ///              nothing, and where the text does not fit.
    /// @note        Any task, never an interrupt. It waits as get() does.
    bool text(const char* key, char* out, size_t room) const;

    /// Sets the number under a key, creating the sections and the lists above it.
    ///
    /// A missing name becomes a list where the name after it is a number. Otherwise it becomes a
    /// section.
    /// A list grows by one entry at its end, so a new entry's number equals the list's count. The
    /// value keeps six decimal places. Only a known numeric key and a value of its type and range
    /// are accepted, and a list's entry takes the rule written with # for every entry. The next
    /// save() writes it into the file.
    ///
    /// @param key    The key, as for get().
    /// @param value  Lies below VALUE_LIMIT in magnitude.
    /// @return       False where @p value lies outside VALUE_LIMIT or the schema's range, has the
    ///               wrong schema type, or where the key is unknown, names a section or a list,
    ///               where a name of the key holds a value, where a list's entry lies past its
    ///               end, where the key passes more names than a tree has levels, and where the
    ///               tree has no room for what is missing. The tree then stays as it was.
    /// @note         Any task, never an interrupt. It waits as get() does.
    bool set(const char* key, double value);

    /// Sets a switch under a key, as set() sets a number.
    ///
    /// @param key  The key, as for get(). Only a known switch of the schema is accepted.
    /// @param on   Writes true or false.
    /// @return     False where the key is no switch of the schema, and where the tree has no room
    ///             for what is missing. The tree then stays as it was.
    /// @note       Any task, never an interrupt. It waits as get() does.
    bool setSwitch(const char* key, bool on);

    /// Removes the entry under a key with everything under it.
    ///
    /// An entry removed from a list moves the entries after it down by one number. A missing key
    /// changes nothing. The next save() writes the file without the entry.
    ///
    /// @param key  The key, as for get().
    /// @note       Any task, never an interrupt. It waits as get() does.
    void remove(const char* key);

    /// Starts writing the whole tree as the file and returns.
    ///
    /// The file then holds every entry of the tree, those no part reads included. Comments in the
    /// file are lost.
    ///
    /// @return  False while the previous save is still being written, and where the tree's text
    ///          takes more than FILE_BYTES. The file then stays as it was.
    /// @note    Any task, never an interrupt. It waits as get() does, never for the card.
    bool save();

    /// Writes the whole tree as the text save() writes into the file.
    ///
    /// A config that took every default, from a missing or a rejected file, writes no entry.
    ///
    /// @param out    Takes the text, without a 0 byte.
    /// @param room   The size of @p out.
    /// @param bytes  Set to the characters written.
    /// @return       False where the text takes more than @p room. @p out then holds no whole
    ///               text.
    /// @note         Any task, never an interrupt. It waits as get() does, never for the card.
    bool write(char* out, size_t room, size_t& bytes) const;

    /// Gets how the last save stands: IDLE before the first, PENDING while it is being written,
    /// then SUCCEEDED or FAILED.
    FileStatus saveStatus() const { return saving.status(); }

private:
    static constexpr size_t TEXT_BYTES = 8192;       // config.md: the names and the values together
    static constexpr size_t CACHE_LINE_BYTES = 32;   // the processor's cache line

    /// Gets the entry under a key, adding what set() adds.
    ///
    /// @param textBytes  The characters of the value the entry is to take, with its 0 byte.
    /// @return           NONE where set() refuses the key.
    YamlTree::Id make(const char* key, size_t textBytes);

    /// Gets the value under a key's entry as a number held inside a range, as get() does.
    ///
    /// @param key       The key, for the log.
    /// @param at        The key's entry, NONE where there is none.
    /// @param fallback  Where it points to a value, that value is written into the log where the
    ///                  entry holds no number.
    /// @return          No value where the entry is missing, unset or holds no number.
    std::optional<double> number(const char* key, YamlTree::Id at, const double* fallback,
                                 double min, double max) const;

    /// Checks the parsed tree against the rules, as begin() describes.
    ///
    /// @return  The warnings it wrote into the log.
    uint16_t checkSchema();

    /// Puts a value the rules refuse at its default.
    ///
    /// An entry of a list stays empty, so the entries after it keep their numbers.
    void refuse(YamlTree::Id id);

    FileSystem& files;
    Source from = Source::MISSING;
    uint16_t warningCount = 0;   // the warnings begin() wrote
    const char* const path;
    const ConfigRule* const rules;
    const size_t ruleCount;
    mutable std::mutex mutex;               // guards the tree, buffer and saving
    YamlTree::Entry entries[ENTRIES + 1];   // the tree's entries, its top included
    char treeText[TEXT_BYTES];              // the tree's names and values
    YamlTree tree;
    /// The file's text, which begin() reads and save() writes.
    alignas(CACHE_LINE_BYTES) char buffer[FILE_BYTES];
    FileRequest saving;   // the write save() started last
};
