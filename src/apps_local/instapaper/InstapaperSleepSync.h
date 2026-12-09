#pragma once

namespace instapaper {

// Best-effort silent two-way sync executed after the sleep screen is already
// painted on the panel, before deep sleep powers down. Returns true if the
// user pressed the power button during sync to wake the device back up (caller
// should abort deep sleep and restart). Returns false in all normal paths.
bool sleepSync();

}  // namespace instapaper
