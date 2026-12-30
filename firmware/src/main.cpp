// The firmware's start: setup() starts the clock, creates the main task and starts FreeRTOS. The
// main task runs the start order of docs/firmware/general-design.md and then the main loop.

// Keeps Arduino's macros, which FastLED's Teensy 4 code and WDT_T4 use.
#define USE_ARDUINO_DEFINES
#include "arduino_freertos.h"
#include "core/clock.h"
#include "components/card-resources.h"
#include "components/card-service.h"
#include "components/config.h"
#include "components/config-settings.h"
#include "components/config-settings-lamps.h"
#include "components/config-settings-targets.h"
#include "components/file-system.h"
#include "components/lamp-counts.h"
#include "components/lamps.h"
#include "components/bumpers.h"
#include "components/drain.h"
#include "components/hit-targets.h"
#include "components/rotating-sea-lion.h"
#include "components/sounds.h"
#include "components/controls.h"
#include "components/screen.h"
#include "components/scoop.h"
#include "components/video-player.h"
#include "core/device-monitor.h"
#include "core/event-queue.h"
#include "core/firmware-commit.h"
#include "core/heap-floor.h"
#include "core/heap-spare.h"
#include "core/interrupt-priorities.h"
#include "core/fault-handler.h"
#include "core/version.h"
#include "core/watchdog.h"
#include "drivers/audio.h"
#include "drivers/backlight.h"
#include "drivers/break-beam.h"
#include "drivers/display.h"
#include "drivers/lighting.h"
#include "drivers/magnetic-rotary.h"
#include "drivers/servo-driver.h"
#include "drivers/solenoid-driver.h"
#include "drivers/ir-phases.h"
#include "drivers/ir-sensing.h"
#include "drivers/storage.h"
#include "drivers/toggle-switch.h"
#include "drivers/flipper-buttons.h"
#include "drivers/touch.h"
#include "game/card-games.h"
#include "game/game-lights.h"
#include "game/machine.h"
#include "game/rules/loader/machine-shots.h"
#include "host/boot-film-coils.h"
#include "host/event-injector.h"
#include "host/film-coils.h"
#include "host/game-host.h"
#include "host/host-lights.h"
#include "host/host-screens.h"
#include "host/ir-recorder.h"
#include "host/live-lights.h"
#include "host/main-helpers.h"
#include "host/operator-test.h"
#include "host/replay-recorder.h"
#include "host/replay-watch.h"
#include "host/status-lines.h"
#include "host/screen-access.h"
#include "host/views/view-files.h"
#include "io/command-input.h"
#include "io/i2c-bus.h"
#include "io/port-expander.h"
#include "io/usb-card-link.h"
#include "io/usb-command-port.h"
#include "logging/debug-log.h"
#include "logging/logger.h"
#include <Arduino.h>
#include <Entropy.h>
#include <stdio.h>
// FastLED's fl/gfx/colorutils.h turns warnings off twice and back on once, so without
// the push and pop -Wunused-parameter and -Wreturn-type stay off for all code after it.
#pragma GCC diagnostic push
#include <FastLED.h>
#pragma GCC diagnostic pop

/// The most driver events one pass of the main loop hands on, an estimate. A debug build reports a
/// pass that finds more waiting.
constexpr uint32_t EVENTS_PER_PASS = 64;
/// The firmware's version, its kind of build and its commit, such as "0.1.0 release f1ac42a-dirty"
constexpr size_t FIRMWARE_NAME_BYTES = 48;

/// PJRC's guard behind the static variables is 32 bytes, and an MPU region of 32 bytes has to start
/// on a multiple of its size
constexpr uintptr_t GUARD_BYTES = 32;
/// ARMv7-M Architecture Reference Manual, B3.5: region 15 is the last of the 16 and wins over every
/// region PJRC's start-up sets, and SIZE 4 gives 2^(4+1) = 32 bytes
constexpr uint32_t GUARD_REGION = 15;
constexpr uint32_t GUARD_SIZE = 4;

/// general-design.md, Interrupts: the pin interrupts' row. tempmon.c of the Teensy core sets the
/// temperature panic to 0, which the start of FreeRTOS resets to 128 with every other interrupt.
constexpr uint8_t PIN_PRIORITY = 96;
constexpr uint8_t TEMPERATURE_PANIC_PRIORITY = 0;

/// ARMv7-M Architecture Reference Manual, B3.2.6: AIRCR takes a write only with the key 0x05FA in
/// its upper half, and SYSRESETREQ, bit 2, restarts the processor
constexpr uint32_t AIRCR_VECTKEY = 0x05FA0000;
constexpr uint32_t AIRCR_SYSRESETREQ = 1u << 2;

/// PJRC's linker script: the end of the static variables in RAM1, and the top of the stack
extern "C" uint8_t _ebss[];
extern "C" uint8_t _estack[];

static StaticTask_t mainTask;

constexpr char LOG_FIRST[] = "/log-a.txt";    // logging.md: the log's first file
constexpr char LOG_SECOND[] = "/log-b.txt";   // logging.md: the log's second file
EXTMEM static uint8_t logBuffer[Logger::BUFFER_BYTES];
EXTMEM static uint8_t replayBuffer[ReplayRecorder::BUFFER_BYTES];
EXTMEM static char replayConfig[ReplayRecorder::CONFIG_BYTES];
EXTMEM static uint8_t replayWatchQueue[ReplayWatch::QUEUE_BYTES];
static char firmwareName[FIRMWARE_NAME_BYTES];

static Watchdog watchdog;
static SolenoidDriver solenoids(events, driverTick);
static AudioDriver audio(events);
static FileSystem files(storage);
DMAMEM static Config config(files);
static Sounds sounds(audio, files);
static Backlight backlight;
static Display display;
static Lighting lighting;
static Lamps lamps(lighting);
static Touch touch(io::wireBus, events, driverTick);
static Screen screen(display);
static MagneticRotaryDriver rotary(io::wire2Bus, events, driverTick);
static RotatingSeaLion seaLion;
static Bumpers bumpers(lamps);
static VideoPlayer videoPlayer(screen, files, sounds);
static io::PortExpander expander(io::wire2Bus, driverTick);
static ToggleSwitch toggleSwitch(expander, events, driverTick);
static FlipperButtons flipperButtons(expander, events, driverTick);
static ServoDriver servo;
static io::UsbCommandPort usbPort;
static io::CommandInput commands(usbPort);
static UsbCardLink cardLink;
// TODO(IR board): delete with IrReader::TEENSY_ADC.
// A build with IR_SMALL_BENCH reads up to two sensors with the Teensy's ADC, on a bench without
// the IR board. The ADC takes two pins of the display's bus, so such a build runs without the
// display.
#if defined(IR_SMALL_BENCH)
static IrPhases irPhases(IrReader::TEENSY_ADC);
#else
static IrPhases irPhases;
#endif
static IrSensing irSensing(irPhases, events);
static BreakBeamDriver breakBeam(events, irSensing);
static IrRecorder irRecorder(irSensing, config);
// The drain's store foils share the port expander with the hit targets' contacts.
static ContactDriver contacts(expander, events);
static HitTargets hitTargets(contacts);
static Drain drain(servo, contacts, irSensing, lamps);
static Scoop scoop(solenoids, irSensing, lamps);

/// Turns the backlight off, which the display board holds on while its pin floats. The Teensy
/// core's start-up runs the hook after it has set its timers up and before it waits for USB, so the
/// screen is white only until then.
extern "C" void firmware_startup_hook() {
    Backlight::switchOff();
}

/// Restarts the Teensy, as the card service does once the computer asks for it.
static void restartTeensy() {
    SCB_AIRCR = AIRCR_VECTKEY | AIRCR_SYSRESETREQ;
}

/// A chunk of a file and a page of a listing take about 5.5 KB, which RAM2 holds instead of the
/// main task's stack in RAM1. Its constructor runs at the start and sets the virtual table
/// pointer, which the start-up copies into RAM1 alone.
DMAMEM static CardService cardService(cardLink, storage, restartTeensy, CARD_RESOURCES,
                                      CARD_RESOURCE_COUNT);

/// Guards the running game's directory against the computer's writes.
static void guardCard(const char* directory) {
    cardService.guard(directory);
}

/// Arms the bumpers' contacts while a game is in Play, as the host asks.
static void armBumpers(bool armed) {
    solenoids.arm(armed);
}

/// Fires a coil of the boot film. The solenoid driver holds the pull time and the cool-down, and
/// a driver that failed its begin() fires nothing.
static bool fireFilmCoil(uint8_t coil) {
    return solenoids.fire(coil);
}

/// Gets whether replays are on, as the settings hold it. It is defined below the host's screens.
static bool replaysOn();

/// Writes the machine config's text for a replay's header.
static bool replayConfigText(char* out, size_t room, size_t& bytes) {
    return config.write(out, room, bytes);
}

/// Guards the replay being written against the computer's writes.
static void guardReplay(const char* path) {
    cardService.guardReplay(path);
}

/// Draws the seed of a game's random generator from the processor's random number generator. The
/// generator refills its pool in the background, and a pool still empty gives the clock instead,
/// so the main loop never waits for it.
static uint32_t drawSeed() {
    return Entropy.available() != 0 ? Entropy.random() : nowUs();
}

/// The recorder's page of a listing and its paths lie in RAM2. Its constructor runs at the start.
DMAMEM static ReplayRecorder replays(storage, replayBuffer, sizeof replayBuffer, replayConfig,
                                     sizeof replayConfig,
                                     {firmwareName, replaysOn, replayConfigText, guardReplay});

// The light shows of the modes of the game read last. Its constructor runs at the start.
EXTMEM static GameLights gameLights(lamps);
static Machine machine{screen,      sounds,      lamps,  videoPlayer, files,   seaLion,
                       viewFiles(), &gameLights, &drain, &scoop,      &replays};
static FilmCoils filmCoils(BOOT_FILM_COILS, BOOT_FILM_COIL_COUNT, fireFilmCoil);
// The host's show player holds its steps in RAM2. Its constructor runs at the start.
DMAMEM static HostLights hostLights(lamps);
// The games on the card share one interpreter, which the PSRAM holds with the loader's rooms.
// Their constructors run at the start.
EXTMEM static YamlTree::Entry gameEntries[GameLoader::TREE_ENTRIES];
EXTMEM static char gameTreeText[GameLoader::TREE_TEXT_BYTES];
EXTMEM static char gameFile[GameLoader::FILE_BYTES];
EXTMEM static char gameText[GameLoader::TEXT_BYTES];
EXTMEM static CardGames::Engine cardEngine;
// The shots the machine config offers every game, which the loader reads at each load.
EXTMEM static MachineShots machineShots;
// The lamps read their settings from here in their begin(), and lampSettings() fills it at the
// start. It is a third of the heap, which has to hold the lighting's frame and the lamps' effects.
EXTMEM static LampConfig lampConfig;
// The blocks the firmware's code takes from the heap. firmware/tools/heap-users.py fails the build
// when another file takes one and this sum lacks it.
static_assert(Lighting::roomBytes(CONFIG_LEDS) +
                      Ws2812Flexio2::roomBytes(CONFIG_LONGEST_CHAIN, Lighting::CHAINS) +
                      Lamps::roomBytes(CONFIG_LAMPS) + HEAP_SPARE_BYTES <=
                  HEAP_FLOOR_BYTES,
              "the LED chains and the lamps of config.yml leave the heap too little room");
static ScreenWait cardWait(screen, watchdog);
DMAMEM static GameLoader gameLoader(files, {gameEntries, gameTreeText, gameFile, gameText},
                                    &cardWait, &viewFiles(), &gameLights, &machineShots);
DMAMEM static CardGames cardGames(machine, gameLoader, cardEngine);
static GameHost host(machine, {armBumpers, guardCard, &hostLights, &filmCoils, &replays, drawSeed,
                               &cardGames});
static HostScreens screens(host, screen, files, storage, config, sounds, touch, backlight);

static bool replaysOn() {
    return screens.replays();
}

/// Gets what has the lights, nullptr while a computer may play its colors on them.
static const char* lightsTaken() {
    if (!host.ready()) {
        return "the boot film plays";
    }
    if (host.testing()) {
        return "the operator test runs";
    }
    return host.game() != nullptr ? "a game runs" : nullptr;
}

/// The computer's colors, whose frame lies in RAM2. The constructor runs at the start.
DMAMEM static LiveLights liveLights(lighting, usbPort, lightsTaken);

/// The port's default starts a 1 ms timer and a task for PJRC's MillisTimer and EventResponder,
/// which the firmware does not use.
namespace freertos {
void setup_event_responder() {}   // NOLINT(misc-use-internal-linkage): replaces the weak default
}   // namespace freertos

/// Blocks the 32 bytes at @p at, as PJRC guards the end of the static variables.
///
/// An overflowing stack then crashes at once instead of overwriting what lies below it.
///
/// @param at  The first of the 32 bytes.
static void guardStack(uintptr_t at) {
    SCB_MPU_RBAR = at | SCB_MPU_RBAR_REGION(GUARD_REGION) | SCB_MPU_RBAR_VALID;
    SCB_MPU_RASR = SCB_MPU_RASR_TEX(0) | SCB_MPU_RASR_AP(0) | SCB_MPU_RASR_XN |
                   SCB_MPU_RASR_SIZE(GUARD_SIZE) | SCB_MPU_RASR_ENABLE;
    asm volatile("dsb");
    asm volatile("isb");
}

/// Reads the start of a log file for the logger's begin().
///
/// @param path  The log file's full path.
/// @param head  Takes the file's first bytes.
/// @note        It waits for the card, so the main task calls it at start-up only.
FLASHMEM static LogFileStart readLogStart(const char* path, uint8_t (&head)[Logger::HEAD_BYTES]) {
    FileRequest r;
    storage.open(path).read(0, head, sizeof head, r);
    r.wait();
    return {head, r.bytes(), r.fileSize()};
}

#if defined(DEBUG)
/// Gets what an IR channel reads for a pull a computer sends.
///
/// @return  The ball for UP, the clear track for DOWN and the sensor for NONE.
FLASHMEM static IrFake irFakeOf(InputPull pull) {
    return pull == InputPull::UP     ? IrFake::BALL
           : pull == InputPull::DOWN ? IrFake::CLEAR
                                     : IrFake::OFF;
}
#endif

/// The main task: sets the machine up, then runs the main loop, which never waits.
static void runMainTask(void*) {
    useCoreFaultHandler();
    NVIC_SET_PRIORITY(IRQ_TEMPERATURE_PANIC, TEMPERATURE_PANIC_PRIORITY);
    NVIC_SET_PRIORITY(IRQ_GPIO6789, PIN_PRIORITY);
    // LEDs may light up in any color at power-on, so every chain turns black before the start
    // reads the card.
    if (!Lighting::blank()) {
        logWarning("main", "the LED chains get no black frame, so they keep their power-on colors");
    }

    // Without a card the log does not begin. Every line is then lost.
    const bool card = storage.begin();
    if (!deviceMonitor.watch(Device::SD_CARD, storage)) {
        logWarning("main", "the device monitor does not watch the card");
    }
    if (!backlight.begin()) {
        logWarning("main", "the backlight driver does not begin, so the backlight stays off");
    }
    // The screen shows the loading sign while the layouts wait for the card. The backlight comes on
    // at full brightness once the panel shows black, and takes the config's level once the config
    // is read. A display that does not begin leaves it off.
    const bool shown = display.begin();
    if (shown) {
        backlight.set(Backlight::FULL_PERCENT);
    } else {
        logWarning("main", "the display does not begin, so the screen stays dark");
    }
    screen.begin();
    static CardFile first(storage.openWriter(LOG_FIRST));
    static CardFile second(storage.openWriter(LOG_SECOND));
    static Logger logger(first, second, logBuffer, sizeof logBuffer);
    if (card) {
        static uint8_t firstHead[Logger::HEAD_BYTES];
        static uint8_t secondHead[Logger::HEAD_BYTES];
        logger.begin(readLogStart(LOG_FIRST, firstHead), readLogStart(LOG_SECOND, secondHead));
    }
    // The host's views read their layouts before the watchdog begins. Until the main loop runs,
    // only FreeRTOS's idle task feeds the watchdog. A slow card keeps the storage task busy for
    // seconds over the layouts' files, which starves the idle task. No coil can pull before the
    // watchdog begins, so the wait only delays the start. libyaml takes its buffers from the
    // heap, which still has all its room here.
    lv_obj_t* sign = controls::loading(ScreenAccess::hostLayer(screen));
    LayoutWarnings layoutWarnings;
    viewFiles().begin(files, layoutWarnings, &cardWait);
    lv_obj_delete(sign);
    // The watchdog begins ahead of the solenoids, so it guards the coils from their first pull.
    watchdog.watch(solenoids);
    watchdog.begin();
    watchdog.report();
    // Every coil pulls once, at the longest pull time, since the config is read after the log.
    if (!solenoids.begin()) {
        logWarning("main", "the solenoid driver does not begin, so no coil fires");
    }
    if (!deviceMonitor.watch(Device::SOLENOIDS, solenoids)) {
        logWarning("main", "the device monitor does not watch the solenoids");
    }
    // Without a card every setting takes its default.
    config.begin();
    if (shown) {
        backlight.setLevel(screenLevel(config));
    }
    solenoids.configure(solenoidSettings(config));
    machineShotSettings(config, machineShots);
    // The heap still has room for libyaml's buffers, which the lighting's and the lamps' memory
    // splits up next.
    screens.loadSaved(GAMES, GAME_COUNT);
    lampSettings(config, lampConfig);
    lamps.configure(lampConfig.settings);
    lighting.configure(lightingSettings(config, lampConfig.settings));
    if (!lighting.begin()) {
        logWarning("main", "the lighting does not begin, so no lamp lights");
    }
    // Without entries in ir.channels the driver does not begin, until the build step has run.
    static IrChannelEntry irEntries[IrSensing::CHANNELS];
    irSensing.configure(irEntries, irChannels(config, irEntries));
    if (!irSensing.begin()) {
        logWarning("main", "the IR sensing does not begin, so no ball is seen");
    }
    irRecorder.begin();
    if (!deviceMonitor.watch(Device::IR_SENSING, irSensing)) {
        logWarning("main", "the device monitor does not watch the IR sensing");
    }

    if (!audio.begin()) {
        logWarning("main", "the audio driver does not begin, so no sound plays");
    }

    // After the display, so the black screen does not wait for the touch controller.
    touch.configure(touchSettings(config));
    if (!touch.begin()) {
        logWarning("main", "the touch driver does not begin, so the screen takes no touch");
    }
    if (!deviceMonitor.watch(Device::TOUCH, touch)) {
        logWarning("main", "the device monitor does not watch the touch controller");
    }
    // The device monitor watches a sensor missing at the start as well, so its first check reports
    // it.
    if (!rotary.begin()) {
        logWarning("main", "the rotary sensor does not begin, so the sea lion reports no shot");
    }
    if (!deviceMonitor.watch(Device::ROTARY_SENSOR, rotary)) {
        logWarning("main", "the device monitor does not watch the rotary sensor");
    }
    if (!breakBeam.begin()) {
        logWarning("main", "the break beam does not begin, so no drained ball is seen");
    }
    if (!deviceMonitor.watch(Device::BREAK_BEAM, breakBeam)) {
        logWarning("main", "the device monitor does not watch the break beam");
    }
    // The contacts take every pin of the port expander that no switch sits on.
    const SwitchPins switches = switchPins(config);
    toggleSwitch.configure(switches.toggle);
    flipperButtons.configure(switches.flipperLeft, switches.flipperRight);
    contacts.configure(switches);
    if (!toggleSwitch.begin()) {
        logWarning("main", "the toggle switch does not begin, so no game sees it flipped");
    }
    // The switch reports no fault, so its tile shows only whether the machine has it.
    if (!toggleSwitch.fitted()) {
        deviceMonitor.leaveOut(Device::TOGGLE_SWITCH);
    }
    if (!flipperButtons.begin()) {
        logWarning("main", "the flipper buttons do not begin, so no game sees a press");
    }
    if (!contacts.begin()) {
        logWarning("main", "the contacts do not begin, so no stored ball and no hit is seen");
    }
    if (contacts.fitted() == 0) {
        deviceMonitor.leaveOut(Device::CONTACTS);
        deviceMonitor.leaveOut(Device::HIT_TARGETS);
    }
    if (!deviceMonitor.watch(Device::CONTACTS, contacts)) {
        logWarning("main", "the device monitor does not watch the contacts");
    }
    hitTargets.configure(hitTargetSettings(config, switches));
    if (!deviceMonitor.watch(Device::HIT_TARGETS, hitTargets)) {
        logWarning("main", "the device monitor does not watch the hit targets");
    }
    // A game that needs a part the machine lacks carries a warning in the game choice.
    MachineParts parts;
    parts.add(MachinePart::BELLS, hitTargets.fitted(EventType::BELL_HIT, 1) &&
                                      hitTargets.fitted(EventType::BELL_HIT, 2));
    parts.add(MachinePart::TARGETS, hitTargets.fitted(EventType::TARGET_HIT, 1) &&
                                        hitTargets.fitted(EventType::TARGET_HIT, 2));
    parts.add(MachinePart::FLIPPER_BUTTONS, flipperButtons.fitted());
    parts.add(MachinePart::TOGGLE_SWITCH, toggleSwitch.fitted());
    screens.machineHas(parts);
    servo.configure(servoSettings(config));
    drain.configure(drainSettings(config));
    if (!servo.begin()) {
        logWarning("main", "the servo does not begin, so the drain's seesaw stays where it is");
    }
    if (!deviceMonitor.watch(Device::SERVO, servo)) {
        logWarning("main", "the device monitor does not watch the servo");
    }

    videoPlayer.begin();
    if (!lamps.begin()) {
        logWarning("main", "the lamps do not begin, so no lamp lights");
    }
    if (!deviceMonitor.watch(Device::LED_CHAINS, lamps)) {
        logWarning("main", "the device monitor does not watch the lights");
    }
    if (!commands.add(CardService::PREFIX, cardService)) {
        logWarning("main", "the card service takes no command from the computer");
    }
    // The operator test reaches the drivers, which the host's pages hand it nothing of.
    DMAMEM static OperatorTest operatorTest(host, {solenoids, servo, rotary, breakBeam,
                                                   toggleSwitch, irRecorder, lamps, sounds, files,
                                                   config, usbPort, &logger, &contacts});
    screens.useTest(operatorTest);
    screens.useRecording(irRecorder);
    if (!commands.add(OperatorTest::PREFIX, operatorTest)) {
        logWarning("main", "the operator test takes no command from the computer");
    }
    // The status lines read the same drivers as the test.
    static StatusLines statusLines(host,
                                   {solenoids, servo, rotary, breakBeam, toggleSwitch, irRecorder,
                                    lamps, sounds, files, config, usbPort, &logger, &contacts});
    if (!commands.add(StatusLines::PREFIX, statusLines)) {
        logWarning("main", "the status lines take no command from the computer");
    }
    if (!commands.add(LiveLights::PREFIX, liveLights)) {
        logWarning("main", "the lights take no colors from the computer");
    }
    // A computer follows the running game through the replay the recorder writes.
    static ReplayWatch replayWatch(replays, usbPort, replayWatchQueue, sizeof replayWatchQueue);
    if (!commands.add(ReplayWatch::PREFIX, replayWatch)) {
        logWarning("main", "the replay watch takes no command from the computer");
    }
#if defined(DEBUG)
    // A computer fakes the sensors of a Teensy without the machine around it. The sense
    // lines take a pull on their pin, which their interrupt sees. The break beam and an IR channel
    // read their ball value for a pull up and their clear value for a pull down, which their
    // thresholds take.
    static const EventInjector::Input fakedInputs[] = {
        {"beam", [](InputPull pull) { return breakBeam.pull(pull); }},
        {"sense0", [](InputPull pull) { return solenoids.pullSense(0, pull); }},
        {"sense1", [](InputPull pull) { return solenoids.pullSense(1, pull); }},
        {"sense2", [](InputPull pull) { return solenoids.pullSense(2, pull); }},
        {"ir0", [](InputPull pull) { return irSensing.fake(0, irFakeOf(pull)); }},
        {"ir1", [](InputPull pull) { return irSensing.fake(1, irFakeOf(pull)); }},
        {"ir2", [](InputPull pull) { return irSensing.fake(2, irFakeOf(pull)); }},
        {"ir3", [](InputPull pull) { return irSensing.fake(3, irFakeOf(pull)); }},
        {"ir4", [](InputPull pull) { return irSensing.fake(4, irFakeOf(pull)); }},
        {"ir5", [](InputPull pull) { return irSensing.fake(5, irFakeOf(pull)); }},
        {"ir6", [](InputPull pull) { return irSensing.fake(6, irFakeOf(pull)); }},
        {"ir7", [](InputPull pull) { return irSensing.fake(7, irFakeOf(pull)); }},
        {"ir8", [](InputPull pull) { return irSensing.fake(8, irFakeOf(pull)); }},
        {"ir9", [](InputPull pull) { return irSensing.fake(9, irFakeOf(pull)); }},
        {"ir10", [](InputPull pull) { return irSensing.fake(10, irFakeOf(pull)); }},
        {"ir11", [](InputPull pull) { return irSensing.fake(11, irFakeOf(pull)); }},
        {"ir12", [](InputPull pull) { return irSensing.fake(12, irFakeOf(pull)); }},
        {"ir13", [](InputPull pull) { return irSensing.fake(13, irFakeOf(pull)); }},
        {"ir14", [](InputPull pull) { return irSensing.fake(14, irFakeOf(pull)); }},
        {"ir15", [](InputPull pull) { return irSensing.fake(15, irFakeOf(pull)); }},
    };
    static EventInjector injector(events, usbPort, fakedInputs,
                                  sizeof fakedInputs / sizeof fakedInputs[0]);
    if (!injector.begin() || !commands.add(EventInjector::PREFIX, injector)) {
        logWarning("main", "the event injector takes no command from the computer");
    }
#endif

    sounds.configure(soundSettings(config));
    sounds.begin();
    // The sea lion counts from the sensor's first position.
    seaLion.begin(rotary.position());
    machine.bumpers = &bumpers;
    // The components take a driver event in this order, and the first that takes it ends the
    // offer.
    if (!host.add(screen) || !host.add(sounds) || !host.add(videoPlayer) || !host.add(seaLion) ||
        !host.add(bumpers) || !host.add(hitTargets) || !host.add(drain) || !host.add(scoop)) {
        logWarning("main", "the game host does not take every component");
    }
    snprintf(firmwareName, sizeof firmwareName, "%s %s %s", FIRMWARE_VERSION, FIRMWARE_BUILD,
             FIRMWARE_COMMIT);
    Entropy.Initialize();
    // The listing of the replays ends while the boot film plays.
    replays.begin();
    // The host's screens lead to the first game after the boot film.
    host.begin(GAMES, GAME_COUNT, screens.bootFilm(), false);
    screens.restarted(restartOf(watchdog));
    screens.begin();

    checkInterruptPriorities();
    checkHeapSpare();

    watchdog.loopStarts();
    for (;;) {
        // One event past the cap shows that more waited. It stays first for the next pass, so the
        // order holds.
        static DriverEvent pending[EVENTS_PER_PASS + 1];
        static uint32_t carried = 0;
        const uint32_t n = carried + events.read(pending + carried, EVENTS_PER_PASS + 1 - carried);
        const uint32_t taken = n > EVENTS_PER_PASS ? EVENTS_PER_PASS : n;
        if (n > EVENTS_PER_PASS) {
            DEBUG_LOG("main: more than %lu driver events waited for one pass\n", EVENTS_PER_PASS);
        }
        for (uint32_t i = 0; i < taken; ++i) {
            host.dispatch(pending[i]);
        }
        carried = n - taken;
        if (carried != 0) {
            pending[0] = pending[EVENTS_PER_PASS];
        }
        host.update(nowUs());
        screens.update();
        operatorTest.update();
        statusLines.update();
        commands.update();
        cardService.update();
        irSensing.update();
        irRecorder.update();
        logger.update();
        replays.update();
        replayWatch.update();
        screen.render();
        if (!liveLights.update(nowUs())) {
            lamps.update(nowUs());
        }
        sendDebugLog();
        yield();
        watchdog.check();
    }
}

/// The main task's stack is the rest of RAM1, between PJRC's guard behind the static variables and
/// a guard below the interrupts' stack of configMAIN_STACK_DEPTH bytes at the top of RAM1.
FLASHMEM void setup() {
    startClock();   // before anything takes a time
    const uintptr_t bottom = reinterpret_cast<uintptr_t>(_ebss) + GUARD_BYTES;
    const uintptr_t guard =
        reinterpret_cast<uintptr_t>(_estack) - configMAIN_STACK_DEPTH - GUARD_BYTES;
    guardStack(guard);
    xTaskCreateStatic(runMainTask, "main", (guard - bottom) / sizeof(StackType_t), nullptr, 1,
                      reinterpret_cast<StackType_t*>(bottom), &mainTask);
    vTaskStartScheduler();   // sets every interrupt to priority 128 and never returns
}

/// Never runs, since the main task carries the main loop.
void loop() {}
