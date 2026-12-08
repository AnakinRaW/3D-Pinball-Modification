// ShowPlayer plays a light show from a .lights file on the lamps of one layer. A show lists timed
// steps, and each step starts an effect on lamps or on a strip on one of the show's tracks. A
// higher track covers a lower one. When an effect of a higher track ends, the lower track's effect
// shows again in the rhythm it began with, so a pulse or a run goes on in step.
//
//   name: attract
//   length: 8000          # ms, the end of the last effect by default; the show starts again
//                         #   after it while loop is true, the default
//   loop: true
//   steps:
//     - at: 0             # ms from the start, or "+120" after the step before
//       track: 0          # 0, the default, lies lowest
//       lamps: stars      # a lamp, a named group, playfield, or a list of them
//       strip: ambient    # perimeter_left, perimeter_right, ceiling, perimeter or ambient
//       effect: blink     # set, off, blink, alternate, pulse, fade, run, or clear for the track
//       a: red            # black, white, red, green, blue, amber, "#rrggbb", below, or
//       b: black          #   {palette: rainbow, by: position}; b shows the effect below unless set
//       on: 80            # blink and alternate: the ms in a, then the ms in b
//       off: 80
//       period: 1000      # pulse: the ms from a to b and back
//       ms: 600           # fade: the ms from the lamp's color to a
//       pattern: chase    # run: chase, asteroid or wipe, along direction up or down
//       ms_per_lamp: 80   # a run along lamps
//       mm_per_s: 300     # a run along a strip, which skip_gaps: true lets jump its hidden LEDs
//       for: 800          # the effect ends after this many ms
//
// Palettes: rainbow, rainbow_stripe, party, ocean, lava, forest, cloud, heat, each picked by time,
// position or value.
//
// Design: docs/firmware/components/lamps.md, Shows.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "components/file-report.h"
#include "components/lamps.h"
#include "components/yaml-tree.h"

class ShowPlayer {
public:
    static constexpr uint16_t STEPS = 128;     // a decision: the effects a show holds
    static constexpr uint8_t TRACKS = 8;       // a decision: the tracks a show stacks
    static constexpr uint16_t LAMPS = 256;     // a decision: the playfield lamps a show reaches
    static constexpr size_t NAME_BYTES = 32;   // a decision: the show's name with its end

    /// Creates a player without a show.
    explicit ShowPlayer(Lamps& lamps) : lamps(lamps) {}

    ShowPlayer(const ShowPlayer&) = delete;
    ShowPlayer& operator=(const ShowPlayer&) = delete;

    /// Reads a show from the tree of its file, in place of the show before.
    ///
    /// A step that names several lamps or groups takes one effect for each. Every mistake goes to
    /// @p report with the file, the line and the column: an unknown key, a lamp, a group or a strip
    /// the lamps do not know, an effect without the times it needs, a value outside its range, and
    /// the effects past STEPS. A playing show stops first.
    ///
    /// @param tree    The file's tree, which the player needs only during the call.
    /// @param file    The file's name for the report.
    /// @param report  Takes every mistake found.
    /// @return        False where the file holds a mistake. The player then holds no show.
    /// @note          The lamps' names come from Lamps, so the call follows Lamps::begin().
    bool load(const YamlTree& tree, const char* file, FileReport& report);

    /// Starts the show from its beginning on @p layer, in place of whatever the layer showed.
    ///
    /// @param layer  The layer whose effects the show sets.
    /// @param nowMs  The show's start, on the clock update() takes.
    void start(Layer layer, uint32_t nowMs);

    /// Stops the show and removes its layer's effects.
    void stop();

    /// Starts every step due at @p nowMs, ends every effect whose time is over, and starts a show
    /// that loops again once its length has passed.
    ///
    /// The steps start in the order of their times. An effect that ends at the time a step starts
    /// ends first.
    ///
    /// @param nowMs  A clock in milliseconds that never runs back, such as millis().
    /// @note         The main loop calls it in every pass.
    void update(uint32_t nowMs);

    /// Gets whether a show runs: a show that loops until stop(), one that does not until its
    /// length has passed. A show of length 0 plays its steps once.
    bool playing() const { return running; }

    /// Gets the loaded show's name, the empty text without a show.
    const char* name() const { return showName; }

    /// Gets the loaded show's length in ms.
    uint32_t lengthMs() const { return showLengthMs; }

    /// Gets how many effects the loaded show holds.
    uint16_t effects() const { return count; }

    /// Gets how many tracks the loaded show uses, its highest track plus 1.
    uint8_t tracks() const { return trackCount; }

private:
    static constexpr uint8_t NONE = 0xFF;   // no step
    static constexpr uint8_t STRIPS = 5;    // the strips of LampGroups

    enum class Kind : uint8_t { SET, BLINK, PULSE, FADE, RUN, CLEAR };
    enum class Target : uint8_t { PLAYFIELD, GROUP, LAMP, STRIP, TRACK };

    /// One effect of a show: what it starts on which lamps, and when
    struct Step {
        uint32_t atMs = 0;      // from the round's start
        uint32_t forMs = 0;     // how long it lasts, 0 until the round ends
        uint32_t startMs = 0;   // while it runs: when it began, on the show's clock
        Paint a;
        Paint b;
        uint16_t index = 0;   // the group's or the lamp's place, or the strip
        uint16_t timeA = 0;   // on, period, ms, ms_per_lamp or mm_per_s
        uint16_t timeB = 0;   // off
        Kind kind = Kind::SET;
        Target target = Target::PLAYFIELD;
        uint8_t track = 0;
        Pattern pattern = Pattern::CHASE;
        Direction direction = Direction::UP;
        bool skipGaps = false;
        bool active = false;   // started in this round and not yet ended
    };

    class Reader;

    LampRange rangeOf(const Step& s);
    Strip stripOf(const Step& s);
    template <typename G> void apply(G g, const Step& s);

    void startStep(uint8_t k);
    void endStep(uint8_t k);
    void endTrack(uint8_t track);
    void newRound();
    uint8_t topOfLamp(uint16_t lamp) const;
    uint8_t topOfStrip(uint8_t strip) const;
    void restoreLamp(uint16_t lamp);
    void restoreStrip(uint8_t strip);
    void raiseOver(uint8_t strip, const Step& below);

    Lamps& lamps;
    Step steps[STEPS];
    uint16_t count = 0;
    uint8_t trackCount = 0;
    char showName[NAME_BYTES] = {};
    uint32_t showLengthMs = 0;
    bool loops = true;

    Layer layer = {};
    bool running = false;
    uint16_t next = 0;      // the next step to start in this round
    uint32_t roundMs = 0;   // when this round began, on the show's clock
    /// The step each track shows on each lamp and each strip, NONE for none
    uint8_t lampOwner[LAMPS][TRACKS] = {};
    uint8_t stripOwner[STRIPS][TRACKS] = {};
};
