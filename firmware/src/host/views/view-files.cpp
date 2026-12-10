#include "view-files.h"
#include "host/views/view-contracts.h"
#include "host/views/view-layouts.h"
#include <Arduino.h>

namespace {
// The layouts stay in RAM1, since their constructors have to run at the start. Every other room
// lies in the PSRAM. The rooms of one per layout hold the files and the games' templates on the
// card.
constexpr size_t LAYOUTS = VIEW_LAYOUT_COUNT + SlideFiles::CARD_TEMPLATES;
EXTMEM SlideWidget widgets[SlideFiles::ALL_WIDGETS];
EXTMEM char texts[LAYOUTS][SlideFiles::TEXT_BYTES];
EXTMEM SlideTransition moves[LAYOUTS][SlideFiles::TRANSITIONS];
EXTMEM YamlTree::Entry entries[SlideFiles::TREE_ENTRIES];
EXTMEM char treeText[SlideFiles::TREE_TEXT_BYTES];
EXTMEM char cardText[SlideFiles::CARD_FILE_BYTES];
SlideLayout layouts[LAYOUTS];
uint16_t starts[LAYOUTS];

SlideFiles files(VIEW_LAYOUT_FILES, VIEW_LAYOUT_COUNT,
                 {layouts, starts, texts, moves, widgets, entries, treeText, cardText},
                 viewContract);
}   // namespace

SlideFiles& viewFiles() {
    return files;
}
