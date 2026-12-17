// FileReport takes the mistakes a reader finds in a file of a show, a slide or a host's layout,
// each with the file, the line and the column, as "lights/attract.lights:7:42: lamp "x" unknown"
// names it.
#pragma once
#include <stdint.h>

/// Describes a mistake in a file and where it stands.
struct FileProblem {
    const char* file;   // the file's name, as its reader was handed it
    uint16_t line;      // counted from 1, 0 where the mistake concerns the whole file
    uint16_t column;    // counted from 1, 0 where the mistake concerns the whole file
    const char* text;   // what is wrong, such as "lamp \"x\" unknown"
    /// The entry a warning concerns without its place, such as "mode comet", nullptr for none.
    const char* entry = nullptr;
    /// A second place that explains the problem, nullptr for none.
    const char* alsoFile = nullptr;
    uint16_t alsoLine = 0;
    uint16_t alsoColumn = 0;
};

/// Takes the mistakes a reader finds in a file.
class FileReport {
public:
    /// Takes one mistake.
    ///
    /// @param problem  The mistake. Its texts last until the call returns.
    virtual void found(const FileProblem& problem) = 0;

protected:
    ~FileReport() = default;
};
