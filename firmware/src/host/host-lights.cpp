#include "host-lights.h"
#include "components/file-report.h"
#include "components/yaml-tree.h"
#include "host/host-shows.h"
#include "logging/debug-log.h"
#include "logging/logger.h"
#include <Arduino.h>
#include <stdio.h>
#include <string.h>

namespace {
constexpr uint16_t TREE_ENTRIES = 1024;    // a decision: the entries of one show
constexpr size_t TREE_TEXT_BYTES = 8192;   // a decision: the names and values of one show
constexpr char WHO[] = "lights";           // the writer's name in the log

// The tree lies in the PSRAM. The tree's object stays in RAM1, since its constructor has to run at
// the start.
EXTMEM YamlTree::Entry entries[TREE_ENTRIES];
EXTMEM char treeText[TREE_TEXT_BYTES];
YamlTree tree(entries, TREE_ENTRIES, treeText, TREE_TEXT_BYTES);

/// Writes each problem of a show to the debug output and counts them.
class Problems : public FileReport, public YamlTree::Report {
public:
    explicit Problems(const char* file) : file(file) {}

    void found(const FileProblem& p) override {
        DEBUG_LOG("HostLights: %s:%u:%u: %s\n", p.file, unsigned(p.line), unsigned(p.column),
                  p.text);
        ++count;
    }

    void found(const YamlTree::Problem& p) override {
        found(FileProblem{file, uint16_t(p.line), uint16_t(p.column), p.text});
    }

    uint32_t count = 0;

private:
    const char* file;
};
}   // namespace

bool HostLights::boot(Layer layer, uint32_t nowMs) {
    return play(BOOT_SHOW, layer, nowMs);
}

bool HostLights::idle(uint32_t nowMs) {
    if (player.playing() && strcmp(player.name(), HOST_SHOW) == 0) {
        return true;
    }
    // A show that did not read once is not read again in every pass.
    if (idleRefused) {
        return false;
    }
    idleRefused = !play(HOST_SHOW, SHOW_LAYER, nowMs);
    return !idleRefused;
}

void HostLights::turn(bool forward) {
    lamps.groups(ACCENT_LAYER)
        .perimeterLeft
        .run(Pattern::ASTEROID, forward ? Direction::UP : Direction::DOWN, GOLD, TURN_MM_PER_S)
        .lasting(TURN_MS);
}

void HostLights::flicker() {
    lamps.groups(ACCENT_LAYER)
        .perimeterLeft.alternate(GOLD, DARK_GOLD, FLICKER_ON_MS, FLICKER_OFF_MS);
}

void HostLights::stop() {
    player.stop();
    lamps.remove(ACCENT_LAYER);
}

const char* HostLights::playing() const {
    return player.playing() ? player.name() : "";
}

bool HostLights::play(const char* name, Layer layer, uint32_t nowMs) {
    player.stop();
    const HostShowFile* show = nullptr;
    for (const HostShowFile& f : HOST_SHOW_FILES) {
        show = strcmp(f.name, name) == 0 ? &f : show;
    }
    if (show == nullptr) {
        logWarning(WHO, "the firmware carries no show %s", name);
        return false;
    }
    char file[ShowPlayer::NAME_BYTES + sizeof ".lights"];
    snprintf(file, sizeof file, "%s.lights", name);
    Problems problems(file);
    const bool read = tree.parse(show->text, show->bytes, problems, YamlTree::Names::WORDS) &&
                      player.load(tree, file, problems);
    tree.clear();
    if (!read) {
        logWarning(WHO, "%s holds %lu mistakes, so it does not play", file,
                   static_cast<unsigned long>(problems.count));
        return false;
    }
    player.start(layer, nowMs);
    return true;
}
