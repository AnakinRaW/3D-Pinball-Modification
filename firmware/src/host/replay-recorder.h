// Records every game the host runs into a replay file on the SD card, which the Arcade plays back
// on the firmware's code. A replay names the firmware, the machine config, the game, its setup and
// its seed, then holds every driver event the host dispatched with its time, and the game's phases,
// scores, balls and modes between them. The file grows while the game runs, so a power cut loses
// about the last second. The folder keeps the newest replays and drops the oldest.
//
// Design: docs/firmware/replays.md.
#pragma once
#include "drivers/storage-service.h"
#include "game/game-journal.h"
#include "host/game-host.h"
#include "io/card-appender.h"
#include <cstddef>
#include <stddef.h>
#include <stdint.h>

/// Takes what the recorder appends to a replay, as the computer that follows the game live needs
/// it.
class ReplayListener {
public:
    /// Takes a replay the recorder opened and whose header it appended.
    ///
    /// @param path   The replay's full path on the card. It stays valid until closed().
    /// @param bytes  The size the file has once every waiting part is on the card. The entries
    ///               that added() passes on go behind them.
    virtual void opened(const char* path, uint32_t bytes) = 0;

    /// Takes an entry the recorder appended, as one JSON object.
    ///
    /// @param entry  The object's text without a line break. It stays valid until the call
    ///               returns.
    /// @param n      Its length.
    virtual void added(const char* entry, size_t n) = 0;

    /// Takes the end of the replay, after its closing lines.
    ///
    /// @param lengthUs  The time from the game's start to its stop, as the file's lengthUs.
    virtual void closed(uint64_t lengthUs) = 0;

protected:
    ~ReplayListener() = default;
};

class ReplayRecorder : public GameRecorder, public GameJournal {
public:
    /// The folder of the replays at the card's root.
    static constexpr char FOLDER[] = "/replays";   // replays.md: files
    /// The end of a replay's file name, after its number.
    static constexpr const char* EXTENSION = ".run.json";   // replays.md: format
    /// The replays the folder keeps, the newest by their number.
    static constexpr uint32_t KEEP = 100;   // firmware model: n_replays
    /// The size at which a replay stops growing.
    static constexpr uint32_t FILE_LIMIT_BYTES = 32u << 20;   // firmware model: replay_file_max
    /// The most characters of a replay's name before its number.
    static constexpr size_t NAME_CHARS = 32;   // firmware model: replay_name_max
    /// The digits of a replay's number.
    static constexpr size_t NUMBER_DIGITS = 6;   // replays.md: files
    /// The highest number, after which the recorder records nothing.
    static constexpr uint32_t NUMBER_MAX = 999999;   // the highest number of NUMBER_DIGITS digits
    /// The buffer the caller hands over for the entries waiting for the card.
    static constexpr size_t BUFFER_BYTES = 64u << 10;   // firmware model: replay_buffer
    /// The longest config text the header takes.
    static constexpr size_t CONFIG_BYTES = 8192;   // firmware model: config_max

    /// What the recorder reaches beyond the card.
    struct Links {
        /// The firmware's version, its kind of build and its commit, as the header names them.
        const char* firmware = "";
        /// Gets whether replays are on, host.replays' setting. nullptr keeps them on.
        bool (*enabled)() = nullptr;
        /// Writes the machine config's text, as Config::write() does. nullptr writes an empty
        /// config.
        bool (*config)(char* out, size_t room, size_t& bytes) = nullptr;
        /// Guards the replay being written against the computer's writes, nullptr for none. The
        /// recorder names the file's full path at a game's start and nullptr at its stop.
        void (*guard)(const char* path) = nullptr;
    };

    /// Creates a recorder that records nothing until begin() has listed the folder.
    ///
    /// @param storage     The card the replays go to.
    /// @param buffer      Holds the entries until they are on the card, BUFFER_BYTES as the
    ///                    design sizes it. It stays with the recorder for its whole life.
    /// @param bytes       The size of @p buffer, of which the largest power of two is used.
    /// @param configText  Takes the config's text while a game starts, CONFIG_BYTES as the design
    ///                    sizes it. It stays with the recorder for its whole life.
    /// @param configRoom  The size of @p configText. The config's text takes one byte less.
    ReplayRecorder(StorageService& storage, uint8_t* buffer, size_t bytes, char* configText,
                   size_t configRoom, const Links& links);

    ReplayRecorder(const ReplayRecorder&) = delete;
    ReplayRecorder& operator=(const ReplayRecorder&) = delete;

    /// Starts listing the folder, from whose highest number the next replay goes on.
    ///
    /// A game that starts before the listing has ended is recorded once it has. Its replay counts
    /// the entries before as lost and holds the phase the game had reached.
    ///
    /// @note  Never waits. The main task calls it once at the start, after the storage driver's
    ///        begin().
    void begin();

    /// Writes the waiting entries, lists the folder and removes the oldest replays.
    ///
    /// @note  Never waits. The main loop calls it in every pass.
    void update();

    /// Gets whether the listing begin() started has ended.
    bool ready() const { return listed; }

    /// Gets whether a game is being recorded.
    bool recording() const { return active; }

    /// Gets the number the next replay takes.
    uint32_t nextNumber() const { return next; }

    /// Gets the full path of the replay being recorded or recorded last, empty before the first.
    const char* path() const { return current; }

    /// Gets how many entries were lost since the start, since the buffer was full.
    uint32_t lostEntries() const { return lostTotal; }

    /// Hands every replay's opening, entries and end to a listener from now on.
    ///
    /// @param l  The listener, nullptr for none. It stays valid while it listens.
    void listen(ReplayListener* l) { listener = l; }

    /// Gets the size the replay being recorded has once every waiting entry is on the card.
    uint32_t fileBytes() const { return appender.fileBytes(); }

    /// Writes the waiting entries to the card in the next update(), without waiting for a second.
    void flush() { appender.flush(); }

    /// Gets the time since the game's start in µs, as an entry stamped now carries it.
    ///
    /// @return  0 while no game is recorded.
    uint64_t gameUs();

    /// Writes a replay's name from a game's title.
    ///
    /// Letters and digits stay, in lowercase. ä, ö, ü and ß in UTF-8 become ae, oe, ue and ss.
    /// Every other run of characters becomes one hyphen, and no hyphen stands at either end. The
    /// name keeps its first NAME_CHARS characters. A title that leaves none takes @p id.
    ///
    /// @param title  The game's title, as Game::title() gives it.
    /// @param id     The game's id, as Game::id() gives it.
    /// @param out    Takes the name with its 0 byte, NAME_CHARS + 1 bytes or more.
    /// @return       False where @p out is too small or neither @p title nor @p id leaves a
    ///               character.
    ///
    /// "Star Hunt II" gives "star-hunt-ii". "Über-Bällchen!" gives "ueber-baellchen".
    static bool name(const char* title, const char* id, char* out, size_t room);

    /// The longest setup the header takes, as JSON.
    static constexpr size_t SETUP_BYTES =
        768;   // as SettingsFile::TEXT_BYTES: 8 settings, 3 options

    /// Writes the setup a game plays with as a JSON object.
    ///
    /// The object holds "options", the name of the picked choice under the name of each option,
    /// and "settings", the value under the name of each setting. A setting with options takes the
    /// option's name, any other its number. A game without options or settings gives empty objects.
    ///
    /// @param out    Takes the text with its 0 byte.
    /// @param bytes  Set to the text's length without the 0 byte.
    /// @return       False where the text needs more than @p room bytes.
    ///
    /// A game with the option play on challenge and the setting balls at 3 gives
    /// {"options":{"play":"challenge"},"settings":{"balls":3}}.
    static bool setup(const Game& game, char* out, size_t room, size_t& bytes);

    /// Reads the number of a replay from its file name.
    ///
    /// @param file    A file name without its folder, such as "free-play-000042.run.json".
    /// @param number  Set to the number where @p file is a replay's name.
    /// @return        False where @p file is no replay's name: a name, a hyphen, NUMBER_DIGITS
    ///                digits and EXTENSION.
    static bool number(const char* file, uint32_t& number);

    void started(const Game& game, uint32_t seed, uint32_t now) override;
    void dispatched(const DriverEvent& e) override;
    void entered(GameHost::Phase phase, uint32_t now) override;
    void scored(uint8_t player, int64_t score, uint32_t now) override;

    /// Writes a ball record at the time nowUs() gives.
    void ballStarted(uint8_t player, uint8_t ball) override;

    /// Writes a mode record at the time nowUs() gives.
    void modeChanged(const char* mode, ModeOutcome outcome) override;

private:
    /// The bytes of a file name inside the folder, which leaves room for FOLDER and a slash.
    static constexpr size_t FILE_NAME_BYTES = FILE_PATH_BYTES - sizeof FOLDER;
    /// The bytes of a listing's page, which holds several of the folder's entries.
    static constexpr size_t PAGE_BYTES = 512;

    /// A replay's file as the card appender writes it. It takes the next file once its last
    /// write has ended.
    class ReplayFile : public AppendFile {
    public:
        /// Turns to another file.
        void use(const FileWriter& file) { writer = file; }

        /// Gets whether a write still runs.
        bool busy() const { return request.status() == FileStatus::PENDING; }

    private:
        void write(uint32_t at, const uint8_t* data, size_t n) override;
        void rewrite(const uint8_t* data, size_t n) override;
        AppendStatus status() const override;

        FileWriter writer;
        FileRequest request;
    };

    /// What the folder's listing is for.
    enum class Scan : uint8_t { NONE, LISTING, REMOVING };

    /// Gets the time of a stamp in µs since the game's start, counted beyond the clock's wrap.
    ///
    /// A stamp before the start counts at 0.
    uint64_t since(uint32_t stamp);

    /// The bytes ArduinoJson takes for one value or one entry. A document of an entry holds a
    /// dozen values and refers to its texts in place.
    static constexpr size_t JSON_BYTES = 1024;
    /// The most fields of an entry after its time.
    static constexpr size_t FIELDS_MAX = 4;

    /// A field of an entry: its key and a text, or a number where the text is nullptr.
    struct Field {
        const char* key;
        const char* text;
        int64_t number;
    };

    /// Appends an entry with its time and its fields, after a lost record where entries were lost.
    void add(uint64_t at, const Field* fields, size_t count);

    /// Hands an entry the buffer took to the listener, where one listens.
    void tell(const char* entry, size_t n);

    /// Appends the header: the format, the firmware, the config, the game, its setup and the seed.
    ///
    /// @return  False where a part of it found the buffer full.
    bool header(const Game& game, uint32_t seed);

    /// Appends the game's setup, as setup() writes it.
    ///
    /// @return  False where it found the buffer full.
    bool appendSetup(const Game& game);

    /// Appends the closing lines with the length and ends the recording.
    void close(uint64_t at);

    /// Opens a game's replay and appends its header.
    ///
    /// @param now  The time of the game's start, from which the entries count.
    /// @return     False where no replay was opened.
    bool open(const Game& game, uint32_t seed, uint32_t now);

    /// Appends a phase record.
    void phaseRecord(GameHost::Phase phase, uint64_t at);

    /// Opens the replay of the game that started before the first listing had ended.
    void openWaiting();

    /// Starts listing the folder from its first entry.
    void startScan();

    /// Takes the lines of a listing's page into the count, the highest and the lowest number.
    void takePage(size_t bytes);

    /// Ends a listing and removes the oldest replay where the folder holds too many.
    ///
    /// @param succeeded  False where the listing failed, as for a missing folder.
    void endScan(bool succeeded);

    StorageService& storage;
    CardAppender appender;
    char* const configText;
    const size_t configRoom;
    const Links links;
    ReplayListener* listener = nullptr;   // takes what the recorder appends, nullptr for none
    ReplayFile files[2];                  // the replay being written and the one before it
    uint8_t slot = 0;                     // the file of the replay being written
    bool listed = false;                  // the first listing has ended
    bool active = false;                  // a game is being recorded
    bool separated = false;               // an entry stands, so the next one takes a comma
    bool exhausted = false;               // NUMBER_MAX is used, which the log has heard
    uint32_t next = 1;                    // the number of the next replay
    char current[FILE_PATH_BYTES] = {};   // the full path of the replay being written
    uint32_t refUs = 0;                   // the stamp the time counts from
    uint64_t refAt = 0;                   // the time since the game's start at refUs
    uint32_t lostCount = 0;               // entries lost since the last lost record
    uint32_t lostTotal = 0;               // entries lost since the start
    /// The game that started before the first listing had ended, nullptr for none.
    const Game* waiting = nullptr;
    uint32_t waitingSeed = 0;                                  // that game's seed
    uint32_t waitingUs = 0;                                    // that game's start
    GameHost::Phase waitingPhase = GameHost::Phase::STOPPED;   // the phase it has reached
    uint32_t waitingPhaseUs = 0;                               // the time it entered that phase
    uint32_t waitingEntries = 0;   // the events and scores it had meanwhile

    Scan scan = Scan::NONE;
    bool pruneWanted = false;                // a game has started, so the oldest replays go
    bool rescan = false;                     // a game started while a listing ran
    uint32_t scanFirst = 0;                  // the entry the next page of the listing starts at
    uint32_t scanCount = 0;                  // the replays the listing found, the one written aside
    uint32_t scanHighest = 0;                // the highest number the listing found
    uint32_t scanLowest = 0;                 // the lowest number the listing found, 0 for none
    char lowestName[FILE_NAME_BYTES] = {};   // the file name of the lowest number
    char removing[FILE_PATH_BYTES] = {};     // the full path being removed
    char page[PAGE_BYTES] = {};              // the listing's page
    FileRequest listRequest;
    FileRequest removeRequest;
    alignas(std::max_align_t) uint8_t json[JSON_BYTES] = {};   // ArduinoJson's memory
};
