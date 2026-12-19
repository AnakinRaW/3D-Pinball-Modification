// Names in plain words why a device failed, from the error code its driver reported, for the
// start report, the list of failed devices and the operator test's stations.
//
// Design: docs/firmware/error-handling.md.
#pragma once
#include "core/device-monitor.h"
#include <stddef.h>
#include <stdint.h>

/// The longest cause with its end, which a line of an operator test's station holds.
constexpr size_t FAULT_CAUSE_BYTES = 32;

/// Writes in plain words why a device failed, as a sentence without its full stop.
///
/// @param code  The error code the device's driver reported. A code of flags is read from its
///              highest-ranked flag, and a code the device does not give names the device's
///              general failure.
/// @param out   Takes the cause.
/// @return      Whether the whole cause fit into @p out.
///
/// The toggle switch with the flag of a chip that gives no answer gets "No answer from the
/// expander".
bool faultCause(Device d, uint32_t code, char (&out)[FAULT_CAUSE_BYTES]);
