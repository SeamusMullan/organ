#include "organ/tui.hpp"
#include <ftxui/component/component.hpp>
#include <ftxui/dom/elements.hpp>
#include <sstream>
#include <iomanip>

using namespace ftxui;

namespace organ {
namespace tui {
namespace views {

// Helper: format bytes to human-readable string
static std::string format_size(uint64_t kb) {
    if (kb < 1024) {
        return std::to_string(kb) + " KB";
    } else if (kb < 1024 * 1024) {
        return std::to_string(kb / 1024) + " MB";
    } else {
        std::ostringstream oss;
        oss << std::fixed << std::setprecision(2) << (kb / 1024.0 / 1024.0) << " GB";
        return oss.str();
    }
}

// Helper: provider enum to string
static std::string provider_to_string(Provider p) {
    switch (p) {
        case Provider::GitHub: return "GitHub";
        case Provider::GitLab: return "GitLab";
        case Provider::Unknown: return "Unknown";
        default: return "Unknown";
    }
}

// Helper: sync status enum to string
static std::string sync_status_to_string(SyncStatus s) {
    switch (s) {
        case SyncStatus::Idle: return "Idle";
        case SyncStatus::Connecting: return "Connecting";
        case SyncStatus::Syncing: return "Syncing";
        case SyncStatus::Complete: return "Complete";
        case SyncStatus::Error: return "Error";
        default: return "Unknown";
    }
}

Component devices_view(AppState& state) {
    // Render list of devices
    return Renderer([&state] {
        if (state.devices.empty()) {
            return vbox({
                text("No devices configured") | center,
                text("Edit devices.toml to add peer devices") | dim | center,
            });
        }

        Elements rows;
        rows.push_back(hbox({
            text("Name") | bold | size(WIDTH, EQUAL, 20),
            separator(),
            text("Host") | bold | size(WIDTH, EQUAL, 30),
            separator(),
            text("Port") | bold | size(WIDTH, EQUAL, 10),
        }));
        rows.push_back(separator());

        for (size_t i = 0; i < state.devices.size(); ++i) {
            const auto& dev = state.devices[i];
            auto row = hbox({
                text(dev.name) | size(WIDTH, EQUAL, 20),
                separator(),
                text(dev.host) | size(WIDTH, EQUAL, 30),
                separator(),
                text(std::to_string(dev.port)) | size(WIDTH, EQUAL, 10),
            });

            // Highlight selected device (bounds-checked)
            if (state.selected_device_idx >= 0 &&
                static_cast<size_t>(state.selected_device_idx) == i) {
                row = row | inverted;
            }

            rows.push_back(row);
        }

        return vbox({
            text("Configured Peer Devices") | bold,
            separator(),
            vbox(rows) | border,
            text("") | flex,
            hbox({
                text("This device: "),
                text(state.this_device_name) | bold,
            }) | dim,
        });
    });
}

Component repos_view(AppState& state) {
    // Render table of repositories
    return Renderer([&state] {
        if (state.repos.empty()) {
            return vbox({
                text("No repositories cached") | center,
                text("Run 'organ fetch' to populate from configured registries") | dim | center,
            });
        }

        Elements rows;
        rows.push_back(hbox({
            text("Name") | bold | size(WIDTH, EQUAL, 25),
            separator(),
            text("Owner") | bold | size(WIDTH, EQUAL, 20),
            separator(),
            text("Provider") | bold | size(WIDTH, EQUAL, 10),
            separator(),
            text("Size") | bold | size(WIDTH, EQUAL, 12),
            separator(),
            text("LFS") | bold | size(WIDTH, EQUAL, 5),
        }));
        rows.push_back(separator());

        for (size_t i = 0; i < state.repos.size(); ++i) {
            const auto& repo = state.repos[i];
            auto row = hbox({
                text(repo.name) | size(WIDTH, EQUAL, 25),
                separator(),
                text(repo.owner) | size(WIDTH, EQUAL, 20),
                separator(),
                text(provider_to_string(repo.provider)) | size(WIDTH, EQUAL, 10),
                separator(),
                text(format_size(repo.size_kb)) | size(WIDTH, EQUAL, 12),
                separator(),
                text(repo.has_lfs ? "Yes" : "No") | size(WIDTH, EQUAL, 5),
            });

            // Highlight selected repo (bounds-checked)
            if (state.selected_repo_idx >= 0 &&
                static_cast<size_t>(state.selected_repo_idx) == i) {
                row = row | inverted;
            }

            rows.push_back(row);
        }

        return vbox({
            text("Cached Repositories") | bold,
            separator(),
            vbox(rows) | vscroll_indicator | frame | flex,
            text("") | flex,
            hbox({
                text("Total: "),
                text(std::to_string(state.repos.size()) + " repositories") | bold,
            }) | dim,
        });
    });
}

Component layout_view(AppState& state) {
    // Render local layout and diff against selected peer
    return Renderer([&state] {
        if (state.layout.empty()) {
            return vbox({
                text("No local repositories discovered") | center,
                text("Run 'organ scan' to find git repositories") | dim | center,
            });
        }

        Elements rows;
        rows.push_back(text("Local Layout") | bold);
        rows.push_back(separator());

        rows.push_back(hbox({
            text("Repository") | bold | size(WIDTH, EQUAL, 30),
            separator(),
            text("Path") | bold | size(WIDTH, EQUAL, 60),
            separator(),
            text("Status") | bold | size(WIDTH, EQUAL, 10),
        }));
        rows.push_back(separator());

        for (const auto& entry : state.layout) {
            auto status_text = entry.exists ? text("OK") | color(Color::Green) : text("Missing") | color(Color::Red);
            rows.push_back(hbox({
                text(entry.repo_name) | size(WIDTH, EQUAL, 30),
                separator(),
                text(entry.abs_path) | size(WIDTH, EQUAL, 60),
                separator(),
                status_text | size(WIDTH, EQUAL, 10),
            }));
        }

        return vbox({
            vbox(rows) | border | vscroll_indicator | frame | flex,
            text("") | flex,
            hbox({
                text("Total: "),
                text(std::to_string(state.layout.size()) + " repositories") | bold,
            }) | dim,
            text("") | flex,
            text("Note: Use 'organ diff <peer>' to compare layouts") | dim,
        });
    });
}

Component sync_view(AppState& state) {
    // Render sync controls and status
    return Renderer([&state] {
        Elements content;

        // Sync status header
        content.push_back(text("Sync Status") | bold);
        content.push_back(separator());

        auto status_str = sync_status_to_string(state.sync_status);
        Element status_elem;
        switch (state.sync_status) {
            case SyncStatus::Idle:
                status_elem = text(status_str) | color(Color::White);
                break;
            case SyncStatus::Connecting:
            case SyncStatus::Syncing:
                status_elem = text(status_str) | color(Color::Yellow);
                break;
            case SyncStatus::Complete:
                status_elem = text(status_str) | color(Color::Green);
                break;
            case SyncStatus::Error:
                status_elem = text(status_str) | color(Color::Red);
                break;
        }

        content.push_back(hbox({
            text("Status: "),
            status_elem,
        }));

        // Status message
        if (!state.status_message.empty()) {
            content.push_back(text(""));
            content.push_back(text(state.status_message) | dim);
        }

        content.push_back(text(""));
        content.push_back(separator());

        // Selected device and repo info
        if (!state.devices.empty() && state.selected_device_idx >= 0 &&
            state.selected_device_idx < static_cast<int>(state.devices.size())) {
            const auto& dev = state.devices[state.selected_device_idx];
            content.push_back(hbox({
                text("Source Device: "),
                text(dev.name + " (" + dev.host + ":" + std::to_string(dev.port) + ")") | bold,
            }));
        } else {
            content.push_back(text("No device selected") | dim);
        }

        if (!state.repos.empty() && state.selected_repo_idx >= 0 &&
            state.selected_repo_idx < static_cast<int>(state.repos.size())) {
            const auto& repo = state.repos[state.selected_repo_idx];
            content.push_back(hbox({
                text("Repository: "),
                text(repo.full_name) | bold,
            }));
        } else {
            content.push_back(text("No repository selected") | dim);
        }

        content.push_back(text(""));
        content.push_back(separator());
        content.push_back(text(""));

        // Instructions
        content.push_back(text("Sync Operations") | bold);
        content.push_back(text(""));
        content.push_back(text("Use the CLI to perform sync operations:") | dim);
        content.push_back(text("  organ pull <device> <repo>") | dim);
        content.push_back(text("  organ serve                  (start sync server)") | dim);

        content.push_back(text("") | flex);

        return vbox(content) | border;
    });
}

} // namespace views
} // namespace tui
} // namespace organ
