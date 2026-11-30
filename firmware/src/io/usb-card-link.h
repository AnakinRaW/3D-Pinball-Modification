// The card service's link to the computer over the Teensy's USB serial port. It takes the bytes
// that have arrived without waiting, and its answers leave with the debug lines from the main loop
// without mixing with them.
#pragma once
#include "components/card-service.h"

class UsbCardLink final : public CardLink {
public:
    size_t read(uint8_t* to, size_t n) override;
    bool answer(const uint8_t* head, size_t headBytes, const uint8_t* body,
                size_t bodyBytes) override;
};
