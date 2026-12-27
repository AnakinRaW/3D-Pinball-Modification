// The instances of test-drivers.h, made in the order of the firmware's main.cpp.

#include "test-drivers.h"
#include "components/file-system.h"
#include "components/hit-targets.h"
#include "components/rotating-sea-lion.h"
#include "components/screen.h"
#include "components/sounds.h"
#include "components/video-player.h"
#include "core/event-queue.h"
#include "drivers/audio.h"
#include "drivers/backlight.h"
#include "drivers/break-beam.h"
#include "drivers/contacts.h"
#include "drivers/display.h"
#include "drivers/ir-phases.h"
#include "drivers/ir-sensing.h"
#include "drivers/lighting.h"
#include "drivers/solenoid-driver.h"
#include "drivers/magnetic-rotary.h"
#include "drivers/storage.h"
#include "drivers/toggle-switch.h"
#include "drivers/flipper-buttons.h"
#include "drivers/touch.h"
#include "io/i2c-bus.h"
#include "io/port-expander.h"

namespace test {

AudioDriver audio(events);
FileSystem files(storage);
Sounds sounds(audio, files);
Backlight backlight;
Display display;
Touch touch(io::wireBus, events, driverTick);
Screen screen(display);
VideoPlayer videoPlayer(screen, files, sounds);
SolenoidDriver solenoids(events, driverTick);
Lighting lighting;
IrPhases irPhases;
IrSensing irSensing(irPhases, events);
BreakBeamDriver breakBeam(events, irSensing);
io::PortExpander expander(io::wire2Bus, driverTick);
ContactDriver contacts(expander, events);
HitTargets hitTargets(contacts);
ToggleSwitch toggleSwitch(expander, events, driverTick);
FlipperButtons flipperButtons(expander, events, driverTick);
MagneticRotaryDriver rotary(io::wire2Bus, events, driverTick);
RotatingSeaLion seaLion;

}   // namespace test
