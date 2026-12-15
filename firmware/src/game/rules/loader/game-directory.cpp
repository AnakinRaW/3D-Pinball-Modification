#include "game-directory.h"
#include "logging/debug-log.h"
#include <stdio.h>

namespace {
/// The longest path of a file, its end included.
constexpr size_t PATH_BYTES = 96;   // /games/, an id of 31 characters and the file's name

/// Waits for a request to end.
bool finish(FileRequest& r, CardWait* wait) {
    while (wait != nullptr && r.status() == FileStatus::PENDING) {
        wait->waiting();
    }
    return r.wait();
}
}   // namespace

bool GameDirectory::read(const FileSystem& files, const char* id, const char* name, char* text,
                         size_t room, size_t& bytes, CardWait* wait) {
    char path[PATH_BYTES];
    snprintf(path, sizeof path, "/games/%s/%s", id, name);
    bytes = 0;
    FileRequest r;
    files.openFull(path).read(0, text, room, r);
    if (!finish(r, wait) || r.fileSize() > room) {
        DEBUG_LOG("GameDirectory::read: %s cannot be read whole\n", path);
        return false;
    }
    bytes = r.bytes();
    return true;
}

bool GameDirectory::remove(const FileSystem& files, const char* id, const char* name,
                           CardWait* wait) {
    char path[PATH_BYTES];
    snprintf(path, sizeof path, "/games/%s/%s", id, name);
    FileRequest r;
    const FileWriter file = files.openFull(path);
    file.remove(r);
    if (finish(r, wait)) {
        return true;
    }
    // The removal fails for a missing file as well, which a read tells apart: it finds no bytes.
    char probe = 0;
    file.read(0, &probe, 1, r);
    if (finish(r, wait) && r.fileSize() == 0) {
        return true;
    }
    DEBUG_LOG("GameDirectory::remove: the card keeps %s\n", path);
    return false;
}
