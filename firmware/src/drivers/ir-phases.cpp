#include "ir-phases.h"
#include "core/clock.h"
#include "drivers/ir-phase-plan.h"
#include "logging/debug-log.h"
#include "logging/debug-trace.h"
#include <SPI.h>
#include <inttypes.h>

namespace {

constexpr uint8_t CLOCK_PIN = 14;   // pin-assignment.md: CLOCK
constexpr uint8_t CS_A_PIN = 15;    // pin-assignment.md: CS-A
constexpr uint8_t CS_B_PIN = 16;    // pin-assignment.md: CS-B

constexpr uint8_t PRIORITY =
    64;   // general-design.md, Interrupts: both rows of the IR ball sensing

// IMXRT1060RM, IOMUXC SW_MUX_CTL_PAD_GPIO_AD_B1_02: ALT1 gives the pad to QTIMER3_TIMER2.
constexpr uint32_t MUX_QTIMER3 = 1;

constexpr uint32_t PRESCALE = 4;   // ir-reflective model: qt_prescale
// IMXRT1060RM, TMR CTRL: CM 001 counts the rising edges of the primary source, PCS 1010 takes the
// peripheral clock divided by 4, and OUTMODE 011 toggles the output on a compare.
constexpr uint16_t COUNT_RISING = 1;
constexpr uint16_t SOURCE_BUS_DIV4 = 10;
constexpr uint16_t TOGGLE_ON_COMPARE = 3;
constexpr uint32_t COUNTERS = (1u << 2) | (1u << 3);   // TMR ENBL: channels 2 and 3
constexpr uint32_t COUNTER_SPAN = 65536;               // a 16-bit counter

#if defined(DEBUG)
constexpr uint32_t US_PER_S = 1000000;
#endif
constexpr uint8_t INPUTS_PER_CONVERTER = 8;   // DS21295D: CH0 to CH7
// DS21295D, section 6.1: the 24 clocks of a conversion carry seven zeros, the start bit, the
// single-ended bit and the three bits of the input, then twelve clocks for the reply.
constexpr uint32_t START_SINGLE_ENDED = 0x018000;
constexpr uint32_t INPUT_SHIFT = 12;
constexpr uint32_t FRAME_SIZE_MASK = 0xFFF;   // IMXRT1060RM, LPSPI TCR: FRAMESZ
// DS21295D: CS stays high for 270 ns at least, t_CSH. The clock's last half period of 370 ns ends
// within the same wait, so SCK is low again when the next CS falls.
constexpr uint32_t CS_HIGH_NS = 400;
constexpr uint32_t STOP_WAIT_US = 100;   // several conversions, of which stop() waits for one
constexpr uint32_t IDLE_MS = 1;

// The Teensy's ADC reads at the converters' ten bits, so both readers share FULL_SCALE and the
// driver's figures. Four samples to a reading are the Teensy core's default.
constexpr uint32_t ADC_BITS = 10;
constexpr uint32_t ADC_AVERAGING = 4;
// IMXRT1060RM, ADC1 inputs: the pad GPIO_AD_B1_03 under the pin of CS-A is ADC1_IN8, and the
// pad GPIO_AD_B1_07 under the pin of CS-B is ADC1_IN12.
constexpr uint32_t ADC_CHANNELS[IrPhases::ADC_INPUTS] = {8, 12};
// The longest read block of one input on the bench, ir-sensing.small-clock. A second input is
// read that much earlier, so the block still ends inside its phase.
constexpr uint32_t ADC_READ_NS = 17300;
// IMXRT1060RM, ADC HC0: ADCH 11111 starts no conversion.
constexpr uint32_t ADC_OFF = 31;

/// The IrPhases that holds the hardware, nullptr before one has begun.
IrPhases* holder = nullptr;

/// Gets how many counts of the counter a time takes.
uint32_t countsOfNs(uint64_t ns) {
    return uint32_t(ns * (F_BUS_ACTUAL / PRESCALE) / ir::NS_PER_S);
}

}   // namespace

void IrPhases::deselect() {
    if (reader != IrReader::MCP3008) {
        return;
    }
    digitalWriteFast(CS_A_PIN, HIGH);
    digitalWriteFast(CS_B_PIN, HIGH);
}

void IrPhases::darken() {
    // IMXRT1060RM, TMR SCTRL: FORCE writes VAL, here 0, to the output while the counter stands,
    // and MSTR lets channel 2's compare restart channel 3.
    TMR3_SCTRL2 = TMR_SCTRL_OEN | TMR_SCTRL_FORCE | TMR_SCTRL_MSTR;
}

bool IrPhases::begin(Handler fn, void* owner) {
    if (begun) {
        return begunOk && fn == handler && owner == context;
    }
    begun = true;
    if (fn == nullptr || holder != nullptr) {
        DEBUG_LOG("ir: begin() refused, %s", fn == nullptr ? "no handler" : "the hardware is held");
        return false;
    }
    handler = fn;
    context = owner;
    // The emitters are dark from the first moment. The pin never becomes INPUT_PULLUP, which the
    // isolator reads as a high.
    digitalWriteFast(CLOCK_PIN, LOW);
    pinMode(CLOCK_PIN, OUTPUT);

    if (reader == IrReader::MCP3008) {
        // Both converters are deselected before SPI starts, or both answer at once.
        deselect();
        pinMode(CS_A_PIN, OUTPUT);
        pinMode(CS_B_PIN, OUTPUT);
        // SPI.begin() sets up the pins and the clock. The bus stays in this one transaction for
        // good, since no other code may use it, and the driver feeds LPSPI4 itself from here on.
        SPI.begin();
        SPI.beginTransaction(SPISettings(ir::SPI_HZ, MSBFIRST, SPI_MODE0));
        LPSPI4_TCR = (LPSPI4_TCR & ~LPSPI_TCR_FRAMESZ(FRAME_SIZE_MASK)) |
                     LPSPI_TCR_FRAMESZ(ir::FRAME_CLOCKS - 1);
        // A receive interrupt comes for every reply.
        LPSPI4_FCR = LPSPI_FCR_RXWATER(0);
        attachInterruptVector(IRQ_LPSPI4, onReply);
        NVIC_SET_PRIORITY(IRQ_LPSPI4, PRIORITY);
        NVIC_ENABLE_IRQ(IRQ_LPSPI4);
        LPSPI4_IER = LPSPI_IER_RDIE;
    } else {
        // INPUT_DISABLE turns the pad's input and its keeper off, which would load the sensor.
        pinMode(CS_A_PIN, INPUT_DISABLE);
        pinMode(CS_B_PIN, INPUT_DISABLE);
        analogReadResolution(ADC_BITS);
        analogReadAveraging(ADC_AVERAGING);
        attachInterruptVector(IRQ_ADC1, onReply);
        NVIC_SET_PRIORITY(IRQ_ADC1, PRIORITY);
        NVIC_ENABLE_IRQ(IRQ_ADC1);
    }

    CCM_CCGR6 |= CCM_CCGR6_QTIMER3(CCM_CCGR_ON);
    TMR3_ENBL &= ~COUNTERS;
    TMR3_CTRL2 = 0;
    TMR3_CTRL3 = 0;
    TMR3_SCTRL3 = 0;
    darken();
    attachInterruptVector(IRQ_QTIMER3, onReadTime);
    NVIC_SET_PRIORITY(IRQ_QTIMER3, PRIORITY);
    NVIC_ENABLE_IRQ(IRQ_QTIMER3);
    // The counter's output is low by now, so the pin changes hands without a pulse.
    *(portConfigRegister(CLOCK_PIN)) = MUX_QTIMER3;

    holder = this;
    begunOk = true;
    return true;
}

bool IrPhases::start(uint32_t phaseUs, uint32_t firstReadUs, const uint8_t* inputs, uint8_t n) {
    if (!begunOk || running) {
        DEBUG_LOG("ir: start() refused, %s", running ? "the phases run" : "not begun");
        return false;
    }
    const bool adc = reader == IrReader::TEENSY_ADC;
    const uint32_t phase = countsOfNs(uint64_t(phaseUs) * ir::NS_PER_US);
    uint32_t first = countsOfNs(uint64_t(firstReadUs) * ir::NS_PER_US);
    const uint32_t earlier = adc && n > 1 ? (n - 1) * countsOfNs(ADC_READ_NS) : 0;
    first = first > earlier ? first - earlier : 0;
    if (inputs == nullptr || n == 0 || n > INPUTS || first == 0 || first >= phase ||
        phase > COUNTER_SPAN) {
        DEBUG_LOG("ir: start() refused, phase %" PRIu32 " us, first read %" PRIu32 " us, %u inputs",
                  phaseUs, firstReadUs, n);
        return false;
    }
    for (uint8_t i = 0; i < n; ++i) {
        if (inputs[i] >= INPUTS || (adc && (inputs[i] >= ADC_INPUTS || n > ADC_INPUTS ||
                                            (i > 0 && inputs[i] == inputs[0])))) {
            DEBUG_LOG("ir: start() refused, input %u of %u%s", inputs[i], n,
                      adc ? ", the Teensy's ADC reads inputs 0 and 1 once each" : "");
            return false;
        }
        commands[i] = adc ? ADC_CHANNELS[inputs[i]]
                          : START_SINGLE_ENDED | uint32_t(inputs[i] % INPUTS_PER_CONVERTER)
                                                     << INPUT_SHIFT;
        onB[i] = inputs[i] >= INPUTS_PER_CONVERTER;
    }
    count = n;
    next = 0;
    busy = false;
    phaseCounts = uint16_t(phase - 1);
    firstCounts = uint16_t(first);
    slotCounts = uint16_t(countsOfNs(ir::SLOT_NS) + 1);
    // The counter's output starts low, so the first phase is dark.
    litNext = false;
#if defined(DEBUG)
    lastLit = true;
    clearTiming();
#endif

    // IMXRT1060RM, TMR: channel 2 counts to its compare, toggles the emitters there and starts
    // over, which gives one phase. LENGTH makes it start over, and COINIT lets that compare
    // restart channel 3, whose compare then comes firstReadUs into every phase.
    TMR3_ENBL &= ~COUNTERS;
    TMR3_CTRL2 = 0;
    TMR3_CTRL3 = 0;
    TMR3_CNTR2 = 0;
    TMR3_LOAD2 = 0;
    TMR3_COMP12 = phaseCounts;
    TMR3_CMPLD12 = phaseCounts;
    TMR3_CSCTRL2 = 0;
    darken();
    TMR3_CNTR3 = 0;
    TMR3_LOAD3 = 0;
    TMR3_COMP13 = firstCounts;
    TMR3_CMPLD13 = firstCounts;
    TMR3_CSCTRL3 = 0;
    TMR3_SCTRL3 = TMR_SCTRL_TCFIE;
    TMR3_CTRL3 = TMR_CTRL_CM(COUNT_RISING) | TMR_CTRL_PCS(SOURCE_BUS_DIV4) | TMR_CTRL_COINIT;
    TMR3_CTRL2 = TMR_CTRL_CM(COUNT_RISING) | TMR_CTRL_PCS(SOURCE_BUS_DIV4) | TMR_CTRL_LENGTH |
                 TMR_CTRL_OUTMODE(TOGGLE_ON_COMPARE);
    running = true;
    // One write starts both counters, so channel 3 counts from the same instant as the phase.
    TMR3_ENBL |= COUNTERS;
    return true;
}

void IrPhases::stop() {
    if (!running) {
        return;
    }
    running = false;
    TMR3_ENBL &= ~COUNTERS;
    TMR3_SCTRL3 = 0;
    TMR3_CTRL2 = 0;
    TMR3_CTRL3 = 0;
    darken();
    // The conversion in flight ends the block, since reply() starts no further one.
    const uint32_t stoppedUs = nowUs();
    while (busy && !elapsedUs(stoppedUs, STOP_WAIT_US)) {
    }
    busy = false;
    deselect();
}

void IrPhases::end() {
    if (!begunOk) {
        return;
    }
    stop();
    if (reader == IrReader::MCP3008) {
        LPSPI4_IER = 0;
        NVIC_DISABLE_IRQ(IRQ_LPSPI4);
    } else {
        ADC1_HC0 = ADC_HC_ADCH(ADC_OFF);
        NVIC_DISABLE_IRQ(IRQ_ADC1);
    }
    NVIC_DISABLE_IRQ(IRQ_QTIMER3);
    handler = nullptr;
    context = nullptr;
    holder = nullptr;
    begun = false;
    begunOk = false;
}

void IrPhases::idle() {
    delay(IDLE_MS);
}

void IrPhases::onReadTime() {
    // Writing the flag as 0 clears it, and the interrupt stays enabled.
    TMR3_SCTRL3 = TMR_SCTRL_TCFIE;
    holder->startBlock();
    // The write has to reach the timer before the interrupt returns, or it fires a second time.
    asm volatile("dsb");
}

void IrPhases::onReply() {
    holder->reply();
    asm volatile("dsb");
}

void IrPhases::startBlock() {
    const uint16_t at = TMR3_CNTR3;
    // The counter's output toggles at the end of every phase, so the read times alternate between
    // a dark and a lit phase. The pad gives no level back while the counter drives it, so the
    // phases are counted, every read time included.
    const bool phaseLit = litNext;
    litNext = !litNext;
    if (!running) {
        return;
    }
    // A block still in flight, or a compare served so late that its phase has ended, gives no
    // block.
    if (busy || at < firstCounts) {
        missedCount = missedCount + count;
        DEBUG_TRACE("ir block skipped", busy, at);
        return;
    }
    lit = phaseLit;
    next = 0;
    busy = true;
#if defined(DEBUG)
    startCounts = at;
    startCycles = ARM_DWT_CYCCNT;
#endif
    convert();
}

void IrPhases::convert() {
    const uint16_t left = uint16_t(phaseCounts - TMR3_CNTR3);
    if (!running || next >= count || left < slotCounts) {
        finish();
        return;
    }
    if (reader == IrReader::TEENSY_ADC) {
        // IMXRT1060RM, ADC HC0: the write starts the conversion, and AIEN raises ADC1's
        // interrupt once its result stands in R0.
        ADC1_HC0 = ADC_HC_AIEN | ADC_HC_ADCH(commands[next]);
        return;
    }
    if (next > 0) {
        delayNanoseconds(CS_HIGH_NS);
    }
    if (onB[next]) {
        digitalWriteFast(CS_B_PIN, LOW);
    } else {
        digitalWriteFast(CS_A_PIN, LOW);
    }
    // LPSPI4 waits half a clock period between this write and the first clock, which covers the
    // 100 ns the converter asks for after CS falls, t_SUCS of DS21295D.
    LPSPI4_TDR = commands[next];
}

void IrPhases::reply() {
    // Reading the reply clears the receive flag, and reading R0 clears ADC1's.
    const uint32_t word = reader == IrReader::MCP3008 ? LPSPI4_RDR : ADC1_R0;
    deselect();
    if (!busy) {
        return;
    }
    readings[next] = uint16_t(word & FULL_SCALE);
    next = next + 1;
    convert();
}

void IrPhases::finish() {
    const uint8_t read = next;
    busy = false;
#if defined(DEBUG)
    const uint16_t end = TMR3_CNTR3;
    const uint32_t cycles = ARM_DWT_CYCCNT - startCycles;
    if (blocks == 0 || startCounts < earliestStart) {
        earliestStart = startCounts;
    }
    if (end < startCounts) {
        pastPhase = pastPhase + 1;
    } else if (end > latestEnd) {
        latestEnd = end;
    }
    if (cycles > longestBlock) {
        longestBlock = cycles;
    }
    if (lit == lastLit) {
        samePhase = samePhase + 1;
    }
    lastLit = lit;
    blocks = blocks + 1;
#endif
    if (!running) {
        return;
    }
    if (read < count) {
        // The second number is what was left of the phase, in counts of the counter.
        missedCount = missedCount + (count - read);
        DEBUG_TRACE("ir reads missed", count - read, uint16_t(phaseCounts - TMR3_CNTR3));
    }
    handler(context, lit, readings, read);
}

#if defined(DEBUG)
IrPhases::Timing IrPhases::timing() const {
    const uint64_t countsPerS = F_BUS_ACTUAL / PRESCALE;
    Timing t = {};
    t.blocks = blocks;
    t.earliestStartUs = uint32_t(uint64_t(earliestStart) * US_PER_S / countsPerS);
    t.latestEndUs = uint32_t((uint64_t(latestEnd) * US_PER_S + countsPerS - 1) / countsPerS);
    t.longestBlockNs = uint32_t(uint64_t(longestBlock) * ir::NS_PER_S / F_CPU_ACTUAL);
    t.pastPhase = pastPhase;
    t.samePhase = samePhase;
    return t;
}

void IrPhases::clearTiming() {
    blocks = 0;
    earliestStart = 0;
    latestEnd = 0;
    longestBlock = 0;
    pastPhase = 0;
    samePhase = 0;
}
#endif
