// The memory card for the computer tests. Its files lie in memory, each as a string that a test
// fills and reads under the file's full path. The storage task is played by the test, which serves
// the waiting requests when it wants them served.
//
// A test takes the card with the least it needs: ReadOnlyCard for code that only reads, MemoryCard
// for code that writes files, and DirectoryCard for code that lists, moves or removes them. A test
// that watches the card or makes it fail derives from one of them.
#pragma once
#include "drivers/storage-service.h"
#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

/// A card whose files are read alone. Every write, listing, move and removal fails, and so does
/// opening a missing file.
struct ReadOnlyCard : CardFiles {
    std::map<std::string, std::string> files;
    std::string slotPath[SLOTS];   // the file each slot holds
    bool present = true;           // a card answers

    bool mount() override { return present; }
    bool remount() override { return present; }
    uint32_t failedTransfers() const override { return 0; }
    uint32_t errorCode() const override { return 0; }

    bool open(uint8_t slot, const char* path, bool) override {
        if (files.count(path) == 0) {
            return false;
        }
        slotPath[slot] = path;
        return true;
    }

    void close(uint8_t) override {}
    uint32_t size(uint8_t slot) override { return uint32_t(files[slotPath[slot]].size()); }

    bool read(uint8_t slot, uint32_t at, uint8_t* to, size_t n, size_t& got) override {
        const std::string& f = files[slotPath[slot]];
        got = at >= f.size() ? 0 : std::min(n, f.size() - at);
        f.copy(reinterpret_cast<char*>(to), got, at);
        return true;
    }

    bool write(uint8_t, uint32_t, const uint8_t*, size_t) override { return false; }
    bool cut(uint8_t, uint32_t) override { return false; }
    bool commit(uint8_t) override { return false; }
};

/// A card whose files are read alone, and whose next reads fail as often as a test sets.
struct FailingCard : ReadOnlyCard {
    uint32_t failNext = 0;   // reads that fail from now on

    bool read(uint8_t slot, uint32_t at, uint8_t* to, size_t n, size_t& got) override {
        if (failNext > 0) {
            failNext = failNext - 1;
            return false;
        }
        return ReadOnlyCard::read(slot, at, to, n, got);
    }
};

/// A card whose files are read and written. Opening a missing file for writing creates it. The card
/// knows no directories, so every listing, move and removal fails.
struct MemoryCard : ReadOnlyCard {
    bool open(uint8_t slot, const char* path, bool writes) override {
        if (writes) {
            files[path];
        }
        return ReadOnlyCard::open(slot, path, writes);
    }

    bool write(uint8_t slot, uint32_t at, const uint8_t* data, size_t n) override {
        std::string& f = files[slotPath[slot]];
        if (f.size() < at + n) {
            f.resize(at + n);
        }
        f.replace(at, n, reinterpret_cast<const char*>(data), n);
        return true;
    }

    bool cut(uint8_t slot, uint32_t size) override {
        files[slotPath[slot]].resize(size);
        return true;
    }

    bool commit(uint8_t) override { return true; }
};

/// A card whose files are read, written, listed, moved and removed. A directory is every path above
/// a file.
struct DirectoryCard : MemoryCard {
    /// Lists the files and the directories right below a path, each line as the storage driver
    /// writes it. The root lists on an empty card as well, and any other path needs a file below
    /// it.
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
        for (size_t i = first; i < lines.size() && got + lines[i].size() <= n; ++i) {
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

    bool remove(const char* path) override { return files.erase(path) > 0; }
};

/// The storage service with the storage task played by the test. A caller that waits for a request
/// never gets on, so a test hangs where code waits that must not.
struct NoWaitService : StorageService {
    explicit NoWaitService(CardFiles& card) : StorageService(card) {}

    /// Serves every waiting request.
    void serveAll() {
        while (serveNext()) {
        }
    }
};

/// The storage service with the storage task played by the test. A caller that waits for a request
/// serves the next one, as the storage task would meanwhile.
struct TestService : NoWaitService {
    explicit TestService(CardFiles& card) : NoWaitService(card) {}
    void pause() override { serveNext(); }
};
