#pragma once

#include "types.hpp"
#include <ftxui/component/component.hpp>

namespace organ {
namespace tui {

// Launch the TUI application
// state: application state (config, devices, repos, layout, etc.)
// Blocks until user quits (q or Esc)
void run_tui(AppState& state);

// Individual view components
namespace views {

// Devices view: list configured peer devices
ftxui::Component devices_view(AppState& state);

// Repos view: table of cached repositories from registry
ftxui::Component repos_view(AppState& state);

// Layout view: this-device layout + diff against selected peer
ftxui::Component layout_view(AppState& state);

// Sync view: trigger pull from selected peer, show status
ftxui::Component sync_view(AppState& state);

} // namespace views

} // namespace tui
} // namespace organ
