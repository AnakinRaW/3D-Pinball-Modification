// The machine's log for the computer tests: one logger on two files in memory, and what a test
// reads from them. logInfo() and logWarning() write into it once a test has called logger.begin(),
// and keep doing so until the program ends.
#pragma once
#include "log-file.h"
#include "logging/logger.h"
#include <string>

constexpr size_t LOG_BUFFER_BYTES = 16384;

/// The files the logger takes in turn. The log of a test starts in logA.
inline LogFile logA;
inline LogFile logB;
inline uint8_t logBuffer[LOG_BUFFER_BYTES];
inline Logger logger(logA, logB, logBuffer, sizeof logBuffer);

/// Gets the log's first file, once the logger's waiting lines have reached it.
inline const std::string& logText() {
    logger.flush();
    // One pass may still end an earlier write, so the second one writes what waits.
    logger.update();
    logger.update();
    return logA.content;
}

/// Gets whether the log holds a text, such as " W lamps no lamp left\n".
inline bool logged(const std::string& text) {
    return logText().find(text) != std::string::npos;
}

/// Gets how often the log holds a text.
inline uint32_t logCount(const std::string& text) {
    const std::string& log = logText();
    uint32_t n = 0;
    for (size_t at = log.find(text); at != std::string::npos; at = log.find(text, at + 1)) {
        ++n;
    }
    return n;
}
