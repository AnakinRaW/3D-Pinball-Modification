// Dims the display's backlight. A FlexPWM timer switches the backlight on and off thousands of
// times a second, and the share of each period it is lit sets how bright the screen looks.
//
// The backlight's pin turns the backlight off while it is high. The display board holds the
// backlight on while the pin floats, so the screen is white from power-up until the firmware drives
// the pin. switchOff() drives it high before the Teensy core's start-up waits for USB.
//
// Design: docs/firmware/drivers/display.md.
#pragma once
#include <Arduino.h>
#include "drivers/driver-base.h"

class Backlight : public Driver {
public:
    static constexpr uint32_t PWM_HZ = 4000;       // display model: f_bl_pwm
    static constexpr uint8_t FULL_PERCENT = 100;   // lit throughout the period

    /// Drives the backlight's pin high, which turns the backlight off.
    ///
    /// @note  Needs no object, so the Teensy core's start-up hook may call it before the C++
    ///        constructors have run.
    static void switchOff();

    /// Sets the pin's timer to PWM_HZ and turns the backlight off, and takes set() from then on.
    ///
    /// A second call returns true and changes nothing.
    ///
    /// @return  Always true.
    /// @note    The main task calls it before the main loop.
    bool begin() override;

    /// Sets the brightness as the share of each period that the backlight is lit.
    ///
    /// 0 turns the backlight off, and FULL_PERCENT leaves it lit throughout. A value above
    /// FULL_PERCENT counts as FULL_PERCENT. Between the two, the timer takes the share at the
    /// nearest of 4096 steps of its period, from the next period on. Does nothing before begin().
    ///
    /// @param percent  The share of each period that the backlight is lit, in percent.
    /// @note           The main task calls it.
    void set(uint8_t percent);

    /// Gets the brightness the last set() gave, in percent.
    ///
    /// @return  0 before begin() and until the first set().
    uint8_t brightness() const { return percent; }

private:
    bool begun = false;
    uint8_t percent = 0;   // what the last set() gave, FULL_PERCENT at most
};
