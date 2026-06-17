#pragma once

#include "types.hpp"
#include <string>
#include <vector>
#include <optional>

namespace organ {
namespace config {

// Settings from settings.toml
struct Settings {
    std::string github_token;
    std::string gitlab_token;
    std::string gitlab_host;
    std::string this_device_name;
};

// Result type for I/O operations
template<typename T>
struct Result {
    std::optional<T> value;
    std::string error;

    bool ok() const { return value.has_value(); }
    operator bool() const { return ok(); }
};

// Specialization for void (no value to store)
template<>
struct Result<void> {
    std::string error;

    bool ok() const { return error.empty(); }
    operator bool() const { return ok(); }
};

// Get the configuration directory path (respects XDG_CONFIG_HOME, defaults to ~/.config/organ)
std::string get_config_dir();

// Ensure config directory exists; create with default files if missing
// Returns error message on failure, empty string on success
std::string ensure_config_dir();

// Load settings.toml from config directory
Result<Settings> load_settings();

// Save settings.toml to config directory
Result<void> save_settings(const Settings& settings);

// Load devices.toml (list of peer devices)
Result<std::vector<Device>> load_devices();

// Save devices.toml
Result<void> save_devices(const std::vector<Device>& devices);

// Load repos.toml (cached registry from last fetch)
Result<std::vector<Repo>> load_repos();

// Save repos.toml (cache registry results)
Result<void> save_repos(const std::vector<Repo>& repos);

} // namespace config
} // namespace organ
