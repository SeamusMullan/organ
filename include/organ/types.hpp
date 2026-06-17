#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <ctime>

namespace organ {

// Git hosting provider
enum class Provider {
    GitHub,
    GitLab,
    Unknown
};

// Sync operation status
enum class SyncStatus {
    Idle,
    Connecting,
    Syncing,
    Complete,
    Error
};

// Remote repository metadata
struct Repo {
    std::string name;           // Repository name
    std::string full_name;      // owner/repo or namespace/project
    std::string owner;          // Owner or organization
    std::string clone_url;      // HTTPS clone URL
    std::string ssh_url;        // SSH clone URL
    bool has_lfs = false;       // LFS enabled
    uint64_t size_kb = 0;       // Size in kilobytes
    Provider provider = Provider::Unknown;
};

// Peer device configuration
struct Device {
    std::string name;           // Device identifier
    std::string host;           // Hostname or IP
    uint16_t port = 0;          // TCP port for sync protocol
};

// Local layout entry (discovered repo on this device)
struct LayoutEntry {
    std::string repo_name;      // Repository name
    std::string abs_path;       // Absolute path on filesystem
    bool exists = true;         // Directory exists
};

// File metadata for sync protocol
struct FileMeta {
    std::string relpath;        // Relative path within repo
    uint64_t size = 0;          // Size in bytes
    std::string sha256_hex;     // SHA-256 hash (64 hex chars)
    std::time_t mtime = 0;      // Modification time (Unix timestamp)
};

// Application global state
struct AppState {
    // Configuration
    std::string github_token;
    std::string gitlab_token;
    std::string gitlab_host;
    std::string this_device_name;

    // Devices and repos
    std::vector<Device> devices;
    std::vector<Repo> repos;
    std::vector<LayoutEntry> layout;

    // Runtime state
    SyncStatus sync_status = SyncStatus::Idle;
    std::string status_message;
    int selected_device_idx = 0;
    int selected_repo_idx = 0;
};

} // namespace organ
