#include "fault-handler.h"
#include <Arduino.h>

/// The processor's exception numbers of its faults, from the hard fault to the usage fault, as the
/// ARMv7-M Architecture Reference Manual numbers them in B1.5.2.
constexpr uint32_t HARD_FAULT = 3;
constexpr uint32_t USAGE_FAULT = 6;

/// The Teensy core's handler of faults and of interrupts without a handler.
extern "C" void unused_interrupt_vector();

void useCoreFaultHandler() {
    for (uint32_t exception = HARD_FAULT; exception <= USAGE_FAULT; ++exception) {
        _VectorsRam[exception] = unused_interrupt_vector;
    }
}
