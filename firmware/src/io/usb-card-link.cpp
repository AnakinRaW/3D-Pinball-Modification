#include "usb-card-link.h"
#include "logging/debug-log.h"

bool UsbCardLink::answer(const uint8_t* head, size_t headBytes, const uint8_t* body,
                         size_t bodyBytes) {
    return serialAnswer(head, headBytes, body, bodyBytes);
}
