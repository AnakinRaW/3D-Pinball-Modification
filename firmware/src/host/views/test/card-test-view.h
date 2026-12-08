// Draws the memory card's station: the lines the log lost and the result of a write and a read.
//
// Design: docs/firmware/operator-test.md.
#pragma once
#include "host/views/test/test-view.h"

/// The memory card's station. WRITE writes a test file to the card, reads it back and compares the
/// two. The layout comes from card-test-view.yml.
class CardTestView : public TestView {
public:
    enum Action : uint8_t { BACK, WRITE };
    static constexpr const char* ACTIONS[] = {"back", "write"};
    static constexpr const char* WIDGETS[] = {"back", "state", "write"};
    static constexpr Value VALUES[] = {
        {"state", Kind::NUMBER},   // the device's controls::Light
        {"fault", Kind::TEXT},     // the device's failure, empty while it works
        {"lost", Kind::NUMBER},    // the log's lines lost since the start
        {"result", Kind::TEXT},    // how the last write and read went
    };

    CardTestView() : TestView("card-test-view", VALUES, ACTIONS) {}
};
