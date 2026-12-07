#include "host/page-stack.h"
#include "logging/debug-log.h"

void PageStack::begin(lv_obj_t* layerIn, lv_obj_t* aboveIn) {
    layer = layerIn;
    above = aboveIn;
}

bool PageStack::push(Page& page) {
    if (depth == DEPTH) {
        DEBUG_LOG("PageStack::push: holds %u pages already\n", unsigned(DEPTH));
        return false;
    }
    if (depth > 0) {
        pages[depth - 1]->close();
    }
    pages[depth] = &page;
    ++depth;
    openTop();
    return true;
}

void PageStack::pop() {
    if (depth == 0) {
        return;
    }
    pages[depth - 1]->close();
    --depth;
    if (depth > 0) {
        openTop();
    } else if (emptied != nullptr) {
        emptied(context);
    }
}

void PageStack::clear() {
    if (depth > 0) {
        pages[depth - 1]->close();
    }
    depth = 0;
}

void PageStack::update() {
    if (depth > 0) {
        pages[depth - 1]->update();
    }
}

void PageStack::raise() {
    if (above != nullptr) {
        lv_obj_move_foreground(above);
    }
}

void PageStack::openTop() {
    pages[depth - 1]->open(layer);
    raise();
}
