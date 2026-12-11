#include "slide-files.h"
#include "core/clock.h"
#include "logging/debug-log.h"
#include "logging/logger.h"
#include <Arduino.h>
#include <stdio.h>
#include <string.h>

namespace {
constexpr char WHO[] = "layouts";           // the writer's name in the log
constexpr char TEMPLATES[] = "templates";   // the folder of the templates
constexpr size_t MESSAGE_BYTES = 96;
constexpr size_t LISTING_BYTES = 64;   // one line of a listing, which shows the directory opens

/// Hands what the tree finds to a file report under the file's name.
class TreeReport : public YamlTree::Report {
public:
    TreeReport(const char* file, FileReport& report) : file(file), report(report) {}

    void found(const YamlTree::Problem& p) override {
        report.found({file, uint16_t(p.line), uint16_t(p.column), p.text});
    }

private:
    const char* file;
    FileReport& report;
};

/// Drops every problem, which the slide reader writes to the debug output as well.
class Silent : public FileReport {
public:
    void found(const FileProblem&) override {}
};

/// Hands every problem on to a report and counts them.
class Counted : public FileReport {
public:
    explicit Counted(FileReport& report) : report(report) {}

    void found(const FileProblem& p) override {
        ++problems;
        report.found(p);
    }

    uint32_t problems = 0;

private:
    FileReport& report;
};
}   // namespace

SlideFiles::SlideFiles(const SlideFile* files, size_t count, const Rooms& rooms,
                       ContractOf contractOf)
    : files(files), fileCount(count), rooms(rooms), contractOf(contractOf),
      tree(rooms.entries, TREE_ENTRIES, rooms.treeText, TREE_TEXT_BYTES) {
    for (size_t i = 0; i < layoutCount(); ++i) {
        rooms.starts[i] = 0;
    }
}

/// Gets the name of the layout at @p i, a file's, a template's from the card or a slide's from the
/// card.
const char* SlideFiles::nameOf(size_t i) const {
    if (i < fileCount) {
        return files[i].name;
    }
    return i < slideSlot(0) ? cardNames[i - fileCount] : slideNames[i - slideSlot(0)];
}

/// Gets the format of the layout at @p i: after the files come the card's templates, then the
/// card's slides.
SlideReader::Format SlideFiles::formatOf(size_t i) const {
    if (i < fileCount) {
        return files[i].format;
    }
    return i < slideSlot(0) ? SlideReader::Format::TEMPLATE : SlideReader::Format::SLIDE;
}

/// Gets the place of a slide readGame() read by its name, layoutCount() where it read none.
size_t SlideFiles::cardSlideOf(const char* name) const {
    for (uint8_t s = 0; s < slideCount; ++s) {
        if (strcmp(slideNames[s], name) == 0) {
            return slideSlot(s);
        }
    }
    return layoutCount();
}

/// Gives back the places of the slides readGame() read and of the templates they asked for.
void SlideFiles::clearGame() {
    for (uint8_t s = begunCount; s < cardCount; ++s) {
        rooms.layouts[fileCount + s].clear();
        cardNames[s][0] = '\0';
    }
    cardCount = begunCount;
    cardFull = false;
    for (uint8_t s = 0; s < CARD_SLIDES; ++s) {
        rooms.layouts[slideSlot(s)].clear();
        slideNames[s][0] = '\0';
    }
    slideCount = 0;
}

/// Gets the place of a layout by its name, the count of files where there is none.
size_t SlideFiles::placeOf(const char* name) const {
    for (size_t i = 0; i < fileCount; ++i) {
        if (strcmp(files[i].name, name) == 0) {
            return i;
        }
    }
    return fileCount;
}

/// Gets the place of a template asked from the card by its name, layoutCount() where the card was
/// not asked for it.
size_t SlideFiles::slotOf(const char* name) const {
    for (uint8_t s = 0; s < cardCount; ++s) {
        if (strcmp(cardNames[s], name) == 0) {
            return fileCount + s;
        }
    }
    return layoutCount();
}

/// Moves the widgets of every layout but the one at @p skip together at the start of the room, in
/// the order they lie in, and gets the first widget past them.
uint16_t SlideFiles::pack(size_t skip) {
    SlideLayout* layouts = rooms.layouts;
    uint16_t* starts = rooms.starts;
    uint16_t end = 0;
    uint16_t floor = 0;   // the first start not moved yet
    bool any = true;
    while (any) {
        any = false;
        size_t next = layoutCount();
        for (size_t i = 0; i < layoutCount(); ++i) {
            if (i != skip && layouts[i].size() != 0 && starts[i] >= floor &&
                (next == layoutCount() || starts[i] < starts[next])) {
                next = i;
            }
        }
        if (next != layoutCount()) {
            any = true;
            floor = uint16_t(starts[next] + 1);
            // The runs below this one have moved down already, so its new start lies at or below
            // its old.
            layouts[next].moveWidgets(&rooms.widgets[end]);
            starts[next] = end;
            end = uint16_t(end + layouts[next].size());
        }
    }
    return end;
}

/// Reads a text into the layout at @p i, with @p file the name its problems carry.
///
/// While begin() reads, a game's slide that asks for a template its game does not carry has the
/// card asked for it, and then reads again.
///
/// @param held  The bytes at the start of the room for the card's files that @p yaml takes.
bool SlideFiles::read(size_t i, const char* file, const char* yaml, size_t bytes,
                      FileReport& report, size_t held) {
    Lookup lookup(*this, nameOf(i));
    if (card == nullptr || formatOf(i) != SlideReader::Format::SLIDE) {
        return readInto(i, file, yaml, bytes, report, lookup);
    }
    // The tree holds one file at a time, so the templates are read after the slide. The first read
    // finds them and drops its problems, and the second reports.
    Silent silent;
    Counted probe(silent);
    if (readInto(i, file, yaml, bytes, probe, lookup) && probe.problems == 0 &&
        lookup.wantedCount() == 0) {
        return true;
    }
    bool ok = true;
    for (uint8_t k = 0; k < lookup.wantedCount(); ++k) {
        ok = readCardTemplate(lookup.wanted(k), rooms.cardText + held, CARD_FILE_BYTES - held,
                              report) &&
             ok;
    }
    lookup.forget();
    return readInto(i, file, yaml, bytes, report, lookup) && ok;
}

/// Reads a text into the layout at @p i with the templates @p lookup finds.
///
/// The layout's earlier widgets give their room back, and the new ones take the room's free end.
bool SlideFiles::readInto(size_t i, const char* file, const char* yaml, size_t bytes,
                          FileReport& report, Lookup& lookup) {
    SlideLayout& layout = rooms.layouts[i];
    const uint16_t start = pack(i);
    const uint16_t free = uint16_t(ALL_WIDGETS - start);
    rooms.starts[i] = start;
    layout.assign(&rooms.widgets[start], free < WIDGETS ? free : WIDGETS, rooms.texts[i],
                  TEXT_BYTES, rooms.moves[i], TRANSITIONS);
    TreeReport treeReport(file, report);
    const uint32_t parseStartUs = nowUs();
    bool ok = tree.parse(yaml, bytes, treeReport, YamlTree::Names::WORDS);
    const uint32_t fillStartUs = nowUs();
    parseUs += fillStartUs - parseStartUs;
    ++parses;
    if (ok) {
        ok = SlideReader::read(tree, file, formatOf(i), layout, report, contractOf(nameOf(i)),
                               &lookup);
        tree.clear();
        fillUs += nowUs() - fillStartUs;
    } else {
        DEBUG_LOG("SlideFiles: %s does not parse\n", file);
    }
    // The layout ends its run at the widgets it holds, so the next read takes the rest.
    layout.moveWidgets(&rooms.widgets[start]);
    return ok;
}

/// Reads the file the firmware carries into the layout at @p i.
bool SlideFiles::readCarried(size_t i, FileReport& report) {
    char file[NAME_BYTES];
    snprintf(file, sizeof file, "%s.yml", files[i].name);
    return read(i, file, files[i].text, files[i].bytes, report);
}

/// Gets whether the card holds every directory above @p path, while begin() reads.
///
/// Each directory is asked for once, by the first page of its listing, which fails where the
/// directory does not open. A missing directory spares the card a miss for every file below it.
bool SlideFiles::heldOnCard(const char* path) {
    if (directories == nullptr) {
        return true;
    }
    char dir[NAME_BYTES];
    for (const char* slash = strchr(path + 1, '/'); slash != nullptr;
         slash = strchr(slash + 1, '/')) {
        const size_t length = size_t(slash - path);
        if (length >= sizeof dir) {
            return true;
        }
        memcpy(dir, path, length);
        dir[length] = '\0';
        uint8_t k = 0;
        while (k < directories->count && strcmp(directories->paths[k], dir) != 0) {
            ++k;
        }
        bool held = false;
        if (k < directories->count) {
            held = directories->held[k];
        } else {
            char line[LISTING_BYTES];
            FileRequest r;
            card->openFull(dir).list(0, line, sizeof line, r);
            while (cardWait != nullptr && r.status() == FileStatus::PENDING) {
                cardWait->waiting();
            }
            held = r.wait();
            if (directories->count < CardDirectories::MOST) {
                memcpy(directories->paths[directories->count], dir, length + 1);
                directories->held[directories->count] = held;
                ++directories->count;
            }
        }
        if (!held) {
            return false;
        }
    }
    return true;
}

/// Reads a file of the card into @p to while begin() reads, with the caller's wait.
///
/// @return  False where the card did not read the file, which the storage reports, and where the
///          card lacks a directory above it.
bool SlideFiles::fetch(const char* path, char* to, size_t capacity, FileRequest& r) {
    if (!heldOnCard(path)) {
        return false;
    }
    card->openFull(path).read(0, to, capacity, r);
    while (cardWait != nullptr && r.status() == FileStatus::PENDING) {
        cardWait->waiting();
    }
    if (!r.wait()) {
        DEBUG_LOG("SlideFiles: %s unreadable\n", path);
        return false;
    }
    return true;
}

/// Reads the layout at @p i from its file on the card, where the card holds one.
///
/// A file that is missing or rejected leaves the layout without a read file.
///
/// @param bytes  Gets the size of the file read, 0 where the card held none.
SlideFiles::CardLayout SlideFiles::readCard(size_t i, FileReport& report, size_t& bytes) {
    bytes = 0;
    const char* path = files[i].path;
    FileRequest r;
    // A card that does not read is reported by the storage, so the layout takes the firmware's
    // file without a further line.
    if (!fetch(path, rooms.cardText, CARD_FILE_BYTES, r)) {
        return CardLayout::MISSING;
    }
    if (r.fileSize() > CARD_FILE_BYTES) {
        logWarning(WHO, "%s larger than %u bytes, the firmware's layout stands", path,
                   unsigned(CARD_FILE_BYTES));
        return CardLayout::REJECTED;
    }
    if (r.bytes() == 0) {
        return CardLayout::MISSING;
    }
    Counted counted(report);
    if (!read(i, path, rooms.cardText, r.bytes(), counted, r.bytes()) || counted.problems != 0) {
        logWarning(WHO, "%s holds a mistake, the firmware's layout stands", path);
        return CardLayout::REJECTED;
    }
    logInfo(WHO, "%s takes the place of the firmware's layout", path);
    bytes = r.bytes();
    return CardLayout::READ;
}

/// Reads a game's template from the card into the next layout after the files, where the card
/// holds it.
///
/// A template the card lacks keeps its name in an empty layout, so the card is asked once.
///
/// @param name  Such as "a/templates/players-jackpot", read from /games/a/templates/
///              players-jackpot.yml.
/// @param to    The room the file is read into, which no file being read takes.
/// @return      False where the file holds a mistake, which leaves the layout empty.
bool SlideFiles::readCardTemplate(const char* name, char* to, size_t capacity, FileReport& report) {
    char path[NAME_BYTES];
    snprintf(path, sizeof path, "/games/%s.yml", name);
    if (cardCount == CARD_TEMPLATES) {
        if (!cardFull) {
            logWarning(WHO, "more than %u templates on the card, %s stays unread",
                       unsigned(CARD_TEMPLATES), path);
        }
        cardFull = true;
        return true;
    }
    const size_t slot = fileCount + cardCount;
    snprintf(cardNames[cardCount], NAME_BYTES, "%s", name);
    ++cardCount;
    FileRequest r;
    if (!fetch(path, to, capacity, r) || r.bytes() == 0) {
        return true;
    }
    if (r.fileSize() > capacity) {
        logWarning(WHO, "%s larger than %u bytes, the firmware's template stands", path,
                   unsigned(capacity));
        return false;
    }
    Counted counted(report);
    Lookup none(*this, name);
    if (!readInto(slot, path, to, r.bytes(), counted, none) || counted.problems != 0) {
        logWarning(WHO, "%s holds a mistake, the firmware's template stands", path);
        rooms.layouts[slot].clear();
        return false;
    }
    logInfo(WHO, "%s read for its game's slides", path);
    return true;
}

/// Reads every layout the firmware carries, once, where begin() has not read them.
void SlideFiles::loadCarried() {
    if (loaded) {
        return;
    }
    loaded = true;
    Silent silent;
    for (size_t i = 0; i < fileCount; ++i) {
        readCarried(i, silent);
    }
}

bool SlideFiles::begin(const FileSystem& from, FileReport& report, CardWait* wait) {
    loaded = true;
    card = &from;
    cardWait = wait;
    CardDirectories asked;
    directories = &asked;
    parseUs = 0;
    fillUs = 0;
    parses = 0;
    begunCount = 0;
    clearGame();
    bool ok = true;
    // NOLINTNEXTLINE(clang-analyzer-deadcode.DeadStores): only the debug build's log line reads it
    const uint32_t startedUs = nowUs();
    size_t total = 0;      // the bytes of every file read
    size_t held = 0;       // the widgets of every layout
    uint32_t cardUs = 0;   // the time the card's files took, read or missing
    for (size_t i = 0; i < fileCount; ++i) {
        size_t bytes = 0;
        const uint32_t askedUs = nowUs();
        const CardLayout found = readCard(i, report, bytes);
        cardUs += nowUs() - askedUs;
        if (found == CardLayout::REJECTED) {
            ok = false;
        }
        if (found != CardLayout::READ) {
            ok = readCarried(i, report) && ok;
            bytes = files[i].bytes;
        }
        total += bytes;
        held += rooms.layouts[i].size();
    }
    for (uint8_t s = 0; s < cardCount; ++s) {
        held += rooms.layouts[fileCount + s].size();
    }
    begunCount = cardCount;
    card = nullptr;
    cardWait = nullptr;
    directories = nullptr;
    DEBUG_LOG("SlideFiles: %u layouts of %u bytes and %u of %u widgets read in %lu us\n",
              unsigned(fileCount + cardCount), unsigned(total), unsigned(held),
              unsigned(ALL_WIDGETS), static_cast<unsigned long>(nowUs() - startedUs));
    DEBUG_LOG("SlideFiles: %lu us on the card for %u directories, %lu us in %u parses, %lu us "
              "filling the widgets\n",
              static_cast<unsigned long>(cardUs), unsigned(asked.count),
              static_cast<unsigned long>(parseUs), unsigned(parses),
              static_cast<unsigned long>(fillUs));
    return ok;
}

bool SlideFiles::readGame(const FileSystem& from, const char* id, const char* const* names,
                          uint8_t count, FileReport& report, CardWait* wait) {
    loadCarried();
    clearGame();
    card = &from;
    cardWait = wait;
    bool ok = true;
    for (uint8_t k = 0; k < count; ++k) {
        char name[NAME_BYTES];
        snprintf(name, sizeof name, "%s/%s", id, names[k]);
        if (cardSlideOf(name) != layoutCount()) {
            continue;
        }
        char file[NAME_BYTES];
        snprintf(file, sizeof file, "slides/%s.yml", names[k]);
        char message[MESSAGE_BYTES];
        if (slideCount == CARD_SLIDES) {
            snprintf(message, sizeof message, "more than %u slides", unsigned(CARD_SLIDES));
            report.found(FileProblem{file, 0, 0, message});
            ok = false;
            break;
        }
        // The game's folder and the file inside it, each a name at most
        char path[2 * NAME_BYTES];
        snprintf(path, sizeof path, "/games/%s/%s", id, file);
        FileRequest r;
        // A slide the card lacks stays unread, and the game's check names the mode that wants it.
        if (!fetch(path, rooms.cardText, CARD_FILE_BYTES, r) || r.bytes() == 0) {
            continue;
        }
        if (r.fileSize() > CARD_FILE_BYTES) {
            snprintf(message, sizeof message, "larger than %u bytes", unsigned(CARD_FILE_BYTES));
            report.found(FileProblem{file, 0, 0, message});
            ok = false;
            continue;
        }
        snprintf(slideNames[slideCount], NAME_BYTES, "%s", name);
        const size_t slot = slideSlot(slideCount);
        ++slideCount;
        Counted counted(report);
        ok = read(slot, file, rooms.cardText, r.bytes(), counted, r.bytes()) &&
             counted.problems == 0 && ok;
    }
    card = nullptr;
    cardWait = nullptr;
    DEBUG_LOG("SlideFiles: %s's %u slides read from the card\n", id, unsigned(slideCount));
    return ok;
}

const SlideLayout* SlideFiles::find(const char* name) {
    loadCarried();
    size_t i = placeOf(name);
    if (i == fileCount) {
        i = cardSlideOf(name);
    }
    if (i == fileCount || i == layoutCount()) {
        DEBUG_LOG("SlideFiles::find: no layout is called %s\n", name);
        return nullptr;
    }
    return &rooms.layouts[i];
}

bool SlideFiles::replace(const char* name, const char* yaml, size_t bytes, FileReport& report) {
    const size_t i = placeOf(name);
    if (i == fileCount) {
        DEBUG_LOG("SlideFiles::replace: no layout is called %s\n", name);
        return false;
    }
    loadCarried();
    char file[NAME_BYTES];
    snprintf(file, sizeof file, "%s.yml", name);
    const bool ok = read(i, file, yaml, bytes, report);
    if (files[i].format == SlideReader::Format::TEMPLATE) {
        Silent silent;
        for (size_t s = 0; s < fileCount; ++s) {
            if (files[s].format == SlideReader::Format::SLIDE) {
                readCarried(s, silent);
            }
        }
    }
    // A view fills its widgets without a check, so a text that lacks one leaves the carried file.
    const SlideReader::Contract* contract = contractOf(name);
    if (contract != nullptr && !SlideReader::meets(rooms.layouts[i], *contract)) {
        Silent silent;
        readCarried(i, silent);
    }
    return ok;
}

const SlideLayout* SlideFiles::Lookup::find(const char* name) {
    // A game's layout is called "<id>/<file>", so the game's templates are called
    // "<id>/templates/<name>".
    const char* slash = strchr(layout, '/');
    char path[NAME_BYTES];
    const size_t id = slash != nullptr ? size_t(slash - layout) : 0;
    if (id != 0 && (id != strlen(TEMPLATES) || strncmp(layout, TEMPLATES, id) != 0)) {
        snprintf(path, sizeof path, "%.*s/%s/%s", int(id), layout, TEMPLATES, name);
        size_t i = files.placeOf(path);
        if (i == files.fileCount) {
            // The firmware carries no such template of the game, so the card's stands in its place.
            i = files.slotOf(path);
            if (i == files.layoutCount() && files.card != nullptr) {
                want(path);
            }
        }
        if (i < files.layoutCount() && files.rooms.layouts[i].size() != 0) {
            return &files.rooms.layouts[i];
        }
    }
    snprintf(path, sizeof path, "%s/%s", TEMPLATES, name);
    const size_t i = files.placeOf(path);
    if (i < files.fileCount && files.rooms.layouts[i].size() != 0) {
        return &files.rooms.layouts[i];
    }
    return nullptr;
}

/// Notes a template the card is asked for once the slide is read.
void SlideFiles::Lookup::want(const char* name) {
    for (uint8_t k = 0; k < count; ++k) {
        if (strcmp(names[k], name) == 0) {
            return;
        }
    }
    if (count < WANTED) {
        snprintf(names[count], NAME_BYTES, "%s", name);
        ++count;
    }
}

const char* SlideFiles::name(size_t i) const {
    return i < fileCount ? files[i].name : nullptr;
}

const char* SlideFiles::text(size_t i, size_t& bytes) const {
    bytes = i < fileCount ? files[i].bytes : 0;
    return i < fileCount ? files[i].text : nullptr;
}
