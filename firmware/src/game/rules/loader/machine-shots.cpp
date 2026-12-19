#include "machine-shots.h"
#include "components/config-keys.h"
#include "components/config.h"
#include "logging/debug-log.h"
#include "logging/logger.h"
#include <stdio.h>
#include <string.h>

namespace {

/// The longest key read: a section, a name, a key below it and the number of a list's entry
constexpr size_t KEY_BYTES =
    sizeof "shot_groups." + MachineShots::NAME_BYTES + sizeof ".event" + sizeof ".255";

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

/// Fills a MachineShots entry after entry, and counts what it leaves out.
class ShotReader {
public:
    ShotReader(const Config& config, MachineShots& out) : config(config), out(out) {}

    /// Reads the shot at a place of the config's shots.
    void shot(uint16_t i) {
        char key[KEY_BYTES];
        const char* name = copyName(ConfigKey::SHOTS, i);
        if (name == nullptr) {
            return;
        }
        if (out.shotCount == MachineShots::SHOTS) {
            full.add(ConfigKey::SHOTS);
            return;
        }
        const char* event = join(key, ConfigKey::SHOTS, name, "event") ? copyText(key) : nullptr;
        if (event == nullptr) {
            noEvent.add(key);
            return;
        }
        MachineShots::Shot& s = out.shots[out.shotCount++];
        s.name = name;
        s.event = event;
        s.lamp = join(key, ConfigKey::SHOTS, name, "lamp") ? copyText(key) : nullptr;
    }

    /// Reads the group at a place of the config's shot groups.
    void group(uint16_t i) {
        const char* name = copyName(ConfigKey::SHOT_GROUPS, i);
        if (name == nullptr) {
            return;
        }
        if (out.groupCount == MachineShots::GROUPS) {
            full.add(ConfigKey::SHOT_GROUPS);
            return;
        }
        MachineShots::Group& g = out.groups[out.groupCount++];
        g.name = name;
        g.shots = out.members + out.memberCount;
        g.shotCount = 0;
        char key[KEY_BYTES];
        const uint16_t n = join(key, ConfigKey::SHOT_GROUPS, name, nullptr) ? config.count(key) : 0;
        for (uint16_t k = 0; k < n; ++k) {
            char entry[KEY_BYTES];
            char number[sizeof "65535"];
            snprintf(number, sizeof number, "%u", unsigned(k));
            const char* shot = join(entry, key, number, nullptr) ? copyText(entry) : nullptr;
            if (shot == nullptr || out.shot(shot) == nullptr) {
                unknown.add(entry);
            } else if (out.memberCount == MachineShots::MEMBERS) {
                full.add(entry);
            } else {
                out.members[out.memberCount++] = shot;
                ++g.shotCount;
            }
        }
    }

    /// Writes one line for each kind of entry it left out.
    void report() const {
        if (longName.count > 0) {
            logWarning("config", "%u shot names empty or too long, the first under %s",
                       longName.count, longName.first);
        }
        if (noEvent.count > 0) {
            logWarning("config", "%u shots without an event, the first is %s", noEvent.count,
                       noEvent.first);
        }
        if (unknown.count > 0) {
            logWarning("config", "%u shots of groups unknown, the first is %s", unknown.count,
                       unknown.first);
        }
        if (full.count > 0) {
            logWarning("config", "%u shots or groups past the room, the first under %s", full.count,
                       full.first);
        }
    }

private:
    /// Writes a key with up to two names below it, joined by dots.
    ///
    /// @return  False where the joined key does not fit KEY_BYTES.
    static bool join(char (&into)[KEY_BYTES], const char* key, const char* name,
                     const char* below) {
        const int n = below != nullptr ? snprintf(into, sizeof into, "%s.%s.%s", key, name, below)
                                       : snprintf(into, sizeof into, "%s.%s", key, name);
        if (n < 0 || size_t(n) >= sizeof into) {
            DEBUG_LOG("machineShotSettings: a key below %s takes %u bytes or more\n", key,
                      unsigned(KEY_BYTES));
            return false;
        }
        return true;
    }

    /// Gets the room left for a name, at most NAME_BYTES.
    size_t room() const {
        const size_t left = sizeof out.text - out.textBytes;
        return left < MachineShots::NAME_BYTES ? left : MachineShots::NAME_BYTES;
    }

    /// Copies the name of a section's entry into the room for names.
    ///
    /// @return  The copy, nullptr where it is empty or does not fit.
    const char* copyName(const char* key, uint16_t i) {
        char* at = out.text + out.textBytes;
        if (!config.name(key, i, at, room()) || at[0] == '\0') {
            longName.add(key);
            return nullptr;
        }
        out.textBytes += strlen(at) + 1;
        return at;
    }

    /// Copies the text under a key into the room for names.
    ///
    /// @return  The copy, nullptr where the key is missing, empty or does not fit.
    const char* copyText(const char* key) {
        char* at = out.text + out.textBytes;
        if (!config.text(key, at, room()) || at[0] == '\0') {
            return nullptr;
        }
        out.textBytes += strlen(at) + 1;
        return at;
    }

    const Config& config;
    MachineShots& out;
    LeftOut longName;
    LeftOut noEvent;
    LeftOut unknown;
    LeftOut full;
};

}   // namespace

MachineShots::MachineShots() {
    clear();
}

void MachineShots::clear() {
    shotCount = 0;
    groupCount = 0;
    memberCount = 0;
    textBytes = 0;
}

const MachineShots::Shot* MachineShots::shot(const char* name) const {
    for (uint8_t i = 0; i < shotCount; ++i) {
        if (strcmp(shots[i].name, name) == 0) {
            return &shots[i];
        }
    }
    return nullptr;
}

const MachineShots::Group* MachineShots::group(const char* name) const {
    for (uint8_t i = 0; i < groupCount; ++i) {
        if (strcmp(groups[i].name, name) == 0) {
            return &groups[i];
        }
    }
    return nullptr;
}

void machineShotSettings(const Config& config, MachineShots& out) {
    out.clear();
    ShotReader reader(config, out);
    const uint16_t shots = config.count(ConfigKey::SHOTS);
    for (uint16_t i = 0; i < shots; ++i) {
        reader.shot(i);
    }
    const uint16_t groups = config.count(ConfigKey::SHOT_GROUPS);
    for (uint16_t i = 0; i < groups; ++i) {
        reader.group(i);
    }
    reader.report();
    DEBUG_LOG("machineShotSettings: %u shots, %u groups\n", unsigned(out.shotCount),
              unsigned(out.groupCount));
}
