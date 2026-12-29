#include "config-settings-lamps.h"
#include "components/config-keys.h"
#include "logging/debug-log.h"
#include "logging/logger.h"
#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace {

/// The config's keys of a group of Lamps::Group, nullptr where the group has no such key
struct GroupKeys {
    const char* chain;
    const char* leds;
    const char* gaps;
    const char* heights;
    const char* lamps;
};

/// The keys of each group, in the order of Lamps::Group
constexpr GroupKeys GROUP_KEYS[Lamps::GROUPS] = {
    {ConfigKey::LAMPS_PERIMETER_LEFT_CHAIN, ConfigKey::LAMPS_PERIMETER_LEFT_LEDS,
     ConfigKey::LAMPS_PERIMETER_LEFT_GAPS, ConfigKey::LAMPS_PERIMETER_LEFT_HEIGHTS, nullptr},
    {ConfigKey::LAMPS_PERIMETER_RIGHT_CHAIN, ConfigKey::LAMPS_PERIMETER_RIGHT_LEDS,
     ConfigKey::LAMPS_PERIMETER_RIGHT_GAPS, ConfigKey::LAMPS_PERIMETER_RIGHT_HEIGHTS, nullptr},
    {ConfigKey::LAMPS_CEILING_CHAIN, ConfigKey::LAMPS_CEILING_LEDS, ConfigKey::LAMPS_CEILING_GAPS,
     nullptr, nullptr},
    {ConfigKey::LAMPS_PLAYFIELD_LOWER_CHAIN, ConfigKey::LAMPS_PLAYFIELD_LOWER_LEDS, nullptr,
     nullptr, ConfigKey::LAMPS_PLAYFIELD_LOWER_LAMPS},
    {ConfigKey::LAMPS_PLAYFIELD_MIDDLE_CHAIN, ConfigKey::LAMPS_PLAYFIELD_MIDDLE_LEDS, nullptr,
     nullptr, ConfigKey::LAMPS_PLAYFIELD_MIDDLE_LAMPS},
    {ConfigKey::LAMPS_PLAYFIELD_UPPER_CHAIN, ConfigKey::LAMPS_PLAYFIELD_UPPER_LEDS, nullptr,
     nullptr, ConfigKey::LAMPS_PLAYFIELD_UPPER_LAMPS},
};

constexpr char CHAIN_LETTERS[] = "ABCDEF";   // design.md: chains A to F, which are 0 to 5
constexpr uint16_t NUMBER_MAX = 0xFFFF;      // the largest number the lamps' settings hold
constexpr uint16_t PAIR = 2;                 // a hidden stretch and a height are pairs
/// The longest key read: a section's lamps, a name and the number of a list's entry
constexpr size_t KEY_BYTES =
    sizeof "lamps.playfield_middle.lamps." + LampConfig::NAME_BYTES + sizeof ".65535.1";

/// Writes a key with a name below it, joined by a dot.
///
/// @return  False where the joined key does not fit KEY_BYTES.
bool join(char (&out)[KEY_BYTES], const char* key, const char* name) {
    const int n = snprintf(out, sizeof out, "%s.%s", key, name);
    if (n < 0 || size_t(n) >= sizeof out) {
        DEBUG_LOG("lampSettings: %s.%s takes %u bytes or more\n", key, name, unsigned(KEY_BYTES));
        return false;
    }
    return true;
}

/// Writes a key with the number of a list's entry below it, joined by a dot.
///
/// @return  False where the joined key does not fit KEY_BYTES.
bool join(char (&out)[KEY_BYTES], const char* key, uint16_t i) {
    char number[sizeof "65535"];
    const int n = snprintf(number, sizeof number, "%u", unsigned(i));
    return n > 0 && size_t(n) < sizeof number && join(out, key, number);
}

/// Fills the room of a LampConfig entry after entry, and counts what it leaves out.
class LampReader {
public:
    LampReader(const Config& config, LampConfig& out) : config(config), out(out) {}

    /// Reads a whole number of 0 to NUMBER_MAX.
    ///
    /// @return  False where the key holds no number.
    bool number(const char* key, uint16_t& value) const {
        const std::optional<double> v = config.get(key, 0, NUMBER_MAX);
        if (!v) {
            return false;
        }
        value = uint16_t(lround(*v));
        return true;
    }

    /// Reads a list of pairs of numbers into the room for numbers.
    ///
    /// @param count  Takes how many pairs it read.
    /// @return       The pairs, nullptr where there are none.
    const uint16_t* pairs(const char* key, uint16_t& count) {
        count = 0;
        const uint16_t* start = out.numbers + numberCount;
        const uint16_t n = config.count(key);
        for (uint16_t i = 0; i < n; ++i) {
            char pair[KEY_BYTES];
            char a[KEY_BYTES];
            char b[KEY_BYTES];
            uint16_t first = 0;
            uint16_t second = 0;
            if (!join(pair, key, i) || !join(a, pair, uint16_t(0)) || !join(b, pair, uint16_t(1)) ||
                config.count(pair) != PAIR || !number(a, first) || !number(b, second) ||
                !roomFor(PAIR)) {
                noPair.add(pair);
                continue;
            }
            out.numbers[numberCount++] = first;
            out.numbers[numberCount++] = second;
            ++count;
        }
        return count > 0 ? start : nullptr;
    }

    /// Reads a playfield lamp of a section: its name, and its LED or the list of its LEDs.
    ///
    /// @param key  The section's lamps.
    /// @param i    The lamp's place among them.
    /// @return     False where the room for lamps is full.
    bool lamp(const char* key, uint16_t i, Lamps::Group section) {
        if (lampCount == Config::ENTRIES) {
            return false;
        }
        Lamps::LampSettings& l = out.lamps[lampCount];
        l = {};
        l.name = name(key, i);
        if (l.name == nullptr) {
            return true;
        }
        l.section = section;
        char lampKey[KEY_BYTES];
        l.leds = out.numbers + numberCount;
        const bool joined = join(lampKey, key, l.name);
        const uint16_t n = joined ? config.count(lampKey) : 0;
        uint16_t led = 0;
        // A lamp of one LED holds a number, and a lamp of several a list of them.
        if (joined && n == 0 && roomFor(1) && number(lampKey, led)) {
            out.numbers[numberCount++] = led;
            ++l.ledCount;
        }
        for (uint16_t k = 0; k < n; ++k) {
            char entry[KEY_BYTES];
            if (join(entry, lampKey, k) && roomFor(1) && number(entry, led)) {
                out.numbers[numberCount++] = led;
                ++l.ledCount;
            }
        }
        ++lampCount;
        return true;
    }

    /// Reads a named group: its name and the names of its lamps.
    ///
    /// @param i  The group's place in lamps.groups.
    /// @return   False where the room for groups is full.
    bool group(uint16_t i) {
        if (groupCount == Config::ENTRIES) {
            return false;
        }
        Lamps::LampGroupSettings& g = out.groups[groupCount];
        g = {};
        g.name = name(ConfigKey::LAMPS_GROUPS, i);
        if (g.name == nullptr) {
            return true;
        }
        char key[KEY_BYTES];
        g.lamps = out.members + memberCount;
        const uint16_t n = join(key, ConfigKey::LAMPS_GROUPS, g.name) ? config.count(key) : 0;
        for (uint16_t k = 0; k < n && memberCount < Config::ENTRIES; ++k) {
            char entry[KEY_BYTES];
            const char* lamp = join(entry, key, k) ? name(entry, TEXT) : nullptr;
            if (lamp != nullptr) {
                out.members[memberCount++] = lamp;
                ++g.lampCount;
            }
        }
        ++groupCount;
        return true;
    }

    /// Reads the share of lamps.led_shares that names a lamp read before into that lamp.
    ///
    /// @param i  The share's place in lamps.led_shares.
    void share(uint16_t i) {
        char lamp[LampConfig::NAME_BYTES];
        char key[KEY_BYTES];
        const bool named = config.name(ConfigKey::LAMPS_LED_SHARES, i, lamp, sizeof lamp) &&
                           join(key, ConfigKey::LAMPS_LED_SHARES, lamp);
        const std::optional<double> v = named ? config.get(key, 0, 1) : std::nullopt;
        if (!v) {
            noShare.add(ConfigKey::LAMPS_LED_SHARES);
            return;
        }
        // Every lamp of that name takes the share, and the lamps' begin() keeps the first.
        bool found = false;
        for (uint16_t k = 0; k < lampCount; ++k) {
            Lamps::LampSettings& l = out.lamps[k];
            if (l.name != nullptr && strcmp(l.name, lamp) == 0) {
                l.share = float(*v);
                found = true;
            }
        }
        if (!found) {
            noShare.add(key);
        }
    }

    /// Reads the LEDs of lamps.leds_3a that names a lamp read before into that lamp.
    ///
    /// @param i  The entry's place in lamps.leds_3a.
    void leds3a(uint16_t i) {
        char lamp[LampConfig::NAME_BYTES];
        char key[KEY_BYTES];
        if (!config.name(ConfigKey::LAMPS_LEDS_3A, i, lamp, sizeof lamp) ||
            !join(key, ConfigKey::LAMPS_LEDS_3A, lamp)) {
            no3a.add(ConfigKey::LAMPS_LEDS_3A);
            return;
        }
        Lamps::LampSettings* l = nullptr;
        for (uint16_t k = 0; k < lampCount && l == nullptr; ++k) {
            const char* name = out.lamps[k].name;
            l = name != nullptr && strcmp(name, lamp) == 0 ? &out.lamps[k] : nullptr;
        }
        const uint16_t n = l != nullptr ? config.count(key) : 0;
        if (n == 0) {
            no3a.add(key);
            return;
        }
        l->leds3a = out.numbers + numberCount;
        for (uint16_t k = 0; k < n; ++k) {
            char entry[KEY_BYTES];
            uint16_t led = 0;
            if (!join(entry, key, k) || !roomFor(1) || !number(entry, led) ||
                std::find(l->leds, l->leds + l->ledCount, led) == l->leds + l->ledCount) {
                no3a.add(key);
                continue;
            }
            out.numbers[numberCount++] = led;
            ++l->led3aCount;
        }
    }

    /// Writes one line for each kind of entry it left out.
    void report() const {
        if (longName.count > 0) {
            logWarning("config", "%u lamp names empty or too long, the first under %s",
                       longName.count, longName.first);
        }
        if (noPair.count > 0) {
            logWarning("config", "%u gaps or heights are no pair, the first is %s", noPair.count,
                       noPair.first);
        }
        if (noShare.count > 0) {
            logWarning("config", "%u LED shares name no lamp, the first under %s", noShare.count,
                       noShare.first);
        }
        if (no3a.count > 0) {
            logWarning("config", "%u entries of leds_3a fit no lamp's LEDs, the first is %s",
                       no3a.count, no3a.first);
        }
    }

    uint16_t lampCount = 0;
    uint16_t groupCount = 0;

private:
    static constexpr uint16_t TEXT = 0xFFFF;   // name() reads the text under the key

    /// Counts the entries of one kind it leaves out, and keeps the key of the first.
    struct LeftOut {
        uint16_t count = 0;
        char first[KEY_BYTES] = {};

        void add(const char* key) {
            if (count++ == 0) {
                snprintf(first, sizeof first, "%s", key);
            }
        }
    };

    /// Copies a name of a section, or the text under a key, into the room for names.
    ///
    /// @param i  The entry's place in the section, or TEXT for the text under @p key.
    /// @return   The copy, nullptr where it is empty or does not fit NAME_BYTES or the room.
    const char* name(const char* key, uint16_t i) {
        char* at = out.text + textBytes;
        const size_t left = sizeof out.text - textBytes;
        const size_t room = left < LampConfig::NAME_BYTES ? left : LampConfig::NAME_BYTES;
        const bool read = i == TEXT ? config.text(key, at, room) : config.name(key, i, at, room);
        if (!read || at[0] == '\0') {
            longName.add(key);
            return nullptr;
        }
        textBytes += strlen(at) + 1;
        return at;
    }

    bool roomFor(uint16_t n) const { return numberCount + n <= Config::ENTRIES; }

    const Config& config;
    LampConfig& out;
    uint16_t numberCount = 0;
    uint16_t memberCount = 0;
    size_t textBytes = 0;
    LeftOut longName;
    LeftOut noPair;
    LeftOut noShare;
    LeftOut no3a;
};

/// Gets the chain a letter names, or @p none for any other text.
uint8_t chainOf(const char* letter, uint8_t none) {
    if (letter[0] == '\0' || letter[1] != '\0') {
        return none;
    }
    const char* at = strchr(CHAIN_LETTERS, letter[0]);
    return at != nullptr ? uint8_t(at - CHAIN_LETTERS) : none;
}

}   // namespace

void lampSettings(const Config& config, LampConfig& out) {
    out.settings = {};
    LampReader reader(config, out);
    for (uint8_t g = 0; g < Lamps::GROUPS; ++g) {
        const GroupKeys& keys = GROUP_KEYS[g];
        Lamps::GroupSettings& s = out.settings.groups[g];
        char letter[sizeof "A"];
        if (config.text(keys.chain, letter, sizeof letter)) {
            s.chain = chainOf(letter, s.chain);
        }
        uint16_t leds = 0;
        if (reader.number(keys.leds, leds)) {
            s.leds = leds > Lighting::MAX_CHAIN_LEDS ? Lighting::MAX_CHAIN_LEDS : leds;
        }
        if (keys.gaps != nullptr) {
            s.gaps = reader.pairs(keys.gaps, s.gapCount);
        }
        if (keys.heights != nullptr) {
            s.heights = reader.pairs(keys.heights, s.heightCount);
        }
        const uint16_t lamps = keys.lamps != nullptr ? config.count(keys.lamps) : 0;
        bool room = true;
        for (uint16_t i = 0; i < lamps && room; ++i) {
            room = reader.lamp(keys.lamps, i, Lamps::Group(g));
        }
    }
    const uint16_t shares = config.count(ConfigKey::LAMPS_LED_SHARES);
    for (uint16_t i = 0; i < shares; ++i) {
        reader.share(i);
    }
    const uint16_t entries3a = config.count(ConfigKey::LAMPS_LEDS_3A);
    for (uint16_t i = 0; i < entries3a; ++i) {
        reader.leds3a(i);
    }
    const uint16_t groups = config.count(ConfigKey::LAMPS_GROUPS);
    bool room = true;
    for (uint16_t i = 0; i < groups && room; ++i) {
        room = reader.group(i);
    }
    out.settings.lamps = out.lamps;
    out.settings.lampCount = reader.lampCount;
    out.settings.lampGroups = out.groups;
    out.settings.lampGroupCount = reader.groupCount;
    reader.report();
}

Lighting::Settings lightingSettings(const Config& config, const Lamps::Settings& lamps) {
    Lighting::Settings s;
    s.adapterA = uint8_t(lround(config.get(ConfigKey::LIGHTING_ADAPTER_A, Lighting::ADAPTER_MIN_A,
                                           Lighting::ADAPTER_MIN_A, Lighting::ADAPTER_MAX_A)));
    Lamps::chainLeds(lamps, s.leds);
    return s;
}
