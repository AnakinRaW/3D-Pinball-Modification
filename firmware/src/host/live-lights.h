// Lets a computer on the USB port play its colors on the machine's LEDs while no game runs. The
// computer sends whole frames, one color for every LED of every chain, and the lighting driver
// shows them under the cap of the machine's adapter. The Arcade plays its light shows and its
// brightness calibration on the machine this way. The machine's lights come back once the computer
// stops, falls silent or a game starts.
//
// Design: docs/firmware/components/lamps.md.
#pragma once
#include "drivers/lighting.h"
#include "io/command-input.h"
#include <stddef.h>
#include <stdint.h>

class LiveLights final : public io::CommandHandler {
public:
    /// The start of the lines the live lights take from the computer and send to it.
    static constexpr const char* PREFIX = "LIGHTS ";
    /// The time between two frames to the driver, the same as the lamps'.
    static constexpr uint32_t FRAME_US = 10000;   // lighting model: t_frame
    /// How long the last frame stays while no further one comes, a decision: a browser wakes a
    /// page in the background once a second.
    static constexpr uint32_t SILENCE_US = 3000000;
    /// The bytes of the largest frame, three for each LED.
    static constexpr size_t FRAME_BYTES = 3u * Lighting::CHAINS * Lighting::MAX_CHAIN_LEDS;
    /// The longest line to the computer with its end.
    static constexpr size_t ANSWER_BYTES = 80;

    /// Creates the live lights, which show nothing until the computer asks.
    ///
    /// @param lighting  The driver of the LEDs.
    /// @param port      The port the answers go out on.
    /// @param taken     Gets what has the lights at the moment, such as "a game runs", and nullptr
    ///                  while the computer may take them.
    LiveLights(Lighting& lighting, io::CommandPort& port, const char* (*taken)());

    LiveLights(const LiveLights&) = delete;
    LiveLights& operator=(const LiveLights&) = delete;

    /// Takes a command from the computer:
    ///
    /// - "LIGHTS LIVE" hands the LEDs to the computer. It answers "LIGHTS READY <cap> <a> <b> <c>
    ///   <d> <e> <f>" with the lights' cap in mA and the LEDs of each chain, or "LIGHTS FAIL <why>"
    ///   while something else has the lights.
    /// - "LIGHTS FRAME <bytes>" announces a frame, whose bytes follow the line: red, green and blue
    ///   of every LED, chain after chain. A frame of another size than the chains take answers
    ///   "LIGHTS FAIL <why>". A frame while the computer does not have the LEDs changes nothing.
    /// - "LIGHTS STOP" gives the LEDs back to the machine.
    ///
    /// "LIGHTS END <why>" tells the computer that the machine took the LEDs back. Any other command
    /// answers "LIGHTS FAIL unknown command".
    void command(const char* line) override;

    size_t bytesWanted() const override { return wanted; }
    void takeBytes(const uint8_t* bytes, size_t n) override;

    /// Hands the driver the computer's frame once a frame period has passed since the last one,
    /// and takes the LEDs back from a silent computer or for a game.
    ///
    /// @param now  The time of this pass, as nowUs() gives it.
    /// @return     Whether the computer has the LEDs, so the lamps leave them alone.
    /// @note       The main loop calls it once per pass, in front of the lamps' update().
    bool update(uint32_t now);

    /// Gets whether the computer has the LEDs.
    bool live() const { return on; }

private:
    /// Gets the bytes of a frame for the driver's chains.
    size_t frameBytes() const;

    /// Announces the frame whose line came.
    void expect(const char* size);

    /// Copies the whole frame into the driver's chains.
    void place();

    /// Gives the LEDs back to the machine, all of them dark.
    void leave();

    /// Queues a line for the computer in place of one that still waits.
    void say(const char* word, const char* text);

    /// Sends the line that waits, once the port has room.
    void send();

    Lighting& lighting;
    io::CommandPort& port;
    const char* (*const taken)();
    bool on = false;          // the computer has the LEDs
    size_t wanted = 0;        // the bytes of the frame still to come
    size_t arrived = 0;       // the bytes of the frame that came
    bool fits = false;        // the frame that comes has the chains' size
    uint32_t frameUs = 0;     // nowUs() at the last frame, or at LIVE
    uint32_t shownUs = 0;     // the update() that handed the driver a frame last
    size_t answerBytes = 0;   // the line that waits, 0 for none
    char answer[ANSWER_BYTES] = {};
    uint8_t frame[FRAME_BYTES] = {};
};
