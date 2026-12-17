// Plans the timing of the IR ball sensing: how long the emitters stay lit and how long dark, and
// when in such a phase the channels are read. A longer phase lets the sensors settle further and
// catches only a slower ball, so the plan takes the longest phase a ball's dwell allows and puts
// the read block at its end. It also gives how far under the detection threshold a ball is
// released at a phase.
//
// Design: docs/firmware/drivers/ir-sensing.md, Phase length.
#pragma once
#include <stdint.h>

namespace ir {

constexpr uint32_t DWELL_MS = 3;              // ir-reflective model: dwell
constexpr uint32_t CONFIRMATIONS = 2;         // ir-reflective model: k_confirm
constexpr uint32_t DRAIN_CONFIRMATIONS = 1;   // ir-reflective model: k_confirm_drain
constexpr uint32_t SPI_HZ = 1350000;          // ir-reflective model: f_clk
constexpr uint32_t FRAME_CLOCKS = 24;         // ir-reflective model: clocks_frame
constexpr uint32_t OVERHEAD_US = 2;           // ir-reflective model: t_ovh
constexpr uint32_t SENSOR_TAU_US = 70;        // ir-reflective model: tau_sensor
constexpr uint32_t JITTER_US = 10;            // ir-reflective model: t_jitter
constexpr uint32_t GRAIN_US = 10;             // ir-reflective model: budget_grain
constexpr uint32_t STOCK_PHASE_US = 1500;     // ir-reflective model: t_phase_fallback

constexpr uint64_t NS_PER_S = 1000000000;
constexpr uint32_t NS_PER_US = 1000;
constexpr uint32_t LN2_PPM = 693147;   // ln 2 in millionths
constexpr uint32_t PPM = 1000000;

/// The time one conversion takes with the firmware's share, rounded up to a nanosecond.
constexpr uint32_t SLOT_NS =
    (FRAME_CLOCKS * NS_PER_S + SPI_HZ - 1) / SPI_HZ + OVERHEAD_US * NS_PER_US;

/// The earliest a channel may be read in a phase: the sensor's time constant times ln 2, after
/// which its output carries more of this phase than of the last.
constexpr uint32_t SETTLE_NS = uint64_t(SENSOR_TAU_US) * NS_PER_US * LN2_PPM / PPM;

}   // namespace ir

/// One phase of the IR channels: the emitters stay lit or dark for phaseUs, and the channels are
/// read at its end.
struct IrPhasePlan {
    uint32_t phaseUs;       // how long the emitters stay lit, and how long dark
    uint32_t budgetUs;      // how long reading every channel takes
    uint32_t firstReadUs;   // when in the phase the first channel is read
};

/// The phases the driver runs, each longer than the one before it.
enum class IrPhaseChoice : uint8_t {
    TWO_READINGS,   // the longest phase in which a ball's dwell carries two readings
    ONE_READING,    // the longest phase in which the dwell carries one reading
    STOCK,          // the phase the stock machine runs
    COUNT,          // the number of choices
};

/// Gets the length of a phase choice.
///
/// @return  The phase in microseconds, a multiple of ir::GRAIN_US. 0 for IrPhaseChoice::COUNT.
uint32_t irPhaseUs(IrPhaseChoice choice);

/// Plans a phase for a number of channels.
///
/// The read block takes a slot of ir::SLOT_NS for every channel, rounded up to ir::GRAIN_US. It
/// ends ir::JITTER_US ahead of the phase's end and starts no earlier than ir::SETTLE_NS into the
/// phase.
///
/// @param channels  The channels read in every phase.
/// @param plan      Receives the plan. It stays as it was where the function returns false.
/// @return          False for no channel, for IrPhaseChoice::COUNT and where the read block of
///                  @p channels does not fit the phase.
bool planIrPhase(uint8_t channels, IrPhaseChoice choice, IrPhasePlan& plan);

/// Gets how far under the detection threshold the release threshold lies at a phase, in multiples
/// of the noise a channel's reading carries.
///
/// A ball that rests exactly on the detection threshold is then released by noise alone once a
/// year: two readings in a row have to fall under the release threshold, and a year holds one
/// reading every two phases.
///
/// @param phaseUs  The phase in microseconds, above 0.
double irReleaseMargin(uint32_t phaseUs);
