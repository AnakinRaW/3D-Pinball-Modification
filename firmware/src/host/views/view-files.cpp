#include "view-files.h"
#include "host/views/view-contracts.h"
#include "host/views/view-layouts.h"
#include <Arduino.h>

namespace {
// The layouts stay in RAM1, since their constructors have to run at the start. Every other room
// lies in the PSRAM.
EXTMEM SlideWidget widgets[SlideFiles::ALL_WIDGETS];
EXTMEM char texts[VIEW_LAYOUT_COUNT][SlideFiles::TEXT_BYTES];
EXTMEM SlideTransition moves[VIEW_LAYOUT_COUNT][SlideFiles::TRANSITIONS];
EXTMEM YamlTree::Entry entries[SlideFiles::TREE_ENTRIES];
EXTMEM char treeText[SlideFiles::TREE_TEXT_BYTES];
EXTMEM char cardText[SlideFiles::CARD_FILE_BYTES];
SlideLayout layouts[VIEW_LAYOUT_COUNT];
uint16_t starts[VIEW_LAYOUT_COUNT];

SlideFiles files(VIEW_LAYOUT_FILES, VIEW_LAYOUT_COUNT,
                 {layouts, starts, texts, moves, widgets, entries, treeText, cardText},
                 viewContract);
}   // namespace

SlideFiles& viewFiles() {
    return files;
}
