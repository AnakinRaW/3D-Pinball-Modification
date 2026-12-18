// Writes a score as a text for the screen: in full with a comma between each group of three
// digits, or short enough for a small slot, in millions or billions. Writes a time to a goal in
// minutes, seconds and tenths.
#pragma once
#include <stddef.h>
#include <stdint.h>

/// The room of a score's text, "9,223,372,036,854,775,807" and its end.
constexpr size_t SCORE_TEXT_CHARS = 26;

/// Writes a score with a comma between each group of three digits, as "1,352,330".
///
/// A score below 0 is written as 0.
void writeScore(int64_t value, char (&out)[SCORE_TEXT_CHARS]);

/// Writes a score short enough for a small slot: in full below a million, and above that in
/// millions or billions with three digits, such as "1.28M" or "12.3B".
///
/// The digits are cut rather than rounded, so a score never reads higher than it is. A count of
/// a thousand billion or more is written in full.
void writeShortScore(int64_t value, char (&out)[SCORE_TEXT_CHARS]);

/// The room of a time's text, "71582:47.2" for the longest time and its end.
constexpr size_t CLOCK_TEXT_CHARS = 12;

/// Writes a time in minutes, seconds and tenths, as "0:42.7" or "12:05.0".
///
/// The hundredths are cut rather than rounded, as a stopwatch shows them.
void writeClockTime(uint32_t ms, char (&out)[CLOCK_TEXT_CHARS]);
