# Servo driver

The driver sets the angle of the servo that [`docs/parts/servo/design.md`](../../parts/servo/design.md) describes. It uses PWMServoT4, which [`firmware/src/drivers/pwm-servo-t4.h`](../../../firmware/src/drivers/pwm-servo-t4.h) holds. That library is this repository's copy of [PWMServo](https://github.com/PaulStoffregen/PWMServo), for the Teensy 4 only.

A timer repeats the servo pulse in every frame of 20 ms. A new pulse width written to the timer takes effect at the start of the next frame. Until then, the timer keeps the width it already holds. For the servo's pin, the Teensy core sets that width to the whole frame at boot. PWMServo's first `write()` connects the pin to the timer at once. The servo then first gets a pulse of up to 20 ms and drives to its stop. PWMServoT4's `attach()` therefore sets the timer to no pulse and waits until the timer has taken that setting. The first pulse the servo gets is then the one the first `write()` names.

`attach()` takes only a pin that a channel X of FlexPWM1 drives, because the no-pulse setting goes into that channel's compare register. The header name differs from PWMServo's, so the compiler cannot include the PWMServo that Teensyduino bundles in its place.

## Servo positions

The servo sits in the ball drain as part of the ball separator, where it moves a small seesaw. It has two positions. The start position and the end position put the seesaw at its two extremes.

`moveTo()` takes the servo to one of the two positions at the speed the [config](#config) sets. The config holds their angles as well. A speed handed to `moveTo()` holds for that move, so the [drain](../components/drain.md#release) can turn the separator faster to set a resting ball rolling.

## Config

The two angles stand in the [machine config](../components/config.md) in whole degrees, the speed in degrees per second:

| Key | Default | Range |
|---|---|---|
| `servo.start_deg` | 0 | 0 to 80 |
| `servo.end_deg` | 40 | 0 to 80 |
| `servo.speed_deg_s` | 50 | 10 to 600 |

The main task hands the three values to `configure()` before `begin()`. A value outside its range counts as the nearer end.


## Driver events

The servo has no feedback line, so the driver cannot tell when a move has ended. It publishes no event. `position()` gives the end position last moved to. A component that has to know the servo has arrived waits a fixed travel time, or waits for another sensor to show the move.

## PWMServo

The timer of pin [1](../../pin-assignment.md "Servo signal") is FlexPWM1.0. PWMServo sets it to a frame of 20 ms. Once per frame, the driver tick moves the pulse toward the target by what the speed covers in a frame. At the default, that is one degree per frame. At a slower speed, the pulse moves one degree every few frames. `moveTo()` only sets the target and returns at once.

`attach()` takes the SER0049's pulse range, 500 µs for 0° and 2500 µs for 180°.

## Start-up

If the timer has not taken the no-pulse setting after two frames, `attach()` returns false, and so does `begin()`. The servo then gets no pulse.

After power-up, the servo's position is unknown. Its first move runs at full speed, whatever pulse it gets. The first pulse points at the start position, where the servo rests between moves. A servo that stands there does not move at power-up. One that stands at the end position runs the whole way to the start position at full speed.

## Device faults

The servo counts as failed when its timer has not taken the no-pulse setting in `attach()`. A move that fails stays unseen, since the servo has no feedback line.

## Driver Code

The driver's interface stands in [`firmware/src/drivers/servo-driver.h`](../../../firmware/src/drivers/servo-driver.h).
