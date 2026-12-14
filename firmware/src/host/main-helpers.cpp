#include "host/main-helpers.h"
#include "components/screen.h"
#include "core/watchdog.h"
#include "logging/logger.h"
#include <FreeRTOS.h>
#include <task.h>

void ScreenWait::waiting() {
    screen.render();
    // The read goes on in the storage task, which a tick of rest lets run.
    vTaskDelay(1);
    // The feed still checks the coils' guards, so a coil held on too long restarts the machine
    // during a read as well.
    watchdog.check();
}

void LayoutWarnings::found(const FileProblem& p) {
    logWarning("host", "%s:%u:%u: %s", p.file, unsigned(p.line), unsigned(p.column), p.text);
}

HostScreens::Restart restartOf(const Watchdog& w) {
    if (w.lastCrashed()) {
        return HostScreens::Restart::CRASH;
    }
    if (w.lastCause() == RestartCause::COIL) {
        return HostScreens::Restart::COIL;
    }
    if (w.lastCause() == RestartCause::HANG) {
        return HostScreens::Restart::HANG;
    }
    return w.lastByWatchdog() ? HostScreens::Restart::STOPPED : HostScreens::Restart::NONE;
}
