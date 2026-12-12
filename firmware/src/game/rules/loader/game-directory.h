// Reads and removes a file in a game's directory on the card, /games/<id>/<name>, while no game
// runs. The host's pages of a game's statistics read the file of its machine variables with it and
// remove that file when the statistics are reset.
//
// Design: docs/firmware/game-files.md, Machine variables.
#pragma once
#include "components/file-system.h"
#include "components/slide-files.h"
#include <stddef.h>

class GameDirectory {
public:
    /// Reads a file of a game's directory whole into @p text.
    ///
    /// @param id     The game's directory below /games, such as "star-hunt".
    /// @param name   The file's name, such as "machine.yml".
    /// @param bytes  Set to the bytes read, 0 for a missing file.
    /// @param wait   Runs while the file waits for the card. Without it, the read waits as
    ///               FileRequest::wait() does.
    /// @return       False where the card cannot read the file or the file takes more than
    ///               @p room. A missing file reads as 0 bytes and true.
    /// @note         The main loop, while no game runs, since it waits for the card.
    static bool read(const FileSystem& files, const char* id, const char* name, char* text,
                     size_t room, size_t& bytes, CardWait* wait = nullptr);

    /// Removes a file of a game's directory.
    ///
    /// @return  False where the card keeps the file. A missing file counts as removed.
    /// @note    The main loop, while no game runs, since it waits for the card.
    static bool remove(const FileSystem& files, const char* id, const char* name,
                       CardWait* wait = nullptr);
};
