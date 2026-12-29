// Runs the phases of the IR ball sensing in hardware. A counter of QuadTimer3 switches the
// emitters on and off, so every phase keeps its length however busy the processor is. Near the
// end of each phase every input it was given is read once, and the readings of the phase go to
// the function of the driver that evaluates them.
//
// The machine reads its sensors through two MCP3008 converters on LPSPI4. A bench with a single
// sensor can read it through the Teensy's ADC1 on pin 15 instead, with no converter. Pins 15 and 16
// belong to the display's bus in the machine, so such a bench runs without the display.
//
// Design: docs/firmware/drivers/ir-sensing.md, Reading the channels.
#pragma once
#include <Arduino.h>

// TODO(IR board): delete TEENSY_ADC once the IR board with its converters is in use, together with
// everything that serves the bench without it: ADC_INPUTS, ADC_READ_NS, the ADC1 code and pins 15
// and 16 in ir-phases.cpp, the build switch IR_SMALL_BENCH and the small bench's tests. Every place
// carries this TODO.
/// What reads the sensors.
enum class IrReader : uint8_t {
    MCP3008,      // the two converters on LPSPI4, inputs 0 to 15
    TEENSY_ADC,   // the Teensy's ADC1 on pins 15 and 16, inputs 0 and 1
};

class IrPhases {
public:
    /// The inputs of the two converters: 0 to 7 on the converter CS-A selects, 8 to 15 on the one
    /// CS-B selects. The Teensy's ADC reads input 0 on pin 15 and input 1 on pin 16.
    static constexpr uint8_t INPUTS = 16;
    static constexpr uint8_t ADC_INPUTS = 2;
    // The longest read block of one input on the bench, ir-sensing.small-clock. A second input is
    // read that much earlier, so the block still ends inside its phase.
    static constexpr uint32_t ADC_READ_NS = 17300;
    static constexpr uint16_t FULL_SCALE = 1023;   // DS21295D: the largest ten-bit reading

    /// Sets what reads the sensors. The emitters light while CLOCK is high.
    ///
    /// @param reader  The machine's IR board takes MCP3008. TEENSY_ADC reads up to two sensors at
    ///                the bench, at the same ten bits.
    explicit IrPhases(IrReader reader = IrReader::MCP3008) : reader(reader) {}

    /// Takes the readings of one phase.
    ///
    /// @param context   The pointer begin() took.
    /// @param lit       Whether the emitters were lit in the phase.
    /// @param readings  The readings in the order start() took their inputs, each 0 to FULL_SCALE.
    /// @param read      How many inputs were read. It is less than start() took where the phase
    ///                  ended ahead of the read block.
    /// @note            Runs in the reader's interrupt, LPSPI4's or ADC1's.
    using Handler = void (*)(void* context, bool lit, const uint16_t* readings, uint8_t read);

    /// Takes the pins, the reader and QuadTimer3, with the emitters dark.
    ///
    /// MCP3008 takes LPSPI4 and leaves both converters deselected. TEENSY_ADC takes ADC1 and
    /// leaves pins 15 and 16 analog inputs, which the code never drives.
    ///
    /// A second call with the same handler and context returns what the first returned.
    ///
    /// @param handler  Takes the readings of every phase.
    /// @param context  Handed to @p handler unchanged.
    /// @return         False for no handler, when another IrPhases holds the hardware, and for
    ///                 another handler or context than the one it has taken, until end().
    /// @note           A task calls it after FreeRTOS has started, since it sets the priority of
    ///                 its interrupts.
    bool begin(Handler handler, void* context);

    /// Starts the phases, the first one dark.
    ///
    /// @param phaseUs      How long the emitters stay dark, and how long lit.
    /// @param firstReadUs  When in each phase the first input is read, above 0 and under
    ///                     @p phaseUs.
    /// @param inputs       The converter inputs in the order they are read, each under INPUTS,
    ///                     and 0 alone for the Teensy's ADC.
    /// @param count        How many inputs @p inputs holds, 1 to INPUTS.
    /// @return             False before begin(), while the phases run, for a value outside its
    ///                     range and for a phase longer than the 16-bit counter holds.
    bool start(uint32_t phaseUs, uint32_t firstReadUs, const uint8_t* inputs, uint8_t count);

    /// Stops the phases and leaves the emitters dark.
    ///
    /// It returns once the conversion in flight has ended, after 100 us at most. The handler is
    /// not called afterwards.
    void stop();

    /// Stops the phases and gives the hardware up, so that a later begin() takes it anew with
    /// another handler.
    ///
    /// The emitters stay dark, and with MCP3008 both converters stay deselected.
    void end();

    /// Gets what reads the sensors.
    IrReader readerUsed() const { return reader; }

    /// Hands the processor to the other tasks for a millisecond.
    ///
    /// @note  A task calls it while it waits for readings.
    void idle();

    /// Gets how many readings were left out since begin(), because their phase ended first.
    uint32_t missed() const { return missedCount; }

#if defined(DEBUG)
    /// When the read blocks ran in their phases, for the bench.
    struct Timing {
        uint32_t blocks;            // the read blocks since clearTiming()
        uint32_t earliestStartUs;   // the earliest a block started in its phase
        uint32_t latestEndUs;       // the latest a block ended in its phase
        uint32_t longestBlockNs;    // the longest block, from its start to its last reply
        uint32_t pastPhase;         // the blocks that ended in the phase after theirs
        uint32_t samePhase;         // the blocks that found the emitters as the block before did
    };

    /// Gets the timing of the read blocks since clearTiming().
    Timing timing() const;

    /// Starts the timing anew.
    void clearTiming();
#endif

private:
    /// Starts the read block of a phase.
    ///
    /// @note  Runs in QuadTimer3's interrupt.
    void startBlock();

    /// Starts the next conversion while one still fits the phase, and ends the block otherwise.
    void convert();

    /// Takes a conversion's reply and goes on with the block.
    ///
    /// @note  Runs in the reader's interrupt.
    void reply();

    /// Ends the block and hands its readings to the handler.
    void finish();

    /// Leaves both converters deselected. It does nothing with the Teensy's ADC.
    void deselect();

    /// Forces the emitters dark while the counter stands.
    void darken();

    /// Calls startBlock() of the IrPhases that holds the hardware.
    static void onReadTime();

    /// Calls reply() of the IrPhases that holds the hardware.
    static void onReply();

    const IrReader reader;
    Handler handler = nullptr;
    void* context = nullptr;
    bool begun = false;
    bool begunOk = false;
    volatile bool running = false;
    volatile bool busy = false;      // a read block is in flight
    bool lit = false;                // the emitters' state in the block's phase
    volatile bool litNext = false;   // the emitters' state at the next read time
    uint8_t count = 0;               // the inputs of a block
    volatile uint8_t next = 0;       // the input the block reads next
    uint16_t phaseCounts = 0;        // a phase in counts of the counter
    uint16_t firstCounts = 0;        // the block's start in the phase, in counts
    uint16_t slotCounts = 0;         // a conversion with the firmware's share, in counts
    uint32_t commands[INPUTS] = {};
    bool onB[INPUTS] = {};   // the input sits on the converter CS-B selects
    uint16_t readings[INPUTS] = {};
    volatile uint32_t missedCount = 0;

#if defined(DEBUG)
    volatile uint32_t blocks = 0;
    volatile uint16_t earliestStart = 0;
    volatile uint16_t latestEnd = 0;
    volatile uint32_t longestBlock = 0;   // in cycles of the processor's clock
    volatile uint32_t pastPhase = 0;
    volatile uint32_t samePhase = 0;
    uint16_t startCounts = 0;   // when the running block started in its phase
    uint32_t startCycles = 0;   // the processor's cycle count at the running block's start
    bool lastLit = true;        // the phase of the block before, lit ahead of the first dark one
#endif
};
