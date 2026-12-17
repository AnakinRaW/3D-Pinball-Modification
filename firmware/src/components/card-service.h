// Serves the files of the SD card to a computer over USB while the machine runs, so the Arcade
// lists, reads and writes them without taking the card out of the Teensy and without flashing
// another program. A file travels in chunks, each with its checksum, and the computer waits for
// each answer before it sends on. The main loop never waits for the computer or the card.
//
// Design: docs/firmware/components/card-service.md.
#pragma once
#include "drivers/storage-service.h"
#include "io/command-input.h"
#include <stddef.h>
#include <stdint.h>

/// The way the answers go back to the computer.
class CardLink {
public:
    /// Sends an answer made of a head and a body, whole or not at all.
    ///
    /// @param head       The answer's line.
    /// @param headBytes  Its length with its line break.
    /// @param body       The bytes behind the line, such as a chunk of a file. nullptr for none.
    /// @param bodyBytes  Their count.
    /// @return           False when there is no room for the whole answer yet.
    /// @note             Never waits.
    virtual bool answer(const uint8_t* head, size_t headBytes, const uint8_t* body,
                        size_t bodyBytes) = 0;

protected:
    ~CardLink() = default;
};

/// A file the firmware takes from the card, with the size and the checksum the build gave it.
struct CardResource {
    const char* path;   // the full path on the card
    uint32_t bytes;     // the file's size
    uint32_t crc;       // its CRC-32
    /// The card's copy belongs to the machine, such as the config the screens and the Arcade
    /// write. Only its absence counts.
    bool seed;
};

class CardService final : public io::CommandHandler {
public:
    static constexpr char PREFIX[] = "CARD ";   // the start of every command and answer
    /// The largest chunk the service takes, and what CHECK reads at once.
    static constexpr size_t CHUNK_BYTES = 32768;   // card-service.md: the largest chunk taken
    /// The chunk GET sends. It leaves whole through the answers waiting for USB. GET reads
    /// CHUNK_BYTES from the card at once and sends their chunks while the answers have room.
    static constexpr size_t SEND_BYTES = 4096;   // card-service.md: the chunk GET sends
    static_assert(SEND_BYTES <= CHUNK_BYTES, "GET sends from the buffer of a chunk");
    /// The chunks GET sends in one pass at most. The 16 KB of answers waiting for USB hold three,
    /// and three keep the pass's checksums within a millisecond.
    static constexpr size_t SENDS_PER_PASS = 3;   // card-service.md: the chunks of one pass
    static constexpr uint32_t QUIET_MS = 2000;    // card-service.md: the longest silence in a file
    static constexpr uint32_t RESTART_MS = 100;   // card-service.md: the wait before a restart
    /// The longest command with its end: MOVE with two full paths and the words around them.
    static constexpr size_t LINE_BYTES = 2 * FILE_PATH_BYTES + 32;
    static_assert(LINE_BYTES <= io::CommandInput::LINE_BYTES, "the input cuts MOVE's lines");
    /// The bytes of a directory's entries the card lists at once. Its longest entry takes 280.
    static constexpr size_t PAGE_BYTES = 1024;

    /// Creates the service on a link to the computer and the card's files.
    ///
    /// The service takes its commands from a CommandInput, registered for PREFIX.
    ///
    /// @param link     Takes the answers.
    /// @param storage  Gives the files on the card by their full paths.
    /// @param restart  Restarts the Teensy, so the machine starts with the new files.
    /// @param resources      The files the firmware takes from the card. They stay in place for
    ///                       the service's life.
    /// @param resourceCount  Their count.
    CardService(CardLink& link, StorageService& storage, void (*restart)(),
                const CardResource* resources = nullptr, size_t resourceCount = 0)
        : link(link), storage(storage), restart(restart), resources(resources),
          resourceCount(resourceCount) {}

    CardService(const CardService&) = delete;
    CardService& operator=(const CardService&) = delete;

    /// Carries out a command from the computer.
    ///
    /// A command is a line that starts with "CARD ", and every answer starts so too.
    /// "CARD HELLO <word>" answers "CARD HELLO <word> READY <version> <debug or release>", or
    /// "CARD HELLO <word> FAIL <reason>" while the card counts as failed. "CARD LIST <path>"
    /// answers "CARD ENTRY <D or F> <bytes> <name>" for each entry of the directory and
    /// "CARD END <entries>" after the last. "CARD CHECK" answers "CARD RESOURCE <OK, MISSING or
    /// OUTDATED> <path>" for each resource, after reading the whole file for its checksum, and
    /// "CARD END <resources>" after the last.
    /// "CARD GET <path>" answers "CARD SIZE <bytes>", then "CARD DATA <bytes> <crc32> <at>"
    /// followed by that many bytes for each chunk, <at> being the chunk's place in the file, then
    /// "CARD DONE <bytes>". A missing file reads as empty. "CARD GET <path><tab><from>" sends the
    /// chunks from byte <from> on, with the same SIZE and DONE, so a computer that lost a chunk
    /// takes up the file where it broke off. The place of each chunk shows a chunk that went
    /// missing on the way.
    /// "CARD PUT <path> <bytes>" starts a file, which "CARD OPEN" answers, or "CARD DONE 0" for an
    /// empty file. "CARD DATA <bytes> <crc32>" followed by that many bytes is answered by
    /// "CARD OK <bytes so far>" once they are on the card, or by "CARD DONE <bytes>" for the last
    /// chunk. "CARD MOVE <from><tab><to>" puts a file in the place of another and answers
    /// "CARD MOVED". "CARD DELETE <path>" removes a file, or a directory that holds no entry, and
    /// answers "CARD DELETED". "CARD RESTART" restarts the Teensy RESTART_MS after "CARD
    /// RESTARTING". A failure answers "CARD FAIL <reason>". After a mismatched checksum the
    /// computer sends the chunk again. Every other failure ends the file, which then holds the
    /// chunks written before.
    ///
    /// @param line  The line with "CARD " at its start.
    /// @note        The command input calls it from the main loop while ready() holds. It never
    ///              waits.
    void command(const char* line) override;

    /// Gets whether the service takes a command: once the look at the start has begun and the
    /// command before has ended.
    bool ready() const override { return startLooked && state == State::LINE; }

    /// Gets how many bytes of the chunk announced by "CARD DATA" are still to come.
    size_t bytesWanted() const override { return state == State::DATA ? chunkBytes - chunkGot : 0; }

    /// Takes bytes of the chunk announced by "CARD DATA".
    ///
    /// @param n  Never more than bytesWanted() gave.
    void takeBytes(const uint8_t* bytes, size_t n) override;

    /// Carries the current command on by one step.
    ///
    /// The first calls look at each resource's size before any command, and write one warning
    /// to the log where resources are missing or have another size. A file being received ends
    /// with "CARD FAIL no byte for too long" after QUIET_MS without a command or a byte of it.
    ///
    /// @note  The main loop calls it in every pass, after the command input's update(). It never
    ///        waits.
    void update();

    /// Refuses PUT, MOVE and DELETE of the paths in a directory the running game reads from.
    ///
    /// A path inside the directory, the directory itself and a directory that holds it are
    /// refused with "CARD FAIL the running game uses the path". A file being received there ends
    /// with that answer at its next chunk. Every other path and command goes on.
    ///
    /// @param directory  The directory's full path, such as "/games/a", nullptr for none. A path
    ///                   of FILE_PATH_BYTES or more counts as none.
    void guard(const char* directory);

    /// Refuses PUT, MOVE and DELETE of the replay a running game writes, as guard() refuses them
    /// for the game's directory.
    ///
    /// @param path  The replay's full path, such as "/replays/free-play-000042.run.json", nullptr
    ///              for none. A path of FILE_PATH_BYTES or more counts as none.
    void guardReplay(const char* path);

    /// Gets whether a command is being carried out.
    bool busy() const { return state != State::LINE || inFile; }

private:
    static constexpr size_t CACHE_LINE_BYTES = 32;   // the processor's cache line
    /// The line ahead of a chunk GET sends, "CARD DATA 4096 0123abcd 4294967295" with its end
    static constexpr size_t DATA_LINE_BYTES = 40;

    /// What update() waits for.
    enum class State : uint8_t {
        LINE,         // the next command
        DATA,         // the bytes of a chunk from the computer
        WRITING,      // the card's end of a chunk's write
        READING,      // the card's end of a read for GET
        SENDING,      // room for the answers with the chunks GET has read
        SENT,         // GET's next read
        LISTING,      // the card's end of a page of a listing
        ENTRIES,      // the answer with the next entry of a page
        ENTRY_SENT,   // the step to the entry behind it
        MOVING,       // the card's end of a move
        DELETING,     // the card's end of a removal
        CHECKING,     // the card's end of a read of the resource being checked
        CHECKED,      // the step to the next resource once its answer has left
        ANSWER,       // room for an answer that did not fit
        RESTART,      // the wait before the restart
    };

    void hello(const char* word);
    void put(const char* args);
    void data(const char* args);
    void get(const char* args);
    void list(const char* path);
    void move(const char* args);
    void remove(const char* path);

    /// Starts going through the resources: at the start by their sizes alone, for CHECK by
    /// their checksums.
    void startCheck(bool whole);

    /// Starts the read of the next resource, or ends the check after the last.
    void checkNext();

    /// Carries the check on once a read of the current resource has ended.
    void checkRead();

    /// Takes the verdict on the current resource and goes on to the next.
    void judge(const char* verdict);

    /// Starts the write of a chunk once all its bytes have arrived.
    void receive();

    /// Carries GET on once a read has ended.
    void readEnded();

    /// Sends the chunks of GET's read that are left, as many as the link has room for, and goes
    /// on to the next read after the last.
    void sendRead();

    /// Carries a listing on once a page has ended.
    void pageEnded();

    /// Answers the next entry of the current page.
    void answerEntry();

    /// Ends the file being received after a failure, with an answer naming the reason.
    void fail(const char* reason);

    /// Sends an answer, formatted like printf, with a body behind it, and goes on to a state once
    /// it has left. An answer without room waits in ANSWER.
    void reply(State next, const uint8_t* body, size_t bodyBytes, const char* format, ...)
        __attribute__((format(printf, 5, 6)));

    /// Copies a full path out of a command, or answers why it is none.
    ///
    /// @return  False after the answer.
    bool takePath(const char* text, size_t length, char (&to)[FILE_PATH_BYTES]);

    /// Gets whether a full path lies in the guarded directory or replay, is it or holds it.
    bool inGuarded(const char* full) const;

    /// Gets whether a full path lies in one guarded path, is it or holds it.
    ///
    /// @param guardedPath  The guarded path, empty for none.
    static bool inPath(const char* full, const char* guardedPath);

    /// Copies a path to guard, or none.
    static void keep(char (&to)[FILE_PATH_BYTES], const char* path);

    CardLink& link;
    StorageService& storage;
    void (*const restart)();
    const CardResource* const resources;
    const size_t resourceCount;
    State state = State::LINE;
    char guarded[FILE_PATH_BYTES] = {};   // the running game's directory, empty for none
    char replay[FILE_PATH_BYTES] = {};    // the replay the running game writes, empty for none
    // the answer that waits for room, and the state after it
    char pending[LINE_BYTES] = {};
    size_t pendingBytes = 0;
    const uint8_t* pendingBody = nullptr;
    size_t pendingBodyBytes = 0;
    State afterAnswer = State::LINE;
    // PUT
    FileWriter file;         // the file being received
    bool inFile = false;     // a file is being received
    uint32_t size = 0;       // its size
    uint32_t done = 0;       // its bytes on the card
    size_t chunkBytes = 0;   // the bytes the current chunk takes
    size_t chunkGot = 0;     // the bytes of it that have arrived
    uint32_t chunkCrc = 0;   // the checksum it has to match
    uint32_t heardUs = 0;    // the time the last command or byte of a file arrived
    // GET
    FileReader source;    // the file being sent
    uint32_t total = 0;   // its size when the first read ended
    uint32_t sent = 0;    // its bytes sent
    bool sizeSent = false;
    size_t readAt = 0;      // where the next chunk to send starts in the read
    size_t readCrcAt = 0;   // the chunk readCrc belongs to, SIZE_MAX for none
    uint32_t readCrc = 0;   // the checksum of the chunk waiting for room
    // LIST
    FileReader directory;     // the directory being listed
    uint32_t nextEntry = 0;   // the entry the next page starts at
    uint32_t entries = 0;     // the entries answered
    size_t pageBytes = 0;     // the bytes of the current page
    size_t pageAt = 0;        // where the next entry starts in it
    size_t entryBytes = 0;    // the bytes of the entry being answered
    // MOVE
    char moveTarget[FILE_PATH_BYTES] = {};
    FileRequest request;
    uint32_t restartUs = 0;   // the time "CARD RESTARTING" left
    // CHECK and the look at the start
    bool startLooked = false;   // the look at the start has begun
    bool wholeCheck = false;    // the check reads every byte, for CHECK
    size_t checkAt = 0;         // the resource being checked
    uint32_t hashed = 0;        // its bytes in the checksum
    uint32_t runningCrc = 0;    // their checksum so far
    size_t faulty = 0;          // the resources missing or of another size, at the start
    const char* firstFaulty = nullptr;
    // A chunk of a file, or what CHECK reads at once. The buffer starts on a cache line, so the
    // card's reads land in it without a copy.
    alignas(CACHE_LINE_BYTES) uint8_t chunk[CHUNK_BYTES] = {};
    uint8_t page[PAGE_BYTES] = {};
};
