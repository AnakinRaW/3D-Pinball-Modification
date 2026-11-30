// Serves the files of the SD card to a computer over USB while the machine runs, so the Arcade
// lists, reads and writes them without taking the card out of the Teensy and without flashing
// another program. A file travels in chunks, each with its checksum, and the computer waits for
// each answer before it sends on. The main loop never waits for the computer or the card.
//
// Design: docs/firmware/components/card-service.md.
#pragma once
#include "drivers/storage-service.h"
#include <stddef.h>
#include <stdint.h>

/// The bytes that arrive from the computer and the answers that go back.
class CardLink {
public:
    /// Takes the bytes that have arrived, up to a count.
    ///
    /// @param to  Takes the bytes.
    /// @param n   The most bytes it takes.
    /// @return    How many bytes it took, 0 where none have arrived.
    /// @note      Never waits.
    virtual size_t read(uint8_t* to, size_t n) = 0;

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

class CardService {
public:
    static constexpr size_t CHUNK_BYTES = 4096;   // card-service.md: the largest chunk
    static constexpr uint32_t QUIET_MS = 2000;    // card-service.md: the longest silence in a file
    static constexpr uint32_t RESTART_MS = 100;   // card-service.md: the wait before a restart
    /// The longest command with its end: MOVE with two full paths and the words around them.
    static constexpr size_t LINE_BYTES = 2 * FILE_PATH_BYTES + 32;
    /// The bytes of a directory's entries the card lists at once. Its longest entry takes 280.
    static constexpr size_t PAGE_BYTES = 1024;

    /// Creates the service on a link to the computer and the card's files.
    ///
    /// @param link     Brings the computer's bytes and takes the answers.
    /// @param storage  Gives the files on the card by their full paths.
    /// @param restart  Restarts the Teensy, so the machine starts with the new files.
    CardService(CardLink& link, StorageService& storage, void (*restart)())
        : link(link), storage(storage), restart(restart) {}

    CardService(const CardService&) = delete;
    CardService& operator=(const CardService&) = delete;

    /// Takes what the computer has sent and carries the current command on by one step.
    ///
    /// A command is a line that starts with "CARD ", and every answer starts so too.
    /// "CARD HELLO <word>" answers "CARD HELLO <word> READY", or "CARD HELLO <word> FAIL <reason>"
    /// while the card counts as failed. "CARD LIST <path>" answers "CARD ENTRY <D or F> <bytes>
    /// <name>" for each entry of the directory and "CARD END <entries>" after the last.
    /// "CARD GET <path>" answers "CARD SIZE <bytes>", then "CARD DATA <bytes> <crc32>" followed by
    /// that many bytes for each chunk, then "CARD DONE <bytes>". A missing file reads as empty.
    /// "CARD PUT <path> <bytes>" starts a file, which "CARD OPEN" answers, or "CARD DONE 0" for an
    /// empty file. "CARD DATA <bytes> <crc32>" followed by that many bytes is answered by
    /// "CARD OK <bytes so far>" once they are on the card, or by "CARD DONE <bytes>" for the last
    /// chunk. "CARD MOVE <from><tab><to>" puts a file in the place of another and answers
    /// "CARD MOVED". "CARD DELETE <path>" removes a file, or a directory that holds no entry, and
    /// answers "CARD DELETED". "CARD RESTART" restarts the Teensy RESTART_MS after "CARD
    /// RESTARTING". A failure answers "CARD FAIL <reason>". After a mismatched checksum the
    /// computer sends the chunk again. Every other failure ends the file, which then holds the
    /// chunks written before. A line that does not start with "CARD " is ignored.
    ///
    /// @note  The main loop calls it in every pass. It never waits.
    void update();

    /// Allows or refuses PUT, MOVE and DELETE, which a running game must not meet.
    ///
    /// A refused command answers "CARD FAIL the machine is playing". A file being received when
    /// writes are refused ends with that answer at its next chunk.
    void allowWrites(bool allowed) { writesAllowed = allowed; }

    /// Gets whether a command is being carried out.
    bool busy() const { return state != State::LINE || inFile; }

private:
    /// What update() waits for.
    enum class State : uint8_t {
        LINE,         // the next command
        DATA,         // the bytes of a chunk from the computer
        WRITING,      // the card's end of a chunk's write
        READING,      // the card's end of a chunk's read for GET
        SENDING,      // the answer with the chunk GET has read
        SENT,         // the read of GET's next chunk
        LISTING,      // the card's end of a page of a listing
        ENTRIES,      // the answer with the next entry of a page
        ENTRY_SENT,   // the step to the entry behind it
        MOVING,       // the card's end of a move
        DELETING,     // the card's end of a removal
        ANSWER,       // room for an answer that did not fit
        RESTART,      // the wait before the restart
    };

    /// Carries out a command line.
    void command(char* line);

    void hello(const char* word);
    void put(char* args);
    void data(const char* args);
    void get(const char* path);
    void list(const char* path);
    void move(char* args);
    void remove(const char* path);

    /// Takes the bytes of a chunk from the computer and starts its write once all have arrived.
    void receive();

    /// Takes the bytes of commands from the computer and carries out each whole line.
    void readCommands();

    /// Carries GET on once a read has ended.
    void readEnded();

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

    CardLink& link;
    StorageService& storage;
    void (*const restart)();
    State state = State::LINE;
    bool writesAllowed = true;
    char line[LINE_BYTES] = {};
    size_t lineLength = 0;
    bool lineTooLong = false;   // the current line ran past LINE_BYTES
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
    uint32_t heardUs = 0;    // the time the last byte of a file arrived
    // GET
    FileReader source;    // the file being sent
    uint32_t total = 0;   // its size when the first read ended
    uint32_t sent = 0;    // its bytes sent
    bool sizeSent = false;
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
    uint8_t chunk[CHUNK_BYTES] = {};
    uint8_t page[PAGE_BYTES] = {};
};
