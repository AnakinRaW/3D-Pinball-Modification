// The memory card for the test programs that need one.
#pragma once
#include "drivers/storage.h"
#include "test-harness.h"

namespace test {

/// Begins the storage driver, and skips the test when no card is in the socket.
/// @return  Whether the test can use the card. Without one it has reported and ends.
inline bool cardReady() {
    if (storage.begin()) {
        return true;
    }
    skip("no card in the socket");
    return false;
}

}   // namespace test
