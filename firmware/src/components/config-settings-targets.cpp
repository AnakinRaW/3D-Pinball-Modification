#include "config-settings-targets.h"
#include "components/config-keys.h"
#include "logging/logger.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

constexpr size_t KEY_BYTES = 64;   // the longest key of a list entry's value, with its end
// the values of an entry of hit_targets
constexpr char TARGET_PIN[] = "pin";
constexpr char TARGET_EVENT[] = "event";
constexpr size_t EVENT_TEXT_BYTES = 24;   // the longest event, "target_hit:255", with room
constexpr int DECIMAL = 10;

SwitchPins switchPins(const Config& config) {
    const SwitchPins stock;
    SwitchPins p;
    p.toggle =
        uint8_t(lround(config.get(ConfigKey::TOGGLE_SWITCH_PIN, stock.toggle, 0, UINT8_MAX)));
    p.flipperLeft = uint8_t(
        lround(config.get(ConfigKey::FLIPPER_BUTTONS_LEFT_PIN, stock.flipperLeft, 0, UINT8_MAX)));
    p.flipperRight = uint8_t(
        lround(config.get(ConfigKey::FLIPPER_BUTTONS_RIGHT_PIN, stock.flipperRight, 0, UINT8_MAX)));
    uint32_t taken = ContactDriver::FOILS;
    for (const uint8_t number : {p.toggle, p.flipperLeft, p.flipperRight}) {
        if (number == 0) {
            continue;
        }
        const uint32_t bit = io::PortExpander::maskOf(number);
        if (bit == 0 || (taken & bit) != 0) {
            logWarning("config",
                       "toggle_switch and flipper_buttons clash, the default pins are taken");
            return stock;
        }
        taken |= bit;
    }
    return p;
}

/// Gets the stock targets whose pins are not in @p taken, and writes one warning for the others.
static HitTargets::Settings stockTargets(uint32_t taken) {
    const HitTargets::Settings stock;
    HitTargets::Settings s;
    s.count = 0;
    for (uint8_t i = 0; i < stock.count; ++i) {
        if ((taken & (1u << stock.targets[i].source)) == 0) {
            s.targets[s.count++] = stock.targets[i];
        }
    }
    if (s.count != stock.count) {
        logWarning("config", "%u stock hit targets sit on a switch's pin and are left out",
                   unsigned(stock.count - s.count));
    }
    return s;
}

/// Reads an event of a hit target, such as "target_hit:3".
///
/// @param text    The event as the config holds it.
/// @param type    Set to BELL_HIT or TARGET_HIT.
/// @param number  Set to the number after the colon.
/// @return        False for any other text.
static bool targetEvent(const char* text, EventType& type, uint8_t& number) {
    const char* colon = strchr(text, ':');
    if (colon == nullptr || !pinballEventType(text, size_t(colon - text), type) ||
        (type != EventType::BELL_HIT && type != EventType::TARGET_HIT)) {
        return false;
    }
    char* end = nullptr;
    const unsigned long n = strtoul(colon + 1, &end, DECIMAL);
    if (end == colon + 1 || *end != '\0' || n == 0 || n > UINT8_MAX) {
        return false;
    }
    number = uint8_t(n);
    return true;
}

HitTargets::Settings hitTargetSettings(const Config& config, const SwitchPins& switches) {
    uint32_t taken = uint32_t(ContactDriver::FOILS) | switches.mask();
    const char* list = ConfigKey::HIT_TARGETS;
    const uint16_t listed = config.count(list);
    if (listed == 0) {
        return stockTargets(taken);
    }
    if (listed > HitTargets::TARGETS) {
        logWarning("config", "%s holds %u entries, the first %u are taken", list, listed,
                   HitTargets::TARGETS);
    }
    const uint8_t n = listed > HitTargets::TARGETS ? HitTargets::TARGETS : uint8_t(listed);
    HitTargets::Settings s;
    s.count = 0;
    uint8_t badPins = 0;
    uint8_t firstBadPin = 0;
    uint8_t badEvents = 0;
    uint8_t firstBadEvent = 0;
    for (uint8_t i = 0; i < n; ++i) {
        // A missing pin gets 0, which no pin has.
        char key[KEY_BYTES];
        snprintf(key, sizeof key, "%s.%u.%s", list, unsigned(i), TARGET_PIN);
        const std::optional<double> number = config.get(key, 0, UINT8_MAX);
        const uint8_t pin = number.has_value() ? uint8_t(lround(*number)) : 0;
        const uint32_t bit = io::PortExpander::maskOf(pin);
        if (bit == 0 || (taken & bit) != 0) {
            firstBadPin = badPins == 0 ? i : firstBadPin;
            ++badPins;
            continue;
        }
        char text[EVENT_TEXT_BYTES];
        snprintf(key, sizeof key, "%s.%u.%s", list, unsigned(i), TARGET_EVENT);
        HitTargets::Target& t = s.targets[s.count];
        if (!config.text(key, text, sizeof text) || !targetEvent(text, t.type, t.number)) {
            firstBadEvent = badEvents == 0 ? i : firstBadEvent;
            ++badEvents;
            continue;
        }
        // E-n is the contact driver's source n - 1.
        t.source = uint8_t(pin - 1);
        taken |= bit;
        ++s.count;
    }
    if (badPins != 0) {
        logWarning("config", "%u entries of %s, the first %u, name no free contact pin", badPins,
                   list, firstBadPin);
    }
    if (badEvents != 0) {
        logWarning("config", "%u entries of %s, the first %u, raise no bell_hit or target_hit",
                   badEvents, list, firstBadEvent);
    }
    return s;
}
