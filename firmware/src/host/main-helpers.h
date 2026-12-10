// Small parts of the firmware's start and main loop: the wait that keeps the screen drawing while
// a file comes from the card, the report that writes a layout's mistakes to the log, and the
// reason of the last restart for the host's screens.
#pragma once
#include "components/file-report.h"
#include "components/slide-files.h"
#include "host/host-screens.h"

class Screen;
class Watchdog;

/// Keeps the screen drawing and the watchdog fed while a read waits for the card.
///
/// The read goes on in the storage task, so each wait rests a tick. A loading sign turns
/// meanwhile, and a slow card that takes longer than the watchdog's time over a game's files
/// leaves the machine running.
class ScreenWait final : public CardWait {
public:
    /// Creates the wait for a screen and the watchdog it feeds.
    ///
    /// @param watchdog  Fed on every wait. Before its begin() a feed does nothing, so the wait
    ///                  serves the start as well.
    ScreenWait(Screen& screen, Watchdog& watchdog) : screen(screen), watchdog(watchdog) {}

    /// Draws the screen, rests a tick and feeds the watchdog.
    ///
    /// @note  The main task calls it, as a read from the card waits.
    void waiting() override;

private:
    Screen& screen;
    Watchdog& watchdog;
};

/// Writes each mistake of a host view's layout to the log, as a warning of the host.
class LayoutWarnings final : public FileReport {
public:
    void found(const FileProblem& p) override;
};

/// Gets why the machine restarted itself before this start, as the watchdog's begin() read it.
///
/// @note  Call it after the watchdog's begin().
HostScreens::Restart restartOf(const Watchdog& w);
