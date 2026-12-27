// The heap's free room as it is, with the blocks of the libraries counted in, and the check that
// the start leaves HEAP_SPARE_BYTES of it.
#pragma once
#include <stddef.h>

/// Gets how many bytes of the heap are free, in the gaps between its blocks and behind the last.
///
/// @note  Waits while another task takes or frees a block, so never in an interrupt.
size_t freeHeapBytes();

/// Writes the heap's free room to the log, as a warning when it is less than HEAP_SPARE_BYTES.
///
/// A file read while the machine runs may then find no room for libyaml's buffers.
///
/// @return  False when the heap keeps less.
/// @note    The main task calls it once the start has taken every block.
bool checkHeapSpare();
