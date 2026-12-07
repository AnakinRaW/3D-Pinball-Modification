// The firmware's slide files: the layouts of the host's views and the slides of the built-in games,
// which the firmware carries, each held to what its view needs of it.
#pragma once
#include "components/slide-files.h"

/// Gets the firmware's slide files, which every view builds from.
///
/// @note  The main loop.
SlideFiles& viewFiles();
