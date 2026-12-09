#pragma once

namespace instapaper {

// Best-effort silent two-way sync executed after the sleep screen is already
// painted on the panel, before deep sleep powers down. Returns immediately
// when unpaired, low on battery, clean-and-recent, or offline. Never touches
// the display.
void sleepSync();

}  // namespace instapaper
