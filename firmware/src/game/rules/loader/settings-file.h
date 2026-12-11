// The file that keeps the values of a game's settings on the card, /games/<id>/settings.yml. Each
// setting stands on one line as "name: value", a whole number or the name of one of its options.
// A value the file lacks, one out of its range and a name the game does not declare leave the
// setting at its default, so a game whose settings changed reads an older file.
//
// Design: docs/firmware/game-files.md, Settings.
#pragma once
#include "components/file-system.h"
#include "components/slide-files.h"
#include "game/rules/interpreter/game-definition.h"
#include <stddef.h>
#include <stdint.h>

class SettingsFile {
public:
    /// The file in a game's directory.
    static constexpr const char* NAME = "settings.yml";   // game-files.md: the settings' file
    /// The longest text of the file.
    static constexpr size_t TEXT_BYTES = 512;   // a decision: 8 settings of 64 characters

    /// Reads a game's settings from the card into @p values.
    ///
    /// @param id      The game's directory below /games, such as "star-hunt".
    /// @param values  Takes the value of each setting of @p d, an option's number for a setting
    ///                with options. A setting the file leaves out takes its default.
    /// @param wait    Runs while the file waits for the card. Without it, the read waits as
    ///                FileRequest::wait() does.
    /// @return        False where the card cannot read the file, which gives the defaults. A
    ///                missing file gives them as well, and true.
    /// @note          The main loop, while no game runs, since it waits for the card.
    static bool read(const FileSystem& files, const char* id, const GameDefinition& d,
                     int32_t* values, CardWait* wait = nullptr);

    /// Writes a game's settings to the card.
    ///
    /// @param values  The value of each setting of @p d, as read() gives them.
    /// @return        False where the text finds no room or the card cannot write the file.
    /// @note          The main loop, while no game runs, since it waits for the card.
    static bool write(const FileSystem& files, const char* id, const GameDefinition& d,
                      const int32_t* values, CardWait* wait = nullptr);

    /// Reads the settings from a file's text, as read() does after the card.
    static void parse(const char* text, size_t bytes, const GameDefinition& d, int32_t* values);

    /// Writes the settings as the file's text.
    ///
    /// @return  False where the text needs more than @p room bytes.
    static bool format(const GameDefinition& d, const int32_t* values, char* out, size_t room,
                       size_t& bytes);
};
