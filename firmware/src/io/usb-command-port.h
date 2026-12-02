// The command input's port on the Teensy's USB serial port. It takes the bytes that have arrived
// without waiting, and its answers leave with the debug lines from the main loop without mixing
// with them.
#pragma once
#include "io/command-input.h"

namespace io {

class UsbCommandPort final : public CommandPort {
public:
    size_t read(uint8_t* to, size_t n) override;
    bool answer(const uint8_t* head, size_t headBytes, const uint8_t* body,
                size_t bodyBytes) override;
};

}   // namespace io
