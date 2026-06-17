#include "organ/config.hpp"
#include <toml++/toml.h>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;

namespace organ {
namespace config {

std::string get_config_dir() {
    const char* xdg_config = std::getenv("XDG_CONFIG_HOME");
    if (xdg_config && xdg_config[0] != '\0') {
        return std::string(xdg_config) + "/organ";
    }

    const char* home = std::getenv("HOME");
    if (home && home[0] != '\0') {
        return std::string(home) + "/.config/organ";
    }

    return "./organ_config";  // Fallback
}

std::string ensure_config_dir() {
    std::string config_dir = get_config_dir();

    try {
        if (!fs::exists(config_dir)) {
            fs::create_directories(config_dir);

            // Create default settings.toml
            std::string settings_path = config_dir + "/settings.toml";
            std::ofstream settings(settings_path);
            if (!settings.is_open()) {
                return "Failed to create settings.toml";
            }
            settings << "# Organ configuration\n";
            settings << "github_token = \"\"\n";
            settings << "gitlab_token = \"\"\n";
            settings << "gitlab_host = \"https://gitlab.com\"\n";
            settings << "this_device_name = \"default\"\n";
            if (settings.fail()) {
                return "Failed to write settings.toml";
            }
            settings.close();

            // Create empty devices.toml
            std::string devices_path = config_dir + "/devices.toml";
            std::ofstream devices(devices_path);
            if (!devices.is_open()) {
                return "Failed to create devices.toml";
            }
            devices << "# Peer devices\n";
            devices << "[[device]]\n";
            devices << "# name = \"laptop\"\n";
            devices << "# host = \"192.168.1.10\"\n";
            devices << "# port = 9876\n";
            if (devices.fail()) {
                return "Failed to write devices.toml";
            }
            devices.close();

            // Create empty repos.toml
            std::string repos_path = config_dir + "/repos.toml";
            std::ofstream repos(repos_path);
            if (!repos.is_open()) {
                return "Failed to create repos.toml";
            }
            repos << "# Cached repository registry\n";
            if (repos.fail()) {
                return "Failed to write repos.toml";
            }
            repos.close();
        }
        return "";
    } catch (const std::exception& e) {
        return std::string("Failed to create config directory: ") + e.what();
    }
}

Result<Settings> load_settings() {
    Result<Settings> result;

    std::string config_dir = get_config_dir();
    std::string path = config_dir + "/settings.toml";

    // Return defaults if file doesn't exist
    if (!fs::exists(path)) {
        Settings settings;
        settings.github_token = "";
        settings.gitlab_token = "";
        settings.gitlab_host = "https://gitlab.com";
        settings.this_device_name = "default";
        result.value = settings;
        return result;
    }

    try {
        auto tbl = toml::parse_file(path);
        Settings settings;
        settings.github_token = tbl["github_token"].value_or("");
        settings.gitlab_token = tbl["gitlab_token"].value_or("");
        settings.gitlab_host = tbl["gitlab_host"].value_or("https://gitlab.com");
        settings.this_device_name = tbl["this_device_name"].value_or("default");
        result.value = settings;
    } catch (const std::exception& e) {
        result.error = std::string("Failed to parse settings.toml: ") + e.what();
    }

    return result;
}

Result<void> save_settings(const Settings& settings) {
    Result<void> result;

    std::string config_dir = get_config_dir();
    std::string path = config_dir + "/settings.toml";

    try {
        toml::table tbl;
        tbl.insert_or_assign("github_token", settings.github_token);
        tbl.insert_or_assign("gitlab_token", settings.gitlab_token);
        tbl.insert_or_assign("gitlab_host", settings.gitlab_host);
        tbl.insert_or_assign("this_device_name", settings.this_device_name);

        std::ofstream file(path);
        if (!file.is_open()) {
            result.error = "Failed to open settings.toml for writing";
            return result;
        }
        file << tbl;
        if (file.fail()) {
            result.error = "Failed to write settings.toml";
            return result;
        }
        file.close();

        // result.error remains empty on success
    } catch (const std::exception& e) {
        result.error = std::string("Failed to write settings.toml: ") + e.what();
    }

    return result;
}

Result<std::vector<Device>> load_devices() {
    Result<std::vector<Device>> result;

    std::string config_dir = get_config_dir();
    std::string path = config_dir + "/devices.toml";

    if (!fs::exists(path)) {
        result.value = std::vector<Device>();  // Empty list is OK
        return result;
    }

    try {
        auto tbl = toml::parse_file(path);
        std::vector<Device> devices;

        if (auto arr = tbl["device"].as_array()) {
            for (auto& elem : *arr) {
                if (auto device_tbl = elem.as_table()) {
                    Device dev;
                    dev.name = (*device_tbl)["name"].value_or("");
                    dev.host = (*device_tbl)["host"].value_or("");
                    dev.port = (*device_tbl)["port"].value_or(9876);
                    devices.push_back(dev);
                }
            }
        }

        result.value = devices;
    } catch (const std::exception& e) {
        result.error = std::string("Failed to parse devices.toml: ") + e.what();
    }

    return result;
}

Result<void> save_devices(const std::vector<Device>& devices) {
    Result<void> result;

    std::string config_dir = get_config_dir();
    std::string path = config_dir + "/devices.toml";

    try {
        toml::table tbl;
        toml::array arr;

        for (const auto& dev : devices) {
            toml::table dev_tbl;
            dev_tbl.insert_or_assign("name", dev.name);
            dev_tbl.insert_or_assign("host", dev.host);
            dev_tbl.insert_or_assign("port", dev.port);
            arr.push_back(dev_tbl);
        }

        tbl.insert_or_assign("device", arr);

        std::ofstream file(path);
        if (!file.is_open()) {
            result.error = "Failed to open devices.toml for writing";
            return result;
        }
        file << tbl;
        if (file.fail()) {
            result.error = "Failed to write devices.toml";
            return result;
        }
        file.close();

        // result.error remains empty on success
    } catch (const std::exception& e) {
        result.error = std::string("Failed to write devices.toml: ") + e.what();
    }

    return result;
}

Result<std::vector<Repo>> load_repos() {
    Result<std::vector<Repo>> result;

    std::string config_dir = get_config_dir();
    std::string path = config_dir + "/repos.toml";

    if (!fs::exists(path)) {
        result.value = std::vector<Repo>();  // Empty list is OK
        return result;
    }

    try {
        auto tbl = toml::parse_file(path);
        std::vector<Repo> repos;

        if (auto arr = tbl["repo"].as_array()) {
            for (auto& elem : *arr) {
                if (auto repo_tbl = elem.as_table()) {
                    Repo repo;
                    repo.name = (*repo_tbl)["name"].value_or("");
                    repo.full_name = (*repo_tbl)["full_name"].value_or("");
                    repo.owner = (*repo_tbl)["owner"].value_or("");
                    repo.clone_url = (*repo_tbl)["clone_url"].value_or("");
                    repo.ssh_url = (*repo_tbl)["ssh_url"].value_or("");
                    repo.has_lfs = (*repo_tbl)["has_lfs"].value_or(false);
                    repo.size_kb = (*repo_tbl)["size_kb"].value_or(0);

                    std::string provider_str = (*repo_tbl)["provider"].value_or("");
                    if (provider_str == "GitHub") repo.provider = Provider::GitHub;
                    else if (provider_str == "GitLab") repo.provider = Provider::GitLab;
                    else repo.provider = Provider::Unknown;

                    repos.push_back(repo);
                }
            }
        }

        result.value = repos;
    } catch (const std::exception& e) {
        result.error = std::string("Failed to parse repos.toml: ") + e.what();
    }

    return result;
}

Result<void> save_repos(const std::vector<Repo>& repos) {
    Result<void> result;

    std::string config_dir = get_config_dir();
    std::string path = config_dir + "/repos.toml";

    try {
        toml::table tbl;
        toml::array arr;

        for (const auto& repo : repos) {
            toml::table repo_tbl;
            repo_tbl.insert_or_assign("name", repo.name);
            repo_tbl.insert_or_assign("full_name", repo.full_name);
            repo_tbl.insert_or_assign("owner", repo.owner);
            repo_tbl.insert_or_assign("clone_url", repo.clone_url);
            repo_tbl.insert_or_assign("ssh_url", repo.ssh_url);
            repo_tbl.insert_or_assign("has_lfs", repo.has_lfs);
            repo_tbl.insert_or_assign("size_kb", static_cast<int64_t>(repo.size_kb));

            std::string provider_str;
            if (repo.provider == Provider::GitHub) provider_str = "GitHub";
            else if (repo.provider == Provider::GitLab) provider_str = "GitLab";
            else provider_str = "Unknown";
            repo_tbl.insert_or_assign("provider", provider_str);

            arr.push_back(repo_tbl);
        }

        tbl.insert_or_assign("repo", arr);

        std::ofstream file(path);
        if (!file.is_open()) {
            result.error = "Failed to open repos.toml for writing";
            return result;
        }
        file << tbl;
        if (file.fail()) {
            result.error = "Failed to write repos.toml";
            return result;
        }
        file.close();

        // result.error remains empty on success
    } catch (const std::exception& e) {
        result.error = std::string("Failed to write repos.toml: ") + e.what();
    }

    return result;
}

} // namespace config
} // namespace organ
