// Holds the host's pages that lead from one to the next, so a page opens over the page that led to
// it and Back returns there. Opening a page closes the view of the page beneath, and leaving a page
// builds the view beneath again. A page group pushes its pages and answers their presses.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "host/host-stage.h"
#include <lvgl.h>
#include <stdint.h>

/// A page of the host's screens: a view and what the page does while it shows.
class Page {
public:
    /// Creates a page that stands for @p stage.
    explicit Page(HostStage stage) : stage_(stage) {}

    Page(const Page&) = delete;
    Page& operator=(const Page&) = delete;

    /// Builds the page's view.
    ///
    /// @param layer  The host's layer, which the view builds into.
    virtual void open(lv_obj_t* layer) = 0;

    /// Closes the page's view.
    virtual void close() = 0;

    /// Moves the page on. The stack calls it once per pass while the page lies on top.
    virtual void update() {}

    /// Gets the stage the page stands for.
    HostStage stage() const { return stage_; }

protected:
    ~Page() = default;

private:
    HostStage stage_;
};

/// The pages that stand over one another, the top one showing.
class PageStack {
public:
    /// A decision: Settings, Service, the test's menu, a station or the calibration, and one spare
    static constexpr uint8_t DEPTH = 5;

    /// Runs when a pop leaves the stack empty, so the screen beneath the pages shows again.
    using Emptied = void (*)(void* context);

    /// Creates an empty stack.
    ///
    /// @param emptied  Runs when pop() takes the last page, nullptr for nothing.
    explicit PageStack(Emptied emptied = nullptr, void* context = nullptr)
        : emptied(emptied), context(context) {}

    PageStack(const PageStack&) = delete;
    PageStack& operator=(const PageStack&) = delete;

    /// Takes the layer the pages build into and the object that stays over every page.
    ///
    /// @param above  Raised over each page that opens, such as the curtain. nullptr for none.
    void begin(lv_obj_t* layer, lv_obj_t* above);

    /// Closes the view of the page on top and opens @p page over it.
    ///
    /// @return  False once DEPTH pages stand, which leaves the stack as it was.
    bool push(Page& page);

    /// Closes the page on top and opens the page beneath it again. Where none lies beneath, the
    /// stack is empty and runs the function it was created with.
    void pop();

    /// Closes the page on top and empties the stack, without the function pop() runs.
    void clear();

    /// Raises the object above the pages over what the page on top built since it opened, such
    /// as a dialog.
    void raise();

    /// Gets the page on top, nullptr while the stack is empty.
    Page* top() const { return depth == 0 ? nullptr : pages[depth - 1]; }

    /// Gets whether no page stands.
    bool empty() const { return depth == 0; }

    /// Moves the page on top on.
    void update();

private:
    /// Builds the view of the page on top and raises the object above the pages.
    void openTop();

    Emptied emptied;
    void* context;
    lv_obj_t* layer = nullptr;
    lv_obj_t* above = nullptr;
    Page* pages[DEPTH] = {};
    uint8_t depth = 0;
};
