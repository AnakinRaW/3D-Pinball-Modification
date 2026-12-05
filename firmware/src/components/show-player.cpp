#include "show-player.h"
#include "core/clock.h"
#include "logging/debug-log.h"
#include <stdio.h>
#include <string.h>

namespace {
constexpr size_t PROBLEM_BYTES = 96;       // a decision: one mistake's text with its end
constexpr uint32_t TIME_MAX_MS = 0xFFFF;   // an effect's times fit its 16 bits
constexpr uint32_t AT_MAX_MS = 86400000;   // a decision: a step starts within a day
constexpr int HEX_DIGITS = 6;              // "#rrggbb"
constexpr int HEX_BASE = 16;
constexpr uint32_t BYTE_SHIFT = 8;
constexpr int HEX_LETTER = 10;   // the value of the digit a

/// The strips a step names, in the order of LampGroups
constexpr uint8_t STRIP_KINDS = 5;
const char* const STRIP_NAMES[STRIP_KINDS] = {"perimeter_left", "perimeter_right", "ceiling",
                                              "perimeter", "ambient"};
/// Which strips cover LEDs of which others: the perimeters lie in `perimeter` and `ambient`, the
/// ceiling in `ambient`.
constexpr bool OVERLAP[STRIP_KINDS][STRIP_KINDS] = {
    {true, false, false, true, true},  {false, true, false, true, true},
    {false, false, true, false, true}, {true, true, false, true, true},
    {true, true, true, true, true},
};

struct NamedColor {
    const char* name = "";
    Color color;
};
const NamedColor COLORS[] = {
    {"black", Color::BLACK}, {"white", Color::WHITE}, {"red", Color::RED},
    {"green", Color::GREEN}, {"blue", Color::BLUE},   {"amber", Color::AMBER},
    {"below", Color::NONE},
};

struct NamedPalette {
    const char* name;
    const TProgmemRGBPalette16* colors;
};
const NamedPalette PALETTES[] = {
    {"rainbow", &RainbowColors_p}, {"rainbow_stripe", &RainbowStripeColors_p},
    {"party", &PartyColors_p},     {"ocean", &OceanColors_p},
    {"lava", &LavaColors_p},       {"forest", &ForestColors_p},
    {"cloud", &CloudColors_p},     {"heat", &HeatColors_p},
};

const char* const TOP_KEYS[] = {"name", "length", "loop", "steps"};
const char* const STEP_KEYS[] = {
    "at",     "track", "lamps",   "strip",     "effect",      "a",        "b",         "on", "off",
    "period", "ms",    "pattern", "direction", "ms_per_lamp", "mm_per_s", "skip_gaps", "for"};

template <size_t N> bool listed(const char* const (&names)[N], const char* name) {
    for (const char* n : names) {
        if (strcmp(n, name) == 0) {
            return true;
        }
    }
    return false;
}

int hexDigit(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + HEX_LETTER;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + HEX_LETTER;
    }
    return -1;
}
}   // namespace

/// Reads the steps of a show's tree and reports each mistake with its place.
class ShowPlayer::Reader {
public:
    Reader(ShowPlayer& player, const YamlTree& tree, const char* file, FileReport& report)
        : player(player), tree(tree), file(file), report(report) {}

    bool read();

private:
    void problem(YamlTree::Id at, const char* format, const char* a = "", const char* b = "");
    bool whole(YamlTree::Id id, const char* key, uint32_t low, uint32_t high, uint32_t& v);
    bool time(YamlTree::Id step, const char* key, uint16_t& v);
    bool paint(YamlTree::Id id, Paint& p);
    void readStep(YamlTree::Id step, uint32_t& lastMs);
    void add(const Step& s, YamlTree::Id at);

    ShowPlayer& player;
    const YamlTree& tree;
    const char* file;
    FileReport& report;
    bool ok = true;
};

void ShowPlayer::Reader::problem(YamlTree::Id at, const char* format, const char* a,
                                 const char* b) {
    char text[PROBLEM_BYTES];
    snprintf(text, sizeof text, format, a, b);
    const uint16_t line = at == YamlTree::NONE ? 0 : tree.line(at);
    const uint16_t column = at == YamlTree::NONE ? 0 : tree.column(at);
    DEBUG_LOG("ShowPlayer: %s:%u:%u: %s\n", file, line, column, text);
    report.found({file, line, column, text});
    ok = false;
}

bool ShowPlayer::Reader::whole(YamlTree::Id id, const char* key, uint32_t low, uint32_t high,
                               uint32_t& v) {
    double d = 0;
    if (tree.kind(id) != YamlTree::Kind::VALUE || !YamlTree::readNumber(tree.text(id), d) ||
        d < low || d > high || d != double(uint32_t(d))) {
        char range[PROBLEM_BYTES];
        snprintf(range, sizeof range, "%lu to %lu", static_cast<unsigned long>(low),
                 static_cast<unsigned long>(high));
        problem(id, "%s takes a whole number from %s", key, range);
        return false;
    }
    v = uint32_t(d);
    return true;
}

bool ShowPlayer::Reader::time(YamlTree::Id step, const char* key, uint16_t& v) {
    const YamlTree::Id id = tree.child(step, key, strlen(key));
    if (id == YamlTree::NONE) {
        return false;
    }
    uint32_t ms = 0;
    if (whole(id, key, 1, TIME_MAX_MS, ms)) {
        v = uint16_t(ms);
    }
    return true;
}

bool ShowPlayer::Reader::paint(YamlTree::Id id, Paint& p) {
    if (tree.kind(id) == YamlTree::Kind::SECTION) {
        const YamlTree::Id name = tree.child(id, "palette", strlen("palette"));
        const YamlTree::Id by = tree.child(id, "by", strlen("by"));
        const char* pick = by == YamlTree::NONE ? "value" : tree.text(by);
        By how = By::VALUE;
        if (strcmp(pick, "time") == 0) {
            how = By::TIME;
        } else if (strcmp(pick, "position") == 0) {
            how = By::POSITION;
        } else if (strcmp(pick, "value") != 0) {
            problem(by, "by \"%s\" is none of time, position and value", pick);
            return false;
        }
        for (YamlTree::Id k = tree.first(id); k != YamlTree::NONE; k = tree.next(k)) {
            if (strcmp(tree.name(k), "palette") != 0 && strcmp(tree.name(k), "by") != 0) {
                problem(k, "%s: unknown key of a palette", tree.name(k));
            }
        }
        for (const NamedPalette& np : PALETTES) {
            if (name != YamlTree::NONE && strcmp(tree.text(name), np.name) == 0) {
                p = Paint(*np.colors, how);
                return true;
            }
        }
        problem(name == YamlTree::NONE ? id : name, "palette \"%s\" unknown",
                name == YamlTree::NONE ? "" : tree.text(name));
        return false;
    }
    const char* t = tree.text(id);
    for (const NamedColor& nc : COLORS) {
        if (tree.kind(id) == YamlTree::Kind::VALUE && strcmp(t, nc.name) == 0) {
            p = nc.color;
            return true;
        }
    }
    if (tree.kind(id) == YamlTree::Kind::VALUE && t[0] == '#' &&
        strlen(t) == size_t(HEX_DIGITS + 1)) {
        uint32_t rgb = 0;
        bool digits = true;
        for (int i = 1; i <= HEX_DIGITS; ++i) {
            const int d = hexDigit(t[i]);
            digits = digits && d >= 0;
            rgb = rgb * HEX_BASE + uint32_t(d < 0 ? 0 : d);
        }
        if (digits) {
            p = Color{uint8_t(rgb >> (2U * BYTE_SHIFT)), uint8_t(rgb >> BYTE_SHIFT), uint8_t(rgb),
                      false};
            return true;
        }
    }
    problem(id, "color \"%s\" unknown", t);
    return false;
}

void ShowPlayer::Reader::add(const Step& s, YamlTree::Id at) {
    if (player.count >= STEPS) {
        char most[PROBLEM_BYTES];
        snprintf(most, sizeof most, "%u", unsigned(STEPS));
        problem(at, "the show holds more than %s effects", most);
        return;
    }
    // The steps stand in the order of their times, and steps of one time in the file's order.
    uint16_t place = player.count;
    while (place > 0 && player.steps[place - 1].atMs > s.atMs) {
        player.steps[place] = player.steps[place - 1];
        --place;
    }
    player.steps[place] = s;
    ++player.count;
    if (s.track + 1 > player.trackCount) {
        player.trackCount = uint8_t(s.track + 1);
    }
}

void ShowPlayer::Reader::readStep(YamlTree::Id step, uint32_t& lastMs) {
    if (tree.kind(step) != YamlTree::Kind::SECTION) {
        problem(step, "a step is a section of keys");
        return;
    }
    for (YamlTree::Id k = tree.first(step); k != YamlTree::NONE; k = tree.next(k)) {
        if (!listed(STEP_KEYS, tree.name(k))) {
            problem(k, "%s: unknown key of a step", tree.name(k));
        }
    }
    Step s;
    const YamlTree::Id at = tree.child(step, "at", strlen("at"));
    if (at == YamlTree::NONE) {
        problem(step, "a step needs at");
    } else if (tree.text(at)[0] == '+') {
        uint32_t later = 0;
        double d = 0;
        if (YamlTree::readNumber(tree.text(at) + 1, d) && d >= 0 && d <= AT_MAX_MS &&
            d == double(uint32_t(d))) {
            later = uint32_t(d);
        } else {
            problem(at, "at \"%s\" is a time in ms or + and a time after the step before",
                    tree.text(at));
        }
        s.atMs = lastMs + later;
    } else {
        whole(at, "at", 0, AT_MAX_MS, s.atMs);
    }
    lastMs = s.atMs;
    uint32_t v = 0;
    const YamlTree::Id track = tree.child(step, "track", strlen("track"));
    if (track != YamlTree::NONE && whole(track, "track", 0, TRACKS - 1, v)) {
        s.track = uint8_t(v);
    }
    const YamlTree::Id lasting = tree.child(step, "for", strlen("for"));
    if (lasting != YamlTree::NONE) {
        whole(lasting, "for", 1, AT_MAX_MS, s.forMs);
    }

    const YamlTree::Id effect = tree.child(step, "effect", strlen("effect"));
    const char* e = effect == YamlTree::NONE ? "" : tree.text(effect);
    bool needsA = true;
    if (strcmp(e, "set") == 0) {
        s.kind = Kind::SET;
    } else if (strcmp(e, "off") == 0) {
        s.kind = Kind::SET;
        s.a = Color::BLACK;
        needsA = false;
    } else if (strcmp(e, "blink") == 0 || strcmp(e, "alternate") == 0) {
        s.kind = Kind::BLINK;
        if (!time(step, "on", s.timeA) || !time(step, "off", s.timeB)) {
            problem(effect, "%s needs on and off", e);
        }
    } else if (strcmp(e, "pulse") == 0) {
        s.kind = Kind::PULSE;
        if (!time(step, "period", s.timeA)) {
            problem(effect, "pulse needs period");
        }
    } else if (strcmp(e, "fade") == 0) {
        s.kind = Kind::FADE;
        if (!time(step, "ms", s.timeA)) {
            problem(effect, "fade needs ms");
        }
    } else if (strcmp(e, "run") == 0) {
        s.kind = Kind::RUN;
    } else if (strcmp(e, "clear") == 0) {
        s.kind = Kind::CLEAR;
        s.target = Target::TRACK;
        needsA = false;
    } else {
        problem(effect == YamlTree::NONE ? step : effect,
                "effect \"%s\" is none of set, off, blink, alternate, pulse, fade, run and clear",
                e);
        return;
    }

    const YamlTree::Id a = tree.child(step, "a", strlen("a"));
    const YamlTree::Id b = tree.child(step, "b", strlen("b"));
    if (a != YamlTree::NONE) {
        paint(a, s.a);
    } else if (needsA) {
        problem(effect, "%s needs a", e);
    }
    s.b = Color::NONE;
    if (b != YamlTree::NONE) {
        paint(b, s.b);
    }
    if (s.kind == Kind::RUN) {
        const YamlTree::Id pattern = tree.child(step, "pattern", strlen("pattern"));
        const char* p = pattern == YamlTree::NONE ? "chase" : tree.text(pattern);
        if (strcmp(p, "chase") == 0) {
            s.pattern = Pattern::CHASE;
        } else if (strcmp(p, "asteroid") == 0) {
            s.pattern = Pattern::ASTEROID;
        } else if (strcmp(p, "wipe") == 0) {
            s.pattern = Pattern::WIPE;
        } else {
            problem(pattern, "pattern \"%s\" is none of chase, asteroid and wipe", p);
        }
        const YamlTree::Id direction = tree.child(step, "direction", strlen("direction"));
        const char* d = direction == YamlTree::NONE ? "up" : tree.text(direction);
        if (strcmp(d, "down") == 0) {
            s.direction = Direction::DOWN;
        } else if (strcmp(d, "up") != 0) {
            problem(direction, "direction \"%s\" is neither up nor down", d);
        }
    }
    const YamlTree::Id skip = tree.child(step, "skip_gaps", strlen("skip_gaps"));
    if (skip != YamlTree::NONE) {
        if (strcmp(tree.text(skip), "true") == 0) {
            s.skipGaps = true;
        } else if (strcmp(tree.text(skip), "false") != 0) {
            problem(skip, "skip_gaps is true or false");
        }
    }

    if (s.kind == Kind::CLEAR) {
        add(s, step);
        return;
    }
    bool named = false;
    const YamlTree::Id strip = tree.child(step, "strip", strlen("strip"));
    if (strip != YamlTree::NONE) {
        named = true;
        Step t = s;
        t.target = Target::STRIP;
        bool found = false;
        for (uint8_t k = 0; k < STRIPS; ++k) {
            if (strcmp(tree.text(strip), STRIP_NAMES[k]) == 0) {
                t.index = k;
                found = true;
            }
        }
        if (!found) {
            problem(strip,
                    "strip \"%s\" is none of perimeter_left, perimeter_right, ceiling, perimeter "
                    "and ambient",
                    tree.text(strip));
        } else if (t.kind == Kind::RUN && !time(step, "mm_per_s", t.timeA)) {
            problem(effect, "a run along a strip needs mm_per_s");
        } else {
            add(t, strip);
        }
    }
    const YamlTree::Id names = tree.child(step, "lamps", strlen("lamps"));
    if (names != YamlTree::NONE) {
        named = true;
        if (s.kind == Kind::RUN && !time(step, "ms_per_lamp", s.timeA)) {
            problem(effect, "a run along lamps needs ms_per_lamp");
        }
        const bool list = tree.kind(names) == YamlTree::Kind::LIST;
        for (YamlTree::Id n = list ? tree.first(names) : names; n != YamlTree::NONE;
             n = list ? tree.next(n) : YamlTree::NONE) {
            const char* name = tree.text(n);
            Step t = s;
            bool found = strcmp(name, "playfield") == 0;
            t.target = Target::PLAYFIELD;
            for (uint16_t g = 0; !found && g < player.lamps.lampGroupCount(); ++g) {
                if (strcmp(player.lamps.lampGroupName(g), name) == 0) {
                    t.target = Target::GROUP;
                    t.index = g;
                    found = true;
                }
            }
            for (uint16_t l = 0; !found && player.lamps.lampName(l) != nullptr; ++l) {
                if (strcmp(player.lamps.lampName(l), name) == 0) {
                    t.target = Target::LAMP;
                    t.index = l;
                    found = true;
                }
            }
            if (found) {
                add(t, n);
            } else {
                problem(n, "lamp \"%s\" unknown", name);
            }
        }
    }
    if (!named) {
        problem(step, "a step names lamps or a strip");
    }
}

bool ShowPlayer::Reader::read() {
    const YamlTree::Id root = tree.root();
    for (YamlTree::Id k = tree.first(root); k != YamlTree::NONE; k = tree.next(k)) {
        if (!listed(TOP_KEYS, tree.name(k))) {
            problem(k, "%s: unknown key of a show", tree.name(k));
        }
    }
    const YamlTree::Id name = tree.find("name");
    if (name != YamlTree::NONE) {
        strncpy(player.showName, tree.text(name), NAME_BYTES - 1);
        player.showName[NAME_BYTES - 1] = '\0';
    }
    const YamlTree::Id loop = tree.find("loop");
    if (loop != YamlTree::NONE) {
        if (strcmp(tree.text(loop), "false") == 0) {
            player.loops = false;
        } else if (strcmp(tree.text(loop), "true") != 0) {
            problem(loop, "loop is true or false");
        }
    }
    const YamlTree::Id list = tree.find("steps");
    if (list == YamlTree::NONE || tree.kind(list) != YamlTree::Kind::LIST ||
        tree.count(list) == 0) {
        problem(list, "a show needs a list of steps");
    } else {
        uint32_t lastMs = 0;
        for (YamlTree::Id s = tree.first(list); s != YamlTree::NONE; s = tree.next(s)) {
            readStep(s, lastMs);
        }
    }
    const YamlTree::Id length = tree.find("length");
    if (length != YamlTree::NONE) {
        whole(length, "length", 1, AT_MAX_MS, player.showLengthMs);
    } else {
        // Without a length, a round lasts until its last effect has ended.
        for (uint16_t k = 0; k < player.count; ++k) {
            const Step& st = player.steps[k];
            if (st.atMs + st.forMs > player.showLengthMs) {
                player.showLengthMs = st.atMs + st.forMs;
            }
        }
    }
    return ok;
}

bool ShowPlayer::load(const YamlTree& tree, const char* file, FileReport& report) {
    stop();
    count = 0;
    trackCount = 0;
    showName[0] = '\0';
    showLengthMs = 0;
    loops = true;
    Reader reader(*this, tree, file, report);
    if (!reader.read()) {
        count = 0;
        trackCount = 0;
        showName[0] = '\0';
        showLengthMs = 0;
        return false;
    }
    return true;
}

LampRange ShowPlayer::rangeOf(const Step& s) {
    LampRange all = lamps.groups(layer).playfield;
    if (s.target == Target::GROUP) {
        return lamps.range(lamps.lampGroupName(s.index), layer);
    }
    if (s.target == Target::LAMP) {
        return all.sub(s.index, 1);
    }
    return all;
}

Strip ShowPlayer::stripOf(const Step& s) {
    LampGroups g = lamps.groups(layer);
    Strip* const strips[STRIPS] = {&g.perimeterLeft, &g.perimeterRight, &g.ceiling, &g.perimeter,
                                   &g.ambient};
    const Strip strip = *strips[s.index];
    return s.skipGaps ? strip.skipGaps() : strip;
}

template <typename G> void ShowPlayer::apply(G g, const Step& s) {
    switch (s.kind) {
    case Kind::SET:
        g.set(s.a);
        break;
    case Kind::BLINK:
        g.alternate(s.a, s.b, s.timeA, s.timeB);
        break;
    case Kind::PULSE:
        g.pulse(s.a, s.b, s.timeA);
        break;
    case Kind::FADE:
        g.fade(s.a, s.timeA);
        break;
    case Kind::RUN:
        g.run(s.pattern, s.direction, s.a, s.timeA, s.b);
        break;
    case Kind::CLEAR:
        return;
    }
    // The effect runs as if it had begun when its step began, so a restored pulse or run goes on
    // in step and a restored fade stands where its time has brought it.
    g.since(s.startMs);
}

uint8_t ShowPlayer::topOfLamp(uint16_t lamp) const {
    for (uint8_t t = TRACKS; t > 0; --t) {
        if (lampOwner[lamp][t - 1] != NONE) {
            return lampOwner[lamp][t - 1];
        }
    }
    return NONE;
}

uint8_t ShowPlayer::topOfStrip(uint8_t strip) const {
    for (uint8_t t = TRACKS; t > 0; --t) {
        if (stripOwner[strip][t - 1] != NONE) {
            return stripOwner[strip][t - 1];
        }
    }
    return NONE;
}

void ShowPlayer::raiseOver(uint8_t strip, const Step& below) {
    // The strips' effects of one layer stack by the order they were set in, so after an effect
    // starts on a strip, the effects of higher tracks on the strips that overlap it are lifted
    // above it again, lowest track first.
    uint8_t lift[STRIPS];
    uint8_t n = 0;
    for (uint8_t v = 0; v < STRIPS; ++v) {
        const uint8_t j = v == strip || !OVERLAP[strip][v] ? NONE : topOfStrip(v);
        if (j == NONE) {
            continue;
        }
        const Step& s = steps[j];
        if (s.track < below.track ||
            (s.track == below.track && !before(below.startMs, s.startMs))) {
            continue;
        }
        uint8_t at = n++;
        while (at > 0 && (steps[lift[at - 1]].track > s.track ||
                          (steps[lift[at - 1]].track == s.track &&
                           before(s.startMs, steps[lift[at - 1]].startMs)))) {
            lift[at] = lift[at - 1];
            --at;
        }
        lift[at] = j;
    }
    for (uint8_t k = 0; k < n; ++k) {
        stripOf(steps[lift[k]]).raise();
    }
}

void ShowPlayer::restoreLamp(uint16_t lamp) {
    const uint8_t j = topOfLamp(lamp);
    if (j == NONE) {
        lamps.groups(layer).playfield.sub(lamp, 1).clear();
        return;
    }
    const LampRange range = rangeOf(steps[j]);
    for (uint16_t i = 0; i < range.size(); ++i) {
        if (range.lampOf(i) == lamp) {
            apply(range.part(i, 1), steps[j]);
            return;
        }
    }
}

void ShowPlayer::restoreStrip(uint8_t strip) {
    const uint8_t j = topOfStrip(strip);
    if (j == NONE) {
        Step bare;
        bare.index = strip;
        stripOf(bare).clear();
        return;
    }
    apply(stripOf(steps[j]), steps[j]);
    raiseOver(strip, steps[j]);
}

void ShowPlayer::startStep(uint8_t k) {
    Step& s = steps[k];
    s.startMs = roundMs + s.atMs;
    if (s.kind == Kind::CLEAR) {
        endTrack(s.track);
        return;
    }
    s.active = true;
    if (s.target == Target::STRIP) {
        const uint8_t strip = uint8_t(s.index);
        const uint8_t replaced = stripOwner[strip][s.track];
        if (replaced != NONE) {
            steps[replaced].active = false;
        }
        stripOwner[strip][s.track] = k;
        if (topOfStrip(strip) == k) {
            apply(stripOf(s), s);
            raiseOver(strip, s);
        }
        return;
    }
    // The step takes its track on each of its lamps and shows where no higher track covers the
    // lamp. Each run of lamps it shows on gets the effect at once, with the places of the whole
    // range.
    const LampRange range = rangeOf(s);
    uint16_t first = 0;
    uint16_t shown = 0;
    for (uint16_t i = 0; i <= range.size(); ++i) {
        const uint16_t lamp = range.lampOf(i);
        bool shows = false;
        // a place past the range's end, NO_LAMP, lies past LAMPS as well
        if (lamp < LAMPS) {
            lampOwner[lamp][s.track] = k;
            shows = topOfLamp(lamp) == k;
        }
        if (shows) {
            if (shown == 0) {
                first = i;
            }
            ++shown;
        } else if (shown > 0) {
            apply(range.part(first, shown), s);
            shown = 0;
        }
    }
}

void ShowPlayer::endStep(uint8_t k) {
    Step& s = steps[k];
    s.active = false;
    if (s.target == Target::STRIP) {
        const uint8_t strip = uint8_t(s.index);
        if (stripOwner[strip][s.track] != k) {
            return;
        }
        const bool shown = topOfStrip(strip) == k;
        stripOwner[strip][s.track] = NONE;
        if (shown) {
            restoreStrip(strip);
        }
        return;
    }
    const LampRange range = rangeOf(s);
    for (uint16_t i = 0; i < range.size(); ++i) {
        const uint16_t lamp = range.lampOf(i);
        if (lamp >= LAMPS || lampOwner[lamp][s.track] != k) {
            continue;
        }
        const bool shown = topOfLamp(lamp) == k;
        lampOwner[lamp][s.track] = NONE;
        if (shown) {
            restoreLamp(lamp);
        }
    }
}

void ShowPlayer::endTrack(uint8_t track) {
    for (uint16_t k = 0; k < count; ++k) {
        if (steps[k].active && steps[k].track == track) {
            endStep(uint8_t(k));
        }
    }
}

void ShowPlayer::newRound() {
    lamps.remove(layer);
    memset(lampOwner, NONE, sizeof lampOwner);
    memset(stripOwner, NONE, sizeof stripOwner);
    for (uint16_t k = 0; k < count; ++k) {
        steps[k].active = false;
    }
    next = 0;
}

void ShowPlayer::start(Layer given, uint32_t nowMs) {
    stop();
    if (count == 0) {
        DEBUG_LOG("ShowPlayer::start: holds no show\n");
        return;
    }
    layer = given;
    running = true;
    roundMs = nowMs;
    newRound();
    update(nowMs);
}

void ShowPlayer::stop() {
    if (running) {
        lamps.remove(layer);
    }
    running = false;
}

void ShowPlayer::update(uint32_t nowMs) {
    while (running) {
        // The earliest effect that ends, and the next step to start.
        uint8_t ending = NONE;
        for (uint16_t k = 0; k < count; ++k) {
            const Step& s = steps[k];
            if (s.active && s.forMs > 0 &&
                (ending == NONE ||
                 before(s.startMs + s.forMs, steps[ending].startMs + steps[ending].forMs))) {
                ending = uint8_t(k);
            }
        }
        const uint32_t endMs = ending == NONE ? 0 : steps[ending].startMs + steps[ending].forMs;
        const bool endDue = ending != NONE && !before(nowMs, endMs);
        const bool stepDue = next < count && !before(nowMs, roundMs + steps[next].atMs);
        if (endDue && (!stepDue || !before(roundMs + steps[next].atMs, endMs))) {
            endStep(ending);
            continue;
        }
        if (stepDue) {
            startStep(uint8_t(next++));
            continue;
        }
        if (next < count || before(nowMs, roundMs + showLengthMs)) {
            return;
        }
        // A round of no length would start again in the same pass for ever, so it plays once.
        if (!loops || showLengthMs == 0) {
            running = false;
            return;
        }
        roundMs += showLengthMs;
        newRound();
    }
}
