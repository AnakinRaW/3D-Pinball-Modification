#include "replay-recorder.h"
#include "core/clock.h"
#include "core/event-names.h"
#include "core/json.h"
#include "logging/debug-log.h"
#include "logging/logger.h"
#include <cstddef>
#include <stdio.h>
#include <string.h>

constexpr char WHO[] = "replays";              // the writer's name in the log
constexpr char RUN_FORMAT[] = "pinball-run";   // replays.md: the format's name
constexpr unsigned RUN_VERSION = 1;            // replays.md: the format's version
constexpr size_t LINE_BYTES = 192;             // an entry with its separator, the longest one
constexpr size_t CHUNK_BYTES = 128;            // the JSON handed to the card appender at once
/// The room an entry keeps free below the file's limit for the limit record and the closing.
constexpr uint32_t CLOSING_BYTES = 2 * LINE_BYTES;
constexpr char ENTRY_INDENT[] = "    ";   // replays.md: one entry to a line
constexpr char SEPARATOR[] = ",\n";
constexpr char LETTER_HYPHEN = '-';
constexpr uint32_t DECIMAL = 10;   // the base of a number's digits

/// The phases as a replay names them, in the order of GameHost::Phase.
constexpr const char* PHASE_NAMES[] = {"stopped", "intro", "play", "post_game"};
constexpr const char* OUTCOME_NAMES[] = {"started", "completed", "failed"};
static_assert(sizeof OUTCOME_NAMES / sizeof OUTCOME_NAMES[0] ==
                  size_t(GameJournal::ModeOutcome::FAILED) + 1,
              "an outcome without a name");
static_assert(sizeof PHASE_NAMES / sizeof PHASE_NAMES[0] == size_t(GameHost::Phase::POST_GAME) + 1,
              "every phase has a name");

namespace {
/// A letter of a title in UTF-8 that a replay's name spells in plain letters.
struct Spelled {
    uint8_t second;      // the byte after 0xc3 in UTF-8
    const char* plain;   // the letters the name takes
};

/// Hands ArduinoJson its memory out of a fixed buffer. Nothing returns to the buffer before the
/// pool ends, so a document never reaches the heap.
class FixedPool : public ArduinoJson::Allocator {
public:
    FixedPool(uint8_t* buffer, size_t bytes) : buffer(buffer), bytes(bytes) {}

    void* allocate(size_t size) override {
        const size_t taken = HEAD + rounded(size);
        if (taken > bytes - used) {
            return nullptr;
        }
        uint8_t* block = buffer + used;
        memcpy(block, &size, sizeof size);
        used = used + taken;
        return block + HEAD;
    }

    void deallocate(void*) override {}

    void* reallocate(void* ptr, size_t size) override {
        if (ptr == nullptr) {
            return allocate(size);
        }
        uint8_t* block = static_cast<uint8_t*>(ptr) - HEAD;
        size_t old = 0;
        memcpy(&old, block, sizeof old);
        // The last block grows or shrinks in place.
        if (block + HEAD + rounded(old) == buffer + used) {
            const size_t start = size_t(block - buffer);
            if (HEAD + rounded(size) > bytes - start) {
                return nullptr;
            }
            memcpy(block, &size, sizeof size);
            used = start + HEAD + rounded(size);
            return ptr;
        }
        void* moved = allocate(size);
        if (moved != nullptr) {
            memcpy(moved, ptr, old < size ? old : size);
        }
        return moved;
    }

private:
    /// A block's size stands before it, and every block starts on this alignment.
    static constexpr size_t HEAD = alignof(std::max_align_t);

    static size_t rounded(size_t size) { return (size + HEAD - 1) / HEAD * HEAD; }

    uint8_t* buffer;
    size_t bytes;
    size_t used = 0;
};

/// Hands the JSON ArduinoJson writes to the card appender in chunks.
class AppenderWriter {
public:
    explicit AppenderWriter(CardAppender& appender) : appender(appender) {}

    size_t write(uint8_t c) { return write(&c, 1); }

    size_t write(const uint8_t* data, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            if (used == sizeof chunk) {
                flush();
            }
            chunk[used++] = data[i];
        }
        return n;
    }

    /// Appends what waits in the chunk.
    ///
    /// @return  False where a chunk found the buffer full.
    bool flush() {
        if (used > 0 && !appender.append(chunk, used)) {
            failed = true;
        }
        used = 0;
        return !failed;
    }

private:
    CardAppender& appender;
    uint8_t chunk[CHUNK_BYTES] = {};
    size_t used = 0;
    bool failed = false;
};
}   // namespace
constexpr uint8_t UTF8_LATIN1 = 0xc3;   // the first byte of ä, ö, ü and ß in UTF-8
constexpr Spelled SPELLED[] = {
    {0xa4, "ae"}, {0xb6, "oe"}, {0xbc, "ue"}, {0x84, "ae"},
    {0x96, "oe"}, {0x9c, "ue"}, {0x9f, "ss"},
};

/// Appends a value as JSON. A text goes in by reference, so the pool holds no copy of it.
///
/// @return  False where the pool or the buffer was too small.
template <typename T>
static bool appendJson(CardAppender& appender, uint8_t* memory, size_t bytes, const T& value) {
    FixedPool pool(memory, bytes);
    JsonDocument doc(&pool);
    if (!doc.set(value)) {
        DEBUG_LOG("ReplayRecorder: a value of the header overflows ArduinoJson's pool\n");
        return false;
    }
    AppenderWriter writer(appender);
    serializeJson(doc, writer);
    return writer.flush();
}

/// Writes a number as JSON.
///
/// @return  The characters written without the 0 byte, 0 where the number does not fit.
static size_t jsonNumber(char* out, size_t room, uint8_t* memory, size_t bytes, uint64_t value) {
    FixedPool pool(memory, bytes);
    JsonDocument doc(&pool);
    if (!doc.set(value)) {
        return 0;
    }
    const size_t n = serializeJson(doc, out, room);
    return n + 1 < room ? n : 0;
}

/// Appends a text that ends with a 0 byte as JSON.
static bool appendJsonText(CardAppender& appender, uint8_t* memory, size_t bytes,
                           const char* text) {
    // A static string keeps only its pointer in the document, which reads it up to its 0 byte.
    return appendJson(appender, memory, bytes, JsonString(text, true));
}

/// Appends literal text, such as the punctuation between the header's values.
static bool appendText(CardAppender& appender, const char* text) {
    return appender.append(text, strlen(text));
}

static bool isLetterOrDigit(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

static char lower(char c) {
    return c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c;
}

/// Spells a text as a replay's name, as ReplayRecorder::name() gives it.
///
/// @return  The characters written, 0 where the text leaves none.
static size_t spell(const char* text, char* out, size_t chars) {
    size_t n = 0;
    bool hyphenDue = false;
    for (size_t i = 0; text[i] != '\0' && n < chars; ++i) {
        const char* plain = nullptr;
        char one[2] = {};
        const uint8_t byte = uint8_t(text[i]);
        if (isLetterOrDigit(text[i])) {
            one[0] = lower(text[i]);
            plain = one;
        } else if (byte == UTF8_LATIN1 && text[i + 1] != '\0') {
            for (const Spelled& s : SPELLED) {
                if (uint8_t(text[i + 1]) == s.second) {
                    plain = s.plain;
                    i = i + 1;
                    break;
                }
            }
        }
        if (plain == nullptr) {
            hyphenDue = n > 0;
            continue;
        }
        if (hyphenDue && n < chars) {
            out[n++] = LETTER_HYPHEN;
        }
        hyphenDue = false;
        for (size_t k = 0; plain[k] != '\0' && n < chars; ++k) {
            out[n++] = plain[k];
        }
    }
    while (n > 0 && out[n - 1] == LETTER_HYPHEN) {
        n = n - 1;
    }
    out[n] = '\0';
    return n;
}

bool ReplayRecorder::name(const char* title, const char* id, char* out, size_t room) {
    if (out == nullptr || room < NAME_CHARS + 1) {
        DEBUG_LOG("ReplayRecorder::name: refused, the name takes %u bytes\n",
                  unsigned(NAME_CHARS + 1));
        return false;
    }
    if (title != nullptr && spell(title, out, NAME_CHARS) > 0) {
        return true;
    }
    if (id != nullptr && spell(id, out, NAME_CHARS) > 0) {
        return true;
    }
    DEBUG_LOG("ReplayRecorder::name: neither the title nor the id leaves a character\n");
    return false;
}

bool ReplayRecorder::number(const char* file, uint32_t& number) {
    const size_t n = strlen(file);
    const size_t extension = strlen(EXTENSION);
    // A name of one character, the hyphen, the digits and the extension.
    if (n < 1 + 1 + NUMBER_DIGITS + extension || strcmp(file + n - extension, EXTENSION) != 0) {
        return false;
    }
    const size_t first = n - extension - NUMBER_DIGITS;
    if (file[first - 1] != LETTER_HYPHEN) {
        return false;
    }
    uint32_t value = 0;
    for (size_t i = first; i < first + NUMBER_DIGITS; ++i) {
        if (file[i] < '0' || file[i] > '9') {
            return false;
        }
        value = value * DECIMAL + uint32_t(file[i] - '0');
    }
    number = value;
    return true;
}

ReplayRecorder::ReplayRecorder(StorageService& storage, uint8_t* buffer, size_t bytes,
                               char* configText, size_t configRoom, const Links& links)
    : storage(storage), appender(buffer, bytes), configText(configText), configRoom(configRoom),
      links(links) {}

void ReplayRecorder::begin() {
    startScan();
}

void ReplayRecorder::update() {
    if (active) {
        // A fresh reference keeps the count right across the clock's wrap in a quiet game.
        since(nowUs());
    }
    appender.update();
    if (scan == Scan::LISTING && listRequest.ended()) {
        const bool listedPage =
            listRequest.status() == FileStatus::SUCCEEDED && listRequest.bytes() > 0;
        if (!listedPage) {
            endScan(listRequest.status() == FileStatus::SUCCEEDED);
            return;
        }
        takePage(listRequest.bytes());
        storage.open(FOLDER).list(scanFirst, page, sizeof page, listRequest);
    } else if (scan == Scan::REMOVING && removeRequest.ended()) {
        if (removeRequest.status() != FileStatus::SUCCEEDED) {
            logWarning(WHO, "%s not removed", removing);
            pruneWanted = false;
            scan = Scan::NONE;
            if (rescan) {
                startScan();
            }
            return;
        }
        startScan();
    }
}

void ReplayRecorder::started(const Game& game, uint32_t seed, uint32_t now) {
    if (active) {
        close(since(now));
    }
    waiting = nullptr;
    if (links.enabled != nullptr && !links.enabled()) {
        return;
    }
    if (!listed) {
        // Without a running listing the card is missing, and nothing is recorded until the next
        // start.
        if (scan != Scan::LISTING) {
            DEBUG_LOG("ReplayRecorder::started: %s not recorded, no card\n", game.id());
            return;
        }
        // The number is known once the first listing has ended, which the game waits for.
        waiting = &game;
        waitingSeed = seed;
        waitingUs = now;
        waitingPhase = GameHost::Phase::STOPPED;
        waitingPhaseUs = now;
        waitingEntries = 0;
        return;
    }
    open(game, seed, now);
}

bool ReplayRecorder::open(const Game& game, uint32_t seed, uint32_t now) {
    if (next > NUMBER_MAX) {
        if (!exhausted) {
            logWarning(WHO, "every number up to %lu used, no further replay",
                       static_cast<unsigned long>(NUMBER_MAX));
            exhausted = true;
        }
        return false;
    }
    char base[NAME_CHARS + 1];
    char path[FILE_PATH_BYTES];
    if (!name(game.title(), game.id(), base, sizeof base)) {
        return false;
    }
    const int written = snprintf(path, sizeof path, "%s/%s-%06lu%s", FOLDER, base,
                                 static_cast<unsigned long>(next), EXTENSION);
    if (written < 0 || size_t(written) >= sizeof path) {
        DEBUG_LOG("ReplayRecorder::open: the path of %s is too long\n", game.id());
        return false;
    }
    // The other file is free once the appender has turned from it to the current one.
    const uint8_t other = slot ^ 1;
    if (appender.turning() || files[other].busy()) {
        DEBUG_LOG("ReplayRecorder::open: %s not recorded, the last replay still writes\n",
                  game.id());
        return false;
    }
    files[other].use(storage.openWriter(path));
    if (!appender.start(files[other])) {
        return false;
    }
    slot = other;
    memcpy(current, path, size_t(written) + 1);
    next = next + 1;
    refUs = now;
    refAt = 0;
    separated = false;
    lostCount = 0;
    active = true;
    if (!header(game, seed)) {
        logWarning(WHO, "%s has no room for its header", current);
        active = false;
        return false;
    }
    if (links.guard != nullptr) {
        links.guard(current);
    }
    if (listener != nullptr) {
        listener->opened(current, appender.fileBytes());
    }
    pruneWanted = true;
    if (scan == Scan::NONE) {
        startScan();
    } else {
        rescan = true;
    }
    return true;
}

void ReplayRecorder::openWaiting() {
    const Game& game = *waiting;
    waiting = nullptr;
    if (!open(game, waitingSeed, waitingUs)) {
        return;
    }
    lostCount = waitingEntries;
    if (waitingPhase != GameHost::Phase::STOPPED) {
        phaseRecord(waitingPhase, since(waitingPhaseUs));
    }
}

void ReplayRecorder::dispatched(const DriverEvent& e) {
    if (waiting != nullptr) {
        waitingEntries = waitingEntries + 1;
        return;
    }
    if (!active) {
        return;
    }
    const Field fields[] = {{"type", driverEventName(e.type), 0},
                            {"source", nullptr, e.source},
                            {"payload", nullptr, e.payload}};
    add(since(e.time), fields, sizeof fields / sizeof fields[0]);
}

void ReplayRecorder::entered(GameHost::Phase phase, uint32_t now) {
    if (waiting != nullptr) {
        // A game that stops before the first listing has ended leaves no replay.
        if (phase == GameHost::Phase::STOPPED) {
            waiting = nullptr;
            return;
        }
        waitingPhase = phase;
        waitingPhaseUs = now;
        return;
    }
    if (!active) {
        return;
    }
    const uint64_t at = since(now);
    phaseRecord(phase, at);
    if (phase == GameHost::Phase::STOPPED && active) {
        close(at);
    }
}

void ReplayRecorder::phaseRecord(GameHost::Phase phase, uint64_t at) {
    const Field fields[] = {{"record", "phase", 0}, {"phase", PHASE_NAMES[size_t(phase)], 0}};
    add(at, fields, sizeof fields / sizeof fields[0]);
}

void ReplayRecorder::scored(uint8_t player, int64_t score, uint32_t now) {
    if (waiting != nullptr) {
        waitingEntries = waitingEntries + 1;
        return;
    }
    if (!active) {
        return;
    }
    const Field fields[] = {
        {"record", "score", 0}, {"player", nullptr, player}, {"score", nullptr, score}};
    add(since(now), fields, sizeof fields / sizeof fields[0]);
}

void ReplayRecorder::ballStarted(uint8_t player, uint8_t ball) {
    if (waiting != nullptr) {
        waitingEntries = waitingEntries + 1;
        return;
    }
    if (!active) {
        return;
    }
    const Field fields[] = {
        {"record", "ball", 0}, {"player", nullptr, player}, {"ball", nullptr, ball}};
    add(since(nowUs()), fields, sizeof fields / sizeof fields[0]);
}

void ReplayRecorder::modeChanged(const char* mode, ModeOutcome outcome) {
    if (waiting != nullptr) {
        waitingEntries = waitingEntries + 1;
        return;
    }
    if (!active) {
        return;
    }
    const Field fields[] = {
        {"record", "mode", 0}, {"mode", mode, 0}, {"outcome", OUTCOME_NAMES[size_t(outcome)], 0}};
    add(since(nowUs()), fields, sizeof fields / sizeof fields[0]);
}

uint64_t ReplayRecorder::since(uint32_t stamp) {
    const int32_t ahead = static_cast<int32_t>(stamp - refUs);
    if (ahead >= 0) {
        refAt = refAt + uint32_t(ahead);
        refUs = stamp;
        return refAt;
    }
    // An event stamped before the last reference keeps its place behind it.
    const uint64_t back = uint64_t(-int64_t(ahead));
    return back > refAt ? 0 : refAt - back;
}

/// Writes an entry's line: the separator where an entry stands before it, the indent, the time and
/// the fields as one JSON object.
///
/// @param object  Set to where the JSON object starts in the line, behind the separator and the
///                indent.
/// @return        The line's characters without the 0 byte, 0 where the line does not fit.
template <typename Field>
static size_t entryLine(char* line, size_t room, bool separated, uint64_t at, uint8_t* memory,
                        size_t bytes, const Field* fields, size_t count, size_t& object) {
    FixedPool pool(memory, bytes);
    JsonDocument doc(&pool);
    doc[JsonString("at", true)] = at;
    for (size_t i = 0; i < count; ++i) {
        const JsonString key(fields[i].key, true);
        if (fields[i].text != nullptr) {
            doc[key] = JsonString(fields[i].text, true);
        } else {
            doc[key] = fields[i].number;
        }
    }
    if (doc.overflowed()) {
        DEBUG_LOG("ReplayRecorder: an entry overflows ArduinoJson's pool\n");
        return 0;
    }
    const int n = snprintf(line, room, "%s%s", separated ? SEPARATOR : "", ENTRY_INDENT);
    object = size_t(n);
    const size_t written = serializeJson(doc, line + n, room - size_t(n));
    // serializeJson() stops one byte before the end, so a full line did not fit.
    if (size_t(n) + written + 1 >= room) {
        DEBUG_LOG("ReplayRecorder: an entry takes more than %u bytes\n", unsigned(room));
        return 0;
    }
    return size_t(n) + written;
}

void ReplayRecorder::add(uint64_t at, const Field* fields, size_t count) {
    // A lost record goes in with the entry after it, so a full buffer that takes the short record
    // alone counts on instead of leaving a record for every entry it refuses.
    char lines[2 * LINE_BYTES];
    size_t n = 0;
    size_t lostObject = 0;
    if (lostCount > 0) {
        const Field lost[] = {{"record", "lost", 0}, {"count", nullptr, lostCount}};
        n = entryLine(lines, LINE_BYTES, separated, at, json, sizeof json, lost,
                      sizeof lost / sizeof lost[0], lostObject);
    }
    size_t object = 0;
    const size_t entry = entryLine(lines + n, LINE_BYTES, separated || n > 0, at, json, sizeof json,
                                   fields, count, object);
    if (entry == 0) {
        return;
    }
    const size_t lostBytes = n;
    n = n + entry;
    if (appender.fileBytes() + n + CLOSING_BYTES > FILE_LIMIT_BYTES) {
        const Field limit[] = {{"record", "limit", 0}};
        size_t limitObject = 0;
        const size_t m =
            entryLine(lines, LINE_BYTES, separated, at, json, sizeof json, limit, 1, limitObject);
        if (m > 0 && appender.append(lines, m)) {
            separated = true;
            tell(lines + limitObject, m - limitObject);
        }
        logWarning(WHO, "%s has reached its limit of %lu bytes", current,
                   static_cast<unsigned long>(FILE_LIMIT_BYTES));
        close(at);
        return;
    }
    if (appender.append(lines, n)) {
        separated = true;
        lostCount = 0;
        if (lostBytes > 0) {
            tell(lines + lostObject, lostBytes - lostObject);
        }
        tell(lines + lostBytes + object, entry - object);
        return;
    }
    lostCount = lostCount + 1;
    lostTotal = lostTotal + 1;
}

void ReplayRecorder::tell(const char* entry, size_t n) {
    if (listener != nullptr) {
        listener->added(entry, n);
    }
}

uint64_t ReplayRecorder::gameUs() {
    return active ? since(nowUs()) : 0;
}

bool ReplayRecorder::setup(const Game& game, char* out, size_t room, size_t& bytes) {
    bytes = 0;
    alignas(std::max_align_t) uint8_t memory[JSON_BYTES];
    FixedPool pool(memory, sizeof memory);
    JsonDocument doc(&pool);
    // The names live as long as the game, so the document refers to them in place.
    JsonObject options = doc["options"].to<JsonObject>();
    for (uint8_t i = 0; i < game.optionCount(); ++i) {
        GameOption o;
        GameChoice c;
        if (game.option(i, o) && game.choice(i, game.pick(i), c)) {
            options[JsonString(o.name, true)] = JsonString(c.name, true);
        }
    }
    JsonObject settings = doc["settings"].to<JsonObject>();
    for (uint8_t i = 0; i < game.settingCount(); ++i) {
        GameSetting s;
        if (!game.setting(i, s)) {
            continue;
        }
        const int32_t value = game.settingValue(i);
        if (s.options != nullptr && value >= s.min && value <= s.max) {
            settings[JsonString(s.name, true)] = JsonString(s.options[value], true);
        } else {
            settings[JsonString(s.name, true)] = value;
        }
    }
    if (doc.overflowed()) {
        DEBUG_LOG("ReplayRecorder::setup: %s overflows ArduinoJson's pool\n", game.id());
        return false;
    }
    const size_t n = measureJson(doc);
    if (n + 1 > room) {
        DEBUG_LOG("ReplayRecorder::setup: %s needs %u bytes\n", game.id(), unsigned(n + 1));
        return false;
    }
    bytes = serializeJson(doc, out, room);
    return true;
}

bool ReplayRecorder::header(const Game& game, uint32_t seed) {
    size_t bytes = 0;
    // The text keeps a byte for the 0 that ends it, since the config writes none and the buffer
    // holds what the last game's config left behind it.
    const size_t textRoom = configRoom > 0 ? configRoom - 1 : 0;
    if (links.config != nullptr && !links.config(configText, textRoom, bytes)) {
        logWarning(WHO, "%s holds no config, it takes more than %u bytes", current,
                   unsigned(textRoom));
        bytes = 0;
    }
    if (configRoom > 0) {
        configText[bytes] = '\0';
    }
    const char* firmware = links.firmware != nullptr ? links.firmware : "";
    return appendText(appender, "{\n  \"format\": ") &&
           appendJsonText(appender, json, sizeof json, RUN_FORMAT) &&
           appendText(appender, ",\n  \"version\": ") &&
           appendJson(appender, json, sizeof json, RUN_VERSION) &&
           appendText(appender, ",\n  \"firmware\": ") &&
           appendJsonText(appender, json, sizeof json, firmware) &&
           appendText(appender, ",\n  \"config\": ") &&
           appendJsonText(appender, json, sizeof json, configRoom > 0 ? configText : "") &&
           appendText(appender, ",\n  \"game\": ") &&
           appendJsonText(appender, json, sizeof json, game.id()) &&
           appendText(appender, ",\n  \"setup\": ") && appendSetup(game) &&
           appendText(appender, ",\n  \"seed\": ") &&
           appendJson(appender, json, sizeof json, seed) &&
           appendText(appender, ",\n  \"events\": [\n");
}

bool ReplayRecorder::appendSetup(const Game& game) {
    char text[SETUP_BYTES];
    size_t bytes = 0;
    if (!setup(game, text, sizeof text, bytes)) {
        logWarning(WHO, "%s names no setup, it takes more than %u bytes", current,
                   unsigned(sizeof text));
        // The replay still opens, with the setup of a game without options or settings.
        bytes = size_t(snprintf(text, sizeof text, "{\"options\":{},\"settings\":{}}"));
    }
    return appender.append(text, bytes);
}

void ReplayRecorder::close(uint64_t at) {
    char length[LINE_BYTES];
    char line[LINE_BYTES];
    const bool written = jsonNumber(length, sizeof length, json, sizeof json, at) > 0;
    const int n = snprintf(line, sizeof line, "\n  ],\n  \"lengthUs\": %s\n}\n", length);
    if (!written || !appender.append(line, size_t(n))) {
        lostTotal = lostTotal + 1;
        logWarning(WHO, "%s has no room for its closing lines", current);
    }
    if (lostCount > 0) {
        logWarning(WHO, "%s lost %lu entries", current, static_cast<unsigned long>(lostCount));
    }
    appender.flush();
    active = false;
    if (links.guard != nullptr) {
        links.guard(nullptr);
    }
    if (listener != nullptr) {
        listener->closed(at);
    }
}

void ReplayRecorder::startScan() {
    scanFirst = 0;
    scanCount = 0;
    scanHighest = 0;
    scanLowest = 0;
    lowestName[0] = '\0';
    rescan = false;
    scan = Scan::LISTING;
    storage.open(FOLDER).list(0, page, sizeof page, listRequest);
}

void ReplayRecorder::takePage(size_t bytes) {
    // The file being written stands after the folder and its slash in the current path.
    const char* written = active ? current + strlen(FOLDER) + 1 : "";
    size_t start = 0;
    while (start < bytes) {
        const char* line = page + start;
        const char* end = static_cast<const char*>(memchr(line, '\n', bytes - start));
        if (end == nullptr) {
            break;
        }
        start = size_t(end - page) + 1;
        scanFirst = scanFirst + 1;
        // A line reads "F 4096 name": the kind, the size and the name.
        if (end - line < 2 || line[0] != 'F') {
            continue;
        }
        const char* space = static_cast<const char*>(memchr(line + 2, ' ', size_t(end - line - 2)));
        if (space == nullptr) {
            continue;
        }
        char file[FILE_NAME_BYTES];
        const size_t length = size_t(end - space - 1);
        if (length >= sizeof file) {
            continue;
        }
        memcpy(file, space + 1, length);
        file[length] = '\0';
        uint32_t n = 0;
        if (!number(file, n)) {
            continue;
        }
        if (n > scanHighest) {
            scanHighest = n;
        }
        if (strcmp(file, written) == 0) {
            continue;
        }
        scanCount = scanCount + 1;
        if (scanLowest == 0 || n < scanLowest) {
            scanLowest = n;
            memcpy(lowestName, file, length + 1);
        }
    }
}

void ReplayRecorder::endScan(bool succeeded) {
    if (!listed) {
        // A folder the card lacks lists as failed. A card that is missing or failed records
        // nothing until the next start, so no number starts over on it.
        if (!succeeded && (!storage.mounted() || storage.failedCard())) {
            logWarning(WHO, "no card, no replays until the next start");
            waiting = nullptr;
            scan = Scan::NONE;
            return;
        }
        listed = true;
        if (waiting != nullptr) {
            if (scanHighest >= next) {
                next = scanHighest + 1;
            }
            scan = Scan::NONE;
            openWaiting();
            return;
        }
    }
    if (scanHighest >= next) {
        next = scanHighest + 1;
    }
    if (rescan) {
        startScan();
        return;
    }
    if (pruneWanted && scanCount >= KEEP && scanLowest != 0) {
        snprintf(removing, sizeof removing, "%s/%s", FOLDER, lowestName);
        scan = Scan::REMOVING;
        storage.openWriter(removing).remove(removeRequest);
        return;
    }
    pruneWanted = false;
    scan = Scan::NONE;
}

void ReplayRecorder::ReplayFile::write(uint32_t at, const uint8_t* data, size_t n) {
    writer.write(at, data, n, request);
}

void ReplayRecorder::ReplayFile::rewrite(const uint8_t* data, size_t n) {
    writer.rewrite(data, n, request);
}

AppendStatus ReplayRecorder::ReplayFile::status() const {
    switch (request.status()) {
    case FileStatus::IDLE:
        return AppendStatus::IDLE;
    case FileStatus::PENDING:
        return AppendStatus::PENDING;
    case FileStatus::SUCCEEDED:
        return AppendStatus::SUCCEEDED;
    default:
        return AppendStatus::FAILED;
    }
}
