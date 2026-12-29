// The WebAssembly module of the Arcade: the firmware's lamps component and lighting
// driver on a simulated clock. The browser hands over the machine config, which the firmware's
// config component reads as at the start, starts effects on the lamps and light shows, advances
// the time and reads each chain's colors as the LEDs would show them. Every pass of the main loop
// runs the screen as well, which screen-simulator.cpp adds.
#include <emscripten/bind.h>
#include <emscripten/val.h>
#include <string>
#include <utility>
#include <vector>
#include "components/lamps.h"
#include "drivers/lighting.h"
#include "components/config-settings-lamps.h"
#include "components/show-player.h"
#include "components/yaml-tree.h"
#include "logging/debug-log.h"
#include "screen-simulator.h"
#include "simulator.h"

using emscripten::val;

namespace {

// A card that holds the machine config the browser hands over, and nothing else.
struct ConfigCard : CardFiles {
    std::string file;

    bool mount() override { return true; }
    bool remount() override { return true; }
    uint32_t failedTransfers() const override { return 0; }
    uint32_t errorCode() const override { return 0; }
    bool open(uint8_t, const char* path, bool writes) override {
        return !writes && std::string(path) == Config::PATH;
    }
    void close(uint8_t) override {}
    uint32_t size(uint8_t) override { return uint32_t(file.size()); }
    bool read(uint8_t, uint32_t at, uint8_t* to, size_t n, size_t& got) override {
        got = at >= file.size() ? 0 : (n < file.size() - at ? n : file.size() - at);
        file.copy(reinterpret_cast<char*>(to), got, at);
        return true;
    }
    bool write(uint8_t, uint32_t, const uint8_t*, size_t) override { return false; }
    bool cut(uint8_t, uint32_t) override { return false; }
    bool commit(uint8_t) override { return false; }
};

// The storage service on the config's card. The config waits for its read at the start, and the
// simulator runs one task, so the wait serves the read.
struct ConfigService : StorageService {
    explicit ConfigService(CardFiles& card) : StorageService(card) {}
    void pause() override { serveNext(); }
};

ConfigCard configCard;
ConfigService configService(configCard);
FileSystem configFiles(configService);
Config config(configFiles);
LampConfig lampConfig;   // the lamps' settings, which point into it
MachineShots machineShots;   // the shots the machine config offers every game

constexpr uint32_t US_PER_MS = 1000;   // one pass of the main loop advances the clock by 1 ms

// a palette the browser names, and FastLED's colors behind it
struct NamedPalette {
    const char* name;
    const TProgmemRGBPalette16* colors;
};
const NamedPalette PALETTES[] = {
    {"rainbow", &RainbowColors_p}, {"rainbowStripe", &RainbowStripeColors_p},
    {"party", &PartyColors_p},     {"ocean", &OceanColors_p},
    {"lava", &LavaColors_p},       {"forest", &ForestColors_p},
    {"cloud", &CloudColors_p},     {"heat", &HeatColors_p},
};

Lighting lighting;
Lamps lamps(lighting);
Lighting::Settings lightingSetup;
bool started = false;
ShowPlayer show(lamps);
constexpr uint16_t SHOW_ENTRIES = 2048;   // a decision: the entries of the largest show
constexpr size_t SHOW_TEXT_BYTES = 32768;
YamlTree::Entry showEntries[SHOW_ENTRIES];
char showText[SHOW_TEXT_BYTES];
YamlTree showTree(showEntries, SHOW_ENTRIES, showText, SHOW_TEXT_BYTES);

bool has(const val& object, const char* key) {
    return object.hasOwnProperty(key) && !object[key].isNull() && !object[key].isUndefined();
}

// Gets a paint from the browser's description: {r, g, b}, {none: true} for the effect below, or
// {palette: "rainbow", by: "time" | "position" | "value"}. A missing paint shows the effect below.
Paint paintOf(const val& p) {
    if (p.isNull() || p.isUndefined() || (has(p, "none") && p["none"].as<bool>())) {
        return Color::NONE;
    }
    if (has(p, "palette")) {
        const std::string name = p["palette"].as<std::string>();
        const std::string by = has(p, "by") ? p["by"].as<std::string>() : "value";
        const By pick = by == "time" ? By::TIME : by == "position" ? By::POSITION : By::VALUE;
        for (const NamedPalette& np : PALETTES) {
            if (name == np.name) {
                return Paint(*np.colors, pick);
            }
        }
        DEBUG_LOG("simulator: no palette %s, the paint shows the effect below\n", name.c_str());
        return Color::NONE;
    }
    return Color{p["r"].as<uint8_t>(), p["g"].as<uint8_t>(), p["b"].as<uint8_t>(), false};
}

uint16_t number(const val& spec, const char* key, uint16_t fallback) {
    return has(spec, key) ? spec[key].as<uint16_t>() : fallback;
}

// Starts the effect a spec describes on a group of lamps, a LampRange or a Strip.
template <typename Group> bool start(Group group, const val& spec) {
    const std::string kind = spec["kind"].as<std::string>();
    const Paint a = paintOf(spec["a"]);
    const Paint b = paintOf(spec["b"]);
    if (kind == "set") {
        group.set(a);
    } else if (kind == "off") {
        group.off();
    } else if (kind == "blink") {
        const bool dark = has(spec, "dark") && spec["dark"].as<bool>();
        group.blink(a, number(spec, "onMs", 0), number(spec, "offMs", 0),
                    dark ? Off::DARK : Off::THROUGH);
    } else if (kind == "alternate") {
        group.alternate(a, b, number(spec, "onMs", 0), number(spec, "offMs", 0));
    } else if (kind == "pulse") {
        group.pulse(a, b, number(spec, "periodMs", 0));
    } else if (kind == "fade") {
        group.fade(a, number(spec, "ms", 0));
    } else if (kind == "run") {
        const std::string pattern = has(spec, "pattern") ? spec["pattern"].as<std::string>() : "";
        const Pattern p = pattern == "asteroid" ? Pattern::ASTEROID
                          : pattern == "wipe"   ? Pattern::WIPE
                                                : Pattern::CHASE;
        const bool down = has(spec, "down") && spec["down"].as<bool>();
        group.run(p, down ? Direction::DOWN : Direction::UP, a, number(spec, "step", 0), b);
    } else {
        DEBUG_LOG("simulator: no effect %s\n", kind.c_str());
        return false;
    }
    if (has(spec, "lastingMs")) {
        group.lasting(spec["lastingMs"].as<uint16_t>());
    }
    return true;
}

// Reads the machine config's text as the config component reads /config.yml, places the lamp
// groups on their chains and starts the driver and the lamps, as the main task does at the start.
// Returns false on a second call and when a start fails. A config the component rejects leaves
// every group without a chain.
bool setUp(std::string yaml) {
    if (started) {
        DEBUG_LOG("simulator: the lamps are set up already\n");
        return false;
    }
    configCard.file = std::move(yaml);
    if (!configService.mount()) {
        return false;
    }
    config.begin();
    lampSettings(config, lampConfig);
    machineShotSettings(config, machineShots);
    lightingSetup = lightingSettings(config, lampConfig.settings);
    lighting.configure(lightingSetup);
    if (!lighting.begin()) {
        return false;
    }
    lamps.configure(lampConfig.settings);
    if (!lamps.begin()) {
        return false;
    }
    started = true;
    return true;
}

// Selects the profile of another adapter, as a start with that rating in the config would.
bool setAdapter(uint8_t adapterA) {
    lightingSetup.adapterA = adapterA;
    lighting.configure(lightingSetup);
    return lighting.begin();
}

// Gets the adapter's rating the config gives.
uint8_t adapterA() {
    return lightingSetup.adapterA;
}

// Runs one pass of the main loop for every millisecond of ms. Gets how many frames the lamps
// handed the driver.
uint32_t step(uint32_t ms) {
    uint32_t frames = 0;
    for (uint32_t i = 0; i < ms; ++i) {
        GPT2_CNT = GPT2_CNT + US_PER_MS;
        fakeMillis = GPT2_CNT / US_PER_MS;
        show.update(millis());
        if (lamps.update(nowUs())) {
            ++frames;
        }
        screenPass();
        // the debug output goes to the browser's console, as the main loop sends it to USB serial
        sendDebugLog();
    }
    return frames;
}

uint32_t nowMs() {
    return nowUs() / US_PER_MS;
}

// Gets the colors chain c, 0 to 5, shows: three bytes for each LED, red, green, blue, after the
// cap's brightness. The view lies in the module's memory, so the browser copies it at once.
val chain(uint8_t c) {
    const Ws2812Flexio2* stage = Ws2812Flexio2::shown;
    if (stage == nullptr || c >= stage->lanes()) {
        return val::global("Uint8Array").new_(0);
    }
    const std::vector<uint8_t>& frame = stage->frame(c);
    return val(emscripten::typed_memory_view(frame.size(), frame.data()));
}

// Gets the brightness the cap scaled the last frame by, 255 where it dimmed nothing.
uint8_t capBrightness() {
    return lighting.brightness();
}

// Gets the brightness the last frame left for the ambient lights, 255 where the cap held back
// nothing.
uint8_t ambientLimit() {
    return lamps.ambientLimit();
}

val profile() {
    const Profile& p = lighting.profile();
    val out = val::object();
    out.set("perimeterStep", p.perimeterStep);
    out.set("ambientWhite", p.ambientWhite);
    out.set("playfieldMax", p.playfieldMax);
    out.set("capMa", p.capMa);
    return out;
}

// Starts an effect. spec names the target, "playfield" with first and count, "group" with the
// name of a named group and first and count inside it, or a strip: "perimeterLeft",
// "perimeterRight", "ceiling", "perimeter" or "ambient". Its key and priority give the layer, kind
// the effect, a and b the paints. skipGaps: true lets a strip's run jump its hidden LEDs. Gets
// false for an unknown target or kind.
bool effect(val spec) {
    const Layer layer{spec["key"].as<uint8_t>(), spec["priority"].as<uint8_t>()};
    LampGroups g = lamps.groups(layer);
    const std::string target = spec["target"].as<std::string>();
    if (target == "playfield" || target == "group") {
        const std::string name = has(spec, "group") ? spec["group"].as<std::string>() : "";
        const LampRange range = target == "group" ? lamps.range(name.c_str(), layer) : g.playfield;
        return start(range.sub(number(spec, "first", 0), number(spec, "count", range.size())),
                     spec);
    }
    Strip* strip = target == "perimeterLeft"    ? &g.perimeterLeft
                   : target == "perimeterRight" ? &g.perimeterRight
                   : target == "ceiling"        ? &g.ceiling
                   : target == "perimeter"      ? &g.perimeter
                   : target == "ambient"        ? &g.ambient
                                                : nullptr;
    if (strip == nullptr) {
        DEBUG_LOG("simulator: no target %s\n", target.c_str());
        return false;
    }
    // a run that jumps the hidden LEDs, where the spec asks for it
    if (has(spec, "skipGaps") && spec["skipGaps"].as<bool>()) {
        return start(strip->skipGaps(), spec);
    }
    return start(*strip, spec);
}

void removeLayer(uint8_t key) {
    lamps.remove(Layer{key, 0});
}

void clearLamps() {
    lamps.clear();
}

void setBrightness(float playfield, float ambient) {
    lamps.brightness(playfield, ambient);
}

uint32_t refused() {
    return lamps.refused();
}

uint16_t playfieldLamps() {
    return lamps.groups(Layer{0, 0}).playfield.size();
}

// Gets the names of the playfield's lamps in the order of the playfield.
val lampNames() {
    val out = val::array();
    for (uint16_t i = 0; lamps.lampName(i) != nullptr; ++i) {
        out.call<void>("push", std::string(lamps.lampName(i)));
    }
    return out;
}

// Gets the named groups in the config's order, each with its name and its lamps' places in the
// playfield.
val lampGroups() {
    val out = val::array();
    for (uint16_t k = 0; k < lamps.lampGroupCount(); ++k) {
        const char* name = lamps.lampGroupName(k);
        val group = val::object();
        group.set("name", std::string(name));
        group.set("size", lamps.range(name, Layer{0, 0}).size());
        out.call<void>("push", group);
    }
    return out;
}

// Collects the problems of a show's file, the tree's and the player's, as objects for JavaScript.
class ShowProblems final : public FileReport, public YamlTree::Report {
public:
    void found(const FileProblem& p) override { add(p.line, p.column, p.text); }
    void found(const YamlTree::Problem& p) override { add(p.line, p.column, p.text); }

    val list = val::array();

private:
    void add(uint32_t line, uint32_t column, const char* text) {
        val problem = val::object();
        problem.set("line", line);
        problem.set("column", column);
        problem.set("text", std::string(text));
        list.call<void>("push", problem);
    }
};

// Reads a show's file into the firmware's show player. Gets {ok, problems, name, lengthMs,
// effects, tracks}, each problem with its line, its column and its text.
val showLoad(std::string yaml, std::string file) {
    ShowProblems problems;
    const bool parsed = showTree.parse(yaml.data(), yaml.size(), problems, YamlTree::Names::WORDS);
    const bool ok = parsed && show.load(showTree, file.c_str(), problems);
    val out = val::object();
    out.set("ok", ok);
    out.set("problems", problems.list);
    out.set("name", std::string(show.name()));
    out.set("lengthMs", show.lengthMs());
    out.set("effects", show.effects());
    out.set("tracks", show.tracks());
    return out;
}

// Starts the loaded show on the layer of key and priority.
void showStart(uint8_t key, uint8_t priority) {
    show.start(Layer{key, priority}, millis());
}

// Starts the loaded show on the layer of key and priority as though it had begun ms ago: every
// step due by then has started and every effect whose time is over has ended, so the lamps show
// the show at that time.
void showSeek(uint8_t key, uint8_t priority, uint32_t ms) {
    show.start(Layer{key, priority}, millis() - ms);
    show.update(millis());
}

void showStop() {
    show.stop();
}

bool showPlaying() {
    return show.playing();
}

}   // namespace

Config& simulatorConfig() {
    return config;
}

Lamps& simulatorLamps() {
    return lamps;
}

const MachineShots& simulatorShots() {
    return machineShots;
}

EMSCRIPTEN_BINDINGS(simulator) {
    emscripten::function("showLoad", &showLoad);
    emscripten::function("showStart", &showStart);
    emscripten::function("showSeek", &showSeek);
    emscripten::function("showStop", &showStop);
    emscripten::function("showPlaying", &showPlaying);
    emscripten::function("setUp", &setUp);
    emscripten::function("setAdapter", &setAdapter);
    emscripten::function("adapterA", &adapterA);
    emscripten::function("lampNames", &lampNames);
    emscripten::function("lampGroups", &lampGroups);
    emscripten::function("step", &step);
    emscripten::function("nowMs", &nowMs);
    emscripten::function("chain", &chain);
    emscripten::function("capBrightness", &capBrightness);
    emscripten::function("ambientLimit", &ambientLimit);
    emscripten::function("profile", &profile);
    emscripten::function("effect", &effect);
    emscripten::function("removeLayer", &removeLayer);
    emscripten::function("clearLamps", &clearLamps);
    emscripten::function("setBrightness", &setBrightness);
    emscripten::function("refused", &refused);
    emscripten::function("playfieldLamps", &playfieldLamps);
}
