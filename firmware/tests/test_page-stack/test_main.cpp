// Tests on the computer whether the page stack opens a page over the page that led to it and leads
// back there, with pages that count what the stack asks of them.
//
//   push-pop   a push closes the page beneath and opens the new one, a pop closes the top and opens
//              the page beneath again, and the last pop runs the stack's function once
//   full       a push past the stack's depth is refused and leaves the stack as it was
//   clear      clear() closes the top page and empties the stack without the stack's function
//   update     update() moves the page on top on and no other
//
// Run: pio test -e computer, which runs in CI as well.

#include "host/page-stack.h"
#include <unity.h>

/// A page that counts its opens, its closes and its updates.
class CountingPage final : public Page {
public:
    explicit CountingPage(HostStage stage) : Page(stage) {}
    void open(lv_obj_t* layer) override {
        (void)layer;
        ++opens;
    }
    void close() override { ++closes; }
    void update() override { ++updates; }
    uint32_t opens = 0;
    uint32_t closes = 0;
    uint32_t updates = 0;
};

static uint32_t emptied = 0;

static void countEmptied(void* context) {
    (void)context;
    ++emptied;
}

void setUp() {
    emptied = 0;
}
void tearDown() {}

// push-pop: a push closes the page beneath and opens the new one, a pop closes the top and opens
// the page beneath again, and the last pop runs the stack's function once.
static void testPushPop() {
    PageStack stack(countEmptied, nullptr);
    CountingPage settings(HostStage::SETTINGS);
    CountingPage service(HostStage::SERVICE);
    CountingPage calibrating(HostStage::CALIBRATING);
    TEST_ASSERT_TRUE(stack.empty());
    TEST_ASSERT_NULL(stack.top());
    TEST_ASSERT_TRUE(stack.push(settings));
    TEST_ASSERT_TRUE(stack.push(service));
    TEST_ASSERT_TRUE(stack.push(calibrating));
    TEST_ASSERT_EQUAL_PTR(&calibrating, stack.top());
    TEST_ASSERT_TRUE(stack.top()->stage() == HostStage::CALIBRATING);
    TEST_ASSERT_EQUAL_UINT32(1, settings.opens);
    TEST_ASSERT_EQUAL_UINT32(1, settings.closes);
    TEST_ASSERT_EQUAL_UINT32(1, service.opens);
    TEST_ASSERT_EQUAL_UINT32(1, service.closes);
    TEST_ASSERT_EQUAL_UINT32(1, calibrating.opens);
    TEST_ASSERT_EQUAL_UINT32(0, calibrating.closes);
    stack.pop();
    TEST_ASSERT_EQUAL_PTR(&service, stack.top());
    TEST_ASSERT_EQUAL_UINT32(1, calibrating.closes);
    TEST_ASSERT_EQUAL_UINT32(2, service.opens);
    stack.pop();
    TEST_ASSERT_EQUAL_PTR(&settings, stack.top());
    TEST_ASSERT_EQUAL_UINT32(2, settings.opens);
    TEST_ASSERT_EQUAL_UINT32(0, emptied);
    stack.pop();
    TEST_ASSERT_TRUE(stack.empty());
    TEST_ASSERT_EQUAL_UINT32(2, settings.closes);
    TEST_ASSERT_EQUAL_UINT32(1, emptied);
    stack.pop();
    TEST_ASSERT_EQUAL_UINT32(1, emptied);
}

// full: a push past the stack's depth is refused and leaves the stack as it was.
static void testFull() {
    PageStack stack;
    CountingPage pages[PageStack::DEPTH + 1] = {
        CountingPage(HostStage::SETTINGS),         CountingPage(HostStage::LEVELS),
        CountingPage(HostStage::MACHINE_SETTINGS), CountingPage(HostStage::SERVICE),
        CountingPage(HostStage::TEST_MENU),        CountingPage(HostStage::TEST_STATION)};
    for (uint8_t i = 0; i < PageStack::DEPTH; ++i) {
        TEST_ASSERT_TRUE(stack.push(pages[i]));
    }
    TEST_ASSERT_FALSE(stack.push(pages[PageStack::DEPTH]));
    TEST_ASSERT_EQUAL_PTR(&pages[PageStack::DEPTH - 1], stack.top());
    TEST_ASSERT_EQUAL_UINT32(0, pages[PageStack::DEPTH - 1].closes);
    TEST_ASSERT_EQUAL_UINT32(0, pages[PageStack::DEPTH].opens);
}

// clear: clear() closes the top page and empties the stack without the stack's function.
static void testClear() {
    PageStack stack(countEmptied, nullptr);
    CountingPage settings(HostStage::SETTINGS);
    CountingPage status(HostStage::STATUS);
    stack.push(settings);
    stack.push(status);
    stack.clear();
    TEST_ASSERT_TRUE(stack.empty());
    TEST_ASSERT_EQUAL_UINT32(1, status.closes);
    TEST_ASSERT_EQUAL_UINT32(1, settings.opens);
    TEST_ASSERT_EQUAL_UINT32(0, emptied);
}

// update: update() moves the page on top on and no other.
static void testUpdate() {
    PageStack stack;
    stack.update();
    CountingPage service(HostStage::SERVICE);
    CountingPage calibrating(HostStage::CALIBRATING);
    stack.push(service);
    stack.push(calibrating);
    stack.update();
    stack.update();
    TEST_ASSERT_EQUAL_UINT32(2, calibrating.updates);
    TEST_ASSERT_EQUAL_UINT32(0, service.updates);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(testPushPop);
    RUN_TEST(testFull);
    RUN_TEST(testClear);
    RUN_TEST(testUpdate);
    return UNITY_END();
}
