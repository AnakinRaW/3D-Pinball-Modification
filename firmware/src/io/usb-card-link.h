// The card service's answers to the computer over the Teensy's USB serial port. They leave with
// the debug lines from the main loop without mixing with them.
#pragma once
#include "components/card-service.h"

class UsbCardLink final : public CardLink {
public:
    bool answer(const uint8_t* head, size_t headBytes, const uint8_t* body,
                size_t bodyBytes) override;
};
