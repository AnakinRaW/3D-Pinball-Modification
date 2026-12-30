// The operator test: a menu with a tile for each device and a station for each device the firmware
// drives that a test checks, as the test menu of a pinball machine has. The screen's tile opens the
// touch calibration. While the test runs, the host starts no game,
// plays no show and arms no contact, and the test watches every driver event. A station moves its
// device through the driver's calls alone, one pull at a time and never a coil while the servo
// moves. Leaving the test brings every device to rest.
//
// A computer on the USB port that sends "TEST WATCH" gets the values of the page that shows as one
// line each time a value changes. "TEST OPEN <device>" opens a device's station, "TEST PRESS
// <action> [item]" presses one of its buttons, and "TEST CLOSE" leaves the test, so the Arcade runs
// a station as the display's touch does.
//
// main.cpp builds the test with the drivers it reaches and hands it to the host's screens.
//
// Design: docs/firmware/operator-test.md.
#pragma once
// FastLED takes Arduino's macros, which arduino_freertos.h behind <mutex> in config.h hides, so the
// lamps come first.
#include "components/lamps.h"
#include "components/config.h"
#include "components/file-system.h"
#include "components/sounds.h"
#include "drivers/break-beam.h"
#include "drivers/contacts.h"
#include "drivers/magnetic-rotary.h"
#include "drivers/servo-driver.h"
#include "drivers/solenoid-driver.h"
#include "drivers/toggle-switch.h"
#include "host/device-tiles.h"
#include "host/game-host.h"
#include "host/ir-recorder.h"
#include "host/page-stack.h"
#include "host/stations/stations.h"
#include "host/test-entry.h"
#include "host/views/test/test-menu-view.h"
#include "io/command-input.h"
#include "logging/logger.h"
#include <stddef.h>
#include <stdint.h>

/// The drivers and components the operator test reaches.
struct TestBench {
    SolenoidDriver& coils;
    ServoDriver& servo;
    MagneticRotaryDriver& rotary;
    BreakBeamDriver& beam;
    ToggleSwitch& toggle;
    IrRecorder& ir;   // the ball sensors' recording, with the IR driver behind it
    Lamps& lamps;
    Sounds& sounds;
    FileSystem& files;
    Config& config;
    io::CommandPort& port;                     // where the lines of "TEST WATCH" go
    const Logger* logger;                      // nullptr without a card
    const ContactDriver* contacts = nullptr;   // the hit targets' contacts, nullptr for none
};

class OperatorTest final : public TestEntry, public DriverWatcher, public io::CommandHandler {
public:
    /// The start of the lines the test takes from the computer.
    static constexpr const char* PREFIX = "TEST ";
    /// How long ARM keeps the bumpers' contacts armed, a decision: long enough for a few balls.
    static constexpr uint32_t ARM_MS = 60000;
    /// The most coils one press pulls together.
    static constexpr uint8_t COILS_TOGETHER = 3;   // power design: three coils at once
    /// How long a tile's bulb lights after its device reported, a decision.
    static constexpr uint32_t BLINK_MS = 1000;
    /// The longest line of "TEST WATCH" with its end: the ball sensors' page with sixteen
    /// sensors of long names.
    static constexpr size_t LINE_BYTES = 1536;

    /// Creates the test over the host and the drivers. Nothing runs until a page opens.
    OperatorTest(GameHost& host, const TestBench& bench);
    ~OperatorTest();

    OperatorTest(const OperatorTest&) = delete;
    OperatorTest& operator=(const OperatorTest&) = delete;

    bool openMenu(PageStack& stack) override;
    bool openStation(PageStack& stack, uint8_t tile) override;
    bool hasStation(uint8_t tile) const override;
    bool leaveTop() override;
    void calibrateWith(Calibrate calibrate, void* context) override;
    void usePages(PageStack& pages) override { hostPages = &pages; }

    /// Lights the tile of the device that reported, and hands the event to the station that shows.
    void watch(const DriverEvent& e) override;

    /// Takes a command from the computer, each answered with a line "TEST FAIL <why>" where it
    /// does nothing:
    ///
    /// - "TEST WATCH" sends the values of the page that shows and each change of them as a line.
    /// - "TEST STOP" ends the lines.
    /// - "TEST OPEN <device>" opens the device's station on the host's pages, in place of a
    ///   station on top. The device is its layout's name without "-test-view", as "solenoids".
    /// - "TEST PRESS <action> [item]" carries out an action of the station on top, as a press of
    ///   its widget does. The action is the name on_press gives it, as "fire".
    /// - "TEST CLOSE" leaves every page of the test, which ends it.
    void command(const char* line) override;

    /// Ends the test once no page of it shows, disarms the contacts ARM_MS after ARM, brings the
    /// servo back to its start, retries a save the config held up, and sends the page's line.
    ///
    /// @note  The main loop calls it once per pass.
    void update();

    /// Gets whether the test runs.
    bool running() const { return started; }

    // ---- For the stations

    /// Gets the host, whose failed devices the stations show.
    GameHost& host() const { return gameHost; }

    /// Gets the drivers and components.
    const TestBench& devices() const { return bench; }

    /// Leaves the page on top. Leaving the last page of the test ends the test.
    void back();

    /// Fires a coil through SolenoidDriver::fire().
    ///
    /// @param refused  Takes why the test refused, for the page's note.
    /// @return         False while the contacts are armed, while a coil pulls or cools down, while
    ///                 the servo moves, and where the driver refuses.
    bool fire(uint8_t coil, const char*& refused);

    /// Fires several coils at the same moment, each for its pull time.
    ///
    /// @param coils    The coils, bit 0 for coil 0.
    /// @param refused  Takes why the test refused, for the page's note.
    /// @return         False in the cases fire() names, for no coil and for more than
    ///                 COILS_TOGETHER.
    bool fireTogether(uint8_t coils, const char*& refused);

    /// Moves the servo to an end.
    ///
    /// @param refused  Takes why the test refused, for the page's note.
    /// @return         False while the contacts are armed or a coil pulls or cools down.
    bool moveServo(ServoDriver::Position to, const char*& refused);

    /// Arms the bumpers' contacts for ARM_MS, or disarms them with false.
    void arm(bool on);

    /// Gets the milliseconds until the contacts disarm, 0 while they are disarmed.
    uint32_t armedLeftMs() const;

    /// Writes a value into the config and saves it, retrying in update() while an earlier save
    /// holds it up.
    ///
    /// @return  False where the config refuses the key.
    bool save(const char* key, double value);

    /// Moves the servo back to its start with the config's settings, once no coil pulls.
    void parkServo() { parkDue = true; }

    /// Opens the touch calibration over the page on top.
    void calibrate();

private:
    /// The menu, a tile for each device.
    class MenuPage final : public Page {
    public:
        explicit MenuPage(OperatorTest& test) : Page(HostStage::TEST_MENU), test(test) {}
        void open(lv_obj_t* layer) override;
        void close() override { view.close(); }
        void update() override;
        TestMenuView view;

    private:
        static void pressed(uint8_t action, int32_t value, void* context);
        /// Shows each tile's state, lit for BLINK_MS after its device reported.
        void showTiles();
        OperatorTest& test;
        uint32_t refreshedMs = 0;
    };

    /// Gets the station of a tile, nullptr for a tile without one.
    Station* station(uint8_t tile) const;

    /// Gets the station of a device by the name "TEST OPEN" takes, nullptr for none.
    Station* stationNamed(const char* device) const;

    /// Opens a station for "TEST OPEN". A station on top makes room for it.
    ///
    /// @return  Why it did not open, nullptr where it opened.
    const char* openFromComputer(Station& s);

    /// Carries out "TEST PRESS" on the station on top.
    ///
    /// @return  Why nothing happened, nullptr where the station took the press.
    const char* pressFromComputer(const char* args);

    /// Leaves every page of the test for "TEST CLOSE".
    void closeFromComputer();

    /// Answers a command with "TEST FAIL" and the reason.
    void refuse(const char* why);

    /// Starts the test on @p stack unless it runs. False before the boot film's end or while a
    /// game runs.
    bool start(PageStack& stack);

    /// Brings every device to rest and hands the machine back to the host.
    void finish();

    /// Gets whether a page belongs to the test.
    static bool ofTest(const Page* page);

    /// Gets the view of the test's page on top, nullptr where none is on top.
    const TestView* shownView() const;

    /// Sends the line of the page on top where it changed since the last line.
    void sendLine();

    GameHost& gameHost;
    TestBench bench;
    PageStack* stack = nullptr;
    PageStack* hostPages = nullptr;   // where "TEST OPEN" opens a station
    bool started = false;
    MenuPage menu;
    SeaLionStation seaLion;
    DrainBeamStation drainBeam;
    SolenoidsStation solenoids;
    BallSensorsStation ballSensors;
    SeparatorStation separator;
    LightsStation lights;
    CardStation card;
    ToggleStation toggle;
    Station* stationOf[deviceTiles::COUNT] = {};   // each tile's station, nullptr for none
    const char* names[deviceTiles::COUNT] = {};
    uint32_t reportedUs[deviceTiles::COUNT] = {};   // nowUs() at each tile's last report
    bool reported[deviceTiles::COUNT] = {};         // the tile's device reported once
    bool armed = false;
    uint32_t armedUs = 0;       // nowUs() at ARM
    uint32_t coilUs = 0;        // nowUs() at the last pull
    uint32_t coilSpanUs = 0;    // the last pull and its cool-down
    uint32_t servoUs = 0;       // nowUs() at the last move
    uint32_t servoSpanUs = 0;   // the last move's travel
    bool parkDue = false;       // the servo goes back to its start once no coil pulls
    bool savePending = false;   // a save the config held up
    bool watching = false;      // the computer asked for the lines
    uint32_t sentUs = 0;        // nowUs() at the last line
    Calibrate calibrateFn = nullptr;
    void* calibrateContext = nullptr;
    char line[LINE_BYTES] = {};
    char sent[LINE_BYTES] = {};
};
