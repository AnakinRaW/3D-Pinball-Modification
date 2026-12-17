// Tests on the computer the card service on a fake card in memory, with its commands coming
// through the command input. The test plays the computer and the storage task, and moves the clock
// itself.
//
//   hello       HELLO answers with its word, READY with the version while the card works and FAIL
//               once it failed
//   put         a file in several chunks lands on the card whole. A shorter file replaces it
//   empty       a file of no bytes empties the file on the card
//   checksum    a chunk whose checksum does not match is refused. Sent again, it lands. The
//               checksum is the one zlib.crc32() computes
//   refusals    a wrong path, a wrong command and a chunk past the file are refused
//   card-fails  a write the card refuses ends the file
//   quiet       a file with no byte for QUIET_MS ends with a failure
//   restart     RESTART restarts the Teensy RESTART_MS after its answer
//   slow        commands and chunks that arrive a byte at a time land whole
//   get         a file comes back in chunks with their checksums, a missing file as empty, and a
//               file that grows meanwhile at the size it had
//   get-from    GET with a start sends the file from that byte on, with the size of the whole file
//   get-large   a file larger than CHUNK_BYTES comes back whole from reads of CHUNK_BYTES, and one
//               pass sends the chunks of a read the link has room for, SENDS_PER_PASS at most
//   list        a directory's entries come back over several pages, and a missing one fails
//   move        a file takes the place of another, and a missing one fails
//   no-room     an answer without room waits, then leaves once and whole, in order
//   delete      a file and an empty directory go, while a directory that holds a file, a missing
//               path and the root stay
//   guarded     PUT, DATA, MOVE and DELETE in the running game's directory or its replay, onto
//               them and onto a directory that holds them answer that the game uses the path,
//               while every other path, CHECK and GET go on
//   check       CHECK reads each resource whole, CHUNK_BYTES at a time, and answers OK for a
//               matching checksum, MISSING for an absent file, OUTDATED for another size or
//               checksum, and OK for any seed on the card
//   start-look  at the start, one warning names the count of resources missing or of another
//               size and the first of them, and a card with every resource in place writes none
//
// Run: pio test -e computer, which runs in CI as well.

#include "components/card-service.h"
#include "core/clock.h"
#include "core/version.h"
#include "io/command-input.h"
#include "logging/warning-list.h"
#include <Arduino.h>
#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <unity.h>
#include <vector>

constexpr uint32_t US_PER_MS = 1000;
constexpr uint32_t PASSES = 64;   // more passes than any step of a test needs

// The fake card keeps its files in memory. Each file is a string. Each slot names the file it
// holds. A directory is every path above a file.
struct FakeCard : CardFiles {
    std::map<std::string, std::string> files;
    std::string slotPath[SLOTS];
    bool failWrites = false;
    bool present = true;
    size_t largestRead = 0;   // the most bytes one read asked for

    bool mount() override { return present; }
    bool remount() override { return present; }
    uint32_t failedTransfers() const override { return 0; }
    uint32_t errorCode() const override { return 0; }
    bool open(uint8_t slot, const char* path, bool writes) override {
        if (files.count(path) == 0) {
            if (!writes) {
                return false;
            }
            files[path] = "";
        }
        slotPath[slot] = path;
        return true;
    }
    void close(uint8_t) override {}
    uint32_t size(uint8_t slot) override { return uint32_t(files[slotPath[slot]].size()); }
    bool read(uint8_t slot, uint32_t at, uint8_t* to, size_t n, size_t& got) override {
        largestRead = std::max(largestRead, n);
        const std::string& f = files[slotPath[slot]];
        got = at >= f.size() ? 0 : std::min(n, f.size() - at);
        f.copy(reinterpret_cast<char*>(to), got, at);
        return true;
    }
    bool write(uint8_t slot, uint32_t at, const uint8_t* data, size_t n) override {
        if (failWrites) {
            return false;
        }
        std::string& f = files[slotPath[slot]];
        if (f.size() < at + n) {
            f.resize(at + n);
        }
        f.replace(at, n, reinterpret_cast<const char*>(data), n);
        return true;
    }
    bool cut(uint8_t slot, uint32_t bytes) override {
        files[slotPath[slot]].resize(bytes);
        return true;
    }
    bool commit(uint8_t) override { return true; }

    bool list(const char* path, uint32_t first, uint8_t* to, size_t n, size_t& got) override {
        std::string dir = path;
        if (dir.back() != '/') {
            dir += '/';
        }
        std::vector<std::string> lines;
        std::set<std::string> dirs;
        for (const auto& [name, content] : files) {
            if (name.rfind(dir, 0) != 0) {
                continue;
            }
            const std::string rest = name.substr(dir.size());
            const size_t slash = rest.find('/');
            if (slash == std::string::npos) {
                lines.push_back("F " + std::to_string(content.size()) + " " + rest + "\n");
            } else if (dirs.insert(rest.substr(0, slash)).second) {
                lines.push_back("D 0 " + rest.substr(0, slash) + "\n");
            }
        }
        got = 0;
        if (lines.empty() && dir != "/") {
            return false;
        }
        for (size_t i = first; i < lines.size(); ++i) {
            if (got + lines[i].size() > n) {
                break;
            }
            lines[i].copy(reinterpret_cast<char*>(to) + got, lines[i].size());
            got += lines[i].size();
        }
        return true;
    }

    bool move(const char* from, const char* to) override {
        if (files.count(from) == 0) {
            return false;
        }
        files[to] = files[from];
        files.erase(from);
        return true;
    }

    // Removes a file, or a directory no file lies below.
    bool remove(const char* path) override {
        if (files.erase(path) > 0) {
            return true;
        }
        const std::string dir = std::string(path) + "/";
        for (const auto& entry : files) {
            if (entry.first.rfind(dir, 0) == 0) {
                return false;
            }
        }
        return emptyDirs.erase(path) > 0;
    }

    std::set<std::string> emptyDirs;   // directories that hold no file
};

struct TestService : StorageService {
    explicit TestService(FakeCard& card) : StorageService(card) {}
    ~TestService() = default;

    void serveAll() {
        while (serveNext()) {
        }
    }
};

// The computer's side: the bytes it sent that the input has not taken yet, and the answers of the
// input and the service.
struct FakeLink : io::CommandPort, CardLink {
    std::string sent;
    size_t taken = 0;
    size_t perRead = 1u << 20;       // the most bytes one read() hands over
    bool room = true;                // whether an answer finds room
    size_t answersLeft = SIZE_MAX;   // the answers that still find room
    std::string received;            // every answer, as the computer reads them

    size_t read(uint8_t* to, size_t n) override {
        const size_t k = std::min({n, sent.size() - taken, perRead});
        sent.copy(reinterpret_cast<char*>(to), k, taken);
        taken += k;
        return k;
    }

    bool answer(const uint8_t* head, size_t headBytes, const uint8_t* body,
                size_t bodyBytes) override {
        if (!room || answersLeft == 0) {
            return false;
        }
        if (answersLeft != SIZE_MAX) {
            --answersLeft;
        }
        received.append(reinterpret_cast<const char*>(head), headBytes);
        if (bodyBytes > 0) {
            received.append(reinterpret_cast<const char*>(body), bodyBytes);
        }
        return true;
    }
};

static uint32_t restarts = 0;

static void countRestart() {
    restarts = restarts + 1;
}

// Gets the CRC-32 of a text as zlib.crc32() computes it, bit by bit.
static uint32_t crc(const std::string& s) {
    uint32_t c = 0xFFFFFFFF;
    for (const char ch : s) {
        c ^= uint8_t(ch);
        for (int b = 0; b < 8; ++b) {
            c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
        }
    }
    return ~c;
}

// Gets the command and the bytes of one chunk.
static std::string chunk(const std::string& bytes, uint32_t sum) {
    char header[64];
    snprintf(header, sizeof header, "CARD DATA %u %08x\n", unsigned(bytes.size()), unsigned(sum));
    return header + bytes;
}

static std::string chunk(const std::string& bytes) {
    return chunk(bytes, crc(bytes));
}

// A card with its files, the computer, and the service between them.
struct Rig {
    FakeCard card;
    TestService storage{card};
    FakeLink link;
    io::CommandInput input{link};
    CardService service;

    explicit Rig(const CardResource* resources = nullptr, size_t count = 0)
        : service(link, storage, countRestart, resources, count) {
        TEST_ASSERT_TRUE(storage.mount());
        TEST_ASSERT_TRUE(input.add(CardService::PREFIX, service));
        restarts = 0;
        GPT2_CNT = 0;
    }

    // Runs one pass of the main loop: the input, the service and the card.
    void step() {
        input.update();
        service.update();
        storage.serveAll();
    }

    // Sends bytes, then runs the input, the service and the card until all have nothing left to
    // do.
    void send(const std::string& bytes) {
        link.sent += bytes;
        for (uint32_t i = 0; i < PASSES; ++i) {
            step();
        }
    }

    // Gets the answers since the last call, each without its line break, joined by a |. Only
    // answers without a body read well so.
    std::string answers() {
        std::string joined;
        size_t at = 0;
        while (at < link.received.size()) {
            const size_t end = link.received.find('\n', at);
            joined += (joined.empty() ? "" : "|") + link.received.substr(at, end - at);
            at = end + 1;
        }
        link.received.clear();
        return joined;
    }

    // Gets the raw answers since the last call.
    std::string raw() {
        std::string all;
        all.swap(link.received);
        return all;
    }
};

void setUp() {}
void tearDown() {}

static std::string pattern(size_t n, uint32_t seed) {
    std::string s(n, '\0');
    for (size_t i = 0; i < n; ++i) {
        s[i] = char((i * 7 + seed * 13 + (i >> 8)) & 0xFF);
    }
    return s;
}

static void testHello() {
    Rig rig;
    rig.send("CARD HELLO k3x\n");
    const std::string ready =
        std::string("CARD HELLO k3x READY ") + FIRMWARE_VERSION + " " + FIRMWARE_BUILD;
    TEST_ASSERT_EQUAL_STRING(ready.c_str(), rig.answers().c_str());
    FakeCard none;
    none.present = false;
    TestService storage(none);
    TEST_ASSERT_FALSE(storage.mount());
    FakeLink link;
    io::CommandInput input(link);
    CardService service(link, storage, countRestart);
    TEST_ASSERT_TRUE(input.add(CardService::PREFIX, service));
    link.sent = "CARD HELLO w\n";
    // The first pass holds the line until the service has begun.
    for (int i = 0; i < 2; ++i) {
        input.update();
        service.update();
    }
    TEST_ASSERT_EQUAL_STRING("CARD HELLO w FAIL no card answers\n", link.received.c_str());
}

static void testPut() {
    Rig rig;
    const std::string file = pattern(10000, 1);
    rig.send("CARD PUT /games/a/game.yml 10000\n");
    TEST_ASSERT_EQUAL_STRING("CARD OPEN", rig.answers().c_str());
    TEST_ASSERT_TRUE(rig.service.busy());
    rig.send(chunk(file.substr(0, 4096)));
    rig.send(chunk(file.substr(4096, 4096)));
    rig.send(chunk(file.substr(8192)));
    TEST_ASSERT_EQUAL_STRING("CARD OK 4096|CARD OK 8192|CARD DONE 10000", rig.answers().c_str());
    TEST_ASSERT_FALSE(rig.service.busy());
    TEST_ASSERT_TRUE(rig.card.files["/games/a/game.yml"] == file);
    // A shorter file in its place leaves nothing of the longer one.
    rig.send("CARD PUT /games/a/game.yml 3\n" + chunk("abc"));
    TEST_ASSERT_EQUAL_STRING("CARD OPEN|CARD DONE 3", rig.answers().c_str());
    TEST_ASSERT_EQUAL_STRING("abc", rig.card.files["/games/a/game.yml"].c_str());
    // A path may hold spaces.
    rig.send("CARD PUT /video/my clip.rgb 2\n" + chunk("xy"));
    TEST_ASSERT_EQUAL_STRING("CARD OPEN|CARD DONE 2", rig.answers().c_str());
    TEST_ASSERT_EQUAL_STRING("xy", rig.card.files["/video/my clip.rgb"].c_str());
}

static void testEmpty() {
    Rig rig;
    rig.card.files["/config.yml"] = "old";
    rig.send("CARD PUT /config.yml 0\n");
    TEST_ASSERT_EQUAL_STRING("CARD DONE 0", rig.answers().c_str());
    TEST_ASSERT_EQUAL_STRING("", rig.card.files["/config.yml"].c_str());
    TEST_ASSERT_FALSE(rig.service.busy());
}

static void testChecksum() {
    Rig rig;
    // 0xCBF43926 is the CRC-32 of "123456789" that zlib.crc32() gives.
    rig.send("CARD PUT /config.yml 9\n" + chunk("123456789", 0xCBF43927));
    TEST_ASSERT_EQUAL_STRING("CARD OPEN|CARD FAIL checksum", rig.answers().c_str());
    TEST_ASSERT_EQUAL_STRING("", rig.card.files["/config.yml"].c_str());
    TEST_ASSERT_TRUE(rig.service.busy());
    rig.send(chunk("123456789", 0xCBF43926));
    TEST_ASSERT_EQUAL_STRING("CARD DONE 9", rig.answers().c_str());
    TEST_ASSERT_EQUAL_STRING("123456789", rig.card.files["/config.yml"].c_str());
}

static void testRefusals() {
    Rig rig;
    const std::string tooLong = "/" + std::string(FILE_PATH_BYTES, 'x');
    const std::string lines[] = {
        "CARD PUT config.yml 4\n",
        "CARD PUT /games/../config.yml 4\n",
        "CARD PUT " + tooLong + " 4\n",
        "CARD PUT /config.yml\n",
        "CARD PUT /config.yml -4\n",
        "CARD PUT /config.yml 4x\n",
        "CARD GET config.yml\n",
        "CARD LIST " + tooLong + "\n",
        "CARD MOVE /a /b\n",
        "CARD MOVE /a\t../b\n",
    };
    for (const std::string& line : lines) {
        rig.send(line);
        const std::string answer = rig.answers();
        TEST_ASSERT_EQUAL_STRING_LEN("CARD FAIL ", answer.c_str(), 10);
        TEST_ASSERT_FALSE(rig.service.busy());
    }
    rig.send("CARD DATA 3 0\n");
    TEST_ASSERT_EQUAL_STRING("CARD FAIL no file is being received", rig.answers().c_str());
    rig.send("CARD FORMAT\n");
    TEST_ASSERT_EQUAL_STRING("CARD FAIL unknown command", rig.answers().c_str());
    // A chunk past the file, a chunk larger than CHUNK_BYTES and a malformed chunk end the file.
    rig.send("CARD PUT /config.yml 4\nCARD DATA 5 0\n");
    TEST_ASSERT_EQUAL_STRING("CARD OPEN|CARD FAIL the chunk is empty, too large or runs past "
                             "the file",
                             rig.answers().c_str());
    rig.send("CARD PUT /big 100000\nCARD DATA " + std::to_string(CardService::CHUNK_BYTES + 1) +
             " 0\n");
    TEST_ASSERT_EQUAL_STRING("CARD OPEN|CARD FAIL the chunk is empty, too large or runs past "
                             "the file",
                             rig.answers().c_str());
    rig.send("CARD PUT /big 10000\nCARD DATA 10 xyz\n");
    TEST_ASSERT_EQUAL_STRING("CARD OPEN|CARD FAIL DATA takes a size and a checksum",
                             rig.answers().c_str());
    TEST_ASSERT_FALSE(rig.service.busy());
}

static void testCardFails() {
    Rig rig;
    rig.card.failWrites = true;
    rig.send("CARD PUT /config.yml 3\n" + chunk("abc"));
    TEST_ASSERT_EQUAL_STRING("CARD OPEN|CARD FAIL the card did not take the chunk",
                             rig.answers().c_str());
    TEST_ASSERT_FALSE(rig.service.busy());
    rig.card.failWrites = false;
    rig.send("CARD DATA 3 0\n");
    TEST_ASSERT_EQUAL_STRING("CARD FAIL no file is being received", rig.answers().c_str());
}

static void testQuiet() {
    Rig rig;
    rig.send("CARD PUT /config.yml 8\n");
    TEST_ASSERT_EQUAL_STRING("CARD OPEN", rig.answers().c_str());
    GPT2_CNT = (CardService::QUIET_MS - 1) * US_PER_MS;
    rig.send("");
    TEST_ASSERT_EQUAL_STRING("", rig.answers().c_str());
    GPT2_CNT = CardService::QUIET_MS * US_PER_MS;
    rig.send("");
    TEST_ASSERT_EQUAL_STRING("CARD FAIL no byte for too long", rig.answers().c_str());
    TEST_ASSERT_FALSE(rig.service.busy());
    // Inside a chunk as well.
    rig.send("CARD PUT /config.yml 8\n" + std::string("CARD DATA 8 0\nabcd"));
    TEST_ASSERT_EQUAL_STRING("CARD OPEN", rig.answers().c_str());
    GPT2_CNT = GPT2_CNT + CardService::QUIET_MS * US_PER_MS;
    rig.send("");
    TEST_ASSERT_EQUAL_STRING("CARD FAIL no byte for too long", rig.answers().c_str());
}

static void testRestart() {
    Rig rig;
    rig.send("CARD RESTART\n");
    TEST_ASSERT_EQUAL_STRING("CARD RESTARTING", rig.answers().c_str());
    TEST_ASSERT_EQUAL_UINT32(0, restarts);
    GPT2_CNT = (CardService::RESTART_MS - 1) * US_PER_MS;
    rig.send("");
    TEST_ASSERT_EQUAL_UINT32(0, restarts);
    GPT2_CNT = CardService::RESTART_MS * US_PER_MS;
    rig.service.update();
    TEST_ASSERT_EQUAL_UINT32(1, restarts);
}

static void testSlow() {
    Rig rig;
    rig.link.perRead = 1;
    const std::string file = pattern(5000, 2);
    rig.link.sent =
        "CARD PUT /slow.bin 5000\n" + chunk(file.substr(0, 4096)) + chunk(file.substr(4096));
    // A byte at a time takes a pass for every byte.
    for (size_t i = 0; i < rig.link.sent.size() * 2; ++i) {
        rig.step();
    }
    TEST_ASSERT_EQUAL_STRING("CARD OPEN|CARD OK 4096|CARD DONE 5000", rig.answers().c_str());
    TEST_ASSERT_TRUE(rig.card.files["/slow.bin"] == file);
}

// Gets the answer GET gives for a file: its size, each chunk with its line from byte `from` on,
// and the end.
static std::string getAnswer(const std::string& file, size_t from = 0) {
    std::string out = "CARD SIZE " + std::to_string(file.size()) + "\n";
    for (size_t at = from; at < file.size(); at += CardService::SEND_BYTES) {
        const std::string part = file.substr(at, CardService::SEND_BYTES);
        char line[64];
        snprintf(line, sizeof line, "CARD DATA %u %08x %u\n", unsigned(part.size()),
                 unsigned(crc(part)), unsigned(at));
        out += line + part;
    }
    return out + "CARD DONE " + std::to_string(file.size()) + "\n";
}

static void testGet() {
    Rig rig;
    const std::string file = pattern(10000, 3);
    rig.card.files["/log-a.txt"] = file;
    rig.send("CARD GET /log-a.txt\n");
    TEST_ASSERT_TRUE(rig.raw() == getAnswer(file));
    rig.send("CARD GET /missing.yml\n");
    TEST_ASSERT_EQUAL_STRING("CARD SIZE 0|CARD DONE 0", rig.answers().c_str());
    // A file that grows after the first chunk is sent at the size it had.
    rig.link.sent += "CARD GET /log-a.txt\n";
    for (int i = 0; i < 4; ++i) {
        rig.step();
    }
    rig.card.files["/log-a.txt"] += "a line written meanwhile\n";
    rig.send("");
    TEST_ASSERT_TRUE(rig.raw() == getAnswer(file));
}

static void testGetFrom() {
    Rig rig;
    const std::string file = pattern(CardService::CHUNK_BYTES + 5000, 6);
    rig.card.files["/video/a b.rgb"] = file;
    rig.send("CARD GET /video/a b.rgb\t7000\n");
    TEST_ASSERT_TRUE(rig.raw() == getAnswer(file, 7000));
    // A start at the end or past it sends no chunk.
    const std::string size = std::to_string(file.size());
    rig.send("CARD GET /video/a b.rgb\t" + size + "\n");
    TEST_ASSERT_EQUAL_STRING(("CARD SIZE " + size + "|CARD DONE " + size).c_str(),
                             rig.answers().c_str());
    rig.send("CARD GET /video/a b.rgb\t99999999\n");
    TEST_ASSERT_EQUAL_STRING(("CARD SIZE " + size + "|CARD DONE " + size).c_str(),
                             rig.answers().c_str());
    rig.send("CARD GET /video/a b.rgb\tlater\n");
    TEST_ASSERT_EQUAL_STRING("CARD FAIL GET takes a path and the byte to start at",
                             rig.answers().c_str());
    rig.send("CARD GET video\t0\n");
    TEST_ASSERT_EQUAL_STRING("CARD FAIL the path is no full path on the card",
                             rig.answers().c_str());
}

// Counts the chunks in raw answers.
static size_t dataLines(const std::string& raw) {
    size_t n = 0;
    for (size_t at = raw.find("CARD DATA "); at != std::string::npos;
         at = raw.find("CARD DATA ", at + 1)) {
        ++n;
    }
    return n;
}

static void testGetLarge() {
    Rig rig;
    const std::string file = pattern(2 * CardService::CHUNK_BYTES + 5000, 5);
    rig.card.files["/video/a.rgb"] = file;
    rig.send("CARD GET /video/a.rgb\n");
    TEST_ASSERT_TRUE(rig.raw() == getAnswer(file));
    TEST_ASSERT_EQUAL_UINT32(CardService::CHUNK_BYTES, rig.card.largestRead);
    // The pass in which the first read ends sends the size and SENDS_PER_PASS chunks, the next
    // pass as many again.
    rig.link.sent += "CARD GET /video/a.rgb\n";
    rig.step();
    rig.step();
    TEST_ASSERT_EQUAL_UINT32(CardService::SENDS_PER_PASS, dataLines(rig.raw()));
    rig.step();
    TEST_ASSERT_EQUAL_UINT32(CardService::SENDS_PER_PASS, dataLines(rig.raw()));
    rig.send("");
    rig.raw();
    // A link with room for three answers takes the size and two chunks. The rest leave once it
    // has room again, in order.
    rig.link.answersLeft = 3;
    rig.link.sent += "CARD GET /video/a.rgb\n";
    rig.step();
    rig.step();
    rig.step();
    std::string got = rig.raw();
    TEST_ASSERT_EQUAL_UINT32(2, dataLines(got));
    rig.link.answersLeft = SIZE_MAX;
    rig.send("");
    got += rig.raw();
    TEST_ASSERT_TRUE(got == getAnswer(file));
}

static void testList() {
    Rig rig;
    rig.card.files["/config.yml"] = "a: 1\n";
    rig.card.files["/games/star/game.yml"] = "format: 1\n";
    rig.send("CARD LIST /\n");
    TEST_ASSERT_EQUAL_STRING("CARD ENTRY F 5 config.yml|CARD ENTRY D 0 games|CARD END 2",
                             rig.answers().c_str());
    // More entries than one page holds come over several pages, each once.
    for (int i = 0; i < 100; ++i) {
        rig.card.files["/many/file-with-a-long-name-" + std::to_string(1000 + i) + ".wav"] = "x";
    }
    rig.send("CARD LIST /many\n");
    // Each entry takes two passes, its answer and the step behind it.
    for (int i = 0; i < 4; ++i) {
        rig.send("");
    }
    const std::string answer = rig.answers();
    TEST_ASSERT_TRUE(answer.find("CARD ENTRY F 1 file-with-a-long-name-1000.wav|") == 0);
    TEST_ASSERT_TRUE(answer.find("file-with-a-long-name-1099.wav|CARD END 100") !=
                     std::string::npos);
    rig.send("CARD LIST /nothing\n");
    TEST_ASSERT_EQUAL_STRING("CARD FAIL no such directory", rig.answers().c_str());
}

static void testMove() {
    Rig rig;
    rig.card.files["/config.yml"] = "old";
    rig.card.files["/config.yml.part"] = "new";
    rig.send("CARD MOVE /config.yml.part\t/config.yml\n");
    TEST_ASSERT_EQUAL_STRING("CARD MOVED", rig.answers().c_str());
    TEST_ASSERT_EQUAL_STRING("new", rig.card.files["/config.yml"].c_str());
    TEST_ASSERT_EQUAL_UINT32(0, rig.card.files.count("/config.yml.part"));
    rig.send("CARD MOVE /gone\t/config.yml\n");
    TEST_ASSERT_EQUAL_STRING("CARD FAIL the file does not move", rig.answers().c_str());
}

static void testNoRoom() {
    Rig rig;
    const std::string file = pattern(5000, 4);
    rig.card.files["/a.bin"] = file;
    rig.link.room = false;
    rig.send("CARD GET /a.bin\n");
    TEST_ASSERT_EQUAL_STRING("", rig.raw().c_str());
    TEST_ASSERT_TRUE(rig.service.busy());
    rig.link.room = true;
    rig.send("");
    TEST_ASSERT_TRUE(rig.raw() == getAnswer(file));
}

static void testDelete() {
    Rig rig;
    rig.card.files["/games/star/game.yml"] = "format: 1\n";
    rig.card.files["/log-b.txt"] = "x";
    rig.card.emptyDirs.insert("/old");
    rig.send("CARD DELETE /log-b.txt\n");
    TEST_ASSERT_EQUAL_STRING("CARD DELETED", rig.answers().c_str());
    TEST_ASSERT_EQUAL_UINT32(0, rig.card.files.count("/log-b.txt"));
    rig.send("CARD DELETE /old\n");
    TEST_ASSERT_EQUAL_STRING("CARD DELETED", rig.answers().c_str());
    rig.send("CARD DELETE /games/star\n");
    TEST_ASSERT_EQUAL_STRING("CARD FAIL the path does not go", rig.answers().c_str());
    TEST_ASSERT_EQUAL_UINT32(1, rig.card.files.count("/games/star/game.yml"));
    rig.send("CARD DELETE /gone\n");
    TEST_ASSERT_EQUAL_STRING("CARD FAIL the path does not go", rig.answers().c_str());
    rig.send("CARD DELETE /\n");
    TEST_ASSERT_EQUAL_STRING("CARD FAIL the root stays", rig.answers().c_str());
}

static void testGuarded() {
    const std::string refused = "CARD FAIL the running game uses the path";
    Rig rig;
    rig.card.files["/games/a/game.yml"] = "1";
    rig.card.files["/games/b/game.yml"] = "2";
    rig.card.files["/c"] = "3";
    rig.send("CARD PUT /games/a/new 4\n");
    TEST_ASSERT_EQUAL_STRING("CARD OPEN", rig.answers().c_str());
    rig.service.guard("/games/a");
    rig.send(chunk("abcd"));
    TEST_ASSERT_EQUAL_STRING(refused.c_str(), rig.answers().c_str());
    // Inside the directory, onto it and onto a directory that holds it.
    rig.send("CARD PUT /games/a/x 1\n");
    TEST_ASSERT_EQUAL_STRING(refused.c_str(), rig.answers().c_str());
    rig.send("CARD MOVE /c\t/games/a/c\n");
    TEST_ASSERT_EQUAL_STRING(refused.c_str(), rig.answers().c_str());
    rig.send("CARD MOVE /games/a\t/games/z\n");
    TEST_ASSERT_EQUAL_STRING(refused.c_str(), rig.answers().c_str());
    rig.send("CARD DELETE /games/a/game.yml\n");
    TEST_ASSERT_EQUAL_STRING(refused.c_str(), rig.answers().c_str());
    rig.send("CARD DELETE /games\n");
    TEST_ASSERT_EQUAL_STRING(refused.c_str(), rig.answers().c_str());
    TEST_ASSERT_EQUAL_UINT32(1, rig.card.files.count("/games/a/game.yml"));
    TEST_ASSERT_EQUAL_UINT32(0, rig.card.files.count("/games/a/new"));
    // Beside it, everything goes on.
    rig.send("CARD MOVE /c\t/d\n");
    TEST_ASSERT_EQUAL_STRING("CARD MOVED", rig.answers().c_str());
    rig.send("CARD DELETE /games/b/game.yml\n");
    TEST_ASSERT_EQUAL_STRING("CARD DELETED", rig.answers().c_str());
    rig.send("CARD CHECK\n");
    TEST_ASSERT_EQUAL_STRING("CARD END 0", rig.answers().c_str());
    rig.send("CARD GET /games/a/game.yml\n");
    TEST_ASSERT_TRUE(rig.raw() == getAnswer("1"));
    rig.service.guard(nullptr);
    rig.send("CARD MOVE /d\t/games/a/d\n");
    TEST_ASSERT_EQUAL_STRING("CARD MOVED", rig.answers().c_str());

    // The replay being written is guarded as the game's directory is.
    const std::string replay = "/replays/a-000002.run.json";
    rig.card.files[replay] = "{";
    rig.card.files["/replays/a-000001.run.json"] = "{}";
    rig.service.guardReplay(replay.c_str());
    rig.send("CARD PUT " + replay + " 1\n");
    TEST_ASSERT_EQUAL_STRING(refused.c_str(), rig.answers().c_str());
    rig.send("CARD DELETE " + replay + "\n");
    TEST_ASSERT_EQUAL_STRING(refused.c_str(), rig.answers().c_str());
    rig.send("CARD DELETE /replays\n");
    TEST_ASSERT_EQUAL_STRING(refused.c_str(), rig.answers().c_str());
    rig.send("CARD MOVE /games/a/d\t" + replay + "\n");
    TEST_ASSERT_EQUAL_STRING(refused.c_str(), rig.answers().c_str());
    rig.send("CARD GET " + replay + "\n");
    TEST_ASSERT_TRUE(rig.raw() == getAnswer("{"));
    rig.send("CARD DELETE /replays/a-000001.run.json\n");
    TEST_ASSERT_EQUAL_STRING("CARD DELETED", rig.answers().c_str());
    rig.service.guardReplay(nullptr);
    rig.send("CARD DELETE " + replay + "\n");
    TEST_ASSERT_EQUAL_STRING("CARD DELETED", rig.answers().c_str());
}

// The resources of the check: a film of three reads, a sound, a file the card holds with other
// bytes of the same size, one it holds shorter, and a config whose copy belongs to the machine.
static const std::string FILM = pattern(2 * CardService::CHUNK_BYTES + 1000, 1);
static const std::string OLD = pattern(300, 2);
static CardResource checked[] = {
    {"/video/film.rgb", uint32_t(FILM.size()), crc(FILM), false},
    {"/audio/sound.wav", 5, 0x12345678, false},
    {"/old.bin", uint32_t(OLD.size()), crc(OLD), false},
    {"/short.bin", 99, 0, false},
    {"/config.yml", 40, 0, true},
};
constexpr size_t CHECKED = sizeof checked / sizeof checked[0];

static void fillCard(FakeCard& card) {
    card.files["/video/film.rgb"] = FILM;
    card.files["/old.bin"] = pattern(300, 3);
    card.files["/short.bin"] = "abc";
    card.files["/config.yml"] = "a: 1\n";
}

static void testCheck() {
    Rig rig(checked, CHECKED);
    fillCard(rig.card);
    rig.send("CARD CHECK\n");
    rig.send("");
    TEST_ASSERT_EQUAL_STRING(
        "CARD RESOURCE OK /video/film.rgb|CARD RESOURCE MISSING /audio/sound.wav|"
        "CARD RESOURCE OUTDATED /old.bin|CARD RESOURCE OUTDATED /short.bin|"
        "CARD RESOURCE OK /config.yml|CARD END 5",
        rig.answers().c_str());
    TEST_ASSERT_EQUAL_UINT32(CardService::CHUNK_BYTES, rig.card.largestRead);
    rig.card.files.erase("/config.yml");
    rig.send("CARD CHECK\n");
    rig.send("");
    TEST_ASSERT_NOT_NULL(strstr(rig.answers().c_str(), "CARD RESOURCE MISSING /config.yml"));
}

// Gets the count of the card's warning whose text starts with a beginning, 0 where none came.
static uint32_t cardWarnings(const char* beginning) {
    for (uint8_t i = 0; i < warningList.count(); ++i) {
        WarningEntry e;
        if (warningList.read(i, e) && strcmp(e.who, "card") == 0 &&
            strncmp(e.text, beginning, strlen(beginning)) == 0) {
            return e.count;
        }
    }
    return 0;
}

static void testStartLook() {
    const char* const text = "2 resources missing or of another size, first /audio/sound.wav";
    const uint32_t before = cardWarnings(text);
    {
        Rig rig(checked, CHECKED);
        fillCard(rig.card);
        rig.send("");
        TEST_ASSERT_EQUAL_UINT32(before + 1, cardWarnings(text));
        // The look at the start answers nothing.
        TEST_ASSERT_EQUAL_STRING("", rig.answers().c_str());
    }
    static CardResource inPlace[] = {{"/video/film.rgb", uint32_t(FILM.size()), crc(FILM), false}};
    Rig rig(inPlace, 1);
    fillCard(rig.card);
    const uint8_t warnings = warningList.count();
    rig.send("");
    TEST_ASSERT_EQUAL_UINT8(warnings, warningList.count());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testHello);
    RUN_TEST(testPut);
    RUN_TEST(testEmpty);
    RUN_TEST(testChecksum);
    RUN_TEST(testRefusals);
    RUN_TEST(testCardFails);
    RUN_TEST(testQuiet);
    RUN_TEST(testRestart);
    RUN_TEST(testSlow);
    RUN_TEST(testGet);
    RUN_TEST(testGetFrom);
    RUN_TEST(testGetLarge);
    RUN_TEST(testList);
    RUN_TEST(testMove);
    RUN_TEST(testNoRoom);
    RUN_TEST(testDelete);
    RUN_TEST(testGuarded);
    RUN_TEST(testCheck);
    RUN_TEST(testStartLook);
    return UNITY_END();
}
