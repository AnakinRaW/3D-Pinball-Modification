# Lighting, firmware

This driver controls the LED chains. The chains themselves are described in [`docs/parts/lighting/design.md`](../../parts/lighting/design.md).

## Sending the frames

The driver sends the colors of the six LED chains, all chains at the same time. An LED reads each bit from how long the data line stays high, so a bit that comes out late or too long shows as a wrong color.

FastLED's ObjectFLED driver is the usual way to drive many chains from a Teensy 4.1. It sets every edge with a DMA write to the pin. Traffic on the peripheral bus delays those writes and stretches bits. On the bench its LEDs flickered whenever the main loop read the clock. FastLED's FlexIO2 driver sends a single chain only.

The lighting therefore sends its frames through a FlexIO2 output of this repository, [`firmware/src/drivers/ws2812-flexio2.h`](../../../firmware/src/drivers/ws2812-flexio2.h). FlexIO2 times every bit in hardware and sends all six chains at once. Neither the processor nor other work on the Teensy can disturb a frame. The main loop never waits for one. Every frame stays under the current the machine's adapter allows.

An LED may light up in any color at power-on and keeps that color until it gets a frame. Before the start reads the card, `blank()` sends black to every chain, as long as the longest chain the driver allows. The black frame also reaches LEDs that the config does not name. Every pattern of a black frame is the same, so the DMA reads one word for the whole frame and needs no buffer.

## Non-blocking output

Every interrupt stays enabled while a frame is being sent. `show()` returns at once.

A `show()` that comes while the previous frame is still being sent returns false and sends nothing. The [lamps component](../components/lamps.md) therefore hands on frames at a fixed rate, slower than sending the longest chain takes.

## Current cap

The driver keeps the colors of every LED in one block, chain after chain. It keeps the current within the budget the [lighting design](../../parts/lighting/design.md#current-ceiling) sets. Before each frame, the driver works out with FastLED's power model the brightness at which the frame stays under the cap. It scales every color by that brightness.

The driver spreads a rise of the lights' current over three frames, as the level shifter's [supply](../../parts/lighting/design.md#supply) requires. A frame may draw at most a third of the cap more than the frame before it, so a step from dark to the cap takes three frame periods. A frame that draws less goes out at once.

The driver hands FastLED the strip's measured currents as its power model with `setPowerModel`. At 5 V and rounded up, an LED takes 28 mW for red, 31 mW for green and 31 mW for blue, and 3 mW while it is dark. `setPowerModel` exists from FastLED 3.10.4 on.

## Adapter profile

How much current the lighting may draw depends on the machine's adapter. The driver takes the adapter's rating from the [config](#config). It selects the 6 A profile for an adapter rated at 6 A and the 3 A profile for anything less.

The driver then lowers the ambient lights' brightness to what the cap leaves with every configured LED at full white. [`drivers/ambient-brightness.h`](../../../firmware/src/drivers/ambient-brightness.h) works that limit out from the configured LEDs of the perimeters and the ceiling, so it follows the layout in the config.

A profile sets which perimeter LEDs are lamps, how bright the ambient and the playfield lights may be, and the cap. The [lighting design](../../parts/lighting/design.md#current-ceiling) derives the two profiles. The [lamps component](../components/lamps.md) gets the profile with `profile()`. From it, the component takes which perimeter LEDs it uses as lamps and how bright each lamp may be.

## Config

The adapter's rated current stands in the [machine config](../components/config.md):

| Key | Default | Range |
|---|---|---|
| `lighting.adapter_a` | 3 | 3 to 6 A |

The LEDs of each chain come from the [lamp groups](../components/lamps.md#config) of the config. A chain without LEDs keeps its pin low, as `blank()` left it. A chain holds at most 160 LEDs, one meter of the strip. The frame period and RAM2 both leave room for six chains of that length. `begin()` reserves memory once, during the start: a color for every LED, and the buffer FlexIO2 sends the frame from. No memory is reserved later.

## How a frame goes out

FlexIO2 is a part of the processor that shifts prepared bit patterns out on its pins, timed by its clock. Before each frame, `show()` turns every color into such a pattern. While the frame goes out, DMA hands FlexIO2 the patterns piece by piece. Every bit therefore leaves exactly on time, on all chains at once, with no code running. [`firmware/src/drivers/ws2812-flexio2.h`](../../../firmware/src/drivers/ws2812-flexio2.h) does the sending. [`firmware/src/drivers/ws2812-color-encoder.h`](../../../firmware/src/drivers/ws2812-color-encoder.h) turns the colors into patterns. FlexIO2 belongs to the lighting driver, as [`general-design.md`](../general-design.md#exclusive-peripherals) records.

A 0 is 300 ns high and a 1 is 700 ns high. The chips on the two strips are unknown, so both timings lie inside the windows of every WS2812B datasheet at hand. Those are the older WS2812B revision and the [WS2812B-2020](../../datasheets/WS2812B-2020-V6-Worldsemi.pdf) datasheet.

After the longest chain the lines stay low for longer than 280 µs. The LEDs then take over the frame.

FlexIO2 shares its 120 MHz clock with the [display's](display.md) bus. The library sets the clock only while no display runs on it. Where the clock runs at another rate, the library refuses to start. The library holds FlexIO2's software reset for 1 µs and waits 1 µs after it, as the [display driver](display.md#setting-flexio3-up) does at FlexIO3.

The DMA channel that feeds FlexIO2 has the highest priority, so no other channel can delay a refill and stop a frame halfway.

## Device faults

The driver notes no fault. The LED chains give the Teensy no feedback, so a dead chain goes unnoticed.

## Limitations

Each bit the driver sends is a pulse followed by a pause on the data line. The pauses sit on the edge of what the datasheets allow: 600 ns after a 1 and 1000 ns after a 0. The level shifter can shift them by up to 45 ns, enough to land just outside.

## Interface

The driver's interface stands in [`firmware/src/drivers/lighting.h`](../../../firmware/src/drivers/lighting.h). A bench program configures only the LEDs it has.
