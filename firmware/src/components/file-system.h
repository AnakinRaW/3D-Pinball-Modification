// Turns paths into files on the SD card and keeps a game inside its directory. The game's path
// "best" becomes "/games/<id>/best". A path that leaves the directory gives a file whose every
// request fails. A full path reaches any place of the card for the components and the host.
// Before the first game the host names the card's root, where the machine's files lie. Getting a
// file touches no card.
//
// The files and their requests come from drivers/storage-service.h.
//
// Design: docs/firmware/components/file-system.md.
#pragma once
#include "drivers/storage-service.h"

class FileSystem {
public:
    /// Creates the files of a storage driver. No game is named yet.
    ///
    /// @param storage  The driver whose files the component gives.
    explicit FileSystem(StorageService& storage) : storage(storage) {}

    /// Gets a file by its path inside the running game's directory.
    ///
    /// While the host has named the card's root in place of a game, the path counts from there.
    ///
    /// @param path  Names the file inside the directory. "best" gives "/games/<id>/best".
    /// @return      A file whose every request fails for an empty path, a path from the card's
    ///              root, a path with "..", a full path too long for the storage driver, and
    ///              before the host named a game or the card's root.
    /// @note        Touches no card.
    FileWriter open(const char* path) const;

private:
    friend class FileSystemAccess;
    friend class Logger;
    friend class Config;
    friend class Sounds;
    friend class SlideFiles;
    friend class GameLoader;
    friend class SettingsFile;
    friend class GameDirectory;

    /// Gets a file at any place of the card.
    ///
    /// @param path  The file's full path, such as "/config.yml".
    /// @note        Touches no card. The host, the logger, the config, the sounds, the slide files,
    ///              the game loader and the files of a game's directory only.
    FileWriter openFull(const char* path) const;

    /// Names the game in whose directory open() opens files.
    ///
    /// @param game  The game's id, such as "a". It stays in place while the game runs.
    /// @note        The host only, while no file request of the game before is pending.
    void use(const char* game) {
        running = game;
        root = false;
    }

    /// Names the card's root as the directory open() opens files in, until use() names a game.
    ///
    /// "video/intro.rgb" then gives "/video/intro.rgb".
    ///
    /// @note  The host only, for the machine's files, while no file request of a game is pending.
    void useRoot() { root = true; }

    StorageService& storage;
    const char* running = nullptr;   // the running game's id
    bool root = false;               // open() counts from the card's root
};
