#include "usb-command-port.h"
#include "logging/debug-log.h"
#include <Arduino.h>

namespace io {

size_t UsbCommandPort::read(uint8_t* to, size_t n) {
    // readBytes() waits only for bytes that have not arrived, so asking for the arrived ones alone
    // returns at once.
    const int arrived = Serial.available();
    if (arrived <= 0 || n == 0) {
        return 0;
    }
    const size_t take = size_t(arrived) < n ? size_t(arrived) : n;
    return Serial.readBytes(reinterpret_cast<char*>(to), take);
}

bool UsbCommandPort::answer(const uint8_t* head, size_t headBytes, const uint8_t* body,
                            size_t bodyBytes) {
    return serialAnswer(head, headBytes, body, bodyBytes);
}

}   // namespace io
