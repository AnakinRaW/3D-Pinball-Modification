#include "input-pull.h"
#include <Arduino.h>

void pullInput(uint8_t pin, InputPull pull) {
    pinMode(pin, pull == InputPull::UP     ? INPUT_PULLUP
                 : pull == InputPull::DOWN ? INPUT_PULLDOWN
                                           : INPUT);
    *portControlRegister(pin) |= IOMUXC_PAD_HYS;
}
