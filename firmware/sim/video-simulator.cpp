// The video player in the Arcade's WebAssembly module. The browser puts files on a memory card held
// in JavaScript, the storage service reads them for the file system, and the firmware's video
// player streams their frames into the screen's picture memory as on the machine. The sounds run
// on the simulator's audio driver, which plays the files at the clock's pace, so a video follows
// its sound. The browser takes the driver's commands and plays the same files from its copy of the
// card.
#include "video-simulator.h"
#include <emscripten/bind.h>
#include <emscripten/val.h>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "components/sounds.h"
#include "core/clock.h"
#include "drivers/audio.h"
#include "drivers/storage-service.h"
#include "logging/debug-log.h"

using emscripten::val;

namespace {

constexpr double US_PER_MS = 1000;

// A memory card whose files the browser holds, each a Uint8Array under its path. A read copies
// only the bytes it asks for into the module's memory.
struct BrowserCard : CardFiles {
    std::map<std::string, val> files;
    std::string slotPath[SLOTS];

    bool mount() override { return true; }
    bool remount() override { return true; }
    uint32_t failedTransfers() const override { return 0; }
    uint32_t errorCode() const override { return 0; }
    bool open(uint8_t slot, const char* path, bool writes) override {
        if (writes || files.count(path) == 0) {
            return false;
        }
        slotPath[slot] = path;
        return true;
    }
    void close(uint8_t slot) override { slotPath[slot].clear(); }
    uint32_t size(uint8_t slot) override {
        const auto f = files.find(slotPath[slot]);
        return f == files.end() ? 0 : f->second["length"].as<uint32_t>();
    }
    bool read(uint8_t slot, uint32_t at, uint8_t* to, size_t n, size_t& got) override {
        const auto f = files.find(slotPath[slot]);
        if (f == files.end()) {
            return false;
        }
        const uint32_t length = f->second["length"].as<uint32_t>();
        got = at >= length ? 0 : (n < length - at ? n : length - at);
        if (got != 0) {
            val view = val(emscripten::typed_memory_view(got, to));
            view.call<void>("set", f->second.call<val>("subarray", at, uint32_t(at + got)));
        }
        return true;
    }
    bool write(uint8_t, uint32_t, const uint8_t*, size_t) override { return false; }
    bool cut(uint8_t, uint32_t) override { return false; }
    bool commit(uint8_t) override { return false; }

    /// Lists a directory as the storage driver does: a line "F <size> <name>" for each file and
    /// "D 0 <name>" for each directory, from the entry @p first on, in the order of the names.
    bool list(const char* path, uint32_t first, uint8_t* to, size_t n, size_t& got) override {
        std::string dir = path;
        if (dir.empty() || dir.back() != '/') {
            dir += '/';
        }
        std::vector<std::string> lines;
        std::set<std::string> dirs;
        for (const auto& [name, bytes] : files) {
            if (name.rfind(dir, 0) != 0) {
                continue;
            }
            const std::string rest = name.substr(dir.size());
            const size_t slash = rest.find('/');
            if (slash == std::string::npos) {
                lines.push_back("F " + std::to_string(bytes["length"].as<uint32_t>()) + " " + rest +
                                "\n");
            } else if (dirs.insert(rest.substr(0, slash)).second) {
                lines.push_back("D 0 " + rest.substr(0, slash) + "\n");
            }
        }
        got = 0;
        if (lines.empty()) {
            return false;
        }
        for (size_t i = first; i < lines.size() && got + lines[i].size() <= n; ++i) {
            lines[i].copy(reinterpret_cast<char*>(to) + got, lines[i].size());
            got += lines[i].size();
        }
        return true;
    }
};

// The storage service on the browser's card. The simulator runs one task, which serves the reads
// itself, and a caller that waits for a request serves it on the spot.
struct BrowserService : StorageService {
    explicit BrowserService(CardFiles& card) : StorageService(card) {}

    void pause() override { serveNext(); }
};

BrowserCard card;
BrowserService service(card);
FileSystem files(service);
AudioDriver audio;
Sounds sounds(audio, files);
VideoPlayer* player = nullptr;   // made in videoBegin(), once the screen has begun

// Puts a file on the card, such as "/video/intro.rgb", which a later play reads. A file of the same
// path is replaced.
void cardFile(std::string path, val bytes) {
    card.files[path] = bytes;
}

// Gets the bytes of a file on the card as a Uint8Array, null for a file the card lacks.
val cardBytes(std::string path) {
    const auto f = card.files.find(path);
    return f == card.files.end() ? val::null() : f->second;
}

// Gets the audio driver's commands since the last call, oldest first, each {type, channel, number,
// path, loop, fromSamples, level, ms}. type is play, stop, end or volume, and ms is the simulator's
// clock at the call in milliseconds, with its fraction.
val soundCommands() {
    static const char* const KINDS[] = {"play", "stop", "end", "volume"};
    val out = val::array();
    for (const SoundCommand& c : audio.takeCommands()) {
        val e = val::object();
        e.set("type", KINDS[size_t(c.kind)]);
        e.set("channel", c.channel);
        e.set("number", c.number);
        e.set("path", c.path);
        e.set("loop", c.loop);
        e.set("fromSamples", c.fromSamples);
        e.set("level", c.level);
        e.set("ms", double(c.us) / US_PER_MS);
        out.call<void>("push", e);
    }
    return out;
}

}   // namespace

void videoBegin(Screen& screen, EventQueue& events) {
    if (player != nullptr) {
        return;
    }
    if (!service.mount()) {
        DEBUG_LOG("simulator: the card does not mount\n");
    }
    if (!audio.begin(events)) {
        DEBUG_LOG("simulator: the audio driver gets no queue\n");
    }
    sounds.begin();
    static VideoPlayer made(screen, files, sounds);
    player = &made;
    player->begin();
}

void videoPass(bool playerRuns) {
    if (player == nullptr) {
        return;
    }
    while (service.serveNext()) {
    }
    // The card brings what a block asked for before the next block plays, as the storage task
    // keeps the channels' rings filled on the machine.
    while (audio.step(nowUs())) {
        while (service.serveNext()) {
        }
    }
    if (!playerRuns) {
        return;
    }
    PinballEvents out;
    player->update(nowUs(), out);
}

FileSystem& videoFiles() {
    return files;
}

VideoPlayer* videoPlayer() {
    return player;
}

bool videoCardHolds(const char* path) {
    return card.files.count(path) != 0;
}

Sounds& videoSounds() {
    return sounds;
}

EMSCRIPTEN_BINDINGS(video) {
    emscripten::function("cardFile", &cardFile);
    emscripten::function("cardBytes", &cardBytes);
    emscripten::function("soundCommands", &soundCommands);
}
