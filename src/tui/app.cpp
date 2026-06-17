#include "organ/tui.hpp"
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/component/component.hpp>
#include <ftxui/dom/elements.hpp>

using namespace ftxui;

namespace organ {
namespace tui {

void run_tui(AppState& state) {
    auto screen = ScreenInteractive::Fullscreen();

    // Create view components
    auto devices = views::devices_view(state);
    auto repos = views::repos_view(state);
    auto layout = views::layout_view(state);
    auto sync = views::sync_view(state);

    // Tab menu state
    int tab_index = 0;
    std::vector<std::string> tab_entries = {"Devices", "Repos", "Layout", "Sync"};

    // Create horizontal tab menu using Toggle
    auto tab_menu = Toggle(&tab_entries, &tab_index);

    // Container to switch between views based on selected tab
    auto view_container = Container::Tab(
        {
            devices,
            repos,
            layout,
            sync,
        },
        &tab_index
    );

    // Main container: tab menu + active view
    auto main_container = Container::Vertical({
        tab_menu,
        view_container,
    });

    // Renderer for the complete UI
    auto renderer = Renderer(main_container, [&] {
        return vbox({
            // Header
            text("Organ - Cross-Device Repo Orchestration") | bold | center | bgcolor(Color::Blue),
            separator(),
            // Tab menu
            tab_menu->Render() | center,
            separator(),
            // Active view (Container::Tab handles rendering based on tab_index)
            view_container->Render() | flex,
            // Footer
            separator(),
            hbox({
                text("q/Esc: Quit") | dim,
                text(" | ") | dim,
                text("Tab/Arrow Keys: Navigate") | dim,
            }) | center,
        });
    });

    // Add keyboard event handling for quit (q or Esc) and navigation
    auto component_with_exit = CatchEvent(renderer, [&](Event event) {
        // Quit on q or Esc
        if (event == Event::Character('q') || event == Event::Escape) {
            screen.Exit();
            return true;
        }

        // Arrow keys for device/repo selection
        if (event == Event::ArrowDown) {
            if (tab_index == 0 && !state.devices.empty()) {
                // Devices view: navigate down
                if (state.selected_device_idx < static_cast<int>(state.devices.size()) - 1) {
                    state.selected_device_idx++;
                    return true;
                }
            } else if (tab_index == 1 && !state.repos.empty()) {
                // Repos view: navigate down
                if (state.selected_repo_idx < static_cast<int>(state.repos.size()) - 1) {
                    state.selected_repo_idx++;
                    return true;
                }
            }
        }

        if (event == Event::ArrowUp) {
            if (tab_index == 0 && !state.devices.empty()) {
                // Devices view: navigate up
                if (state.selected_device_idx > 0) {
                    state.selected_device_idx--;
                    return true;
                }
            } else if (tab_index == 1 && !state.repos.empty()) {
                // Repos view: navigate up
                if (state.selected_repo_idx > 0) {
                    state.selected_repo_idx--;
                    return true;
                }
            }
        }

        return false;
    });

    // Run the event loop
    screen.Loop(component_with_exit);
}

} // namespace tui
} // namespace organ
