// Opens the functions of the file system that only the game host calls to the host. The file system
// keeps them private, so a game cannot call them through its Machine.
//
// Design: docs/firmware/game-abstraction.md, Host.
#pragma once
#include "components/file-system.h"

class FileSystemAccess {
public:
    /// Names the game in whose directory the file system's open() opens files.
    ///
    /// @param game  The game's id, such as "a". It stays in place while the game runs.
    /// @note        The main loop, while no file request of the game before is pending.
    static void use(FileSystem& files, const char* game) { files.use(game); }

    /// Names the card's root as the directory the file system's open() opens files in, until
    /// use() names a game.
    ///
    /// @note  The main loop, while no file request of a game is pending.
    static void useRoot(FileSystem& files) { files.useRoot(); }

    /// Gets a file at any place of the card.
    ///
    /// @param path  The file's full path, such as "/config.yml".
    /// @note        Touches no card.
    static FileWriter openFull(const FileSystem& files, const char* path) {
        return files.openFull(path);
    }
};
