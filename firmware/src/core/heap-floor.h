// The room the heap keeps in every build. firmware/tools/heap-floor.py reads HEAP_FLOOR_BYTES from
// this file and fails a build whose static variables leave the heap less, so code can count on it
// at compile time.
#pragma once
#include <stddef.h>

/// A decision: the lighting's worst case of six chains of 160 LEDs, 50.4 KB (firmware model:
/// ram_lighting), and room beside it for libyaml's buffers and the lamps' arrays. It rises up to
/// what the build prints as the heap's size.
constexpr size_t HEAP_FLOOR_BYTES = 64 * 1024;

/// A decision: what stays free beside the blocks of the start. libyaml takes its buffers from it
/// for a file the running machine reads, and the gaps between the blocks lie in it.
constexpr size_t HEAP_SPARE_BYTES = 16 * 1024;
