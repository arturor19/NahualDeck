#pragma once

/// Changing between the desktop skin and the touch interface of NahualDeck. Each one is
/// a different way of starting the program, so the change is a restart: it is asked for
/// here, the running interface closes as usual (saving everything) and main() starts the
/// program again just before ending.
namespace mixxx::uiswitch {

/// after this run, start again with the touch interface (`touch`) or the desktop one
void request(bool touch);
/// the closing was cancelled
void cancel();
/// called by main() once everything is shut down
void relaunchIfRequested();

} // namespace mixxx::uiswitch
