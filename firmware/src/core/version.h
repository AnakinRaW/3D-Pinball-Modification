// The firmware's version, which the log writes at every start and the card service names in its
// greeting. It is raised by hand with every release build that goes into the machine.
#pragma once

constexpr char FIRMWARE_VERSION[] = "0.1.0";
// The kind of build, which the log's banner and the card service's greeting name beside the
// version.
#if defined(DEBUG)
constexpr char FIRMWARE_BUILD[] = "debug";
#else
constexpr char FIRMWARE_BUILD[] = "release";
#endif
