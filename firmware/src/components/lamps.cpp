#include "lamps.h"
#include "logging/logger.h"
#include <Arduino.h>
#include <new>
#include <string.h>

/// The lighting model's pitch_strip: 6.25 mm from LED to LED at 160 LEDs/m, in quarter millimeters
constexpr uint32_t PITCH_Q = 25;
constexpr uint32_t Q_PER_MM = 4;
constexpr uint32_t US_PER_MS = 1000;
constexpr uint8_t FULL = 255;   // the value of an effect's second color
/// A palette by time moves one of its 256 steps per frame
constexpr uint32_t PALETTE_STEP_MS = Lamps::FRAME_US / US_PER_MS;
constexpr float HALF = 0.5f;   // rounds a scale to the nearest step
/// What one LED draws by the lighting driver's power model
constexpr ambient::LedDraw LED_DRAW = {Lighting::RED_MW, Lighting::GREEN_MW, Lighting::BLUE_MW};

static CRGB toCrgb(Color c) {
    return CRGB(c.r, c.g, c.b);
}

static Color toColor(const CRGB& c) {
    return {c.r, c.g, c.b, false};
}

/// Gets the start since() takes: @p startMs, or now where @p startMs lies after now.
///
/// @param key  The layer key, for the debug line.
static uint32_t notAfterNow(uint32_t startMs, uint8_t key) {
    const uint32_t nowMs = millis();
    if (before(nowMs, startMs)) {
        DEBUG_LOG("Lamps: since() of key %u lies %lu ms ahead and counts as now\n", key,
                  static_cast<unsigned long>(startMs - nowMs));
        return nowMs;
    }
    return startMs;
}

LampRange LampRange::sub(uint16_t from, uint16_t n) const {
    if (from >= count) {
        return {lamps, members, uint16_t(first + count), 0, layer};
    }
    const uint16_t left = count - from;
    return {lamps, members, uint16_t(first + from), n < left ? n : left, layer};
}

LampRange LampRange::part(uint16_t from, uint16_t n) const {
    LampRange p = sub(from, n);
    p.offset = uint16_t(offset + (from < count ? from : count));
    p.whole = places();
    return p;
}

LampRange& LampRange::fade(Paint c, uint16_t ms) {
    for (uint16_t i = 0; i < count; ++i) {
        const Color now = toColor(lamps->playfieldFrame[at(i)]);
        Lamps::Entry* e = lamps->start(lamps->playfieldEffects[at(i)], layer.key, layer.priority,
                                       now, c, Fade(ms));
        if (e == nullptr) {
            DEBUG_LOG("Lamps: lamp %u holds five effects and refuses a fade of key %u\n", at(i),
                      layer.key);
            continue;
        }
        e->index = placeOf(i);
        e->count = places();
    }
    return *this;
}

LampRange& LampRange::run(Pattern p, Direction d, Paint c, uint16_t stepMs, Paint back) {
    if (stepMs == 0) {
        DEBUG_LOG("Lamps: a run of key %u takes 1 ms a lamp in place of 0\n", layer.key);
        stepMs = 1;
    }
    return play(Run(p, d, stepMs), back, c);
}

LampRange& LampRange::since(uint32_t startMs) {
    startMs = notAfterNow(startMs, layer.key);
    for (uint16_t i = 0; i < count; ++i) {
        Lamps::Entry* e = lamps->playfieldEffects[at(i)].find(
            [this](const Lamps::Entry& x) { return x.key == layer.key; });
        if (e != nullptr) {
            e->startMs = startMs;
        }
    }
    return *this;
}

void LampRange::lasting(uint16_t ms) {
    const uint32_t endMs = millis() + ms;
    for (uint16_t i = 0; i < count; ++i) {
        Lamps::Entry* e = lamps->playfieldEffects[at(i)].find(
            [this](const Lamps::Entry& x) { return x.key == layer.key; });
        if (e != nullptr) {
            e->ends = true;
            e->endMs = endMs;
        }
    }
}

void LampRange::clear() {
    for (uint16_t i = 0; i < count; ++i) {
        lamps->playfieldEffects[at(i)].removeIf(
            [this](const Lamps::Entry& x) { return x.key == layer.key; });
    }
}

uint16_t Strip::size() const {
    return lamps->stripSize(strip);
}

Strip Strip::skipGaps() const {
    Strip s = *this;
    s.inRow = true;
    return s;
}

Strip& Strip::fade(Paint c, uint16_t ms) {
    if (size() == 0) {
        return *this;
    }
    const Color now = toColor(lamps->ambientFrame[lamps->locate(strip, 0, inRow).led]);
    return play(Fade(ms), now, c);
}

Strip& Strip::run(Pattern p, Direction d, Paint c, uint16_t mmPerS, Paint back) {
    return play(Run(p, d, mmPerS), back, c);
}

Strip& Strip::since(uint32_t startMs) {
    startMs = notAfterNow(startMs, layer.key);
    Lamps::Entry* e = lamps->stripEffects[strip].find(
        [this](const Lamps::Entry& x) { return x.key == layer.key; });
    if (e != nullptr) {
        e->startMs = startMs;
    }
    return *this;
}

Strip& Strip::raise() {
    Lamps::Entry* e = lamps->stripEffects[strip].find(
        [this](const Lamps::Entry& x) { return x.key == layer.key; });
    if (e != nullptr) {
        e->seq = ++lamps->seq;
    }
    return *this;
}

void Strip::lasting(uint16_t ms) {
    Lamps::Entry* e = lamps->stripEffects[strip].find(
        [this](const Lamps::Entry& x) { return x.key == layer.key; });
    if (e != nullptr) {
        e->ends = true;
        e->endMs = millis() + ms;
    }
}

void Strip::clear() {
    lamps->stripEffects[strip].removeIf(
        [this](const Lamps::Entry& x) { return x.key == layer.key; });
}

bool Lamps::Entry::above(const Entry& other) const {
    if (priority != other.priority) {
        return priority > other.priority;
    }
    return int32_t(seq - other.seq) > 0;
}

FLASHMEM bool Lamps::begin() {
    if (playfieldEffects != nullptr || ambientFrame != nullptr) {
        DEBUG_LOG("Lamps::begin: keeps the room of the first begin()\n");
        return true;
    }
    roomless = !place();
    if (roomless) {
        release();
    }
    return !roomless;
}

Fault Lamps::failed() const {
    return roomless ? Fault{1, Lighting::NO_ROOM} : lighting.failed();
}

/// Places the groups and takes the room for the lamps from the heap.
///
/// @return  False when the heap has no room. Some of the room is then taken, and release() gives
///          it back.
FLASHMEM bool Lamps::place() {
    bool taken[Lighting::CHAINS] = {};
    for (uint8_t g = 0; g < GROUPS; ++g) {
        const uint8_t chain = settings.groups[g].chain;
        if (chain == NO_CHAIN) {
            continue;
        }
        if (chain >= Lighting::CHAINS || taken[chain]) {
            logWarning("lamps", "group %u finds chain %u past F or taken, and holds no lamps", g,
                       chain);
            continue;
        }
        taken[chain] = true;
        groupChain[g] = chain;
        groupLeds[g] = lighting.leds(chain);
    }
    const uint16_t ambientLeds =
        groupLeds[GROUP_LEFT] + groupLeds[GROUP_RIGHT] + groupLeds[GROUP_CEILING];
    for (uint8_t g = GROUP_LEFT; g < FIRST_SECTION; ++g) {
        visible[g] = new (std::nothrow) uint16_t[groupLeds[g] > 0 ? groupLeds[g] : 1];
        if (visible[g] == nullptr) {
            logWarning("lamps", "no room for the LEDs of group %u", g);
            return false;
        }
        visibleCount[g] = 0;
        for (uint16_t led = 0; led < groupLeds[g]; ++led) {
            if (!hidden(g, led)) {
                visible[g][visibleCount[g]++] = led;
            }
        }
    }
    for (uint8_t g = GROUP_LEFT; g < GROUP_CEILING; ++g) {
        heightQ[g] = new (std::nothrow) uint32_t[groupLeds[g] > 0 ? groupLeds[g] : 1];
        if (heightQ[g] == nullptr) {
            logWarning("lamps", "no room for the heights of group %u", g);
            return false;
        }
        placeHeights(g);
    }
    if (!placeLamps() || !placeGroups()) {
        return false;
    }
    playfieldEffects = new (std::nothrow) Effects[playfieldLamps];
    playfieldFrame = new (std::nothrow) CRGB[playfieldLamps]();
    ambientFrame = new (std::nothrow) CRGB[ambientLeds]();
    if (playfieldEffects == nullptr || playfieldFrame == nullptr || ambientFrame == nullptr) {
        logWarning("lamps", "no room for %u playfield lamps and %u ambient LEDs", playfieldLamps,
                   ambientLeds);
        return false;
    }
    return true;
}

/// Gives the room of place() back to the heap and leaves every group without lamps, so no call
/// reaches for an effect or a color that has no room.
FLASHMEM void Lamps::release() {
    for (uint8_t g = 0; g < GROUPS; ++g) {
        groupChain[g] = NO_CHAIN;
        groupLeds[g] = 0;
    }
    for (uint8_t g = 0; g < FIRST_SECTION; ++g) {
        delete[] visible[g];
        visible[g] = nullptr;
        visibleCount[g] = 0;
    }
    for (uint32_t*& h : heightQ) {
        delete[] h;
        h = nullptr;
    }
    delete[] playfieldEffects;
    playfieldEffects = nullptr;
    delete[] playfieldFrame;
    playfieldFrame = nullptr;
    delete[] ambientFrame;
    ambientFrame = nullptr;
    delete[] spans;
    spans = nullptr;
    delete[] lampLeds;
    lampLeds = nullptr;
    delete[] lit3a;
    lit3a = nullptr;
    delete[] lampNames;
    lampNames = nullptr;
    delete[] nameText;
    nameText = nullptr;
    nameEnd = nullptr;
    playfieldLamps = 0;
    delete[] named;
    named = nullptr;
    delete[] members;
    members = nullptr;
    namedCount = 0;
}

namespace {

/// Counts the entries of the settings that show one kind of mistake, for the one warning after the
/// loop
struct Mistakes {
    uint16_t count = 0;
    const char* first = "";    // the name of the first entry
    uint16_t firstIndex = 0;   // the place of the first entry in the settings

    void add(const char* name, uint16_t index) {
        if (count == 0) {
            first = name != nullptr ? name : "";
            firstIndex = index;
        }
        ++count;
    }
};

/// The fewest LEDs of a lamp of which the 3 A adapter lights every LED_STEP_3A-th one, where the
/// config names none: a lamp of three lights its first and its last.
constexpr uint16_t THINNED_LEDS = 3;
constexpr uint16_t LED_STEP_3A = 2;

/// Gets whether a name is missing or empty.
bool unnamed(const char* name) {
    return name == nullptr || name[0] == '\0';
}

/// Gets whether a list holds an LED.
bool holds(const uint16_t* leds, uint16_t count, uint16_t led) {
    for (uint16_t k = 0; k < count; ++k) {
        if (leds[k] == led) {
            return true;
        }
    }
    return false;
}

/// Gets whether the LEDs the config names for the 3 A adapter hold one of the lamp's.
bool names3a(const Lamps::LampSettings& l) {
    for (uint16_t k = 0; k < l.ledCount && l.leds3a != nullptr; ++k) {
        if (holds(l.leds3a, l.led3aCount, l.leds[k])) {
            return true;
        }
    }
    return false;
}

/// Gets the scale of each lit LED of a lamp: the playfield's scale times the share of the lamp's
/// color the LED shows, rounded to the nearest step.
///
/// Inserts of one size look equally bright whatever count of LEDs lights them, so the lit LEDs of
/// a lamp share its color evenly unless the config gives a share.
///
/// @param scale  The playfield's scale, 0 to 255.
/// @param share  The lamp's share. One above 1 counts as 1, and one below 0 as the even share.
/// @param lit    How many LEDs of the lamp light.
uint8_t ledScale(float scale, float share, uint16_t lit) {
    // NaN fails the comparison as well and counts as the even share.
    const float each = share >= 0 ? share : 1.0f / float(lit);
    return uint8_t(scale * (each < 1 ? each : 1.0f) + HALF);
}

}   // namespace

/// Takes the playfield's lamps of the settings in their order, each with its name and its LEDs.
///
/// The room for the names and the LEDs is sized for every lamp of the settings, so a lamp left out
/// leaves its room unused.
///
/// @return  False when the heap has no room.
FLASHMEM bool Lamps::placeLamps() {
    size_t nameBytes = 0;
    uint32_t ledTotal = 0;
    for (uint16_t i = 0; i < settings.lampCount; ++i) {
        const LampSettings& l = settings.lamps[i];
        nameBytes += unnamed(l.name) ? 0 : strlen(l.name) + 1;
        ledTotal += l.ledCount;
    }
    for (uint16_t g = 0; g < settings.lampGroupCount; ++g) {
        const LampGroupSettings& group = settings.lampGroups[g];
        nameBytes += unnamed(group.name) ? 0 : strlen(group.name) + 1;
    }
    const uint16_t most = settings.lampCount > 0 ? settings.lampCount : 1;
    spans = new (std::nothrow) Span[most]();
    lampNames = new (std::nothrow) const char*[most]();
    lampLeds = new (std::nothrow) uint16_t[ledTotal > 0 ? ledTotal : 1];
    lit3a = new (std::nothrow) bool[ledTotal > 0 ? ledTotal : 1]();
    nameText = new (std::nothrow) char[nameBytes > 0 ? nameBytes : 1];
    if (spans == nullptr || lampNames == nullptr || lampLeds == nullptr || lit3a == nullptr ||
        nameText == nullptr) {
        logWarning("lamps", "no room for %u playfield lamps", settings.lampCount);
        return false;
    }
    // Each section's LEDs that a lamp takes, so a later lamp on one of them is left out.
    bool taken[GROUPS - FIRST_SECTION][Lighting::MAX_CHAIN_LEDS] = {};
    Mistakes noName;
    Mistakes sameName;
    Mistakes noLeds;
    Mistakes pastLeds;
    Mistakes takenLeds;
    uint16_t lamps = 0;
    uint16_t ledAt = 0;
    char* text = nameText;
    for (uint16_t i = 0; i < settings.lampCount; ++i) {
        const LampSettings& l = settings.lamps[i];
        const uint8_t section = uint8_t(l.section);
        if (unnamed(l.name)) {
            noName.add(l.name, i);
            continue;
        }
        if (findLamp(l.name, lamps) != NO_LAMP) {
            sameName.add(l.name, i);
            continue;
        }
        if (l.ledCount == 0 || l.leds == nullptr) {
            noLeds.add(l.name, i);
            continue;
        }
        const bool playfield = section >= FIRST_SECTION && section < GROUPS;
        bool past = !playfield;
        bool twice = false;
        for (uint16_t k = 0; k < l.ledCount && !past; ++k) {
            const uint16_t led = l.leds[k];
            if (led >= groupLeds[section] || led >= Lighting::MAX_CHAIN_LEDS) {
                past = true;
                break;
            }
            twice = twice || taken[section - FIRST_SECTION][led];
            // An LED named twice by one lamp counts as taken as well.
            for (uint16_t j = 0; j < k && !twice; ++j) {
                twice = l.leds[j] == led;
            }
        }
        if (past) {
            pastLeds.add(l.name, i);
            continue;
        }
        if (twice) {
            takenLeds.add(l.name, i);
            continue;
        }
        const bool named3a = names3a(l);
        const uint16_t step = l.ledCount >= THINNED_LEDS ? LED_STEP_3A : 1;
        spans[lamps] = {groupChain[section], ledAt, l.ledCount, 0, l.share};
        for (uint16_t k = 0; k < l.ledCount; ++k) {
            const uint16_t led = l.leds[k];
            taken[section - FIRST_SECTION][led] = true;
            lampLeds[ledAt] = led;
            lit3a[ledAt] = named3a ? holds(l.leds3a, l.led3aCount, led) : k % step == 0;
            spans[lamps].leds3a += lit3a[ledAt] ? 1 : 0;
            ++ledAt;
        }
        const size_t length = strlen(l.name) + 1;
        memcpy(text, l.name, length);
        lampNames[lamps++] = text;
        text += length;
    }
    playfieldLamps = lamps;
    nameEnd = text;
    // One line covers every lamp of a kind, so a long list of lamps fills one warning.
    if (noName.count > 0) {
        logWarning("lamps", "%u playfield lamps have no name, the first is entry %u", noName.count,
                   noName.firstIndex);
    }
    if (sameName.count > 0) {
        logWarning("lamps", "%u playfield lamps take the name of an earlier one, the first is %s",
                   sameName.count, sameName.first);
    }
    if (noLeds.count > 0) {
        logWarning("lamps", "%u playfield lamps take no LED, the first is %s", noLeds.count,
                   noLeds.first);
    }
    if (pastLeds.count > 0) {
        logWarning("lamps",
                   "%u playfield lamps take an LED past their section's LEDs, the first is %s",
                   pastLeds.count, pastLeds.first);
    }
    if (takenLeds.count > 0) {
        logWarning("lamps", "%u playfield lamps take an LED an earlier lamp takes, the first is %s",
                   takenLeds.count, takenLeds.first);
    }
    return true;
}

/// Takes the named groups of the settings in their order, each with its lamps in their order.
///
/// @return  False when the heap has no room.
FLASHMEM bool Lamps::placeGroups() {
    uint32_t memberTotal = 0;
    for (uint16_t g = 0; g < settings.lampGroupCount; ++g) {
        memberTotal += settings.lampGroups[g].lampCount;
    }
    const uint16_t most = settings.lampGroupCount > 0 ? settings.lampGroupCount : 1;
    named = new (std::nothrow) NamedGroup[most]();
    // One more than the names, so a list without names takes room as well.
    const uint32_t memberRoom = memberTotal + 1;
    members = new (std::nothrow) uint16_t[memberRoom];
    if (named == nullptr || members == nullptr) {
        logWarning("lamps", "no room for %u named groups", settings.lampGroupCount);
        return false;
    }
    Mistakes noName;
    Mistakes sameName;
    Mistakes unknown;
    uint16_t groups = 0;
    uint16_t memberAt = 0;
    char* text = nameEnd;
    for (uint16_t g = 0; g < settings.lampGroupCount; ++g) {
        const LampGroupSettings& group = settings.lampGroups[g];
        if (unnamed(group.name)) {
            noName.add(group.name, g);
            continue;
        }
        bool taken = false;
        for (uint16_t k = 0; k < groups && !taken; ++k) {
            taken = strcmp(named[k].name, group.name) == 0;
        }
        if (taken) {
            sameName.add(group.name, g);
            continue;
        }
        const uint16_t first = memberAt;
        for (uint16_t k = 0; k < group.lampCount; ++k) {
            const char* wanted = group.lamps != nullptr ? group.lamps[k] : nullptr;
            const uint16_t lamp = unnamed(wanted) ? NO_LAMP : findLamp(wanted, playfieldLamps);
            if (lamp == NO_LAMP) {
                unknown.add(wanted, g);
                continue;
            }
            // The room holds every name the settings list, as the sum above counted them.
            if (memberAt < memberRoom) {
                members[memberAt++] = lamp;
            }
        }
        const size_t length = strlen(group.name) + 1;
        memcpy(text, group.name, length);
        named[groups++] = {text, first, uint16_t(memberAt - first)};
        text += length;
    }
    namedCount = groups;
    if (noName.count > 0) {
        logWarning("lamps", "%u named groups have no name, the first is entry %u", noName.count,
                   noName.firstIndex);
    }
    if (sameName.count > 0) {
        logWarning("lamps", "%u named groups take the name of an earlier one, the first is %s",
                   sameName.count, sameName.first);
    }
    if (unknown.count > 0) {
        logWarning("lamps", "%u names in named groups name no lamp, the first is %s", unknown.count,
                   unknown.first);
    }
    return true;
}

/// Gets the place of a lamp in the playfield by its name.
///
/// @param name   The name to look for.
/// @param lamps  How many of the playfield's first lamps count.
/// @return       NO_LAMP where none of them has @p name.
uint16_t Lamps::findLamp(const char* name, uint16_t lamps) const {
    for (uint16_t i = 0; i < lamps; ++i) {
        if (strcmp(lampNames[i], name) == 0) {
            return i;
        }
    }
    return NO_LAMP;
}

LampRange Lamps::range(const char* name, Layer layer) {
    for (uint16_t g = 0; name != nullptr && g < namedCount; ++g) {
        if (strcmp(named[g].name, name) == 0) {
            return {this, members, named[g].first, named[g].count, layer};
        }
    }
    DEBUG_LOG("Lamps::range: no named group is called %s\n", name != nullptr ? name : "");
    return {this, nullptr, 0, 0, layer};
}

Lamp Lamps::lamp(const char* name, Layer layer) {
    const uint16_t found = name != nullptr ? findLamp(name, playfieldLamps) : NO_LAMP;
    if (found == NO_LAMP) {
        DEBUG_LOG("Lamps::lamp: no playfield lamp is called %s\n", name != nullptr ? name : "");
        return Lamp(LampRange(this, nullptr, 0, 0, layer));
    }
    return Lamp(LampRange(this, nullptr, found, 1, layer));
}

const char* Lamps::lampName(uint16_t lamp) const {
    return lamp < playfieldLamps ? lampNames[lamp] : nullptr;
}

const char* Lamps::lampGroupName(uint16_t group) const {
    return group < namedCount ? named[group].name : nullptr;
}

bool Lamps::chainLeds(const Settings& settings, uint16_t (&leds)[Lighting::CHAINS]) {
    bool taken[Lighting::CHAINS] = {};
    bool placed = true;
    for (uint16_t& n : leds) {
        n = 0;
    }
    for (uint8_t g = 0; g < GROUPS; ++g) {
        const GroupSettings& group = settings.groups[g];
        if (group.chain == NO_CHAIN) {
            continue;
        }
        if (group.chain >= Lighting::CHAINS || taken[group.chain]) {
            DEBUG_LOG("Lamps::chainLeds: group %u finds chain %u past F or taken\n", g,
                      group.chain);
            placed = false;
            continue;
        }
        taken[group.chain] = true;
        leds[group.chain] = group.leds;
    }
    return placed;
}

LampGroups Lamps::groups(Layer layer) {
    LampGroups g;
    g.perimeterLeft = Strip(this, LEFT, layer);
    g.perimeterRight = Strip(this, RIGHT, layer);
    g.ceiling = Strip(this, CEILING, layer);
    g.perimeter = Strip(this, PERIMETER, layer);
    g.ambient = Strip(this, AMBIENT, layer);
    g.playfield = LampRange(this, nullptr, 0, playfieldLamps, layer);
    return g;
}

void Lamps::remove(Layer layer) {
    DEBUG_LOG("lamps: key %u removes its effects\n", layer.key);
    const uint8_t key = layer.key;
    const auto ofKey = [key](const Entry& e) { return e.key == key; };
    for (uint16_t lamp = 0; lamp < playfieldLamps; ++lamp) {
        playfieldEffects[lamp].removeIf(ofKey);
    }
    for (Effects& strip : stripEffects) {
        strip.removeIf(ofKey);
    }
}

void Lamps::clear() {
    for (uint16_t lamp = 0; lamp < playfieldLamps; ++lamp) {
        playfieldEffects[lamp].clear();
    }
    for (Effects& strip : stripEffects) {
        strip.clear();
    }
    playfieldShare = 1;
    ambientShare = 1;
    reserve.reset();
}

static float share(float value, const char* what) {
    if (value >= 0 && value <= 1) {
        return value;
    }
    const float nearer = value > 1 ? 1 : 0;
    DEBUG_LOG("Lamps::brightness: the %s brightness counts as %d\n", what, int(nearer));
    return nearer;
}

void Lamps::brightness(float playfield, float ambient) {
    playfieldShare = share(playfield, "playfield");
    ambientShare = share(ambient, "ambient");
}

bool Lamps::update(uint32_t now) {
    if (ambientFrame == nullptr) {
        return false;
    }
    if (framed && now - shownUs < FRAME_US) {
        return false;
    }
    framed = true;
    shownUs = now;
    const uint32_t ms = millis();
    expire(ms);
    paintPlayfield(ms);
    paintStrips(ms);
    write(ms);
    lighting.show();
    return true;
}

uint8_t Lamps::step() const {
    const uint8_t s = lighting.profile().perimeterStep;
    return s == 0 ? 1 : s;
}

uint32_t Lamps::pitchQ() const {
    return PITCH_Q * step();
}

/// Gets how many lamps a perimeter group holds, every step-th of its visible LEDs from its first.
///
/// @param group  The perimeter group.
uint16_t Lamps::sideLamps(uint8_t group) const {
    return (visibleCount[group] + step() - 1) / step();
}

/// Gets whether one of a group's gaps holds @p led.
///
/// @param group  The group whose gaps count.
/// @param led    The LED to look for.
bool Lamps::hidden(uint8_t group, uint16_t led) const {
    const GroupSettings& g = settings.groups[group];
    for (uint16_t k = 0; k < g.gapCount; ++k) {
        const uint16_t first = g.gaps[2 * k];
        if (led >= first && led - first < g.gaps[2 * k + 1]) {
            return true;
        }
    }
    return false;
}

/// Works out the height of each LED of a perimeter from the config's points.
///
/// Between two points the height grows evenly from LED to LED. Below the first point and above the
/// last, each LED lies one pitch above the one before, and none lies below the playfield's lower
/// end. Without points, every LED lies one pitch above the one before. A point past the chain or
/// out of order is left out with a line in the log, since a height that falls would run the head
/// backward.
///
/// @param group  The perimeter group.
FLASHMEM void Lamps::placeHeights(uint8_t group) {
    const GroupSettings& g = settings.groups[group];
    uint32_t* h = heightQ[group];
    bool placed = false;   // whether a point has been placed
    uint16_t lastLed = 0;
    uint32_t lastQ = 0;
    uint16_t leftOut = 0;        // the points left out
    uint16_t firstLeftOut = 0;   // the LED of the first point left out
    for (uint16_t k = 0; k < g.heightCount; ++k) {
        const uint16_t led = g.heights[2 * k];
        const uint32_t q = uint32_t(g.heights[2 * k + 1]) * Q_PER_MM;
        if (led >= groupLeds[group] || (placed && (led <= lastLed || q < lastQ))) {
            if (leftOut == 0) {
                firstLeftOut = led;
            }
            ++leftOut;
            continue;
        }
        if (!placed) {
            for (uint16_t i = 0; i <= led; ++i) {
                const uint32_t below = uint32_t(led - i) * PITCH_Q;
                h[i] = q > below ? q - below : 0;
            }
        } else {
            for (uint16_t i = lastLed + 1; i <= led; ++i) {
                h[i] = lastQ + (q - lastQ) * (i - lastLed) / (led - lastLed);
            }
        }
        placed = true;
        lastLed = led;
        lastQ = q;
    }
    // One line covers every point left out, so a long list of heights fills one warning.
    if (leftOut > 0) {
        logWarning("lamps",
                   "group %u leaves out %u heights past its chain or out of order, the first at "
                   "LED %u",
                   group, leftOut, firstLeftOut);
    }
    const uint16_t from = placed ? lastLed + 1 : 0;
    for (uint16_t i = from; i < groupLeds[group]; ++i) {
        h[i] = placed ? lastQ + uint32_t(i - lastLed) * PITCH_Q : uint32_t(i) * PITCH_Q;
    }
}

/// Gets the height of a perimeter's last LED, 0 for a perimeter without LEDs.
///
/// @param group  The perimeter group.
uint32_t Lamps::topQ(uint8_t group) const {
    return groupLeds[group] == 0 ? 0 : heightQ[group][groupLeds[group] - 1];
}

uint16_t Lamps::stripSize(uint8_t strip) const {
    switch (strip) {
    case LEFT:
        return sideLamps(GROUP_LEFT);
    case RIGHT:
        return sideLamps(GROUP_RIGHT);
    case CEILING:
        return visibleCount[GROUP_CEILING];
    case PERIMETER:
        return sideLamps(GROUP_LEFT) + sideLamps(GROUP_RIGHT);
    case AMBIENT:
        return sideLamps(GROUP_LEFT) + visibleCount[GROUP_CEILING] + sideLamps(GROUP_RIGHT);
    default:
        break;
    }
    return 0;
}

/// Gets whether a strip's lamp position is its LED's height.
///
/// Both perimeters start at the playfield's lower end, so the same run on the two stays level, also
/// where one perimeter runs sideways. A path counts only its lamps, so a run around the machine
/// never waits. skipGaps() asks the same of a perimeter.
///
/// @param inRow  Whether skipGaps() counts the strip's lamps in a row.
bool Lamps::byLed(uint8_t strip, bool inRow) const {
    return !inRow && (strip == LEFT || strip == RIGHT);
}

/// The perimeters' chains start at the playfield's lower end and the ceiling's at its left end.
///
/// A lamp's position counts the lamps before it, so a run crosses a gap without a pause. On a
/// perimeter without skipGaps(), it is the height of its LED. A path joins its strips one lamp
/// spacing apart and runs down the right perimeter from its top.
///
/// @param i      The lamp's place in the strip.
/// @param inRow  Whether skipGaps() counts the strip's lamps in a row.
Lamps::Place Lamps::locate(uint8_t strip, uint16_t i, bool inRow) const {
    const uint8_t s = step();
    const uint32_t pitch = pitchQ();
    const uint16_t left = sideLamps(GROUP_LEFT);
    const uint16_t right = sideLamps(GROUP_RIGHT);
    const uint16_t ceiling = visibleCount[GROUP_CEILING];
    const uint16_t* leftLeds = visible[GROUP_LEFT];
    const uint16_t* rightLeds = visible[GROUP_RIGHT];
    const uint16_t* ceilingLeds = visible[GROUP_CEILING];
    // where the right perimeter and the ceiling begin in the ambient frame
    const uint16_t rightLed = groupLeds[GROUP_LEFT];
    const uint16_t ceilingLed = rightLed + groupLeds[GROUP_RIGHT];
    const bool atLed = byLed(strip, inRow);
    switch (strip) {
    case LEFT:
        return {leftLeds[i * s], atLed ? heightQ[GROUP_LEFT][leftLeds[i * s]] : i * pitch};
    case RIGHT:
        return {uint16_t(rightLed + rightLeds[i * s]),
                atLed ? heightQ[GROUP_RIGHT][rightLeds[i * s]] : i * pitch};
    case CEILING:
        return {uint16_t(ceilingLed + ceilingLeds[i]), i * PITCH_Q};
    default:
        break;
    }
    if (i < left) {
        return {leftLeds[i * s], i * pitch};
    }
    i -= left;
    uint32_t start = left * pitch;   // where the path's next part begins
    if (strip == AMBIENT) {
        if (i < ceiling) {
            return {uint16_t(ceilingLed + ceilingLeds[i]), start + i * PITCH_Q};
        }
        i -= ceiling;
        start += ceiling == 0 ? 0 : (ceiling - 1) * PITCH_Q + pitch;
    }
    return {uint16_t(rightLed + rightLeds[(right - 1 - i) * s]), start + i * pitch};
}

/// A perimeter that runs by height reaches up to the higher of the two perimeters' last LEDs,
/// hidden or not.
///
/// Both perimeters then share a length, so a run starts over on both at the same moment.
///
/// @param inRow  Whether skipGaps() counts the strip's lamps in a row.
uint32_t Lamps::stripLength(uint8_t strip, bool inRow) const {
    const uint16_t size = stripSize(strip);
    if (size == 0) {
        return 0;
    }
    if (byLed(strip, inRow)) {
        const uint32_t left = topQ(GROUP_LEFT);
        const uint32_t right = topQ(GROUP_RIGHT);
        return left > right ? left : right;
    }
    return locate(strip, uint16_t(size - 1), inRow).q;
}

Lamps::Entry* Lamps::claim(Effects& effects, uint8_t key, uint8_t priority) {
    // A mode's new effect replaces the effect that mode set before.
    effects.removeIf([key](const Entry& e) { return e.key == key; });
    Entry e;
    e.key = key;
    e.priority = priority;
    e.seq = ++seq;
    e.startMs = millis();
    Entry* placed = effects.insert(e);
    if (placed == nullptr) {
        ++refusedCount;
    }
    return placed;
}

void Lamps::expire(uint32_t ms) {
    const auto over = [ms](const Entry& e) { return e.ends && !before(ms, e.endMs); };
    for (uint16_t lamp = 0; lamp < playfieldLamps; ++lamp) {
        playfieldEffects[lamp].removeIf(over);
    }
    for (Effects& strip : stripEffects) {
        strip.removeIf(over);
    }
}

/// Each lamp mixes its effects from the lowest up, so the top one mixes last.
///
/// @param ms  The time the effects take.
void Lamps::paintPlayfield(uint32_t ms) {
    for (uint16_t lamp = 0; lamp < playfieldLamps; ++lamp) {
        const Effects& effects = playfieldEffects[lamp];
        CRGB c(0, 0, 0);
        for (size_t k = effects.size(); k-- > 0;) {
            const Entry& e = effects[k];
            c = mix(e, ms, Spot{e.index, e.count, 0, 0, 0}, c);
        }
        playfieldFrame[lamp] = c;
    }
}

/// The strips share their LEDs, so the effects of every strip paint in one order, the lowest
/// first, each over what the ones below it painted.
///
/// @param ms  The time the effects take.
void Lamps::paintStrips(uint32_t ms) {
    const uint16_t ambientLeds =
        groupLeds[GROUP_LEFT] + groupLeds[GROUP_RIGHT] + groupLeds[GROUP_CEILING];
    for (uint16_t led = 0; led < ambientLeds; ++led) {
        ambientFrame[led] = CRGB(0, 0, 0);
    }
    const Entry* layers[STRIPS * MAX_EFFECTS];
    uint8_t layerStrips[STRIPS * MAX_EFFECTS];
    uint8_t n = 0;
    for (uint8_t strip = 0; strip < STRIPS; ++strip) {
        const Effects& effects = stripEffects[strip];
        for (size_t k = 0; k < effects.size(); ++k) {
            const Entry& e = effects[k];
            uint8_t at = n++;
            while (at > 0 && layers[at - 1]->above(e)) {
                layers[at] = layers[at - 1];
                layerStrips[at] = layerStrips[at - 1];
                --at;
            }
            layers[at] = &e;
            layerStrips[at] = strip;
        }
    }
    const uint32_t pitch = pitchQ();
    for (uint8_t k = 0; k < n; ++k) {
        const uint8_t strip = layerStrips[k];
        const bool inRow = layers[k]->inRow;
        const uint16_t size = stripSize(strip);
        const uint32_t length = stripLength(strip, inRow);
        for (uint16_t i = 0; i < size; ++i) {
            const Place p = locate(strip, i, inRow);
            CRGB& led = ambientFrame[p.led];
            led = mix(*layers[k], ms, Spot{i, size, p.q, length, pitch}, led);
        }
    }
}

/// Writes the frame into the chains. The playfield's lamps take the brightness the game set, each
/// LED at its lamp's share, and the ambient lights take what the cap leaves beside them.
///
/// @param ms  The frame's time.
void Lamps::write(uint32_t ms) {
    const Profile& profile = lighting.profile();
    const float playfieldScale = float(profile.playfieldMax) * playfieldShare;
    uint32_t playfieldDraw = 0;   // in mW times ambient::FULL
    for (uint16_t lamp = 0; lamp < playfieldLamps; ++lamp) {
        const Span& s = spans[lamp];
        CRGB color = playfieldFrame[lamp];
        // The brightness and the share scale the color in one step, so it rounds once. A lit
        // color keeps at least the lowest step on each LED, since a lamp of three LEDs keeps only
        // a third of the steps, and a dim color would otherwise turn dark.
        const uint16_t lit = profile.fewerLampLeds ? s.leds3a : s.leds;
        color.nscale8_video(ledScale(playfieldScale, s.share, lit));
        playfieldDraw += lit * LED_DRAW.scaled(color.r, color.g, color.b);
        CRGB* chain = lighting.chain(s.chain);
        for (uint16_t i = 0; i < s.leds; ++i) {
            const uint16_t at = s.first + i;
            chain[lampLeds[at]] = profile.fewerLampLeds && !lit3a[at] ? CRGB(0, 0, 0) : color;
        }
    }

    const uint16_t ambientLeds =
        groupLeds[GROUP_LEFT] + groupLeds[GROUP_RIGHT] + groupLeds[GROUP_CEILING];
    uint32_t huesMw = 0;
    for (uint16_t led = 0; led < ambientLeds; ++led) {
        const CRGB& c = ambientFrame[led];
        huesMw += LED_DRAW.hueMw(c.r, c.g, c.b);
    }
    const uint32_t playfieldMw = (playfieldDraw + ambient::FULL - 1) / ambient::FULL;
    const uint32_t reservedMw = reserve.update(playfieldMw, ms);
    const uint32_t roomMw = lighting.colorRoomMw();
    ambientLeft = ambient::brightness(roomMw > reservedMw ? roomMw - reservedMw : 0, huesMw);

    const uint8_t asked = uint8_t(float(ambient::FULL) * ambientShare + HALF);
    const uint8_t most = asked < ambientLeft ? asked : ambientLeft;
    uint8_t heldMost = ambient::FULL;   // the lowest limit of an ambient LED's color
    uint16_t led = 0;
    for (uint8_t g = GROUP_LEFT; g < FIRST_SECTION; ++g) {
        CRGB* chain = groupLeds[g] > 0 ? lighting.chain(groupChain[g]) : nullptr;
        for (uint16_t i = 0; i < groupLeds[g]; ++i) {
            CRGB color = ambientFrame[led++];
            const uint8_t ledMost = ambient::ledMost(profile.ambientWhite, LED_DRAW.whiteMw(),
                                                     LED_DRAW.hueMw(color.r, color.g, color.b));
            chain[i] = color.nscale8(most < ledMost ? most : ledMost);
            heldMost = ledMost < heldMost ? ledMost : heldMost;
        }
    }
    ambientLeft = heldMost < ambientLeft ? heldMost : ambientLeft;
}

CRGB Lamps::paint(const Paint& p, CRGB below, uint8_t value, uint8_t place, uint32_t elapsedMs) {
    if (p.palette != nullptr) {
        uint8_t index = value;
        if (p.by == By::TIME) {
            index = uint8_t(elapsedMs / PALETTE_STEP_MS);
        } else if (p.by == By::POSITION) {
            index = place;
        }
        return ColorFromPalette(*p.palette, index);
    }
    return p.color.below ? below : toCrgb(p.color);
}

CRGB Lamps::mix(const Entry& e, uint32_t ms, const Spot& at, CRGB below) {
    const uint32_t elapsedMs = ms - e.startMs;
    const uint8_t value = e.effect->value(elapsedMs, at);
    uint8_t place = 0;
    if (at.lengthQ > 0) {
        place = uint8_t(uint64_t(at.mmQ) * FULL / at.lengthQ);
    } else if (at.count > 1) {
        place = uint8_t(uint32_t(at.index) * FULL / (at.count - 1));
    }
    return blend(paint(e.from, below, value, place, elapsedMs),
                 paint(e.to, below, value, place, elapsedMs), value);
}
